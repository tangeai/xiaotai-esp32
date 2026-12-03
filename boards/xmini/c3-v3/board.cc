// SPDX-License-Identifier: MIT
#include <cinttypes>
#include <cstdio>

#include "xiaotai/board.hpp"
#include "xiaotai/parts/audio.h"
#include "xiaotai/parts/button.h"
#include "xiaotai/parts/panel_ssd1306.h"
#include "xiaotai/port/log.h"
#include "xiaotai_board_data.hpp"

extern "C" bool xiaotai_xmini_vdd_spi_as_gpio();

namespace {

constexpr char kTag[] = "xmini";
constexpr uint8_t kOledWidth = 128;
constexpr uint8_t kOledHeight = 64;
constexpr xiaotai_gpio_config_t kBootKey{9, true, true, false, false, false};
struct Wiring {
    const char* revision;
    const char* model;
    xiaotai_i2c_config_t i2c;
    xiaotai_i2s_config_t i2s;
    int amplifier_pin;
};

constexpr Wiring kV3{XIAOTAI_BOARD_REVISION, XIAOTAI_BOARD_PROFILE_MODEL,
                     {0, 0, 1, 400000, true, 100},
                     {0, 8, 7, 5, 6, 4, 8000, 256, 2, 2, 4, 160, XIAOTAI_I2S_SLOTS, XIAOTAI_I2S_SLOTS},
                     10};
constexpr Wiring kOriginal{"original", "Xmini-C3",
                           {0, 3, 4, 400000, true, 100},
                           {0, 10, 8, 6, 7, 5, 8000, 256, 2, 2, 4, 160, XIAOTAI_I2S_SLOTS, XIAOTAI_I2S_SLOTS},
                           11};

const Wiring& wiring()
{
    // The original board uses VDD_SPI as its amplifier GPIO. The V3 board
    // needs that pin for flash power. Only read the factory/programmed fuse.
    return xiaotai_xmini_vdd_spi_as_gpio() ? kOriginal : kV3;
}
constexpr xiaotai_network_t kWifi{
    {XIAOTAI_NETWORK_WIFI, XIAOTAI_PROVISION_PORTAL | XIAOTAI_PROVISION_SERIAL},
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};

xiaotai_err_t probe_es8311(xiaotai_i2c_bus_t* bus, uint8_t address)
{
    auto err = xiaotai_i2c_probe(bus, address);
    if (err != XIAOTAI_OK) return err;
    uint8_t id_high = 0, id_low = 0;
    err = xiaotai_i2c_read(bus, address, 0xfd, &id_high, 1);
    if (err != XIAOTAI_OK) return err;
    err = xiaotai_i2c_read(bus, address, 0xfe, &id_low, 1);
    if (err != XIAOTAI_OK) return err;
    if (id_high == 0x83 && id_low == 0x11) return XIAOTAI_OK;
    XIAOTAI_LOGW(kTag, "I2C 0x%02x returned codec ID %02x%02x, expected ES8311",
                 unsigned(address), unsigned(id_high), unsigned(id_low));
    return XIAOTAI_ERR_NOT_FOUND;
}

using Probe = xiaotai_err_t (*)(xiaotai_i2c_bus_t*, uint8_t);

xiaotai_err_t select_i2c_address(xiaotai_i2c_bus_t* bus, const char* part, Probe probe,
                                 uint8_t preferred, uint8_t alternate, uint8_t& selected)
{
    selected = preferred;
    auto err = probe(bus, selected);
    if (err == XIAOTAI_ERR_NOT_FOUND) {
        selected = alternate;
        err = probe(bus, selected);
    }
    if (err == XIAOTAI_ERR_NOT_FOUND) {
        XIAOTAI_LOGE(kTag, "%s not found on I2C at 0x%02x or 0x%02x", part,
                     unsigned(preferred), unsigned(alternate));
    } else if (err != XIAOTAI_OK) {
        XIAOTAI_LOGE(kTag, "%s I2C probe at 0x%02x failed: %d", part, unsigned(selected), err);
    } else {
        XIAOTAI_LOGI(kTag, "%s selected at I2C 0x%02x", part, unsigned(selected));
    }
    return err;
}

class Xmini final : public xiaotai::board::Board {
public:
    xiaotai_err_t Init() override
    {
        const auto& pins = wiring();
        XIAOTAI_LOGI(kTag, "wiring=%s I2C SDA=%d SCL=%d", pins.revision, pins.i2c.sda_pin, pins.i2c.scl_pin);
        xiaotai_i2c_bus_t* bus = nullptr;
        auto err = xiaotai_i2c_create(&pins.i2c, &bus);
        if (err != XIAOTAI_OK) return err;
        uint8_t codec_address = 0, oled_address = 0;
        err = select_i2c_address(bus, "ES8311", probe_es8311, 0x18, 0x19, codec_address);
        if (err != XIAOTAI_OK) return err;
        err = select_i2c_address(bus, "SSD1306", xiaotai_i2c_probe, 0x3c, 0x3d, oled_address);
        if (err != XIAOTAI_OK) return err;

        xiaotai_line_t amplifier{}, key{};
        const xiaotai_gpio_config_t amplifier_config{pins.amplifier_pin, false, false, false, false, false};
        err = xiaotai_line_gpio_output(&amplifier_config, &amplifier);
        if (err != XIAOTAI_OK) return err;
        err = xiaotai_line_gpio_input(&kBootKey, &key);
        if (err != XIAOTAI_OK) return err;

        // Assemble the passive parts before the codec's one-time format check.
        // The BOOT key's contact can drop out for 30 ms and more under a single
        // press; a release counts after 80 ms, so that is not a double click.
        const xiaotai_button_config_t button{key, "main", 30, false, 80};
        err = xiaotai_button_create(&button, &button_);
        if (err != XIAOTAI_OK) return err;
        const xiaotai_panel_ssd1306_config_t oled{bus, oled_address, pins.i2c.hz, pins.i2c.timeout_ms,
                                                  kOledWidth, kOledHeight, true, true, false};
        xiaotai_display_config_t display{};
        display.desc.width = kOledWidth;
        display.desc.height = kOledHeight;
        display.desc.pixel = XIAOTAI_PIXEL_MONO1_VLSB;
        display.desc.render = XIAOTAI_RENDER_FULL;
        err = xiaotai_panel_ssd1306_create(&oled, &display.panel);
        if (err != XIAOTAI_OK) return err;
        err = xiaotai_display_create(&display, &display_);
        if (err != XIAOTAI_OK) return err;

        const xiaotai_es8311_config_t es8311{bus, codec_address, pins.i2s.mclk_multiple,
                                            true, true, false, 5000, 3300, 0, true};
        xiaotai_audio_codec_t* codec = nullptr;
        err = xiaotai_es8311_create(&es8311, &codec);
        if (err != XIAOTAI_OK) return err;
        xiaotai_audio_device_config_t audio{};
        audio.i2s = pins.i2s;
        audio.group = 1;
        audio.capture_codec = codec;
        audio.capture_channels = 1;
        audio.capture_roles[0] = XIAOTAI_CHANNEL_MIC;
        audio.input_gain_db[0] = 24;
        audio.mic_inputs = 0x01;
        audio.gain_max_db = 36;
        audio.gain_step_db = 6;
        audio.echo_coupling_db = 12;
        audio.capture_settle_ms = 300; // 15 legacy echo-guard blocks at 20 ms.
        audio.capture_mode = XIAOTAI_AUDIO_CAPTURE_BLOCKING;
        audio.playback_codec = codec;
        audio.playback_channels = 1;
        audio.max_write_frames = pins.i2s.dma_frames;
        audio.amplifier = amplifier;
        audio.amplifier_pad_frames = pins.i2s.dma_frames;
        audio.verify_at_create = true;
        return xiaotai_audio_device_create(&audio, &microphone_, &speaker_);
    }

