// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "xiaotai/hal.h"
#include "xiaotai/needs.h"
#include "xiaotai/parts/audio.h"
#include "xiaotai/parts/button.h"
#include "xiaotai/parts/display.h"
#include "xiaotai/parts/panel_co5300.h"
#include "xiaotai/parts/panel_spi.h"
#include "xiaotai/parts/power.h"
#include "xiaotai/parts/touch_cst816.h"
#include "xiaotai_board_data.hpp"
#include "xiaotai_bus_host.h"

extern "C" {
#include "spi_fake.h"
}

#define CHECK(expr) do { \
    if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); std::abort(); } \
} while (0)

static unsigned created;
static xiaotai_i2c_bus_t* board_bus;
static constexpr uint8_t kExpander = 0x20, kTouch = 0x15;

static uint8_t expander_output() { return xiaotai_bus_host_i2c_peek(0, kExpander, 1); }

extern "C" {
xiaotai_err_t __real_xiaotai_i2c_create(const xiaotai_i2c_config_t*, xiaotai_i2c_bus_t**);
xiaotai_err_t __wrap_xiaotai_i2c_create(const xiaotai_i2c_config_t* c, xiaotai_i2c_bus_t** out)
{
    CHECK(c->port == 0 && c->sda_pin == 8 && c->scl_pin == 7 && c->hz == 400000 && c->pullup);
    ++created;
    const auto err = __real_xiaotai_i2c_create(c, out);
    board_bus = *out;
    return err;
}

xiaotai_err_t __real_xiaotai_pca9557_create(const xiaotai_pca9557_config_t*, xiaotai_pca9557_t**);
xiaotai_err_t __wrap_xiaotai_pca9557_create(const xiaotai_pca9557_config_t* c, xiaotai_pca9557_t** out)
{
    // TCA9554: P4 panel reset, P5 touch reset, P7 amplifier; resets released, amplifier off.
    CHECK(c->bus == board_bus && c->address == kExpander && c->outputs == 0xb0 && c->initial == 0x30);
    CHECK(c->name && std::strcmp(c->name, "TCA9554") == 0);
    ++created;
    return __real_xiaotai_pca9557_create(c, out);
}

xiaotai_err_t __real_xiaotai_line_gpio_input(const xiaotai_gpio_config_t*, xiaotai_line_t*);
xiaotai_err_t __wrap_xiaotai_line_gpio_input(const xiaotai_gpio_config_t* c, xiaotai_line_t* out)
{
    CHECK(c->pin == 9 && c->active_low && c->pull_up && !c->pull_down);
    ++created;
    return __real_xiaotai_line_gpio_input(c, out);
}

xiaotai_err_t __real_xiaotai_button_create(const xiaotai_button_config_t*, const xiaotai_input_t**);
xiaotai_err_t __wrap_xiaotai_button_create(const xiaotai_button_config_t* c, const xiaotai_input_t** out)
{
    CHECK(c->line.get && !c->contact && c->debounce_ms == 30 && std::strcmp(c->role, "main") == 0);
    ++created;
    return __real_xiaotai_button_create(c, out);
}

xiaotai_err_t __real_xiaotai_panel_spi_create(const xiaotai_panel_spi_controller_t*, const xiaotai_panel_spi_config_t*,
                                             xiaotai_panel_t*);
xiaotai_err_t __wrap_xiaotai_panel_spi_create(const xiaotai_panel_spi_controller_t* controller,
                                             const xiaotai_panel_spi_config_t* c, xiaotai_panel_t* out)
{
    CHECK(controller == xiaotai_panel_co5300());
    CHECK(c->host == 1 && c->quad && c->mosi_pin == 1 && c->quad_pins[0] == 2 && c->quad_pins[1] == 3 &&
          c->quad_pins[2] == 4 && c->sclk_pin == 0 && c->dc_pin == -1 && c->cs_pin == 5);
    CHECK(c->hz == 40000000 && c->spi_mode == 0 && c->max_transfer_bytes == 368u * 16u * 2u && c->wait_done);
    CHECK(c->native_width == 368 && c->native_height == 448 && !c->swap_xy && !c->mirror_x && !c->mirror_y);
    CHECK(c->gap_x == 16 && c->gap_y == 0 && !c->bgr && !c->invert && c->reset.set && c->init && c->init_count);
    // The panel turns on only after it has been cleared.
    for (size_t i = 0; i < c->init_count; ++i) CHECK(c->init[i].command != 0x29);
    ++created;
    return __real_xiaotai_panel_spi_create(controller, c, out);
}

xiaotai_err_t __real_xiaotai_touch_cst816_create(const xiaotai_touch_i2c_config_t*, xiaotai_touch_t*);
xiaotai_err_t __wrap_xiaotai_touch_cst816_create(const xiaotai_touch_i2c_config_t* c, xiaotai_touch_t* out)
{
    CHECK(c->bus == board_bus && c->address == 0 && c->width == 368 && c->height == 448);
    CHECK(!c->swap_xy && !c->mirror_x && !c->mirror_y && c->reset_pin == -1 && c->interrupt_pin == -1);
    ++created;
    return __real_xiaotai_touch_cst816_create(c, out);
}

xiaotai_err_t __real_xiaotai_display_create(const xiaotai_display_config_t*, const xiaotai_display_t**);
xiaotai_err_t __wrap_xiaotai_display_create(const xiaotai_display_config_t* c, const xiaotai_display_t** out)
{
    CHECK(c->desc.render == XIAOTAI_RENDER_PARTIAL && c->desc.transfer_pixels == 368u * 16u);
    CHECK(c->desc.flags == (XIAOTAI_DISPLAY_SWAP_BYTES | XIAOTAI_DISPLAY_EVEN_AREAS | XIAOTAI_DISPLAY_EVEN_ROWS));
    CHECK(!c->backlight.set && c->power_steps == 2 && c->power[0].active && !c->power[1].active);
    ++created;
    return __real_xiaotai_display_create(c, out);
}

xiaotai_err_t __real_xiaotai_es8311_create(const xiaotai_es8311_config_t*, xiaotai_audio_codec_t**);
xiaotai_err_t __wrap_xiaotai_es8311_create(const xiaotai_es8311_config_t* c, xiaotai_audio_codec_t** out)
{
    CHECK(c->bus == board_bus && c->address == 0x18 && c->mclk_multiple == 256 && c->capture && c->playback);
    CHECK(!c->reference && c->route_dac_to_unused_slot);
    ++created;
    return __real_xiaotai_es8311_create(c, out);
}

xiaotai_err_t __real_xiaotai_audio_device_create(const xiaotai_audio_device_config_t*,
                                                 const xiaotai_audio_input_t**, const xiaotai_audio_output_t**);
xiaotai_err_t __wrap_xiaotai_audio_device_create(const xiaotai_audio_device_config_t* c,
                                                 const xiaotai_audio_input_t** in, const xiaotai_audio_output_t** out)
{
    const auto& i = c->i2s;
    CHECK(i.port == 0 && i.mclk_pin == 19 && i.bclk_pin == 20 && i.ws_pin == 22 && i.din_pin == 21 && i.dout_pin == 23);
    CHECK(i.rate_hz == 8000 && i.mclk_multiple == 256 && i.rx_slots == 2 && i.tx_slots == 2 && i.dma_frames == 160);
    CHECK(c->capture_codec && c->capture_codec == c->playback_codec && c->amplifier.set);
    CHECK(c->capture_channels == 1 && c->playback_channels == 1 && c->mic_inputs == 0x01 && c->verify_at_create);
    ++created;
    return __real_xiaotai_audio_device_create(c, in, out);
}
}

