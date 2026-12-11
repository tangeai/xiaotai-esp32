// SPDX-License-Identifier: MIT
#include "touch_io.h"
#include "driver/i2c_master.h"

enum { CST_TIMEOUT_MS = 100, CST_DEFAULT_HZ = 400000 };

/* The device is added on the bus part's native handle: the bus part's own
 * transfers carry an 8-bit register, these carry a 16-bit one. */
static xiaotai_err_t io_open(const xiaotai_touch_i2c_config_t *c, void **out)
{
    const i2c_master_bus_handle_t bus = xiaotai_i2c_native(c->bus);
    if (!bus) return XIAOTAI_ERR_NOT_SUPPORTED;
    const i2c_device_config_t config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = c->address,
        .scl_speed_hz = c->hz ? c->hz : CST_DEFAULT_HZ,
    };
    i2c_master_dev_handle_t device = NULL;
    const esp_err_t err = i2c_master_bus_add_device(bus, &config, &device);
    if (err == ESP_OK) *out = device;
    return err;
}

static xiaotai_err_t io_close(void *io)
{
    return i2c_master_bus_rm_device(io);
}

static xiaotai_err_t io_read(void *io, uint16_t reg, uint8_t *data, size_t size)
{
    const uint8_t address[2] = {(uint8_t)(reg >> 8), (uint8_t)reg};
    return i2c_master_transmit_receive(io, address, sizeof(address), data, size, CST_TIMEOUT_MS);
}

static xiaotai_err_t io_write(void *io, const uint8_t *data, size_t size)
{
    return i2c_master_transmit(io, data, size, CST_TIMEOUT_MS);
}

const cst92xx_io_t xiaotai_cst92xx_io = {.open = io_open, .close = io_close, .read = io_read, .write = io_write};
