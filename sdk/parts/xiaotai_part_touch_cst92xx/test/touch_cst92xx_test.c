// SPDX-License-Identifier: MIT
#include "xiaotai/parts/touch_cst92xx.h"
#include "xiaotai_bus_host.h"
#include "xiaotai_touch_cst92xx_host.h"

#include <assert.h>

/* One point record: pressed (low nibble 6), track id 1, 12-bit X and Y. */
static void point(uint8_t *p, uint16_t x, uint16_t y)
{
    p[0] = 0x16;
    p[1] = (uint8_t)(x >> 4);
    p[2] = (uint8_t)(y >> 4);
    p[3] = (uint8_t)(((x & 0x0f) << 4) | (y & 0x0f));
    p[4] = 0x20;
}

int main(void)
{
    const xiaotai_i2c_config_t bus_config = {.port = 0, .sda_pin = 56, .scl_pin = 3, .hz = 400000};
    xiaotai_i2c_bus_t *bus = NULL;
    assert(xiaotai_i2c_create(&bus_config, &bus) == XIAOTAI_OK);
    xiaotai_touch_i2c_config_t c = {
        .bus = bus, .hz = 400000, .width = 480, .height = 480, .reset_pin = 6, .interrupt_pin = 6,
    };
    xiaotai_touch_t touch;
    assert(xiaotai_touch_cst92xx_create(&c, &touch) == XIAOTAI_ERR_NOT_SUPPORTED && !touch.self);
    c.reset_pin = -1;
    assert(xiaotai_touch_cst92xx_create(&c, &touch) == XIAOTAI_OK && !xiaotai_bus_host_i2c_transfers());
    int sentinel = 1;
    void *native = &sentinel;
    /* Default address 0x5A must answer before the device opens. */
    assert(touch.start(touch.self, &native) == XIAOTAI_ERR_NOT_FOUND && !native && !xiaotai_cst92xx_host_open());
    assert(xiaotai_bus_host_i2c_attach(0, 0x5A) == XIAOTAI_OK);
    xiaotai_touch_point_t points[2];
    size_t count = 9;
    assert(touch.read(touch.self, points, 2, &count) == XIAOTAI_ERR_INVALID_STATE && !count);
    assert(touch.start(touch.self, &native) == XIAOTAI_OK && !native && xiaotai_cst92xx_host_open());
    assert(touch.start(touch.self, &native) == XIAOTAI_ERR_INVALID_STATE);

    uint8_t report[12] = {0};
    point(report, 300, 17);
    report[5] = 0x81;   /* one point; bit 7 is not part of the count */
    report[6] = 0xAB;
    xiaotai_cst92xx_host_report(report, sizeof(report));
    assert(touch.read(touch.self, points, 2, &count) == XIAOTAI_OK && count == 1);
    assert(points[0].x == 300 && points[0].y == 17);
    assert(xiaotai_cst92xx_host_reads() == 1 && xiaotai_cst92xx_host_acks() == 1);

    /* Two points; the second record follows the header. */
    point(report + 7, 5, 470);
    report[5] = 2;
    xiaotai_cst92xx_host_report(report, sizeof(report));
    assert(touch.read(touch.self, points, 2, &count) == XIAOTAI_OK && count == 2);
    assert(points[1].x == 5 && points[1].y == 470);
    assert(touch.read(touch.self, points, 1, &count) == XIAOTAI_OK && count == 1 && points[0].x == 300);

    /* Lifted (low nibble not 6), marker missing, out of range: no point, still acknowledged. */
    report[0] = 0x10;
    report[5] = 1;
    xiaotai_cst92xx_host_report(report, sizeof(report));
    assert(touch.read(touch.self, points, 2, &count) == XIAOTAI_OK && !count);
    point(report, 300, 17);
    report[6] = 0x00;
    xiaotai_cst92xx_host_report(report, sizeof(report));
    const unsigned acks = xiaotai_cst92xx_host_acks();
    assert(touch.read(touch.self, points, 2, &count) == XIAOTAI_OK && !count);
    assert(xiaotai_cst92xx_host_acks() == acks + 1);
    point(report, 480, 17);
    report[6] = 0xAB;
    xiaotai_cst92xx_host_report(report, sizeof(report));
    assert(touch.read(touch.self, points, 2, &count) == XIAOTAI_OK && !count);

    /* Mirror and swap into the panel's frame. */
    assert(touch.stop(touch.self) == XIAOTAI_OK && !xiaotai_cst92xx_host_open());
    c.mirror_x = c.swap_xy = true;
    xiaotai_touch_t turned;
    assert(xiaotai_touch_cst92xx_create(&c, &turned) == XIAOTAI_OK);
    assert(turned.start(turned.self, NULL) == XIAOTAI_OK);
    point(report, 300, 17);
    report[5] = 1;
    xiaotai_cst92xx_host_report(report, sizeof(report));
    assert(turned.read(turned.self, points, 2, &count) == XIAOTAI_OK && count == 1);
    assert(points[0].x == 17 && points[0].y == 179);

    assert(turned.read(turned.self, NULL, 0, &count) == XIAOTAI_OK && !count);
    assert(turned.read(turned.self, NULL, 1, &count) == XIAOTAI_ERR_INVALID_ARG);
    xiaotai_cst92xx_host_fail(XIAOTAI_ERR_TIMEOUT);
    count = 5;
    assert(turned.read(turned.self, points, 1, &count) == XIAOTAI_ERR_TIMEOUT && !count);
    assert(turned.stop(turned.self) == XIAOTAI_OK && turned.stop(turned.self) == XIAOTAI_OK);
    assert(turned.read(turned.self, points, 1, &count) == XIAOTAI_ERR_INVALID_STATE);
    return 0;
}
