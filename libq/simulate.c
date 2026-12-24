/* Simulated sensors: random calibrations around the data sheet's example and random readings. Each line has the
 * calibration, the reading, and what the four variants of the compensation make of it. check.py compares them with
 * exact arithmetic. With an argument, it times the variants instead. */
#include <stdint.h>
#include <stdio.h>
#include <time.h>

#define BME280_64BIT_ENABLE
#include "bme280_defs.h"

struct double_data
{
    double pressure, temperature, humidity;
};

/* bme280_compensate_data of the four builds of bme280.c (CMakeLists.txt) */
#define DECLARE(variant, data) \
    int8_t compensate_##variant(uint8_t, const struct bme280_uncomp_data *, data *, struct bme280_calib_data *);
DECLARE(LIBQ, struct bme280_data)
DECLARE(64BIT, struct bme280_data)
DECLARE(32BIT, struct bme280_data)
DECLARE(DOUBLE, struct double_data)

static uint64_t state = 88172645463325252u;
static uint64_t next(void)
{
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

static int around(int center, int distance)
{
    return center + (int)(next() % (uint64_t)(2 * distance + 1)) - distance;
}

static void sensor(struct bme280_calib_data *c, struct bme280_uncomp_data *raw)
{
    c->dig_t1 = around(27504, 1500);
    c->dig_t2 = around(26435, 1000);
    c->dig_t3 = around(-200, 1000);
    c->dig_p1 = around(36477, 1500);
    c->dig_p2 = around(-10685, 300);
    c->dig_p3 = around(3024, 30);
    c->dig_p4 = around(6500, 2500);
    c->dig_p5 = around(0, 200);
    c->dig_p6 = -7;
    c->dig_p7 = around(12000, 3000);
    c->dig_p8 = around(-12000, 2500);
    c->dig_p9 = around(5000, 1000);
    c->dig_h1 = 75;
    c->dig_h2 = around(365, 20);
    c->dig_h3 = 0;
    c->dig_h4 = around(320, 30);
    c->dig_h5 = around(50, 10);
    c->dig_h6 = 30;
    raw->temperature = 300000 + next() % 340000;
    raw->pressure = 150000 + next() % 450000;
    raw->humidity = 18000 + next() % 30000;
}

#define TIME(variant, data) \
    for (int part = 1; part <= 4; part *= 2) \
    { \
        struct timespec start, end; \
        long sum = 0; \
        clock_gettime(CLOCK_MONOTONIC, &start); \
        for (int round = 0; round < 1000; ++round) \
            for (int i = 0; i < 1000; ++i) \
            { \
                compensate_##variant(part, &raws[i], &data, &calibs[i]); \
                sum += (long)data.temperature + (long)data.pressure + (long)data.humidity; \
            } \
        clock_gettime(CLOCK_MONOTONIC, &end); \
        printf("%-7s %-24s %6.1f ns  (%ld)\n", #variant, \
               part == 1 ? "temperature and pressure" : part == 2 ? "temperature" : "temperature and humidity", \
               ((end.tv_sec - start.tv_sec) * 1e9 + (end.tv_nsec - start.tv_nsec)) / 1e6, sum); \
    }

int main(int argc, char **argv)
{
    static struct bme280_calib_data calibs[1000];
    static struct bme280_uncomp_data raws[1000];
    struct bme280_data d;
    struct double_data dd;

    (void)argv;
    if (argc > 1)
    {
        for (int i = 0; i < 1000; ++i)
            sensor(&calibs[i], &raws[i]);
        TIME(LIBQ, d)
        TIME(64BIT, d)
        TIME(32BIT, d)
        TIME(DOUBLE, dd)
        return 0;
    }
    for (int i = 0; i < 40000; ++i)
    {
        struct bme280_calib_data *c = &calibs[0];
        struct bme280_uncomp_data *raw = &raws[0];
        sensor(c, raw);
        printf("%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %u %u %u", c->dig_t1, c->dig_t2, c->dig_t3,
               c->dig_p1, c->dig_p2, c->dig_p3, c->dig_p4, c->dig_p5, c->dig_p6, c->dig_p7, c->dig_p8, c->dig_p9,
               c->dig_h1, c->dig_h2, c->dig_h3, c->dig_h4, c->dig_h5, c->dig_h6, raw->temperature, raw->pressure,
               raw->humidity);
#define PRINT(variant) \
    compensate_##variant(7, raw, &d, c); \
    printf(" %d %u %u", d.temperature, d.pressure, d.humidity);
        PRINT(LIBQ)
        PRINT(64BIT)
        PRINT(32BIT)
        compensate_DOUBLE(7, raw, &dd, c);
        printf(" %.17g %.17g %.17g\n", dd.temperature, dd.pressure, dd.humidity);
    }
    return 0;
}
