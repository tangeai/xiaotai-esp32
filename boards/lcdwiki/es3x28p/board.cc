// SPDX-License-Identifier: MIT
#include "xiaotai/board.hpp"
#include "xiaotai/parts/audio.h"
#include "xiaotai/parts/button.h"
#include "xiaotai/parts/panel_ili9341.h"
#include "xiaotai/parts/panel_spi.h"
#include "xiaotai/parts/power.h"
#include "xiaotai/parts/touch_ft5x06.h"
#include "xiaotai_board_data.hpp"

namespace {

constexpr xiaotai_i2c_config_t kI2c{0, 16, 15, 100000, true, 0};
constexpr uint8_t kData0[] = {0x00, 0xC1, 0x30};
constexpr uint8_t kData1[] = {0x64, 0x03, 0X12, 0X81};
constexpr uint8_t kData2[] = {0x85, 0x00, 0x78};
constexpr uint8_t kData3[] = {0x39, 0x2C, 0x00, 0x34, 0x02};
constexpr uint8_t kData4[] = {0x20};
constexpr uint8_t kData5[] = {0x00, 0x00};
constexpr uint8_t kData6[] = {0x13};
constexpr uint8_t kData7[] = {0x13};
constexpr uint8_t kData8[] = {0x22, 0x35};
constexpr uint8_t kData9[] = {0xBD};
constexpr uint8_t kData11[] = {0x08};
constexpr uint8_t kData12[] = {0x0A, 0xA2};
constexpr uint8_t kData13[] = {0x55};
constexpr uint8_t kData14[] = {0x01, 0x30};
constexpr uint8_t kData15[] = {0x00, 0x1B};
constexpr uint8_t kData16[] = {0x00};
constexpr uint8_t kData17[] = {0x01};
constexpr uint8_t kData18[] = {0x0F, 0x35, 0x31, 0x0B, 0x0E, 0x06, 0x49, 0xA7, 0x33, 0x07, 0x0F, 0x03, 0x0C, 0x0A, 0x00};
constexpr uint8_t kData19[] = {0x00, 0x0A, 0x0F, 0x04, 0x11, 0x08, 0x36, 0x58, 0x4D, 0x07, 0x10, 0x0C, 0x32, 0x34, 0x0F};
constexpr xiaotai_panel_command_t kInit[] = {
    {0xCF, kData0, 3, 0},
    {0xED, kData1, 4, 0},
    {0xE8, kData2, 3, 0},
    {0xCB, kData3, 5, 0},
    {0xF7, kData4, 1, 0},
    {0xEA, kData5, 2, 0},
    {0xC0, kData6, 1, 0},
    {0xC1, kData7, 1, 0},
    {0xC5, kData8, 2, 0},
    {0xC7, kData9, 1, 0},
    {0x21, nullptr, 0, 0},
    {0x36, kData11, 1, 0},
    {0xB6, kData12, 2, 0},
    {0x3A, kData13, 1, 0},
    {0xF6, kData14, 2, 0},
    {0xB1, kData15, 2, 0},
    {0xF2, kData16, 1, 0},
    {0x26, kData17, 1, 0},
    {0xE0, kData18, 15, 0},
    {0XE1, kData19, 15, 0},
    {0x11, nullptr, 0, 120},
    {0x29, nullptr, 0, 0},
};
constexpr xiaotai_pwm_config_t kBacklight{45, 0, 0, 5000, 10, false};
constexpr xiaotai_gpio_config_t kButton{0, true, true, false, false, false};
// The deployed debounce accepted the sample after the 50 ms boundary.
constexpr uint16_t kButtonDebounceMs = 50 + XIAOTAI_INPUT_POLL_MS;
constexpr uint32_t kRate = 16000;
constexpr uint16_t kMclkMultiple = 256;
constexpr uint16_t kDisplayWidth = 320;
constexpr uint16_t kDisplayHeight = 240;
constexpr uint32_t kTransferPixels = 3200;
constexpr uint32_t kStripPixels = 320 * 120;
constexpr xiaotai_network_t kWifi{
    {XIAOTAI_NETWORK_WIFI, XIAOTAI_PROVISION_PORTAL | XIAOTAI_PROVISION_SERIAL},
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
};

class LcdWiki final : public xiaotai::board::Board {
public:
    xiaotai_err_t Init() override
    {
        auto err = xiaotai_i2c_create(&kI2c, &i2c_);
        if (err != XIAOTAI_OK) return err;
        constexpr xiaotai_gpio_config_t amp{1, true, false, false, false, false};
        xiaotai_line_t amplifier{}, key{};
        if ((err = xiaotai_line_gpio_output(&amp, &amplifier)) != XIAOTAI_OK ||
            (err = xiaotai_level_pwm(&kBacklight, &backlight_)) != XIAOTAI_OK ||
            (err = xiaotai_line_gpio_input(&kButton, &key)) != XIAOTAI_OK) return err;

        if ((err = CreateAudio(amplifier)) != XIAOTAI_OK ||
            (err = CreateDisplay()) != XIAOTAI_OK) return err;
        const xiaotai_button_config_t button{key, "main", kButtonDebounceMs, false, 0};
        return xiaotai_button_create(&button, &key_);
    }

