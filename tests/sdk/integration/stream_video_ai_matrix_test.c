// SPDX-License-Identifier: MIT
#include "stream_video_matrix_fixture.h"
#include "xiaotai/modules/ai_talk.h"
#include "xiaotai/modules/ai_vision.h"

/* AI vision starts off (the camera is the user's to turn on); the matrix runs it turned on. */
static xiaotai_err_t vision_on(void)
{
    const xiaotai_err_t err = xiaotai_module_ai_vision_init();
    return err == XIAOTAI_OK ? xiaotai_ai_vision_set_enabled(true) : err;
}

const xiaotai_module_t stream_video_matrix_extension = {
    .name = "ai_vision",
    .init = vision_on,
};
const char stream_video_matrix_extension_activity[] = XIAOTAI_AI_TALK_ACTIVITY;
const char stream_video_matrix_extension_scene[] = XIAOTAI_AI_TALK_SCENE;

void stream_video_matrix_extension_reset(void)
{
    xiaotai_ai_vision_reset();
}
