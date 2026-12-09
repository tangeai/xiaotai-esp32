// SPDX-License-Identifier: MIT
#include "xiaotai/board.hpp"
#include "xiaotai/parts/audio.h"
#include "xiaotai/parts/bus.h"
#include "xiaotai/parts/button.h"
#include "xiaotai/parts/panel_co5300.h"
#include "xiaotai/parts/panel_spi.h"
#include "xiaotai/parts/power.h"
#include "xiaotai/parts/touch_cst816.h"
#include "xiaotai_board_data.hpp"

namespace {

constexpr xiaotai_i2c_config_t kI2c{0, 8, 7, 400000, true, 100};
constexpr xiaotai_gpio_config_t kBootKey{9, true, true, false, false, false};
// TCA9554: P4 panel reset and P5 touch reset (both low in reset), P7 the
// amplifier (high on). The resets start released and the amplifier off.
constexpr uint8_t kExpander = 0x20;
constexpr uint8_t kPanelResetPin = 4, kTouchResetPin = 5, kAmplifierPin = 7;
constexpr uint8_t kExpanderOutputs = (1u << kPanelResetPin) | (1u << kTouchResetPin) | (1u << kAmplifierPin);
constexpr uint8_t kExpanderInitial = (1u << kPanelResetPin) | (1u << kTouchResetPin);
// The CO5300 frame is 368 x 448 and the board is used upright: the controller
// does not exchange rows and columns, so the frame is drawn as it is.
constexpr uint16_t kDisplayWidth = 368;
constexpr uint16_t kDisplayHeight = 448;
// The glass starts 16 columns into the controller's frame.
constexpr uint16_t kGlassOffset = 16;
// Strips of 16 rows, even as the controller needs: 11.5 KiB of internal RAM.
constexpr uint32_t kStripPixels = uint32_t(kDisplayWidth) * 16;
constexpr xiaotai_i2s_config_t kI2s{0, 19, 20, 22, 21, 23, 8000, 256, 2, 2, 4, 160,
                                    XIAOTAI_I2S_SLOTS, XIAOTAI_I2S_SLOTS};
constexpr xiaotai_network_t kWifi{
    {XIAOTAI_NETWORK_WIFI, XIAOTAI_PROVISION_PORTAL | XIAOTAI_PROVISION_SERIAL},
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};

// The vendor's sequence: brightness control on at full, tearing signal on,
// RGB565, sleep out. The panel part turns the display on once it is black.
constexpr uint8_t kPage0[] = {0x00};
constexpr uint8_t kSpiMode[] = {0x80};
constexpr uint8_t kRgb565[] = {0x55};
constexpr uint8_t kTearing[] = {0x00};
constexpr uint8_t kBrightnessControl[] = {0x20};
constexpr uint8_t kBrightness[] = {0xff};
constexpr uint8_t kHighBrightness[] = {0xff};
constexpr uint8_t kColumns[] = {0x00, 0x00, 0x01, 0x6f};
constexpr uint8_t kRows[] = {0x00, 0x00, 0x01, 0xbf};
constexpr xiaotai_panel_command_t kInit[] = {
    {0xfe, kPage0, 1, 0},           {0xc4, kSpiMode, 1, 0},     {0x3a, kRgb565, 1, 0},
    {0x35, kTearing, 1, 0},         {0x53, kBrightnessControl, 1, 0},
    {0x51, kBrightness, 1, 0},      {0x63, kHighBrightness, 1, 0},
    {0x2a, kColumns, 4, 0},         {0x2b, kRows, 4, 0},
    {0x11, nullptr, 0, 120},
};

class WaveshareC6Amoled final : public xiaotai::board::Board {
public:
    xiaotai_err_t Init() override
    {
        auto err = xiaotai_i2c_create(&kI2c, &i2c_);
        if (err != XIAOTAI_OK) return err;
        const xiaotai_pca9557_config_t expander{i2c_, kExpander, kExpanderOutputs, kExpanderInitial, 500, "TCA9554"};
        err = xiaotai_pca9557_create(&expander, &expander_);
        if (err != XIAOTAI_OK) return err;
        xiaotai_line_t panel_reset{}, touch_reset{}, amplifier{}, key{};
        if ((err = xiaotai_pca9557_line(expander_, kPanelResetPin, true, &panel_reset)) != XIAOTAI_OK ||
            (err = xiaotai_pca9557_line(expander_, kTouchResetPin, true, &touch_reset)) != XIAOTAI_OK ||
            (err = xiaotai_pca9557_line(expander_, kAmplifierPin, false, &amplifier)) != XIAOTAI_OK ||
            (err = xiaotai_line_gpio_input(&kBootKey, &key)) != XIAOTAI_OK) return err;
        // The BOOT key's contact can drop out briefly under one press.
        const xiaotai_button_config_t button{key, "main", 30, false, 80};
        if ((err = xiaotai_button_create(&button, &key_)) != XIAOTAI_OK ||
            (err = CreateDisplay(panel_reset, touch_reset)) != XIAOTAI_OK) return err;
        return CreateAudio(amplifier);
    }

