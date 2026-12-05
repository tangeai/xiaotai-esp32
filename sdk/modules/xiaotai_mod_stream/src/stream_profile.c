// SPDX-License-Identifier: MIT
#include "stream_internal.h"

#include <stdio.h>
#include <string.h>

#include "xiaotai/json.h"
#include "xiaotai/platform.h"

static int overflow(void)
{
    stream_profile_overflow();
    return -1;
}

static int write_profile(char *out, size_t capacity, void *ctx)
{
    (void)ctx;
    if (!out || !capacity) return overflow();
    const xiaotai_stream_config_t *config = stream_config();
    /* Compose in bounded local storage so the platform may give an
     * exact-sized output (the scene does not include a terminator). */
    char audio[192];
    const xiaotai_link_media_t *media = stream_audio();
    xiaotai_json_writer_t json;
    xiaotai_json_writer_init(&json, audio, sizeof(audio));
    xiaotai_json_object_begin(&json, NULL);
    if (media->send) {
        xiaotai_json_put_int(&json, "up_audio_streamid", media->send_stream);
        xiaotai_json_array_begin(&json, "up_audio_mt");
        xiaotai_json_put_string(&json, NULL, "alaw");
        xiaotai_json_array_end(&json);
    }
    if (media->receive) {
        xiaotai_json_put_int(&json, "down_audio_streamid", media->receive_stream);
        xiaotai_json_array_begin(&json, "down_audio_mt");
        for (size_t i = 0; i < XIAOTAI_LINK_RECEIVE_FORMATS; ++i) {
            const xiaotai_link_codec_t codec = media->receive_formats[i].codec;
            if (codec == XIAOTAI_LINK_CODEC_G711A) xiaotai_json_put_string(&json, NULL, "alaw");
            if (codec == XIAOTAI_LINK_CODEC_OPUS) xiaotai_json_put_string(&json, NULL, "opus");
        }
        xiaotai_json_array_end(&json);
    }
    if (media->send || media->receive) {
        xiaotai_json_put_int(&json, "audio_rate", media->send ? media->send_format.rate_hz :
                                                        media->receive_formats[0].rate_hz);
        xiaotai_json_put_int(&json, "audio_channels", 1);
    }
    xiaotai_json_object_end(&json);
    size_t length;
    if (xiaotai_json_writer_end(&json, &length) != XIAOTAI_OK || length > capacity) return overflow();
    memcpy(out, audio, --length);
    if (stream_has_video()) {
        char suffix[80];
        const int m = snprintf(suffix, sizeof(suffix),
                               ",\"up_video_streamid\":%u,\"down_video_streamid\":%u}",
                               (unsigned)config->up_video_stream, (unsigned)config->down_video_stream);
        if (m < 0 || (size_t)m >= sizeof(suffix)) return overflow();
        if ((size_t)m < capacity - length &&
            xiaotai_platform_scene_parts(XIAOTAI_STREAM_ACTIVITY, XIAOTAI_STREAM_PROFILE_SCENE,
                                        out, capacity - (size_t)m, &length)) {
            memcpy(out + length, suffix, (size_t)m);
            return (int)(length + (size_t)m);
        }
        stream_profile_overflow();
    }
    out[length++] = '}';
    return (int)length;
}

xiaotai_err_t stream_profile_register(void)
{
    return xiaotai_platform_profile_scene(XIAOTAI_STREAM_PROFILE_SCENE, write_profile, NULL);
}
