/* The compensation of the BME280 with libq (https://github.com/PeterNeiss/libq).
 *
 * The formulas are the data sheet's, as in the double version of bme280.c. Each
 * number's range and step size are part of its type, so no intermediate result
 * overflows, and each result is rounded where it is stored. */
#include <algorithm>
#include <cstdint>

#include <q/id.hpp>
#include <q/units.hpp>

#include "bme280_defs.h"

namespace
{

using namespace q::literals;
using q::clamp;
using q::div;
using q::id;
using q::mul;
using q::round_half_away;
using q::si::degree_Celsius;
using q::si::pascal;
using q::units::percent;

/* What the registers hold. */
using u8 = id<"[0..255]">;
using s8 = id<"[-128..127]">;
using s12 = id<"[-2048..2047]">;
using u16 = id<"[0..65535]">;
using s16 = id<"[-32768..32767]">;
using adc16 = id<"[0..65535]">;
using adc20 = id<"[0..1048575]">;

/* The temperature in steps of 1/5120 degree, which the other two formulas take. */
using t_fine = id<"[-4194304..4194304] round_toward_zero">;

using temperature = id<"[-40..85] 1/100 [deg_C] clamp|round_half_away">;
using pressure = id<"[30000..110000] 1/100 [Pa] clamp|round_half_away">;
using humidity = id<"[0..100] 1/1024 [%] clamp|round_half_away">;

template <class T>
constexpr auto square(T x)
{
    return x * x;
}

struct fine_and_temperature
{
    t_fine fine;
    temperature value;
};

constexpr fine_and_temperature compensate_temperature(adc20 adc, u16 t1, s16 t2, s16 t3)
{
    const auto fine = (adc / 16384_q - t1 / 1024_q) * t2 + square(adc / 131072_q - t1 / 8192_q) * t3;

    return { t_fine{ fine }, temperature{ fine / 5120_q * degree_Celsius } };
}

struct pressure_coefficients
{
    u16 p1;
    s16 p2, p3, p4, p5, p6, p7, p8, p9;
};

/* The intermediate results are rounded once each, onto steps far below 0.01 Pa that keep every number in 64 bits. */
constexpr pressure compensate_pressure(adc20 adc, t_fine fine, const pressure_coefficients &c)
{
    using counts = id<"[-0x1p21..0x1p21] 0x1p-10 clamp|round_half_away">;
    using divisor = id<"[-0x1p18..0x1p18] 0x1p-14 clamp|round_half_away">;
    using linear = id<"[0..262144] 0x1p-14 clamp|round_half_away">;
    using linear_square = id<"[0..0x1p36] 0x1p-4 round_half_away">;

    const auto t = fine / 2_q - 64000_q;
    const auto offset = (square(t) * c.p6 / 32768_q + t * c.p5 * 2_q) / 4_q + c.p4 * 65536_q;
    const auto slope = (square(t) * c.p3 / 524288_q + t * c.p2) / 524288_q;
    const divisor scale = mul<divisor>(1_q + slope / 32768_q, c.p1);

    /* No calibration, or one of another device: the quotient has no meaning. */
    if (scale <= 0)
        return 30000_q * pascal;

    const counts numerator{ 1048576_q - adc - offset / 4096_q };
    const linear p = div<linear>(numerator * 6250_q, scale).value_or(0_q);
    const linear_square p2 = mul<linear_square>(p, p);

    return pressure{ (p + (p2 * c.p9 / 2147483648_q + p * c.p8 / 32768_q + c.p7) / 16_q) * pascal };
}

struct humidity_coefficients
{
    u8 h1;
    s16 h2;
    u8 h3;
    s12 h4, h5;
    s8 h6;
};

constexpr humidity compensate_humidity(adc16 adc, t_fine fine, const humidity_coefficients &c)
{
    using factor = id<"[-4096..4096] 0x1p-32 clamp|round_half_away">;
    using linear = id<"[-1024..1024] 0x1p-24 clamp|round_half_away">;

    const auto t = fine - 76800_q;
    const auto offset = c.h4 * 64_q + c.h5 * t / 16384_q;
    const auto slope = 1_q + c.h3 * t / 67108864_q;
    const factor curve{ 1_q + c.h6 * t * slope / 67108864_q };
    const linear h = mul<linear>((adc - offset) * c.h2 / 65536_q, mul<factor>(slope, curve));

    return humidity{ mul<humidity::rep>(h, 1_q - c.h1 * h / 524288_q) * percent };
}

} /* namespace */

extern "C" int32_t bme280_libq_temperature(const struct bme280_uncomp_data *raw, struct bme280_calib_data *calib)
{
    const auto [fine, value] = compensate_temperature(adc20{ raw->temperature, clamp }, calib->dig_t1, calib->dig_t2,
                                                      calib->dig_t3);

    calib->t_fine = fine.to<int32_t>();

    return (value.numerical_value_in(degree_Celsius) * 100_q).to<int32_t>();
}

extern "C" uint32_t bme280_libq_pressure(const struct bme280_uncomp_data *raw, const struct bme280_calib_data *calib)
{
    const pressure value = compensate_pressure(adc20{ raw->pressure, clamp }, t_fine{ calib->t_fine, clamp },
                                               { calib->dig_p1, calib->dig_p2, calib->dig_p3, calib->dig_p4,
                                                 calib->dig_p5, calib->dig_p6, calib->dig_p7, calib->dig_p8,
                                                 calib->dig_p9 });

    return (value.numerical_value_in(pascal) * 100_q).to<uint32_t>();
}

extern "C" uint32_t bme280_libq_humidity(const struct bme280_uncomp_data *raw, const struct bme280_calib_data *calib)
{
    const humidity value = compensate_humidity(adc16{ raw->humidity, clamp }, t_fine{ calib->t_fine, clamp },
                                               { calib->dig_h1, calib->dig_h2, calib->dig_h3,
                                                 s12{ calib->dig_h4, clamp }, s12{ calib->dig_h5, clamp },
                                                 calib->dig_h6 });

    return (value.numerical_value_in(percent) * 1024_q).to<uint32_t>();
}