    xiaotai_board_identity_t Identity() const override
    {
        return {XIAOTAI_BOARD_MODEL, XIAOTAI_BOARD_REVISION,
                XIAOTAI_BOARD_PROFILE_MODEL, XIAOTAI_BOARD_PROFILE_CHIP};
    }

    const xiaotai_audio_input_t* AudioInput(size_t i) override { return i == 0 ? microphone_ : nullptr; }
    const xiaotai_audio_output_t* AudioOutput(size_t i) override { return i == 0 ? speaker_ : nullptr; }
    const xiaotai_display_t* Display(size_t i) override { return i == 0 ? display_ : nullptr; }
    const xiaotai_input_t* Input(size_t i) override { return i == 0 ? key_ : nullptr; }
    const xiaotai_network_t* Network(size_t i) override { return i == 0 ? &kWifi : nullptr; }

    void Report(xiaotai_hal_write_fn_t write, void* ctx) override
    {
        xiaotai_pca9557_report(expander_, write, ctx);
        xiaotai_audio_device_report(microphone_, write, ctx);
    }

private:
    xiaotai_err_t CreateDisplay(const xiaotai_line_t& panel_reset, const xiaotai_line_t& touch_reset)
    {
        xiaotai_panel_spi_config_t panel{};
        panel.host = 1;  // ESP-IDF SPI2_HOST (zero-based controller index).
        panel.quad = true;
        panel.mosi_pin = 1;
        panel.quad_pins[0] = 2;
        panel.quad_pins[1] = 3;
        panel.quad_pins[2] = 4;
        panel.sclk_pin = 0;
        panel.dc_pin = -1;
        panel.cs_pin = 5;
        panel.reset = panel_reset;
        panel.reset_hold_ms = 20;
        panel.reset_settle_ms = 150;
        panel.hz = 40000000;
        panel.spi_mode = 0;
        panel.queue_depth = 4;
        panel.max_transfer_bytes = kStripPixels * sizeof(uint16_t);
        panel.native_width = kDisplayWidth;
        panel.native_height = kDisplayHeight;
        panel.gap_x = kGlassOffset;
        // Sent straight from the strip buffer: no staging copy in RAM.
        panel.wait_done = true;
        panel.init = kInit;
        panel.init_count = sizeof(kInit) / sizeof(kInit[0]);

        const xiaotai_touch_i2c_config_t touch{i2c_, 0, kI2c.hz, kDisplayWidth, kDisplayHeight,
                                               false, false, false, -1, false, -1};
        xiaotai_display_config_t display{};
        auto err = xiaotai_panel_spi_create(xiaotai_panel_co5300(), &panel, &display.panel);
        if (err != XIAOTAI_OK) return err;
        err = xiaotai_touch_cst816_create(&touch, &display.touch);
        if (err != XIAOTAI_OK) return err;
        // The touch controller's reset is on the expander: pulse it first.
        display.power[0] = {touch_reset, true, 20};
        display.power[1] = {touch_reset, false, 120};
        display.power_steps = 2;
        display.desc.width = kDisplayWidth;
        display.desc.height = kDisplayHeight;
        display.desc.pixel = XIAOTAI_PIXEL_RGB565;
        display.desc.render = XIAOTAI_RENDER_PARTIAL;
        display.desc.transfer_pixels = kStripPixels;
        display.desc.flags = XIAOTAI_DISPLAY_SWAP_BYTES | XIAOTAI_DISPLAY_EVEN_AREAS | XIAOTAI_DISPLAY_EVEN_ROWS;
        // No backlight: the panel's own display switch turns the screen off.
        return xiaotai_display_create(&display, &display_);
    }

    xiaotai_err_t CreateAudio(const xiaotai_line_t& amplifier)
    {
        const xiaotai_es8311_config_t es8311{i2c_, 0x18, kI2s.mclk_multiple, true, true, false, 0, 0, 0, true};
        xiaotai_audio_codec_t* codec = nullptr;
        auto err = xiaotai_es8311_create(&es8311, &codec);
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
        audio.capture_settle_ms = 300;
        audio.capture_mode = XIAOTAI_AUDIO_CAPTURE_BLOCKING;
        audio.playback_codec = codec;
        audio.playback_channels = 1;
        audio.max_write_frames = kI2s.dma_frames;
        audio.amplifier = amplifier;
        audio.amplifier_pad_frames = kI2s.dma_frames;
        audio.verify_at_create = true;
        return xiaotai_audio_device_create(&audio, &microphone_, &speaker_);
    }

    xiaotai_i2c_bus_t* i2c_ = nullptr;
    xiaotai_pca9557_t* expander_ = nullptr;
    const xiaotai_input_t* key_ = nullptr;
    const xiaotai_display_t* display_ = nullptr;
    const xiaotai_audio_input_t* microphone_ = nullptr;
    const xiaotai_audio_output_t* speaker_ = nullptr;
};

}  // namespace

xiaotai::board::Board& xiaotai::board::SelectedBoard()
{
    static WaveshareC6Amoled board;
    return board;
}
