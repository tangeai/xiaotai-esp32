// SPDX-License-Identifier: MIT
#include "door_internal.h"
#include "xiaotai/modules/call.h"
#include "xiaotai/modules/video_call.h"

#include <string.h>

static const xiaotai_video_call_status_t *status_for_call(const xiaotai_event_t *event)
{
    if (strcmp(event->name, XIAOTAI_EVENT_VIDEO_CALL_STATE) &&
        strcmp(event->name, XIAOTAI_EVENT_VIDEO_CALL_REMOTE) &&
        strcmp(event->name, XIAOTAI_EVENT_VIDEO_CALL_UNSUPPORTED)) return NULL;
    const xiaotai_video_call_status_t *video = event->size == sizeof(*video) ? event->data : NULL;
    if (!video || !video->link) return NULL;
    xiaotai_call_status_t current;
    xiaotai_call_status(&current);
    return (door_call_matches(&current) && current.link == video->link) || door_station_video_link(video->link) ?
           video : NULL;
}

static bool claim(const xiaotai_event_t *event) { return status_for_call(event) != NULL; }

/* A door station never sees the room. Indoors the camera stays off for every door call (on_video), and for
 * any call whose other end says it is a door station (XIAOTAI_APP_DOOR_MESSAGE_HELLO), whichever page is in
 * front: over the face or the clock the call is that application's, the camera still stays off. */
static uint32_t station_call;

static void camera_off(uint32_t link)
{
    xiaotai_video_call_status_t current;
    xiaotai_video_call_status(&current);
    if (current.active && current.link == link && current.camera_enabled) (void)xiaotai_video_call_set_camera(link, false);
}

static void on_message(const xiaotai_event_t *event, void *ctx)
{
    (void)ctx;
    const xiaotai_call_message_t *m = event->size == sizeof(*m) ? event->data : NULL;
    if (!m || m->type != XIAOTAI_APP_DOOR_MESSAGE_HELLO || !m->session) return;
    xiaotai_call_status_t call;
    xiaotai_call_status(&call);
    if (call.session != m->session || station_call == m->session) return;
    station_call = m->session;
    if (call.link) camera_off(call.link);
}

static void on_video(const xiaotai_event_t *event, void *ctx)
{
    (void)ctx;
    if (station_call && !strcmp(event->name, XIAOTAI_EVENT_VIDEO_CALL_STATE) && event->args.value == 1 &&
        event->size == sizeof(xiaotai_video_call_status_t)) {
        const xiaotai_video_call_status_t *started = event->data;
        xiaotai_call_status_t call;
        xiaotai_call_status(&call);
        if (call.session == station_call && call.link == started->link && started->camera_enabled) {
            (void)xiaotai_video_call_set_camera(started->link, false);
            return;
        }
    }
    const xiaotai_video_call_status_t *video = status_for_call(event);
    if (!video) return;
    if (!strcmp(event->name, XIAOTAI_EVENT_VIDEO_CALL_UNSUPPORTED)) {
        xiaotai_video_call_status_t current;
        xiaotai_video_call_status(&current);
        const int32_t value = event->args.value;
        if (!current.active || current.link != video->link || (value != 0 && value != 1) ||
            video->unsupported != (value == 1) || video->unsupported != current.unsupported) return;
        if (value == 1) door_format_show(video->link, &door.call_format_noted, DOOR_CALL_FORMAT_TOAST);
        else door_format_clear(video->link, &door.call_format_noted, DOOR_CALL_FORMAT_TOAST);
    } else if (!strcmp(event->name, XIAOTAI_EVENT_VIDEO_CALL_STATE)) {
        /* The door is shown, not the room: indoors the camera stays off, looking and answering alike. */
        if (event->args.value == 1 && video->camera_enabled && !door.sender)
            (void)xiaotai_video_call_set_camera(video->link, false);
    } else if (!strcmp(event->name, XIAOTAI_EVENT_VIDEO_CALL_REMOTE)) {
        door.call_picture_generation = video->link;
        door.call_picture = event->args.value == 1;
        door_render();
    }
}

/* A camera, and an encoder whose pictures another device can show. */
static bool camera(void) { return xiaotai_video_call_sends(XIAOTAI_CALL_SCENE); }

static bool shows_video(void) { return xiaotai_video_call_receives(XIAOTAI_CALL_SCENE); }

/* The scene of WeChat calls (xiaotai/modules/wechat.h); the door may be built without them. */
static bool wechat_video(void) { return xiaotai_video_call_offers("voip"); }

static xiaotai_err_t init(void)
{
    xiaotai_err_t err = xiaotai_event_subscribe(XIAOTAI_EVENT_VIDEO_CALL_STATE, on_video, NULL);
    if (err == XIAOTAI_OK) err = xiaotai_event_subscribe(XIAOTAI_EVENT_VIDEO_CALL_REMOTE, on_video, NULL);
    if (err == XIAOTAI_OK) err = xiaotai_event_subscribe(XIAOTAI_EVENT_VIDEO_CALL_UNSUPPORTED, on_video, NULL);
    if (err == XIAOTAI_OK) err = xiaotai_event_subscribe(XIAOTAI_EVENT_CALL_MESSAGE, on_message, NULL);
    return err;
}

const door_feature_t door_with_video_call = {.init = init, .claim = claim, .camera = camera, .shows_video = shows_video,
                                              .wechat_video = wechat_video};
