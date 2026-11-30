// SPDX-License-Identifier: MIT
/* The home phone key calls the only WeChat friend; after the friend hung up
 * the same key, touched on the home screen made anew, calls them again. */
#include "product_platform.h"
#include "product_test.h"
#include "xiaotai/apps/companion.h"
#include "xiaotai/modules/contacts.h"
#include "xiaotai/modules/wechat.h"
#include "xiaotai/port/os.h"
#include "xiaotai/ui.h"
#include "xiaotai_transport_host.h"

#include <assert.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

enum { CALLS_MAX = 2, CONTROLS_MAX = 32 };
static atomic_uint calls, request;
static char bodies[CALLS_MAX][96];

static void answer_call(void *unused, const xiaotai_http_host_request_t *http, xiaotai_http_host_reply_t *reply)
{
    (void)unused;
    if (http->method != XIAOTAI_HTTP_POST || !strstr(http->url, "/v1/voip/device/call")) {
        reply->status = 404;
        return;
    }
    const unsigned n = atomic_fetch_add(&calls, 1U) + 1U;
    assert(n <= CALLS_MAX);
    char *body = bodies[n - 1U];
    snprintf(body, sizeof(bodies[0]), "{\"code\":0,\"data\":{\"call_id\":\"fixture-call-%u\"}}", n);
    reply->status = 200;
    reply->body = (const uint8_t *)body;
    reply->body_size = strlen(body);
}

static void submitted(void *ctx, xiaotai_link_kind_t kind, uint32_t id, const char *peer, const char *token)
{
    (void)ctx;
    assert(kind == XIAOTAI_LINK_WHIP && id && !strcmp(peer, "fixture-wx-peer") && !strcmp(token, "fixture-wx-token"));
    atomic_store(&request, id);
}

void product_wechat_redial_prepare(void)
{
    product_platform_prepare(true);
    product_platform_device_contacts_body("{\"code\":200,\"data\":{\"contacts\":["
        "{\"type\":\"voip\",\"device_id\":\"fixture-openid\",\"wx_app_id\":\"fixture-app\",\"name\":\"fixture-friend\"}]}}");
    product_platform_http_responder(answer_call, NULL);
}

static void read_wechat(void *ctx) { xiaotai_wechat_status(ctx); }

static xiaotai_wechat_status_t wait_state(xiaotai_wechat_state_t state, const char *what)
{
    xiaotai_wechat_status_t status = {0};
    for (unsigned i = 0; i < 1000U; ++i) {
        product_on_owner(read_wechat, &status);
        if (status.state == state) return status;
        xiaotai_delay_ms(5U);
    }
    fprintf(stderr, "WeChat %s not reached: state=%d session=%u end=%d\n", what, (int)status.state,
            (unsigned)status.session, (int)status.end);
    assert(false);
    return status;
}

static void wait_page(const char *page)
{
    xiaotai_ui_info_t ui = {0};
    for (unsigned i = 0; i < 1000U; ++i) {
        if (xiaotai_ui_inspect(0, &ui) == XIAOTAI_OK && ui.ready && !strcmp(ui.page, page) && !ui.overlay[0]) return;
        xiaotai_delay_ms(5U);
    }
    fprintf(stderr, "page %s not reached: page=%s overlay=%s\n", page, ui.page, ui.overlay);
    assert(false);
}

static void wait_contacts(void)
{
    xiaotai_contacts_status_t status = {0};
    for (unsigned i = 0; i < 1000U; ++i) {
        xiaotai_contacts_status(&status);
        if (status.fresh && !status.loading && status.cached == 1U) return;
        xiaotai_delay_ms(5U);
    }
    assert(false && "contacts not loaded");
}

/* The phone key of the home screen, pressed as a finger presses it: the touch
 * must reach the key on a home screen that was just made (after boot, after a
 * call's result), not only on one where another button had its place first. */
