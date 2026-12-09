// SPDX-License-Identifier: MIT
#include "xiaotai/parts/panel_co5300.h"
#include "xiaotai/port/mem.h"
#include "esp_lcd_co5300.h"

typedef struct {
    co5300_vendor_config_t config;
    co5300_lcd_init_cmd_t commands[];
} vendor_t;

static xiaotai_err_t prepare(const xiaotai_panel_spi_config_t *config, void **storage)
{
    vendor_t *v = xiaotai_mem_calloc(XIAOTAI_MEM_INTERNAL, 1,
        sizeof(*v) + config->init_count * sizeof(v->commands[0]));
    if (!v) return XIAOTAI_ERR_NO_MEM;
    for (size_t i = 0; i < config->init_count; ++i) {
        const xiaotai_panel_command_t *c = &config->init[i];
        v->commands[i] = (co5300_lcd_init_cmd_t){.cmd = c->command, .data = c->data,
            .data_bytes = c->size, .delay_ms = c->delay_ms};
    }
    v->config.init_cmds = v->commands;
    v->config.init_cmds_size = (uint16_t)config->init_count;
    v->config.flags.use_qspi_interface = config->quad;
    *storage = &v->config;
    return XIAOTAI_OK;
}

static xiaotai_err_t create(void *io, const void *dev, const xiaotai_panel_spi_config_t *config, void **out)
{
    /* Without a board sequence there is no vendor storage, but the library
     * still has to know the bus framing; it copies these fields at creation. */
    esp_lcd_panel_dev_config_t device = *(const esp_lcd_panel_dev_config_t *)dev;
    co5300_vendor_config_t framing = {.flags.use_qspi_interface = config->quad};
    if (!device.vendor_config) device.vendor_config = &framing;
    esp_lcd_panel_handle_t panel = NULL;
    const esp_err_t err = esp_lcd_new_panel_co5300(io, &device, &panel);
    if (err == ESP_OK) *out = panel;
    return err;
}

const xiaotai_panel_spi_controller_t *xiaotai_panel_co5300(void)
{
    static const xiaotai_panel_spi_controller_t controller = {
        .name = "co5300", .create = create, .prepare_vendor = prepare,
    };
    return &controller;
}
