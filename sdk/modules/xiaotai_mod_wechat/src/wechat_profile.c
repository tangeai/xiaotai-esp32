// SPDX-License-Identifier: MIT
#include "wechat_internal.h"

#include <stdio.h>
#include <string.h>
#include "xiaotai/hal.h"

static const xiaotai_media_format_t alaw = XIAOTAI_MEDIA_FORMAT_G711A_8K;
static const xiaotai_media_format_t opus = XIAOTAI_MEDIA_FORMAT_OPUS_16K;
static uint32_t s_video_fallbacks;

void wx_profile_audio(const xiaotai_media_format_t **up, const xiaotai_media_format_t **down)
{
    xiaotai_media_info_t info = {0};
    xiaotai_media_info(&info);
    const bool prefer_opus = !info.capture_pcm && info.capture_encoding == XIAOTAI_CODEC_OPUS;
    const xiaotai_media_format_t *first = prefer_opus ? &opus : &alaw;
    const xiaotai_media_format_t *second = prefer_opus ? &alaw : &opus;
    const bool send_first = xiaotai_media_can_send(first), receive_first = xiaotai_media_can_receive(first);
    const bool send_second = xiaotai_media_can_send(second), receive_second = xiaotai_media_can_receive(second);
    if (send_first && receive_first) {
        *up = *down = first;
    } else if (send_second && receive_second) {
        *up = *down = second;
    } else {
        *up = send_first ? first : send_second ? second : NULL;
        *down = receive_first ? first : receive_second ? second : NULL;
    }
}

static const char *codec_name(const xiaotai_media_format_t *format)
{
    return format->encoding == XIAOTAI_CODEC_OPUS ? "opus" : "alaw";
}

static size_t append_video(char *out, size_t capacity, size_t length)
{
    const void *parts[XIAOTAI_PLATFORM_SCENE_PARTS_MAX];
    const size_t count = xiaotai_activity_contributions(XIAOTAI_WECHAT_ACTIVITY, XIAOTAI_PLATFORM_SLOT_SCENE,
                                                        XIAOTAI_WECHAT_SCENE, parts, XIAOTAI_PLATFORM_SCENE_PARTS_MAX);
    const size_t base = length;
    for (size_t i = 0; i < count; ++i) {
        if (i >= XIAOTAI_PLATFORM_SCENE_PARTS_MAX || length >= capacity) break;
        const xiaotai_platform_scene_part_t *part = parts[i];
        if (!part || !part->write) break;
        const size_t available = capacity - length - 1U;
        const int len = part->write(out + length + 1U, available, part->ctx);
        if (len < 0 || (size_t)len > available) break;
        if (len) {
            out[length] = ',';
            length += (size_t)len + 1U;
        }
        if (i + 1U == count) return length;
    }
    if (count) ++s_video_fallbacks;
    return base;
}

static int write_scene(char *out, size_t capacity, void *ctx)
{
    (void)ctx;
    static const char geometry[] = ",\"camera_rotation\":0,\"down_video_rotation\":0,"
                                   "\"hor_mirror\":false,\"vert_mirror\":false,\"aspect_ratio\":\"4:3\","
                                   "\"object_fit\":\"contain\",\"video_res_mode\":\"auto\"}";
    const xiaotai_media_format_t *up = wx_audio_format(true), *down = wx_audio_format(false);
    const xiaotai_media_format_t *format = down ? down : up;
    if (!out || !capacity) return -1;

    xiaotai_json_writer_t json;
    xiaotai_json_writer_init(&json, out, capacity);
    xiaotai_json_object_begin(&json, NULL);
    const xiaotai_display_t *display = xiaotai_hal_display(0);
    if (display) {
        xiaotai_json_put_int(&json, "screen_width", display->desc.width);
        xiaotai_json_put_int(&json, "screen_height", display->desc.height);
    }
    if (format) {
        xiaotai_json_put_int(&json, "audio_rate", format->rate_hz);
        xiaotai_json_put_int(&json, "audio_channels", format->channels);
    }
    if (up) xiaotai_json_put_string(&json, "up_audio_mt", codec_name(up));
    if (down) xiaotai_json_put_string(&json, "down_audio_mt", codec_name(down));
    xiaotai_json_put_int(&json, "calling_timeout_sec", wx_config()->calling_timeout_s);
    xiaotai_json_object_end(&json);
    size_t base;
    if (xiaotai_json_writer_end(&json, &base) != XIAOTAI_OK) return -1;
    --base; /* Reserve one byte for the closing brace. */
    const size_t length = append_video(out, capacity - 1U, base);
    if (length == base && wx_config()->voice_profile_geometry) {
        if (sizeof(geometry) - 1U > capacity - length) return -1;
        memcpy(out + length, geometry, sizeof(geometry) - 1U);
        return (int)(length + sizeof(geometry) - 1U);
    }
    out[length] = '}';
    return (int)(length + 1U);
}

xiaotai_err_t wx_profile_init(void)
{
    const xiaotai_media_requirement_t g711 = {
        .uplink = alaw, .downlink = alaw, .packet_ms = 20, .latency = wx_config()->latency,
    };
    const xiaotai_media_requirement_t compressed = {
        .uplink = opus, .downlink = opus, .packet_ms = 20, .latency = wx_config()->latency,
        .max_packet_bytes = XIAOTAI_WECHAT_OPUS_PACKET_MAX, .max_bitrate_bps = XIAOTAI_WECHAT_OPUS_BITRATE_MAX,
    };
    xiaotai_err_t err = xiaotai_media_require(&g711);
    if (err == XIAOTAI_OK) err = xiaotai_media_require(&compressed);
    if (err == XIAOTAI_OK) err = xiaotai_platform_profile_scene(XIAOTAI_WECHAT_SCENE, write_scene, NULL);
    return err;
}

uint32_t wx_profile_video_fallbacks(void) { return s_video_fallbacks; }
void wx_profile_reset(void) { s_video_fallbacks = 0; }