    xiaotai_board_identity_t Identity() const override
    {
        const auto& pins = wiring();
        return {XIAOTAI_BOARD_MODEL, pins.revision, pins.model, XIAOTAI_BOARD_PROFILE_CHIP};
    }

    const xiaotai_audio_input_t* AudioInput(size_t i) override { return i == 0 ? microphone_ : nullptr; }
    const xiaotai_audio_output_t* AudioOutput(size_t i) override { return i == 0 ? speaker_ : nullptr; }
    const xiaotai_display_t* Display(size_t i) override { return i == 0 ? display_ : nullptr; }
    const xiaotai_input_t* Input(size_t i) override { return i == 0 ? button_ : nullptr; }
    const xiaotai_network_t* Network(size_t i) override { return i == 0 ? &kWifi : nullptr; }

    void Report(xiaotai_hal_write_fn_t write, void* ctx) override
    {
        xiaotai_audio_device_report(microphone_, write, ctx);
        xiaotai_display_part_stats_t stats{};
        xiaotai_display_part_stats(display_, &stats);
        char line[120];
        std::snprintf(line, sizeof(line), "ssd1306 opens=%" PRIu32 " open_failures=%" PRIu32
                      " present_errors=%" PRIu32 " last_error=%d", stats.opens, stats.open_failures,
                      stats.present_errors, stats.last_error);
        write(ctx, line);
    }

private:
    const xiaotai_input_t* button_ = nullptr;
    const xiaotai_display_t* display_ = nullptr;
    const xiaotai_audio_input_t* microphone_ = nullptr;
    const xiaotai_audio_output_t* speaker_ = nullptr;
};

}  // namespace

xiaotai::board::Board& xiaotai::board::SelectedBoard()
{
    static Xmini board;
    return board;
}