    xiaotai_board_identity_t Identity() const override
    {
        return {XIAOTAI_BOARD_MODEL, XIAOTAI_BOARD_REVISION,
                XIAOTAI_BOARD_PROFILE_MODEL, XIAOTAI_BOARD_PROFILE_CHIP};
    }

    const xiaotai_audio_input_t* AudioInput(size_t i) override { return i == 0 ? mic_ : nullptr; }
    const xiaotai_audio_output_t* AudioOutput(size_t i) override { return i == 0 ? speaker_ : nullptr; }
    const xiaotai_display_t* Display(size_t i) override { return i == 0 ? display_ : nullptr; }
    const xiaotai_input_t* Input(size_t i) override { return i == 0 ? key_ : nullptr; }

    const xiaotai_network_t* Network(size_t i) override { return i == 0 ? &kWifi : nullptr; }

    void Report(xiaotai_hal_write_fn_t write, void* ctx) override
    {

        xiaotai_audio_device_report(mic_, write, ctx);
    }

private:
    xiaotai_err_t CreateAudio(const xiaotai_line_t& amplifier)
    {
        xiaotai_es8311_config_t duplex{};
        duplex.bus = i2c_;
        duplex.capture = duplex.playback = duplex.reference = true;
        duplex.i2c_hz = kI2c.hz;
        duplex.mclk_multiple = kMclkMultiple;
        xiaotai_audio_device_config_t audio{};
        auto err = xiaotai_es8311_create(&duplex, &audio.capture_codec);
        if (err != XIAOTAI_OK) return err;
        audio.playback_codec = audio.capture_codec;
        audio.i2s = {0, 4, 5, 7, 6, 8, kRate, kMclkMultiple, 2, 2, 6, 240,
                     XIAOTAI_I2S_SLOTS, XIAOTAI_I2S_SLOTS};
        audio.group = 1;
        audio.capture_channels = 2;
        audio.capture_roles[0] = XIAOTAI_CHANNEL_MIC;
        audio.capture_roles[1] = XIAOTAI_CHANNEL_REFERENCE;
        audio.input_gain_db[0] = 30;
        audio.mic_inputs = 1;
        audio.max_write_frames = 240;
        audio.echo_coupling_db = XIAOTAI_AUDIO_COUPLING_UNKNOWN;
        audio.capture_mode = XIAOTAI_AUDIO_CAPTURE_BLOCKING;
        audio.playback_channels = 2;
        audio.amplifier = amplifier;
        audio.amplifier_enable_ms = 120;
        return xiaotai_audio_device_create(&audio, &mic_, &speaker_);
    }

    xiaotai_err_t CreateDisplay()
    {
        xiaotai_panel_spi_config_t panel{};
        panel.host = 1;
        panel.mosi_pin = 11;
        panel.sclk_pin = 12;
        panel.dc_pin = 46;
        panel.cs_pin = 10;
        panel.hz = 40000000;
        panel.bgr = true;
        panel.init = kInit;
        panel.init_count = sizeof(kInit) / sizeof(kInit[0]);
        panel.queue_depth = 4;
        panel.max_transfer_bytes = kTransferPixels * sizeof(uint16_t);
        panel.native_width = kDisplayHeight;
        panel.native_height = kDisplayWidth;
        panel.invert = panel.swap_xy = panel.mirror_y = true;

        // FT part mirrors about the supplied maximum before swapping axes.
        const xiaotai_touch_i2c_config_t touch{i2c_, 0, kI2c.hz, kDisplayHeight, kDisplayWidth - 1,
                                               true, false, true, 18, false, 17};
        xiaotai_display_config_t display{};
        auto err = xiaotai_panel_spi_create(xiaotai_panel_ili9341(), &panel, &display.panel);
        if (err != XIAOTAI_OK) return err;
        // ES3N28P has no controller. Keep BOOT and serial control available.
        if (xiaotai_i2c_probe(i2c_, 0x38) == XIAOTAI_OK) {
            err = xiaotai_touch_ft5x06_create(&touch, &display.touch);
            if (err != XIAOTAI_OK) return err;
        }
        display.desc.width = kDisplayWidth;
        display.desc.height = kDisplayHeight;
        display.desc.pixel = XIAOTAI_PIXEL_RGB565;
        display.desc.render = XIAOTAI_RENDER_PARTIAL;
        display.desc.transfer_pixels = kStripPixels;
        display.desc.flags = XIAOTAI_DISPLAY_SWAP_BYTES | XIAOTAI_DISPLAY_EVEN_AREAS | XIAOTAI_DISPLAY_DIMMABLE;
        display.backlight = backlight_;
        return xiaotai_display_create(&display, &display_);
    }

    xiaotai_i2c_bus_t* i2c_ = nullptr;

    xiaotai_level_t backlight_{};
    const xiaotai_audio_input_t* mic_ = nullptr;
    const xiaotai_audio_output_t* speaker_ = nullptr;
    const xiaotai_display_t* display_ = nullptr;
    const xiaotai_input_t* key_ = nullptr;

};

}  // namespace

xiaotai::board::Board& xiaotai::board::SelectedBoard()
{
    static LcdWiki board;
    return board;
}