static void press_phone(void)
{
    xiaotai_ui_control_t controls[CONTROLS_MAX];
    size_t count = 0;
    for (unsigned tries = 0; tries < 100U; ++tries) {
        assert(xiaotai_ui_controls(0, controls, CONTROLS_MAX, &count, 1000) == XIAOTAI_OK);
        for (size_t i = 0; i < count && i < CONTROLS_MAX; ++i) {
            if (strcmp(controls[i].intent, "companion.contact.first")) continue;
            assert(!(controls[i].state & XIAOTAI_STATE_DISABLED));
            xiaotai_ui_info_t before = {0};
            assert(xiaotai_ui_inspect(0, &before) == XIAOTAI_OK);
            const int16_t x = (int16_t)(controls[i].x + controls[i].width / 2);
            const int16_t y = (int16_t)(controls[i].y + controls[i].height / 2);
            xiaotai_err_t err = XIAOTAI_ERR_INVALID_STATE;
            for (unsigned wait = 0; wait < 100U && err == XIAOTAI_ERR_INVALID_STATE; ++wait) {
                err = xiaotai_ui_tap(0, x, y);
                if (err == XIAOTAI_ERR_INVALID_STATE) xiaotai_delay_ms(20U);
            }
            assert(err == XIAOTAI_OK);
            xiaotai_ui_info_t after = before;
            for (unsigned wait = 0; wait < 200U && after.posted == before.posted; ++wait) {
                xiaotai_delay_ms(5U);
                assert(xiaotai_ui_inspect(0, &after) == XIAOTAI_OK);
            }
            if (after.posted == before.posted) {
                fprintf(stderr, "the touch on the phone key posted nothing: posted=%u ignored=%u\n",
                        (unsigned)after.posted, (unsigned)after.ignored);
                assert(false);
            }
            return;
        }
        xiaotai_delay_ms(20U);
    }
    for (size_t i = 0; i < count && i < CONTROLS_MAX; ++i)
        fprintf(stderr, "control %s [%s] state=%u\n", controls[i].intent, controls[i].text, controls[i].state);
    assert(false && "no phone key on the home screen");
}

/* What the call left on the screen, closed as a person closes it: 确认 on a
 * result, if there is one. */
static void leave_result(void)
{
    xiaotai_ui_info_t ui = {0};
    for (unsigned i = 0; i < 400U; ++i) {
        if (xiaotai_ui_inspect(0, &ui) == XIAOTAI_OK && ui.ready &&
            (!strcmp(ui.page, XIAOTAI_APP_COMPANION_PAGE_RESULT) || !strcmp(ui.page, XIAOTAI_APP_COMPANION_PAGE_HOME)))
            break;
        xiaotai_delay_ms(5U);
    }
    if (!strcmp(ui.page, XIAOTAI_APP_COMPANION_PAGE_RESULT))
        assert(xiaotai_intent_post(XIAOTAI_INTENT_APP_COMPANION_END, &(xiaotai_args_t){0}) == XIAOTAI_OK);
}

static void call_once(unsigned n)
{
    const uintptr_t peer = (uintptr_t)0x7400U + n;   /* a connection of its own for every call */
    wait_page(XIAOTAI_APP_COMPANION_PAGE_HOME);
    xiaotai_delay_ms(1000U);   /* a person looks at the screen before pressing again */
    atomic_store(&request, 0U);
    press_phone();
    for (unsigned i = 0; i < 1000U && atomic_load(&calls) < n; ++i) xiaotai_delay_ms(5U);
    assert(atomic_load(&calls) == n);
    const xiaotai_wechat_status_t dialling = wait_state(XIAOTAI_WECHAT_OUTGOING, "outgoing");
    assert(dialling.session && dialling.outgoing);
    char room[256];
    snprintf(room, sizeof(room), "{\"channel\":\"wx\",\"type\":\"call_incoming\",\"payload\":{"
             "\"wx_room_id\":\"fixture-room-%u\",\"wx_room_type\":\"voice\",\"wx_call_id\":\"fixture-call-%u\","
             "\"peer_id\":\"fixture-wx-peer\",\"token\":\"fixture-wx-token\"}}", n, n);
    product_platform_message("cmd", room);
    for (unsigned i = 0; i < 1000U && !atomic_load(&request); ++i) xiaotai_delay_ms(5U);
    assert(atomic_load(&request));
    xiaotai_transport_host_connected(atomic_load(&request), peer, XIAOTAI_LINK_END_PEER, 0);
    assert(xiaotai_transport_host_settle(5000));
    xiaotai_transport_host_command(peer, 0, 0x2000U, NULL, 0);
    const xiaotai_wechat_status_t active = wait_state(XIAOTAI_WECHAT_ACTIVE, "active");
    assert(active.session == dialling.session && active.link);
    /* The friend hangs up. */
    xiaotai_transport_host_closed(peer);
    assert(xiaotai_transport_host_settle(5000));
    const xiaotai_wechat_status_t ended = wait_state(XIAOTAI_WECHAT_IDLE, "idle");
    assert(!ended.session && ended.end == XIAOTAI_WECHAT_END_PEER_HANGUP);
    leave_result();
}

void product_wechat_redial(void)
{
    product_platform_online();
    wait_contacts();
    xiaotai_transport_host_connect_hook(submitted, NULL);
    call_once(1U);
    call_once(2U);
    xiaotai_transport_host_connect_hook(NULL, NULL);
    printf("WeChat redial: the home phone key called again after the friend hung up\n");
}
