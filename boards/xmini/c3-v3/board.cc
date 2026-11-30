// SPDX-License-Identifier: MIT
#include <cinttypes>
#include <cstdio>

#include "xiaotai/board.hpp"
#include "xiaotai/parts/audio.h"
#include "xiaotai/parts/button.h"
#include "xiaotai/parts/panel_ssd1306.h"
#include "xiaotai_board_data.hpp"

namespace {

constexpr uint8_t kCodecAddress = 0x18;
constexpr uint8_t kOledAddress = 0x3c;
constexpr uint8_t kOledWidth = 128;
constexpr uint8_t kOledHeight = 64;
constexpr xiaotai_gpio_config_t kAmplifier{10, false, false, false, false, false};
constexpr xiaotai_gpio_config_t kBootKey{9, true, true, false, false, false};
constexpr xiaotai_i2c_config_t kI2c{0, 0, 1, 400000, true, 100};
constexpr xiaotai_i2s_config_t kI2s{0, 8, 7, 5, 6, 4, 8000, 256, 2, 2, 4, 160,
                                    XIAOTAI_I2S_SLOTS, XIAOTAI_I2S_SLOTS};
constexpr xiaotai_network_t kWifi{
    {XIAOTAI_NETWORK_WIFI, XIAOTAI_PROVISION_PORTAL | XIAOTAI_PROVISION_SERIAL},
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};

class Xmini final : public xiaotai::board::Board {
public:
    xiaotai_err_t Init() override
    {
        xiaotai_line_t amplifier{}, key{};
        auto err = xiaotai_line_gpio_output(&kAmplifier, &amplifier);
        if (err != XIAOTAI_OK) return err;
        err = xiaotai_line_gpio_input(&kBootKey, &key);
        if (err != XIAOTAI_OK) return err;
        xiaotai_i2c_bus_t* bus = nullptr;
        err = xiaotai_i2c_create(&kI2c, &bus);
        if (err != XIAOTAI_OK) return err;
        err = xiaotai_i2c_probe(bus, kCodecAddress);
        if (err != XIAOTAI_OK) return err;
        err = xiaotai_i2c_probe(bus, kOledAddress);
        if (err != XIAOTAI_OK) return err;

        // Assemble the passive parts before the codec's one-time format check.
        // The BOOT key's contact can drop out for 30 ms and more under a single
        // press; a release counts after 80 ms, so that is not a double click.
        const xiaotai_button_config_t button{key, "main", 30, false, 80};
        err = xiaotai_button_create(&button, &button_);
        if (err != XIAOTAI_OK) return err;
        const xiaotai_panel_ssd1306_config_t oled{bus, kOledAddress, kI2c.hz, kI2c.timeout_ms,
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

        const xiaotai_es8311_config_t es8311{bus, kCodecAddress, kI2s.mclk_multiple,
                                            true, true, false, 5000, 3300, 0, true};
        xiaotai_audio_codec_t* codec = nullptr;
        err = xiaotai_es8311_create(&es8311, &codec);
        if (err != XIAOTAI_OK) return err;
        xiaotai_audio_device_config_t audio{};
        audio.i2s = kI2s;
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
        audio.max_write_frames = kI2s.dma_frames;
        audio.amplifier = amplifier;
        audio.amplifier_pad_frames = kI2s.dma_frames;
        audio.verify_at_create = true;
        return xiaotai_audio_device_create(&audio, &microphone_, &speaker_);
    }

    xiaotai_board_identity_t Identity() const override
    {
        return {XIAOTAI_BOARD_MODEL, XIAOTAI_BOARD_REVISION,
                XIAOTAI_BOARD_PROFILE_MODEL, XIAOTAI_BOARD_PROFILE_CHIP};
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
