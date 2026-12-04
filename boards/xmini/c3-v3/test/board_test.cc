// SPDX-License-Identifier: MIT
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

#include "xiaotai/hal.h"
#include "xiaotai/parts/audio.h"
#include "xiaotai/parts/button.h"
#include "xiaotai/parts/panel_ssd1306.h"
#include "xiaotai_board_data.hpp"
#include "xiaotai_bus_host.h"

extern "C" {
#include "audio_io_fake.h"
#include "panel_fake.h"
}

#define CHECK(expr) do { \
    if (!(expr)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #expr); std::abort(); } \
} while (0)

namespace {
constexpr auto kFailure = XIAOTAI_ERR_TIMEOUT;
constexpr int kSteps = 10;
int step, fail;
xiaotai_i2c_bus_t* expected_bus;
xiaotai_audio_codec_t* expected_codec;
bool checking_boot = true;
bool original_wiring;
uint8_t codec_address = 0x18;
uint8_t panel_address = 0x3c;

int amplifier_pin() { return original_wiring ? 11 : 10; }

void unpublished()
{
    CHECK(!xiaotai_hal_audio_input(0) && !xiaotai_hal_audio_output(0));
    CHECK(!xiaotai_hal_input(0) && !xiaotai_hal_display(0) && !xiaotai_hal_network(0));
    CHECK(xiaotai_hal_needs() == 0);
}

bool inject(int expected)
{
    CHECK(++step == expected);
    unpublished();
    return step == fail;
}
}  // namespace

