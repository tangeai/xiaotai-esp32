// SPDX-License-Identifier: MIT
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "xiaotai/hal.h"
#include "xiaotai/needs.h"
#include "xiaotai/parts/audio.h"
#include "xiaotai/parts/button.h"
#include "xiaotai/parts/display.h"
#include "xiaotai/parts/launcher.h"
#include "xiaotai/parts/panel_co5300.h"
#include "xiaotai/parts/panel_spi.h"
#include "xiaotai/parts/touch_cst92xx.h"
#include "xiaotai/parts/usb_console.h"
#include "xiaotai_board_data.hpp"
#include "xiaotai_bus_host.h"

#define CHECK(expr) do { \
    if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); std::abort(); } \
} while (0)

static unsigned created;
static bool v10;
static xiaotai_i2c_bus_t* module_bus;
static xiaotai_i2c_bus_t* board_bus;

extern "C" {
// The chip has 16 MB of PSRAM in its package (board.json "memory").
bool __wrap_xiaotai_mem_has_external(void) { return true; }

xiaotai_err_t __real_xiaotai_usb_console_start(const xiaotai_usb_console_config_t*);
xiaotai_err_t __wrap_xiaotai_usb_console_start(const xiaotai_usb_console_config_t* c)
{
    // First, so the console is up even when a later part fails.
    CHECK(created == 0 && c && c->product && c->auto_download);
    ++created;
    return __real_xiaotai_usb_console_start(c);
}

xiaotai_err_t __real_xiaotai_launcher_start(const xiaotai_launcher_config_t*);
xiaotai_err_t __wrap_xiaotai_launcher_start(const xiaotai_launcher_config_t* c)
{
    // Vibe Mode's settings: right after the console, before any part can fail.
    CHECK(created == 1 && c && std::strcmp(c->store, "sysmeta") == 0);
    CHECK(std::strcmp(c->network_space, "shared") == 0 && std::strcmp(c->ssid_key, "wifi_ssid") == 0 &&
          std::strcmp(c->password_key, "wifi_password") == 0);
    CHECK(std::strcmp(c->record_space, "iris_ota_demo") == 0 && c->confirm_after_ms == 10000);
    ++created;
    return __real_xiaotai_launcher_start(c);
}

xiaotai_err_t __real_xiaotai_i2c_create(const xiaotai_i2c_config_t*, xiaotai_i2c_bus_t**);
xiaotai_err_t __wrap_xiaotai_i2c_create(const xiaotai_i2c_config_t* c, xiaotai_i2c_bus_t** out)
{
    CHECK(c->hz == 400000 && c->pullup);
    const bool module = c->port == 0 && c->sda_pin == 0 && c->scl_pin == 1;
    CHECK(module || (!v10 && c->port == 1 && c->sda_pin == 56 && c->scl_pin == 3));
    ++created;
    const auto err = __real_xiaotai_i2c_create(c, out);
    (module ? module_bus : board_bus) = *out;
    if (module && v10) board_bus = *out;
    return err;
}

xiaotai_err_t __real_xiaotai_line_gpio_soft_start(const xiaotai_soft_start_config_t*, xiaotai_line_t*);
xiaotai_err_t __wrap_xiaotai_line_gpio_soft_start(const xiaotai_soft_start_config_t* c, xiaotai_line_t* out)
{
    CHECK(c->gpio.pin == 60 && c->gpio.active_low && c->ramp_ms == 50 && c->hz == 100000);
    ++created;
    return __real_xiaotai_line_gpio_soft_start(c, out);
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
    CHECK(c->host == 1 && c->quad && c->mosi_pin == 36 && c->quad_pins[0] == 51 && c->quad_pins[1] == 35 &&
          c->quad_pins[2] == 9 && c->sclk_pin == (v10 ? 44 : 42) && c->dc_pin == -1 && c->cs_pin == 50);
    CHECK(c->hz == 40000000 && c->spi_mode == 0 && c->max_transfer_bytes == 480u * 48u * 2u);
    CHECK(c->external_dma && c->wait_done && c->reset.set);
    CHECK(c->native_width == 480 && c->native_height == 480 && !c->swap_xy && !c->mirror_x && !c->mirror_y);
    CHECK(c->gap_x == 0 && c->gap_y == 0 && !c->bgr && !c->invert && c->init && c->init_count);
    // The panel turns on only after it has been cleared.
    for (size_t i = 0; i < c->init_count; ++i) CHECK(c->init[i].command != 0x29);
    ++created;
    return __real_xiaotai_panel_spi_create(controller, c, out);
}

xiaotai_err_t __real_xiaotai_touch_cst92xx_create(const xiaotai_touch_i2c_config_t*, xiaotai_touch_t*);
xiaotai_err_t __wrap_xiaotai_touch_cst92xx_create(const xiaotai_touch_i2c_config_t* c, xiaotai_touch_t* out)
{
    CHECK(c->bus == board_bus && c->address == 0x5a && c->width == 480 && c->height == 480);
    CHECK(!c->swap_xy && !c->mirror_x && !c->mirror_y && c->reset_pin == -1 && c->interrupt_pin == -1);
    ++created;
    return __real_xiaotai_touch_cst92xx_create(c, out);
}

xiaotai_err_t __real_xiaotai_display_create(const xiaotai_display_config_t*, const xiaotai_display_t**);
xiaotai_err_t __wrap_xiaotai_display_create(const xiaotai_display_config_t* c, const xiaotai_display_t** out)
{
    CHECK(c->desc.render == XIAOTAI_RENDER_PARTIAL && c->desc.transfer_pixels == 480u * 48u);
    CHECK(c->desc.flags == (XIAOTAI_DISPLAY_SWAP_BYTES | XIAOTAI_DISPLAY_EVEN_AREAS | XIAOTAI_DISPLAY_EVEN_ROWS));
    CHECK(!c->backlight.set && c->power_steps == 0);
    ++created;
    return __real_xiaotai_display_create(c, out);
}

xiaotai_err_t __real_xiaotai_es8311_create(const xiaotai_es8311_config_t*, xiaotai_audio_codec_t**);
xiaotai_err_t __wrap_xiaotai_es8311_create(const xiaotai_es8311_config_t* c, xiaotai_audio_codec_t** out)
{
    CHECK(c->bus == board_bus && c->address == 0x19 && c->mclk_multiple == 256 && c->capture && c->playback);
    CHECK(c->reference && !c->route_dac_to_unused_slot);
    ++created;
    return __real_xiaotai_es8311_create(c, out);
}

xiaotai_err_t __real_xiaotai_audio_device_create(const xiaotai_audio_device_config_t*,
                                                 const xiaotai_audio_input_t**, const xiaotai_audio_output_t**);
xiaotai_err_t __wrap_xiaotai_audio_device_create(const xiaotai_audio_device_config_t* c,
                                                 const xiaotai_audio_input_t** in, const xiaotai_audio_output_t** out)
{
    const auto& i = c->i2s;
    CHECK(i.port == 0 && i.mclk_pin == 54 && i.bclk_pin == 37 && i.ws_pin == 49 && i.din_pin == 40 && i.dout_pin == 52);
    CHECK(i.rate_hz == 16000 && i.mclk_multiple == 256 && i.rx_slots == 2 && i.tx_slots == 2 && i.dma_frames == 240);
    CHECK(c->capture_codec && c->capture_codec == c->playback_codec && c->amplifier.set);
    CHECK(c->capture_channels == 2 && c->capture_roles[0] == XIAOTAI_CHANNEL_MIC &&
          c->capture_roles[1] == XIAOTAI_CHANNEL_REFERENCE && c->playback_channels == 2 && c->mic_inputs == 1);
    ++created;
    return __real_xiaotai_audio_device_create(c, in, out);
}
}

