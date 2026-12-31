// SPDX-License-Identifier: MIT
#include <cassert>
#include "xiaotai/hal.h"
#include "xiaotai_bus_host.h"

int main(int argc, char**)
{
    const bool touch = argc == 1;
    if (touch) assert(xiaotai_bus_host_i2c_attach(0, 0x38) == XIAOTAI_OK);
    assert(xiaotai_hal_init() == XIAOTAI_OK);
    assert(xiaotai_hal_init() == XIAOTAI_OK);
    assert(!xiaotai_hal_camera(0) && xiaotai_hal_network(0) && xiaotai_hal_input(0));
    const auto* display = xiaotai_hal_display(0);
    assert(display && display->desc.width == 320 && display->desc.height == 240);
    assert(display->desc.touch == touch);
    const auto* mic = xiaotai_hal_audio_input(0);
    const auto* out = xiaotai_hal_audio_output(0);
    assert(mic && out && xiaotai_bus_host_pin(1).level);
    for (int cycle = 0; cycle < 2; ++cycle) {
        assert(mic->open(mic->self) == XIAOTAI_OK && out->open(out->self) == XIAOTAI_OK);
        assert(out->set_enabled(out->self, true) == XIAOTAI_OK && !xiaotai_bus_host_pin(1).level);
        assert(out->close(out->self) == XIAOTAI_OK && xiaotai_bus_host_pin(1).level);
        assert(mic->close(mic->self) == XIAOTAI_OK);
    }
    xiaotai_display_handles_t handles{};
    if (touch) {
        xiaotai_bus_host_i2c_fail(0, 0x38, XIAOTAI_BUS_HOST_PROBE, 1, XIAOTAI_ERR_TIMEOUT);
        assert(display->open(display->self, &handles) == XIAOTAI_ERR_TIMEOUT);
        assert(!handles.panel && !handles.touch);
    }
    assert(display->open(display->self, &handles) == XIAOTAI_OK);
    assert(handles.swap_xy && handles.mirror_y && !handles.mirror_x);
    assert(display->set_backlight(display->self, 100) == XIAOTAI_OK);
    const auto light = xiaotai_bus_host_pwm(0);
    assert(light.pin == 45 && !light.active_low && light.duty == 1023);
    if (touch) {
        for (int i = 0; i < 4; ++i) {
            const int x = i & 1 ? 239 : 0, y = i & 2 ? 319 : 0;
            xiaotai_bus_host_i2c_poke(0, 0x38, 2, 1);
            xiaotai_bus_host_i2c_poke(0, 0x38, 3, 0x80);
            xiaotai_bus_host_i2c_poke(0, 0x38, 4, x);
            xiaotai_bus_host_i2c_poke(0, 0x38, 5, y >> 8);
            xiaotai_bus_host_i2c_poke(0, 0x38, 6, y & 255);
            size_t n = 0;
            xiaotai_touch_point_t p{};
            assert(display->read_touch(display->self, &p, 1, &n) == XIAOTAI_OK && n == 1);
            assert(p.x == 319 - y && p.y == x);
        }
    }
}
