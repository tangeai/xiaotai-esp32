// SPDX-License-Identifier: MIT
#include <cinttypes>
#include <cstdio>
#include "xiaotai/board.hpp"
#include "xiaotai/parts/audio.h"
#include "xiaotai/parts/bus.h"
#include "xiaotai/parts/button.h"
#include "xiaotai/parts/display.h"
#include "xiaotai/parts/launcher.h"
#include "xiaotai/parts/panel_co5300.h"
#include "xiaotai/parts/panel_spi.h"
#include "xiaotai/parts/touch_cst92xx.h"
#include "xiaotai/parts/usb_console.h"
#include "xiaotai/port/os.h"
#include "xiaotai_board_data.hpp"

namespace {

constexpr uint16_t kSize = 480;
// Strips of 48 rows (an even count, as the controller needs) read by DMA
// straight from external RAM.
constexpr uint32_t kStripPixels = uint32_t(kSize) * 48;
constexpr uint32_t kRate = 16000;

// CoreBoard V1.0 has one I2C bus on GPIO0/GPIO1 for everything on the board
// and the modules. V1.2 moved the board's own chips to GPIO56/GPIO3 and left
// GPIO0/GPIO1 to the modules. The IMU (0x69) and the fuel gauge (0x55) answer
// without any supply switched on, so a probe on GPIO0/GPIO1 tells them apart.
constexpr xiaotai_i2c_config_t kModuleBus{0, 0, 1, 400000, true, 100};
constexpr xiaotai_i2c_config_t kBoardBusV12{1, 56, 3, 400000, true, 100};
constexpr uint8_t kImu = 0x69, kFuelGauge = 0x55;
// V1.0 only: the codec's 3.3 V regulator, high on.
constexpr xiaotai_gpio_config_t kCodecPowerV10{56, false, false, false, false, true};

// VCC_3V3 (GPIO60, low on) feeds the screen and the module headers. The
// vendor ramps it over 50 ms so the inrush does not pull the chip's supply
// down; it stays on for the boot.
constexpr xiaotai_soft_start_config_t kRail{{60, true, false, false, false, false}, 1, 1, 100000, 50};
constexpr xiaotai_gpio_config_t kAmplifier{45, false, false, false, false, false};
constexpr xiaotai_gpio_config_t kAiKey{7, true, true, false, false, false};

// I2S0 to the ES8311: the chip's data output is GPIO52, its input GPIO40.
constexpr xiaotai_i2s_config_t kI2s{0, 54, 37, 49, 40, 52, kRate, 256, 2, 2, 6, 240,
                                    XIAOTAI_I2S_SLOTS, XIAOTAI_I2S_SLOTS};

// Vibe Mode, the board's own system, installs XiaoTai into main_app (an OTA
// slot) and keeps its settings in the sysmeta NVS partition: the Wi-Fi network
// chosen there, and the image that last ran well. Its bootloader returns to
// Vibe Mode while a new image has not confirmed that it runs.
constexpr xiaotai_launcher_config_t kVibeMode{"sysmeta", "shared", "wifi_ssid", "wifi_password",
                                              "iris_ota_demo", 10000};

constexpr xiaotai_network_t kWifi{
    {XIAOTAI_NETWORK_WIFI, XIAOTAI_PROVISION_PORTAL | XIAOTAI_PROVISION_SERIAL},
    nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, xiaotai_launcher_network,
};

// The vendor's CO5300 sequence for this glass: sleep out, its page-20
// settings, RGB565, brightness control on at full, the whole 480 x 480 frame.
// The panel part turns the display on once the frame is black.
constexpr uint8_t kPage20[] = {0x20};
constexpr uint8_t kReg19[] = {0x10};
constexpr uint8_t kReg1C[] = {0xa0};
constexpr uint8_t kPage0[] = {0x00};
constexpr uint8_t kSpiMode[] = {0x80};
constexpr uint8_t kRgb565[] = {0x55};
constexpr uint8_t kBrightnessControl[] = {0x20};
constexpr uint8_t kBrightness[] = {0xff};
constexpr uint8_t kHighBrightness[] = {0xff};
constexpr uint8_t kFrame[] = {0x00, 0x00, 0x01, 0xdf};
constexpr xiaotai_panel_command_t kInit[] = {
    {0x11, nullptr, 0, 600},        {0xfe, kPage20, 1, 0},          {0x19, kReg19, 1, 0},
    {0x1c, kReg1C, 1, 0},           {0xfe, kPage0, 1, 0},           {0xc4, kSpiMode, 1, 0},
    {0x3a, kRgb565, 1, 0},          {0x53, kBrightnessControl, 1, 0}, {0x51, kBrightness, 1, 0},
    {0x63, kHighBrightness, 1, 0},  {0x2a, kFrame, 4, 0},           {0x2b, kFrame, 4, 0},
};

class EspMosaico final : public xiaotai::board::Board {
public:
    xiaotai_err_t Init() override
    {
        // The only USB port goes to the chip's USB 2.0 OTG: the console and
        // the flashing tool's automatic download mode run over it.
        const xiaotai_usb_console_config_t usb{"ESP-Mosaico XiaoTai", true};
        auto err = xiaotai_usb_console_start(&usb);
        if (err != XIAOTAI_OK) return err;
        if ((err = xiaotai_launcher_start(&kVibeMode)) != XIAOTAI_OK) return err;
        if ((err = xiaotai_i2c_create(&kModuleBus, &module_bus_)) != XIAOTAI_OK) return err;
        v10_ = xiaotai_i2c_probe(module_bus_, kImu) == XIAOTAI_OK || xiaotai_i2c_probe(module_bus_, kFuelGauge) == XIAOTAI_OK;
        if (v10_) {
            board_bus_ = module_bus_;
            xiaotai_line_t codec_power{};
            if ((err = xiaotai_line_gpio_output(&kCodecPowerV10, &codec_power)) != XIAOTAI_OK) return err;
            xiaotai_delay_ms(10);
        } else if ((err = xiaotai_i2c_create(&kBoardBusV12, &board_bus_)) != XIAOTAI_OK) {
            return err;
        }
        xiaotai_line_t rail{}, amplifier{}, key{};
        if ((err = xiaotai_line_gpio_soft_start(&kRail, &rail)) != XIAOTAI_OK ||
            (err = xiaotai_line_set(&rail, true)) != XIAOTAI_OK ||
            (err = xiaotai_line_gpio_output(&kAmplifier, &amplifier)) != XIAOTAI_OK ||
            (err = xiaotai_line_gpio_input(&kAiKey, &key)) != XIAOTAI_OK) return err;
        const xiaotai_button_config_t button{key, "main", 30, false, 0};
        if ((err = xiaotai_button_create(&button, &key_)) != XIAOTAI_OK ||
            (err = CreateAudio(amplifier)) != XIAOTAI_OK) return err;
        return CreateDisplay();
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
        write(ctx, v10_ ? "coreboard revision=1.0" : "coreboard revision=1.2");
        xiaotai_audio_device_report(microphone_, write, ctx);
        xiaotai_display_part_stats_t display{};
        xiaotai_display_part_stats(display_, &display);
        char line[160];
        std::snprintf(line, sizeof(line), "display opens=%" PRIu32 " open_failures=%" PRIu32
                      " present_errors=%" PRIu32 " touch_errors=%" PRIu32 " latched=%u",
                      display.opens, display.open_failures, display.present_errors, display.touch_errors,
                      static_cast<unsigned>(display.latched));
        write(ctx, line);
    }

private:
    xiaotai_err_t CreateAudio(const xiaotai_line_t& amplifier)
    {
        // The ES8311 adds a loopback of what its DAC plays as the second
        // channel, for the echo canceller.
        xiaotai_es8311_config_t es8311{};
        es8311.bus = board_bus_;
        es8311.address = 0x19;
        es8311.mclk_multiple = kI2s.mclk_multiple;
        es8311.capture = es8311.playback = es8311.reference = true;
        es8311.i2c_hz = 400000;
        xiaotai_audio_codec_t* codec = nullptr;
        auto err = xiaotai_es8311_create(&es8311, &codec);
        if (err != XIAOTAI_OK) return err;
        xiaotai_audio_device_config_t audio{};
        audio.i2s = kI2s;
        audio.group = 1;
        audio.capture_codec = codec;
        audio.capture_channels = 2;
        audio.capture_roles[0] = XIAOTAI_CHANNEL_MIC;
        audio.capture_roles[1] = XIAOTAI_CHANNEL_REFERENCE;
        audio.input_gain_db[0] = audio.gain_min_db = audio.gain_max_db = 30;
        audio.mic_inputs = 1;
        audio.echo_coupling_db = XIAOTAI_AUDIO_COUPLING_UNKNOWN;
        audio.capture_mode = XIAOTAI_AUDIO_CAPTURE_BLOCKING;
        audio.playback_codec = codec;
        audio.playback_channels = 2;
        audio.max_write_frames = kI2s.dma_frames;
        audio.amplifier = amplifier;
        audio.amplifier_enable_ms = 120;
        return xiaotai_audio_device_create(&audio, &microphone_, &speaker_);
    }