extern "C" {
xiaotai_err_t __real_xiaotai_line_gpio_output(const xiaotai_gpio_config_t*, xiaotai_line_t*);
xiaotai_err_t __wrap_xiaotai_line_gpio_output(const xiaotai_gpio_config_t* c, xiaotai_line_t* line)
{
    CHECK(c->pin == amplifier_pin() && !c->active_low && !c->initially_active && !c->open_drain);
    return inject(4) ? kFailure : __real_xiaotai_line_gpio_output(c, line);
}

xiaotai_err_t __real_xiaotai_line_gpio_input(const xiaotai_gpio_config_t*, xiaotai_line_t*);
xiaotai_err_t __wrap_xiaotai_line_gpio_input(const xiaotai_gpio_config_t* c, xiaotai_line_t* line)
{
    CHECK(c->pin == 9 && c->active_low && c->pull_up && !c->pull_down);
    const auto pa = xiaotai_bus_host_pin(amplifier_pin());
    CHECK(pa.output && !pa.level_when_output && !pa.level);
    return inject(5) ? kFailure : __real_xiaotai_line_gpio_input(c, line);
}

xiaotai_err_t __real_xiaotai_i2c_create(const xiaotai_i2c_config_t*, xiaotai_i2c_bus_t**);
xiaotai_err_t __wrap_xiaotai_i2c_create(const xiaotai_i2c_config_t* c, xiaotai_i2c_bus_t** out)
{
    CHECK(c->port == 0 && c->hz == 400000);
    CHECK(c->sda_pin == (original_wiring ? 3 : 0) && c->scl_pin == (original_wiring ? 4 : 1));
    CHECK(c->pullup && c->timeout_ms == 100);
    const auto result = inject(1) ? kFailure : __real_xiaotai_i2c_create(c, out);
    if (result == XIAOTAI_OK) expected_bus = *out;
    return result;
}

xiaotai_err_t __real_xiaotai_i2c_probe(xiaotai_i2c_bus_t*, uint8_t);
xiaotai_err_t __wrap_xiaotai_i2c_probe(xiaotai_i2c_bus_t* bus, uint8_t address)
{
    CHECK(bus == expected_bus);
    if (checking_boot && (address == 0x18 || address == 0x3c)) {
        if (inject(address == 0x18 ? 2 : 3)) return kFailure;
    }
    return __real_xiaotai_i2c_probe(bus, address);
}

xiaotai_err_t __real_xiaotai_button_create(const xiaotai_button_config_t*, const xiaotai_input_t**);
xiaotai_err_t __wrap_xiaotai_button_create(const xiaotai_button_config_t* c, const xiaotai_input_t** out)
{
    CHECK(std::strcmp(c->role, "main") == 0 && c->debounce_ms == 30 && !c->contact && c->release_ms == 80);
    CHECK(c->line.get && xiaotai_line_set(&c->line, true) == XIAOTAI_ERR_NOT_SUPPORTED);
    return inject(6) ? kFailure : __real_xiaotai_button_create(c, out);
}

xiaotai_err_t __real_xiaotai_panel_ssd1306_create(const xiaotai_panel_ssd1306_config_t*, xiaotai_panel_t*);
xiaotai_err_t __wrap_xiaotai_panel_ssd1306_create(const xiaotai_panel_ssd1306_config_t* c, xiaotai_panel_t* out)
{
    CHECK(c->bus == expected_bus && c->address == panel_address && c->hz == 400000 && c->transfer_timeout_ms == 100);
    CHECK(c->width == 128 && c->height == 64 && c->mirror_x && c->mirror_y && !c->invert);
    return inject(7) ? kFailure : __real_xiaotai_panel_ssd1306_create(c, out);
}

xiaotai_err_t __real_xiaotai_display_create(const xiaotai_display_config_t*, const xiaotai_display_t**);
xiaotai_err_t __wrap_xiaotai_display_create(const xiaotai_display_config_t* c, const xiaotai_display_t** out)
{
    CHECK(!c->power_steps && !c->backlight.set && !c->touch.start && !c->desc.rotation);
    CHECK(c->desc.render == XIAOTAI_RENDER_FULL && c->desc.pixel == XIAOTAI_PIXEL_MONO1_VLSB);
    return inject(8) ? kFailure : __real_xiaotai_display_create(c, out);
}

xiaotai_err_t __real_xiaotai_es8311_create(const xiaotai_es8311_config_t*, xiaotai_audio_codec_t**);
xiaotai_err_t __wrap_xiaotai_es8311_create(const xiaotai_es8311_config_t* c, xiaotai_audio_codec_t** out)
{
    CHECK(c->bus == expected_bus && c->address == codec_address && c->mclk_multiple == 256);
    CHECK(c->capture && c->playback && !c->reference && c->route_dac_to_unused_slot);
    CHECK(c->amplifier_mv == 5000 && c->dac_mv == 3300 && !c->i2c_hz);
    const auto result = inject(9) ? kFailure : __real_xiaotai_es8311_create(c, out);
    if (result == XIAOTAI_OK) expected_codec = *out;
    return result;
}

xiaotai_err_t __real_xiaotai_audio_device_create(const xiaotai_audio_device_config_t*,
                                                const xiaotai_audio_input_t**, const xiaotai_audio_output_t**);
xiaotai_err_t __wrap_xiaotai_audio_device_create(const xiaotai_audio_device_config_t* c,
                                                const xiaotai_audio_input_t** mic, const xiaotai_audio_output_t** spk)
{
    const auto& i2s = c->i2s;
    CHECK(i2s.port == 0 && i2s.mclk_pin == (original_wiring ? 10 : 8));
    CHECK(i2s.bclk_pin == (original_wiring ? 8 : 7) && i2s.ws_pin == (original_wiring ? 6 : 5));
    CHECK(i2s.din_pin == (original_wiring ? 7 : 6) && i2s.dout_pin == (original_wiring ? 5 : 4));
    CHECK(i2s.rate_hz == 8000 && i2s.mclk_multiple == 256);
    CHECK(i2s.rx_slots == 2 && i2s.tx_slots == 2 && i2s.dma_descriptors == 4 && i2s.dma_frames == 160);
    CHECK(i2s.rx_mode == XIAOTAI_I2S_SLOTS && i2s.tx_mode == XIAOTAI_I2S_SLOTS);
    CHECK(c->capture_codec == expected_codec && c->playback_codec == expected_codec);
    CHECK(c->capture_channels == 1 && c->playback_channels == 1 && c->group == 1);
    CHECK(c->input_gain_db[0] == 24 && c->mic_inputs == 1 && c->gain_step_db == 6);
    CHECK(c->echo_coupling_db == 12 && c->capture_settle_ms == 300);
    CHECK(c->capture_mode == XIAOTAI_AUDIO_CAPTURE_BLOCKING && !c->ring_blocks && !c->read_timeout_ms);
    CHECK(c->max_write_frames == 160 && c->amplifier_pad_frames == 160 && !c->amplifier_enable_ms);
    CHECK(c->amplifier.set && c->verify_at_create);
    bool active = true;
    CHECK(xiaotai_line_get(&c->amplifier, &active) == XIAOTAI_OK && !active);
    return inject(10) ? kFailure : __real_xiaotai_audio_device_create(c, mic, spk);
}
}