static void print_manifest(const xiaotai_audio_input_t* mic, const xiaotai_audio_output_t* speaker,
                           const xiaotai_display_t* display)
{
    std::printf("{\"audio_input\":[{\"encoding\":\"pcm16\",\"rate_hz\":%u,\"roles\":[\"mic\",\"reference\"]}],"
                "\"audio_output\":[{\"encoding\":\"pcm16\",\"rate_hz\":%u,\"channels\":%u}],"
                "\"display\":[{\"pixel\":\"rgb565\",\"width\":%u,\"height\":%u,\"touch\":%s}],"
                "\"input\":[{\"kind\":\"button\",\"role\":\"main\"}],"
                "\"network\":[{\"kind\":\"wifi\",\"provisioning\":[\"portal\",\"serial\"]}]}\n",
                unsigned(mic->desc.rate_hz), unsigned(speaker->desc.rate_hz), unsigned(speaker->desc.channels),
                unsigned(display->desc.width), unsigned(display->desc.height), display->desc.touch ? "true" : "false");
}

int main(int argc, char** argv)
{
    CHECK(argc == 1 || argc == 2);
    const char* mode = argc == 2 ? argv[1] : "parts";
    xiaotai_bus_host_reset();
    // CoreBoard V1.0 has the IMU on GPIO0/GPIO1; V1.2 has only the modules there.
    v10 = std::strcmp(mode, "wiring-v1.0") == 0;
    if (v10) CHECK(xiaotai_bus_host_i2c_attach(0, 0x69) == XIAOTAI_OK);
    xiaotai_board_identity_t id{};
    xiaotai_hal_identity(&id);
    CHECK(std::strcmp(id.model, "espressif-esp-mosaico") == 0 && std::strcmp(id.revision, "1.2") == 0);
    CHECK(std::strcmp(id.profile_model, "ESP-MOSAICO") == 0);
    CHECK(std::strcmp(id.profile_chip, "ESP32-S31") == 0);
    CHECK(xiaotai_hal_init() == XIAOTAI_OK);
    CHECK(xiaotai_hal_init() == XIAOTAI_OK);
    CHECK(created == (v10 ? 10u : 11u));
    // VCC_3V3 is on (GPIO60 low) and stays a plain output after the ramp.
    const auto rail = xiaotai_bus_host_pin(60);
    CHECK(rail.configured && rail.output && !rail.level);
    // V1.0 powers its codec from GPIO56.
    if (v10) CHECK(xiaotai_bus_host_pin(56).output && xiaotai_bus_host_pin(56).level);
    const auto* mic = xiaotai_hal_audio_input(0);
    const auto* speaker = xiaotai_hal_audio_output(0);
    const auto* display = xiaotai_hal_display(0);
    const auto* key = xiaotai_hal_input(0);
    const auto* network = xiaotai_hal_network(0);
    CHECK(mic && speaker && display && key && network && xiaotai_hal_needs() == XIAOTAI_BOARD_MANIFEST_NEEDS);
    CHECK(!xiaotai_hal_camera(0) && !xiaotai_hal_audio_input(1) && !xiaotai_hal_display(1) && !xiaotai_hal_input(1));
    CHECK(mic->desc.encoding == XIAOTAI_CODEC_PCM16 && mic->desc.channels == 2 && mic->desc.rate_hz == 16000);
    CHECK(mic->desc.roles[0] == XIAOTAI_CHANNEL_MIC && mic->desc.roles[1] == XIAOTAI_CHANNEL_REFERENCE);
    CHECK(speaker->desc.rate_hz == 16000 && speaker->info.group == mic->info.group);
    CHECK(display->desc.pixel == XIAOTAI_PIXEL_RGB565 && display->desc.render == XIAOTAI_RENDER_PARTIAL);
    CHECK(display->desc.width == 480 && display->desc.height == 480 && display->desc.touch);
    CHECK(network->desc.kind == XIAOTAI_NETWORK_WIFI && !network->coprocessor_info);
    CHECK(network->desc.provisioning == (XIAOTAI_PROVISION_PORTAL | XIAOTAI_PROVISION_SERIAL));
    // The network chosen in Vibe Mode reaches the network engine.
    CHECK(network->launcher_network == xiaotai_launcher_network);
    xiaotai_launcher_host_set_network("vibe", "password", XIAOTAI_OK);
    char ssid[33], password[65];
    CHECK(network->launcher_network(network->self, ssid, sizeof(ssid), password, sizeof(password)) == XIAOTAI_OK);
    CHECK(std::strcmp(ssid, "vibe") == 0 && std::strcmp(password, "password") == 0);
    if (std::strncmp(mode, "wiring", 6) == 0) return 0;
    CHECK(std::strcmp(mode, "parts") == 0);
    print_manifest(mic, speaker, display);
    return 0;
}