    xiaotai_err_t CreateDisplay()
    {
        // V1.2 swapped the panel's clock and reset pins.
        const xiaotai_gpio_config_t reset_pin{v10_ ? 42 : 44, true, false, false, false, false};
        xiaotai_line_t reset{};
        auto err = xiaotai_line_gpio_output(&reset_pin, &reset);
        if (err != XIAOTAI_OK) return err;

        xiaotai_display_config_t display{};
        display.desc.width = kSize;
        display.desc.height = kSize;
        display.desc.pixel = XIAOTAI_PIXEL_RGB565;
        display.desc.render = XIAOTAI_RENDER_PARTIAL;
        display.desc.transfer_pixels = kStripPixels;
        display.desc.flags = XIAOTAI_DISPLAY_SWAP_BYTES | XIAOTAI_DISPLAY_EVEN_AREAS | XIAOTAI_DISPLAY_EVEN_ROWS;
        err = xiaotai_panel_spi_external_dma_alignment(&display.desc.buffer_align);
        if (err != XIAOTAI_OK) return err;

        xiaotai_panel_spi_config_t panel{};
        panel.host = 1;  // ESP-IDF SPI2_HOST (zero-based controller index).
        panel.quad = true;
        panel.mosi_pin = 36;
        panel.quad_pins[0] = 51;
        panel.quad_pins[1] = 35;
        panel.quad_pins[2] = 9;
        panel.sclk_pin = v10_ ? 44 : 42;
        panel.dc_pin = -1;
        panel.cs_pin = 50;
        panel.reset = reset;
        panel.reset_hold_ms = 10;
        panel.reset_settle_ms = 120;
        panel.hz = 40000000;
        panel.spi_mode = 0;
        panel.queue_depth = 10;
        panel.max_transfer_bytes = kStripPixels * sizeof(uint16_t);
        panel.native_width = kSize;
        panel.native_height = kSize;
        panel.external_dma = panel.wait_done = true;
        panel.init = kInit;
        panel.init_count = sizeof(kInit) / sizeof(kInit[0]);
        if ((err = xiaotai_panel_spi_create(xiaotai_panel_co5300(), &panel, &display.panel)) != XIAOTAI_OK)
            return err;

        // CST9217 (V1.0) or CST9220 (V1.2) at 0x5A; reset not wired, the
        // interrupt (GPIO6) not used.
        const xiaotai_touch_i2c_config_t touch{board_bus_, 0x5a, 400000, kSize, kSize,
                                               false, false, false, -1, false, -1};
        if ((err = xiaotai_touch_cst92xx_create(&touch, &display.touch)) != XIAOTAI_OK) return err;
        // No backlight: the panel's own display switch turns the screen off.
        return xiaotai_display_create(&display, &display_);
    }

    xiaotai_i2c_bus_t* module_bus_ = nullptr;
    xiaotai_i2c_bus_t* board_bus_ = nullptr;
    bool v10_ = false;
    const xiaotai_input_t* key_ = nullptr;
    const xiaotai_display_t* display_ = nullptr;
    const xiaotai_audio_input_t* microphone_ = nullptr;
    const xiaotai_audio_output_t* speaker_ = nullptr;
};

}  // namespace

xiaotai::board::Board& xiaotai::board::SelectedBoard()
{
    static EspMosaico board;
    return board;
}