static void print_manifest(const xiaotai_audio_input_t* mic, const xiaotai_audio_output_t* speaker,
                           const xiaotai_display_t* display)
{
    std::printf("{\"audio_input\":[{\"encoding\":\"pcm16\",\"rate_hz\":%u,\"roles\":[\"mic\"]}],"
                "\"audio_output\":[{\"encoding\":\"pcm16\",\"rate_hz\":%u,\"channels\":%u}],"
                "\"display\":[{\"pixel\":\"rgb565\",\"width\":%u,\"height\":%u,\"touch\":%s}],"
                "\"input\":[{\"kind\":\"button\",\"role\":\"main\"}],"
                "\"network\":[{\"kind\":\"wifi\",\"provisioning\":[\"portal\",\"serial\"]}]}\n",
                unsigned(mic->desc.rate_hz), unsigned(speaker->desc.rate_hz), unsigned(speaker->desc.channels),
                unsigned(display->desc.width), unsigned(display->desc.height), display->desc.touch ? "true" : "false");
}

static void verify_display(const xiaotai_display_t* display)
{
    const auto* spi = xt_spi_fake_state();
    // Without the touch controller the whole open rolls back.
    xiaotai_display_handles_t handles{};
    CHECK(display->open(display->self, &handles) == XIAOTAI_ERR_NOT_FOUND && !handles.panel);
    CHECK(expander_output() == 0x30);
    CHECK(xiaotai_bus_host_i2c_attach(0, kTouch) == XIAOTAI_OK);
    xiaotai_bus_host_i2c_log_clear();
    CHECK(display->open(display->self, &handles) == XIAOTAI_OK);
    CHECK(!handles.swap_xy && !handles.mirror_x && !handles.mirror_y && spi->config.quad && spi->on);
    // The touch reset was pulsed on the expander and released again, the
    // panel reset as well; the amplifier stayed off.
    xiaotai_bus_host_transfer_t log[XIAOTAI_BUS_HOST_LOG];
    const size_t n = xiaotai_bus_host_i2c_log(log, XIAOTAI_BUS_HOST_LOG);
    bool touch_reset = false, panel_reset = false;
    for (size_t i = 0; i < n; ++i) {
        if (log[i].op != XIAOTAI_BUS_HOST_WRITE || log[i].address != kExpander || log[i].reg != 1) continue;
        touch_reset |= !(log[i].data[0] & 0x20);
        panel_reset |= !(log[i].data[0] & 0x10);
        CHECK(!(log[i].data[0] & 0x80));
    }
    CHECK(touch_reset && panel_reset && expander_output() == 0x30);
    CHECK(xiaotai_bus_host_i2c_peek(0, kTouch, 0xfe) == 1);
    // The touch controller's frame is the panel's: a touch at (18, 300) stays there.
    xiaotai_bus_host_i2c_poke(0, kTouch, 2, 1);
    xiaotai_bus_host_i2c_poke(0, kTouch, 3, 0);
    xiaotai_bus_host_i2c_poke(0, kTouch, 4, 18);
    xiaotai_bus_host_i2c_poke(0, kTouch, 5, 1);
    xiaotai_bus_host_i2c_poke(0, kTouch, 6, 300 - 256);
    size_t count = 0;
    xiaotai_touch_point_t point{};
    CHECK(display->read_touch(display->self, &point, 1, &count) == XIAOTAI_OK && count == 1);
    CHECK(point.x == 18 && point.y == 300);
    // No backlight: the panel's own display switch.
    CHECK(display->set_backlight && display->set_backlight(display->self, 0) == XIAOTAI_OK && !spi->on);
    CHECK(display->set_backlight(display->self, 40) == XIAOTAI_OK && spi->on);
}

