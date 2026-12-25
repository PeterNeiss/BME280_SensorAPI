# The compensation of the BME280 on libq

The branch `libq` of this fork adds a fourth variant of the compensation to
Bosch's driver, beside `double`, 64-bit and 32-bit integers:
[`bme280_compensate.cpp`](../bme280_compensate.cpp), written with
[libq](https://github.com/PeterNeiss/libq), a C++26 library for numbers whose
range and step size are part of the type. It is an experiment and not connected
with Bosch Sensortec.

`BME280_LIBQ_ENABLE` selects it. The interface is that of the 64-bit integers:
1/100 °C, 1/100 Pa and 1/1024 % RH.

The integer variants scale by hand (`* 140737488355328`, `/ 33554432`). With libq
the code is the data sheet's formula, and the types carry the scales:

```cpp
using temperature = id<"[-40..85] 1/100 [deg_C] clamp|round_half_away">;

const auto fine = (adc / 16384_q - t1 / 1024_q) * t2 + square(adc / 131072_q - t1 / 8192_q) * t3;
temperature value{ fine / 5120_q * degree_Celsius };
```

## Results

40 000 simulated sensors against the formula in exact fractions
([`check.py`](check.py)): the largest error, and how often a variant does not
give the nearest value of its interface.

| Variant | Temperature | Pressure | Humidity |
|---|---|---|---|
| libq | 0.005 °C, 0 % | 0.005 Pa, 0.4 % | 0.0005 %, 0 % |
| 64-bit integers | 0.015 °C, 40 % | 0.47 Pa, 70 % | 0.008 %, 56 % |
| 32-bit integers | 0.015 °C, 40 % | 6.5 Pa ¹, 70 % | 0.008 %, 56 % |
| `double` | 6·10⁻¹⁵ °C | 4·10⁻¹¹ Pa | 2·10⁻¹⁴ % |

¹ Within the sensor's −40 … 85 °C. Below about −47 °C two products overflow an
`int`, and the pressure is wrong by up to 25 000 Pa.

The sensor itself is accurate to about 1 °C and 1 hPa, so the rounding of the
integer variants does not matter in practice; the overflow would.

**Speed.** On x86-64 with GCC 16, a temperature takes 3.4 ns (64-bit integers:
3.1 ns), with the pressure 10.3 ns (9.4 ns), with the humidity 9.4 ns (7.0 ns).
The rest pays for the roundings: C code that rounds as this one takes as long.

## Run

It needs a libq newer than 0.15.0; [`CMakeLists.txt`](CMakeLists.txt) names the commit.

```bash
cmake -B build -S libq -DCMAKE_C_COMPILER=gcc-16 -DCMAKE_CXX_COMPILER=g++-16 \
      -DCMAKE_CXX_STANDARD=26 -DCMAKE_BUILD_TYPE=Release
cmake --build build && ctest --test-dir build -V
build/simulate time
```