namespace {
void check_discovery(bool missing_codec, bool wrong_codec, bool missing_panel)
{
    struct Transfer {
        xiaotai_bus_host_op_t operation;
        uint8_t address;
        uint8_t reg = 0;
    };
    std::vector<Transfer> expected;
    if (fail == 0 || fail > 2) {
        expected.push_back({XIAOTAI_BUS_HOST_PROBE, 0x18});
        if (!missing_codec && codec_address == 0x18) {
            expected.push_back({XIAOTAI_BUS_HOST_READ, 0x18, 0xfd});
            expected.push_back({XIAOTAI_BUS_HOST_READ, 0x18, 0xfe});
        }
        if (missing_codec || wrong_codec || codec_address == 0x19) {
            expected.push_back({XIAOTAI_BUS_HOST_PROBE, 0x19});
        }
        if (codec_address == 0x19) {
            expected.push_back({XIAOTAI_BUS_HOST_READ, 0x19, 0xfd});
            expected.push_back({XIAOTAI_BUS_HOST_READ, 0x19, 0xfe});
        }
        if (!missing_codec && !wrong_codec && fail != 3) {
            expected.push_back({XIAOTAI_BUS_HOST_PROBE, 0x3c});
            if (missing_panel || panel_address == 0x3d) {
                expected.push_back({XIAOTAI_BUS_HOST_PROBE, 0x3d});
            }
        }
    }
    std::array<xiaotai_bus_host_transfer_t, 8> log{};
    CHECK(xiaotai_bus_host_i2c_transfers() == expected.size());
    CHECK(xiaotai_bus_host_i2c_log(log.data(), log.size()) == expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        CHECK(log[i].op == expected[i].operation && log[i].address == expected[i].address);
        CHECK(log[i].reg == expected[i].reg && log[i].port == 0 && log[i].timeout_ms == 100);
    }
}

void report(void* ctx, const char* line)
{
    auto& seen = *static_cast<unsigned*>(ctx);
    if (std::strstr(line, "codec registers")) seen |= 1;
    if (std::strstr(line, "port=0 stopped")) seen |= 2;
    if (std::strstr(line, "ssd1306 opens=0")) seen |= 4;
}

void audio_sequence(std::initializer_list<xt_audio_fake_call_t> expected)
{
    xt_audio_fake_record_t logs[32];
    CHECK(xt_audio_fake_log(logs, 32) == expected.size());
    size_t i = 0;
    for (const auto call : expected) CHECK(logs[i++].call == call);
}

void oled_sequence(std::initializer_list<xt_oled_operation_t> expected)
{
    const auto* oled = xt_oled_fake_state();
    CHECK(oled->count == expected.size());
    CHECK(std::equal(expected.begin(), expected.end(), oled->log));
}

void check_oled(const xiaotai_display_t* oled)
{
    CHECK(oled && oled->desc.width == 128 && oled->desc.height == 64 && !oled->desc.touch && !oled->read_touch);
    CHECK(oled->desc.pixel == XIAOTAI_PIXEL_MONO1_VLSB && oled->desc.render == XIAOTAI_RENDER_FULL);
    CHECK(!oled->desc.rotation && !(oled->desc.flags & XIAOTAI_DISPLAY_DIMMABLE));
    CHECK(!xt_oled_fake_state()->count);
    xt_oled_fake_fail(XT_OLED_CONFIGURE, kFailure);
    CHECK(oled->open(oled->self, nullptr) == kFailure);
    oled_sequence({XT_OLED_PROBE, XT_OLED_NEW_IO, XT_OLED_NEW_PANEL, XT_OLED_CONFIGURE,
                   XT_OLED_DEL_PANEL, XT_OLED_DEL_IO});
    CHECK(!xt_oled_fake_state()->on);
    xt_oled_fake_reset();
    xiaotai_display_handles_t handles{};
    CHECK(oled->open(oled->self, &handles) == XIAOTAI_OK);
    oled_sequence({XT_OLED_PROBE, XT_OLED_NEW_IO, XT_OLED_NEW_PANEL, XT_OLED_CONFIGURE, XT_OLED_DRAW, XT_OLED_SWITCH});
    const auto* state = xt_oled_fake_state();
    CHECK(handles.mirror_x && handles.mirror_y && state->mirror_x && state->mirror_y && !state->invert);
    CHECK(state->on && state->frame_bytes == 1024 && state->probe_timeout_ms == 100 && state->io_timeout_ms == 100);
    CHECK(std::all_of(state->frame, state->frame + 1024, [](uint8_t value) { return value == 0; }));
    const xiaotai_rect_t partial{0, 0, 128, 32}, full{0, 0, 128, 64};
    std::array<uint8_t, 1024> pixels{};
    pixels[9] = 0x81;
    CHECK(oled->present(oled->self, &partial, pixels.data()) == XIAOTAI_ERR_INVALID_ARG);
    CHECK(oled->present(oled->self, &full, pixels.data()) == XIAOTAI_OK && state->frame[9] == 0x81);
    CHECK(oled->set_backlight(oled->self, 0) == XIAOTAI_OK && !state->on);
    CHECK(oled->set_backlight(oled->self, 1) == XIAOTAI_OK && state->on);
    CHECK(oled->set_backlight(oled->self, 0) == XIAOTAI_OK && !state->on);
}

void check_audio(const xiaotai_audio_input_t* mic, const xiaotai_audio_output_t* spk)
{
    CHECK(mic && spk && mic->desc.encoding == XIAOTAI_CODEC_PCM16 && spk->desc.encoding == XIAOTAI_CODEC_PCM16);
    CHECK(mic->desc.rate_hz == 8000 && spk->desc.rate_hz == 8000 && mic->desc.channels == 1 && spk->desc.channels == 1);
    CHECK(!mic->desc.frame_ms && !spk->desc.frame_ms);
    CHECK(mic->desc.roles[0] == XIAOTAI_CHANNEL_MIC && spk->desc.roles[0] == XIAOTAI_CHANNEL_MONO);
    CHECK(mic->info.group == 1 && spk->info.group == 1 && mic->info.block_frames == 160);
    CHECK(mic->info.gain_db == 24 && mic->info.gain_min_db == 0 && mic->info.gain_max_db == 36);
    CHECK(mic->info.gain_step_db == 6 && mic->info.echo_coupling_db == 12 && mic->info.settle_ms == 300);
    CHECK(!mic->info.read_timeout_ms && spk->info.latency_ms == 80 && spk->info.volume_span_cdb == 4950);
    CHECK(!spk->info.enable_ms && spk->info.flags == XIAOTAI_AUDIO_OUTPUT_PACED && spk->info.max_write_frames == 160);
    CHECK(spk->flush_frames(spk->self) == 0 && !xiaotai_bus_host_pin(amplifier_pin()).level);
    audio_sequence({FAKE_DESCRIBE, FAKE_START, FAKE_OPEN_OUTPUT, FAKE_OPEN_INPUT, FAKE_CHECK_CLOCK,
                    FAKE_GAIN, FAKE_VOLUME, FAKE_CLOSE_INPUT, FAKE_CLOSE_OUTPUT, FAKE_STOP});

    CHECK(mic->set_gain_db(mic->self, -1) == XIAOTAI_ERR_INVALID_ARG);
    CHECK(mic->set_gain_db(mic->self, 37) == XIAOTAI_ERR_INVALID_ARG);
    CHECK(spk->set_volume(spk->self, 101) == XIAOTAI_ERR_INVALID_ARG);
    CHECK(mic->open(mic->self) == XIAOTAI_OK && spk->open(spk->self) == XIAOTAI_OK);
    CHECK(spk->flush_frames(spk->self) == 800 && !xiaotai_bus_host_pin(amplifier_pin()).level);
    int16_t frame[160]{};
    size_t size{};
    CHECK(mic->read(mic->self, frame, sizeof(frame), &size) == XIAOTAI_OK && size == sizeof(frame));
    CHECK(frame[0] != 0 && spk->set_enabled(spk->self, true) == XIAOTAI_OK && xiaotai_bus_host_pin(amplifier_pin()).level);
    int16_t padding[8];
    CHECK(xt_audio_fake_last_write(padding, sizeof(padding)) == sizeof(frame));
    CHECK(std::all_of(padding, padding + 8, [](int16_t value) { return value == 0; }));
    CHECK(spk->close(spk->self) == XIAOTAI_OK && !xiaotai_bus_host_pin(amplifier_pin()).level);
    CHECK(mic->read(mic->self, frame, sizeof(frame), &size) == XIAOTAI_OK);
    CHECK(mic->close(mic->self) == XIAOTAI_OK && spk->flush_frames(spk->self) == 0);
    CHECK(spk->open(spk->self) == XIAOTAI_OK && spk->close(spk->self) == XIAOTAI_OK);
}

void check_button(const xiaotai_input_t* key)
{
    CHECK(key && key->desc.kind == XIAOTAI_INPUT_BUTTON);
    CHECK(key->desc.events == (XIAOTAI_INPUT_PRESSED | XIAOTAI_INPUT_RELEASED));
    xiaotai_bus_host_pin_drive(9, true);
    CHECK(key->open(key->self) == XIAOTAI_OK && !key->poll(key->self));
    xiaotai_bus_host_pin_drive(9, false);
    CHECK(!key->poll(key->self) && !key->poll(key->self) && !key->poll(key->self));
    CHECK(key->poll(key->self) == XIAOTAI_INPUT_PRESSED);
    // Up for 50 ms under the finger: still the same press.
    xiaotai_bus_host_pin_drive(9, true);
    for (int i = 0; i < 5; ++i) CHECK(!key->poll(key->self));
    xiaotai_bus_host_pin_drive(9, false);
    CHECK(!key->poll(key->self) && !key->poll(key->self));
    // A release counts after 80 ms.
    xiaotai_bus_host_pin_drive(9, true);
    for (int i = 0; i < 8; ++i) CHECK(!key->poll(key->self));
    CHECK(key->poll(key->self) == XIAOTAI_INPUT_RELEASED);
}
}  // namespace