int main(int argc, char** argv)
{
    CHECK(argc == 1 || argc == 2);
    const char* mode = argc == 2 ? argv[1] : "parts";
    xiaotai_bus_host_reset();
    CHECK(xiaotai_bus_host_i2c_attach(0, kExpander) == XIAOTAI_OK);
    xiaotai_board_identity_t id{};
    xiaotai_hal_identity(&id);
    CHECK(std::strcmp(id.model, "waveshare-c6-touch-amoled-1.8") == 0 && std::strcmp(id.revision, "V2") == 0);
    CHECK(std::strcmp(id.profile_model, "Waveshare ESP32-C6-Touch-AMOLED-1.8") == 0);
    CHECK(std::strcmp(id.profile_chip, "ESP32-C6") == 0);
    CHECK(xiaotai_hal_init() == XIAOTAI_OK);
    CHECK(xiaotai_hal_init() == XIAOTAI_OK);
    CHECK(created == 9);
    CHECK(expander_output() == 0x30);
    const auto* mic = xiaotai_hal_audio_input(0);
    const auto* speaker = xiaotai_hal_audio_output(0);
    const auto* display = xiaotai_hal_display(0);
    const auto* key = xiaotai_hal_input(0);
    const auto* network = xiaotai_hal_network(0);
    CHECK(mic && speaker && display && key && network && xiaotai_hal_needs() == XIAOTAI_BOARD_MANIFEST_NEEDS);
    CHECK(!xiaotai_hal_camera(0) && !xiaotai_hal_audio_input(1) && !xiaotai_hal_display(1) && !xiaotai_hal_input(1));
    CHECK(mic->desc.encoding == XIAOTAI_CODEC_PCM16 && mic->desc.channels == 1 && mic->desc.rate_hz == 8000);
    CHECK(mic->desc.roles[0] == XIAOTAI_CHANNEL_MIC && mic->info.group == 1);
    CHECK(speaker->desc.channels == 1 && speaker->desc.rate_hz == 8000 && speaker->info.group == 1);
    CHECK(display->desc.pixel == XIAOTAI_PIXEL_RGB565 && display->desc.render == XIAOTAI_RENDER_PARTIAL);
    CHECK(display->desc.width == 368 && display->desc.height == 448 && display->desc.touch);
    CHECK(network->desc.kind == XIAOTAI_NETWORK_WIFI && !network->coprocessor_info);
    CHECK(network->desc.provisioning == (XIAOTAI_PROVISION_PORTAL | XIAOTAI_PROVISION_SERIAL));
    if (std::strcmp(mode, "wiring") == 0) return 0;
    if (std::strcmp(mode, "display") == 0) {
        verify_display(display);
        return 0;
    }
    CHECK(std::strcmp(mode, "parts") == 0);
    print_manifest(mic, speaker, display);
    return 0;
}
