// SPDX-License-Identifier: MIT
#include "call_internal.h"

#include <string.h>

#include "xiaotai/framework.h"

static int write_call(char *out, size_t capacity, void *ctx)
{
    const xiaotai_call_config_t *config = ctx;
    static const char up[] = "\"up_audio_mt\":[\"alaw\"],";
    static const char down[] = "\"down_audio_mt\":[\"alaw\"],";
    static const char audio_info[] = "\"audio_rate\":8000,\"audio_channels\":1";
    static const char geometry[] = "\"camera_rotation\":0,\"hor_mirror\":false,\"vert_mirror\":false,"
                                   "\"aspect_ratio\":\"4:3\",\"object_fit\":\"contain\"}";
    const xiaotai_link_media_t media = call_link_audio();
    const size_t prefix = 1 + (media.send ? sizeof(up) - 1 : 0) + (media.receive ? sizeof(down) - 1 : 0) +
                          (media.send || media.receive ? sizeof(audio_info) - 1 : 0);
    if (!out || capacity <= prefix) return -1;
    out[0] = '{';
    size_t used = 1;
    if (media.send) {
        memcpy(out + used, up, sizeof(up) - 1);
        used += sizeof(up) - 1;
    }
    if (media.receive) {
        memcpy(out + used, down, sizeof(down) - 1);
        used += sizeof(down) - 1;
    }
    if (media.send || media.receive) memcpy(out + used, audio_info, sizeof(audio_info) - 1);
    used = prefix;

    const void *parts[XIAOTAI_PLATFORM_SCENE_PARTS_MAX];
    size_t count = xiaotai_activity_contributions(XIAOTAI_CALL_ACTIVITY, XIAOTAI_PLATFORM_SLOT_SCENE,
                                                 XIAOTAI_CALL_SCENE, parts, XIAOTAI_PLATFORM_SCENE_PARTS_MAX);
    if (count > XIAOTAI_PLATFORM_SCENE_PARTS_MAX) {
        call_profile_parts_ignored(count - XIAOTAI_PLATFORM_SCENE_PARTS_MAX);
        count = XIAOTAI_PLATFORM_SCENE_PARTS_MAX;
    }
    for (size_t i = 0; i < count; ++i) {
        const xiaotai_platform_scene_part_t *part = parts[i];
        if (!part || !part->write) continue;
        /* Always leave space for the complete host suffix. Unlike the
         * generic scene splicer, call falls back as a whole if a part fails. */
        const size_t comma = used > 1 ? 1 : 0;
        if (capacity - used <= comma) {
            call_profile_fallback();
            goto fallback;
        }
        const size_t available = capacity - used - comma - 1U;
        const int n = part->write(out + used + comma, available, part->ctx);
        if (n < 0 || (size_t)n > available) {
            call_profile_fallback();
            goto fallback;
        }
        if (n != 0) {
            if (comma) out[used++] = ',';
            used += (size_t)n;
        }
    }
    if (used != prefix || !config->voice_profile_geometry) {
        out[used++] = '}';
        return (int)used;
    }

fallback:
    used = prefix;
    if (config->voice_profile_geometry) {
        const size_t comma = used > 1 ? 1 : 0;
        if (capacity - used < comma + sizeof(geometry) - 1) return -1;
        if (comma) out[used++] = ',';
        memcpy(out + used, geometry, sizeof(geometry) - 1);
        return (int)(used + sizeof(geometry) - 1);
    }
    out[used++] = '}';
    return (int)used;
}

xiaotai_err_t call_profile_register(xiaotai_call_config_t *config)
{
    return xiaotai_platform_profile_scene(XIAOTAI_CALL_SCENE, write_call, config);
}