int main(int argc, char** argv)
{
    CHECK(argc == 1 || argc == 2);
    const char* mode = argc == 2 ? argv[1] : "";
    const bool missing_codec = std::strcmp(mode, "missing_codec") == 0;
    const bool missing_panel = std::strcmp(mode, "missing_panel") == 0;
    const bool alternate_addresses = std::strcmp(mode, "alternate_addresses") == 0;
    original_wiring = std::strcmp(mode, "original_wiring") == 0;
    const bool wrong_codec = std::strcmp(mode, "wrong_codec") == 0;
    const bool audio_start = std::strcmp(mode, "audio_partial_start") == 0;
    const bool audio_close = std::strcmp(mode, "audio_close_failure") == 0;
    fail = std::atoi(mode);
    CHECK(fail >= 0 && fail <= kSteps);
    CHECK(!*mode || fail || missing_codec || missing_panel || alternate_addresses || original_wiring ||
          wrong_codec || audio_start || audio_close);
    xiaotai_bus_host_reset();
    // The original board's chip has the fuse that gives VDD_SPI to GPIO use.
    xiaotai_bus_host_vdd_spi_as_gpio(original_wiring);
    if (alternate_addresses) {
        codec_address = 0x19;
        panel_address = 0x3d;
    }
    if (!missing_codec) {
        CHECK(xiaotai_bus_host_i2c_attach(0, codec_address) == XIAOTAI_OK);
        xiaotai_bus_host_i2c_poke(0, codec_address, 0xfd, 0x83);
        xiaotai_bus_host_i2c_poke(0, codec_address, 0xfe, wrong_codec ? 0x12 : 0x11);
    }
    if (!missing_panel) CHECK(xiaotai_bus_host_i2c_attach(0, panel_address) == XIAOTAI_OK);
    if (audio_start) xt_audio_fake_fail(FAKE_OPEN_INPUT, kFailure, true);
    if (audio_close) xt_audio_fake_fail(FAKE_CLOSE_INPUT, kFailure, false);

    const auto expected = missing_codec || missing_panel || wrong_codec ? XIAOTAI_ERR_NOT_FOUND :
        fail || audio_start || audio_close ? kFailure : XIAOTAI_OK;
    const int expected_step = fail ? fail : missing_codec || wrong_codec ? 2 : missing_panel ? 3 : kSteps;
    xiaotai_board_identity_t id{};
    xiaotai_hal_identity(&id);
    CHECK(std::strcmp(id.model, "xmini-c3") == 0);
    CHECK(std::strcmp(id.revision, original_wiring ? "original" : "V3") == 0);
    CHECK(std::strcmp(id.profile_model, original_wiring ? "Xmini-C3" : "Xmini-C3-V3") == 0);
    CHECK(std::strcmp(id.profile_chip, "ESP32-C3") == 0);
    unpublished();
    CHECK(xiaotai_hal_init() == expected && xiaotai_hal_init() == expected && step == expected_step);
    checking_boot = false;
    CHECK(!xt_oled_fake_state()->count && !xiaotai_bus_host_pin(amplifier_pin()).level);
    if (step < 4) CHECK(!xiaotai_bus_host_pin(amplifier_pin()).configured);
    check_discovery(missing_codec, wrong_codec, missing_panel);
    unsigned reported = 0;
    xiaotai_hal_report(report, &reported);
    if (expected != XIAOTAI_OK) {
        unpublished();
        CHECK(reported == 0);
        if (audio_start)
            audio_sequence({FAKE_DESCRIBE, FAKE_START, FAKE_OPEN_OUTPUT, FAKE_OPEN_INPUT,
                            FAKE_CLOSE_INPUT, FAKE_CLOSE_OUTPUT, FAKE_STOP});
        else if (audio_close)
            audio_sequence({FAKE_DESCRIBE, FAKE_START, FAKE_OPEN_OUTPUT, FAKE_OPEN_INPUT, FAKE_CHECK_CLOCK,
                            FAKE_GAIN, FAKE_VOLUME, FAKE_CLOSE_INPUT, FAKE_CLOSE_OUTPUT});
        else
            audio_sequence({});
        return 0;
    }

    CHECK(reported == 7 && xiaotai_hal_needs() == XIAOTAI_BOARD_MANIFEST_NEEDS);
    CHECK(xiaotai_hal_needs() == (XIAOTAI_NEED_AUDIO_IN | XIAOTAI_NEED_PCM_IN | XIAOTAI_NEED_AUDIO_OUT |
                                 XIAOTAI_NEED_DISPLAY | XIAOTAI_NEED_KEY | XIAOTAI_NEED_NETWORK));
    const auto* mic = xiaotai_hal_audio_input(0);
    const auto* spk = xiaotai_hal_audio_output(0);
    const auto* oled = xiaotai_hal_display(0);
    const auto* key = xiaotai_hal_input(0);
    const auto* net = xiaotai_hal_network(0);
    CHECK(!xiaotai_hal_audio_input(1) && !xiaotai_hal_audio_output(1) && !xiaotai_hal_display(1));
    CHECK(!xiaotai_hal_input(1) && !xiaotai_hal_network(1) && !xiaotai_hal_camera(0) && !xiaotai_hal_output(0));
    CHECK(key == xiaotai_hal_input_by_role("main") && net && net->desc.kind == XIAOTAI_NETWORK_WIFI);
    CHECK(net->desc.provisioning == (XIAOTAI_PROVISION_PORTAL | XIAOTAI_PROVISION_SERIAL));
    CHECK(!net->prepare && !net->coprocessor_info && !net->coprocessor_update && !net->coprocessor_command);
    check_audio(mic, spk);
    check_oled(oled);
    check_button(key);

    std::printf("{\"identity\":{\"model\":\"%s\",\"revision\":\"%s\",\"profile_model\":\"%s\",\"profile_chip\":\"%s\"},"
                "\"memory\":{\"external_ram\":false},\"parts\":{"
                "\"audio_input\":[{\"encoding\":\"pcm16\",\"rate_hz\":%u,\"roles\":[\"mic\"]}],"
                "\"audio_output\":[{\"encoding\":\"pcm16\",\"rate_hz\":%u,\"channels\":%u}],"
                "\"display\":[{\"pixel\":\"mono1_vlsb\",\"width\":%u,\"height\":%u,\"touch\":false}],"
                "\"input\":[{\"kind\":\"button\",\"role\":\"%s\"}],"
                "\"network\":[{\"kind\":\"wifi\",\"provisioning\":[\"portal\",\"serial\"]}]}}\n",
                id.model, id.revision, id.profile_model, id.profile_chip, mic->desc.rate_hz,
                spk->desc.rate_hz, unsigned(spk->desc.channels), unsigned(oled->desc.width),
                unsigned(oled->desc.height), key->desc.role);
}
