// SPDX-License-Identifier: MIT
#include "xiaotai/parts/touch_cst816.h"
#include "xiaotai_bus_host.h"
#include "xiaotai_mem_host.h"

#include <assert.h>

static void raw_point(uint8_t address, uint8_t fingers, uint16_t x, uint16_t y)
{
    xiaotai_bus_host_i2c_poke(0, address, 2, fingers);
    xiaotai_bus_host_i2c_poke(0, address, 3, 0x40 | (uint8_t)(x >> 8));  /* event bits above X */
    xiaotai_bus_host_i2c_poke(0, address, 4, (uint8_t)x);
    xiaotai_bus_host_i2c_poke(0, address, 5, 0x10 | (uint8_t)(y >> 8));  /* touch ID above Y */
    xiaotai_bus_host_i2c_poke(0, address, 6, (uint8_t)y);
}

int main(void)
{
    const uint8_t address = 0x15;
    const xiaotai_i2c_config_t bus_config = {.port = 0, .sda_pin = 8, .scl_pin = 7, .hz = 400000};
    xiaotai_i2c_bus_t *bus = NULL;
    assert(xiaotai_i2c_create(&bus_config, &bus) == XIAOTAI_OK);
    xiaotai_touch_i2c_config_t c = {
        .bus = bus, .hz = 400000, .width = 368, .height = 448, .mirror_x = true, .swap_xy = true,
        .reset_pin = 4, .interrupt_pin = 15,
    };
    xiaotai_touch_t touch;
    /* The part drives no reset pin. */
    assert(xiaotai_touch_cst816_create(&c, &touch) == XIAOTAI_ERR_NOT_SUPPORTED && !touch.self);
    c.reset_pin = -1;
    assert(xiaotai_touch_cst816_create(&c, &touch) == XIAOTAI_OK && !xiaotai_bus_host_i2c_transfers());
    int sentinel = 1;
    void *native = &sentinel;
    assert(touch.start(touch.self, &native) == XIAOTAI_ERR_NOT_FOUND && !native);
    assert(xiaotai_bus_host_i2c_attach(0, address) == XIAOTAI_OK);
    xiaotai_touch_point_t points[2];
    size_t count = 9;
    assert(touch.read(touch.self, points, 2, &count) == XIAOTAI_ERR_INVALID_STATE && !count);
    assert(touch.start(touch.self, &native) == XIAOTAI_OK && !native);
    assert(touch.start(touch.self, &native) == XIAOTAI_ERR_INVALID_STATE);
    /* Automatic standby is off, or the controller stops answering until touched. */
    assert(xiaotai_bus_host_i2c_peek(0, address, 0xfe) == 1);
    xiaotai_bus_host_i2c_log_clear();
    raw_point(address, 1, 18, 300);
    assert(touch.read(touch.self, points, 2, &count) == XIAOTAI_OK && count == 1);
    assert(points[0].x == 300 && points[0].y == 350);
    xiaotai_bus_host_transfer_t log[2];
    assert(xiaotai_bus_host_i2c_log(log, 2) == 1 && log[0].reg == 2 && log[0].size == 5);
    raw_point(address, 0, 18, 300);
    assert(touch.read(touch.self, points, 2, &count) == XIAOTAI_OK && !count);
    assert(touch.read(touch.self, NULL, 0, &count) == XIAOTAI_OK && !count);
    assert(touch.read(touch.self, NULL, 1, &count) == XIAOTAI_ERR_INVALID_ARG);
    xiaotai_bus_host_i2c_fail(0, address, XIAOTAI_BUS_HOST_READ, 1, XIAOTAI_ERR_TIMEOUT);
    count = 5;
    assert(touch.read(touch.self, points, 1, &count) == XIAOTAI_ERR_TIMEOUT && !count);
    assert(touch.stop(touch.self) == XIAOTAI_OK && touch.stop(touch.self) == XIAOTAI_OK);
    assert(touch.read(touch.self, points, 1, &count) == XIAOTAI_ERR_INVALID_STATE);
    xiaotai_bus_host_i2c_fail(0, address, XIAOTAI_BUS_HOST_WRITE, 1, XIAOTAI_ERR_TIMEOUT);
    assert(touch.start(touch.self, &native) == XIAOTAI_ERR_TIMEOUT);
    assert(touch.start(touch.self, &native) == XIAOTAI_OK);
    assert(touch.stop(touch.self) == XIAOTAI_OK);
    xiaotai_mem_host_clear();
    xiaotai_mem_host_fail_nth(1);
    xiaotai_touch_t failed;
    assert(xiaotai_touch_cst816_create(&c, &failed) == XIAOTAI_ERR_NO_MEM && !failed.self);
    return 0;
}
