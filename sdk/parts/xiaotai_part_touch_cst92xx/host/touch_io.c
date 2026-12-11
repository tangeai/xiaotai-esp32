// SPDX-License-Identifier: MIT
#include "touch_io.h"
#include "xiaotai_touch_cst92xx_host.h"

#include <string.h>

static uint8_t s_report[16];
static xiaotai_err_t s_fail = XIAOTAI_OK;
static unsigned s_reads, s_acks;
static int s_open;

void xiaotai_cst92xx_host_report(const uint8_t *bytes, size_t size)
{
    memset(s_report, 0, sizeof(s_report));
    if (size > sizeof(s_report)) size = sizeof(s_report);
    if (bytes) memcpy(s_report, bytes, size);
}

void xiaotai_cst92xx_host_fail(xiaotai_err_t error) { s_fail = error; }
unsigned xiaotai_cst92xx_host_reads(void) { return s_reads; }
unsigned xiaotai_cst92xx_host_acks(void) { return s_acks; }
int xiaotai_cst92xx_host_open(void) { return s_open; }

static xiaotai_err_t take_failure(void)
{
    const xiaotai_err_t err = s_fail;
    s_fail = XIAOTAI_OK;
    return err;
}

static xiaotai_err_t io_open(const xiaotai_touch_i2c_config_t *config, void **out)
{
    (void)config;
    s_open = 1;
    s_reads = s_acks = 0;
    *out = &s_open;
    return XIAOTAI_OK;
}

static xiaotai_err_t io_close(void *io)
{
    (void)io;
    s_open = 0;
    return XIAOTAI_OK;
}

static xiaotai_err_t io_read(void *io, uint16_t reg, uint8_t *data, size_t size)
{
    (void)io;
    const xiaotai_err_t err = take_failure();
    if (err != XIAOTAI_OK) return err;
    if (reg != 0xD000 || size > sizeof(s_report)) return XIAOTAI_ERR_INVALID_ARG;
    memcpy(data, s_report, size);
    ++s_reads;
    return XIAOTAI_OK;
}

static xiaotai_err_t io_write(void *io, const uint8_t *data, size_t size)
{
    (void)io;
    const xiaotai_err_t err = take_failure();
    if (err != XIAOTAI_OK) return err;
    if (size == 3 && data[0] == 0xD0 && data[1] == 0x00 && data[2] == 0xAB) ++s_acks;
    return XIAOTAI_OK;
}

const cst92xx_io_t xiaotai_cst92xx_io = {.open = io_open, .close = io_close, .read = io_read, .write = io_write};
