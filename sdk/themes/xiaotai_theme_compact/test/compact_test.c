// SPDX-License-Identifier: MIT
/* The compact theme on a 368 x 448 display: every view kind draws with its
 * controls inside the screen; the keypad, a switch, a choice and a list post
 * what they should; a page shown again keeps where its list was scrolled;
 * the talk button wears a face that blinks, changes with the emotion and
 * opens its mouth with the voice. */
#include "lvgl.h"
#include "ui_internal.h"
#include "ui_test.h"
#include "xiaotai/theme_compact.h"

#include <string.h>

enum { W = 368, H = 448, CONTROLS = 48, MAX_POSTS = 64 };
typedef struct {
    const char *intent;
    xiaotai_args_t args;
} posted_t;

static uint32_t now;
static size_t posts, flushes;
static uint16_t pixels[W * H];
static posted_t post[MAX_POSTS];
static xiaotai_signal_t drained;

static uint32_t test_clock(void) { return now; }

static void handle(const xiaotai_args_t *args, void *ctx)
{
    if (posts < MAX_POSTS) post[posts++] = (posted_t){.intent = ctx, .args = *args};
}

static void signal_drain(void *unused)
{
    (void)unused;
    xiaotai_signal_give(&drained);
}

static int drain(void)
{
    CHECK(xiaotai_run(signal_drain, NULL) == XIAOTAI_OK);
    CHECK(xiaotai_signal_take(&drained, 5000U));
    CHECK(posts < MAX_POSTS);
    return 0;
}

static const char *const names[] = {"talk", "menu", "call", "form.code", "form.submit", "form.back", "set.switch",
    "set.step", "set.choice", "list.open", "dialog.ok", "dialog.no", "call.answer", "call.end"};

static xiaotai_err_t register_fixture(void)
{
    xiaotai_err_t err = xiaotai_ui_theme_register(&xiaotai_theme_compact);
    for (size_t i = 0; err == XIAOTAI_OK && i < sizeof(names) / sizeof(names[0]); ++i)
        err = xiaotai_intent_handle(names[i], handle, (void *)names[i]);
    return err;
}

static xiaotai_err_t present(void *ctx, const xiaotai_rect_t *area, const void *data)
{
    (void)ctx;
    if (!data || area->x + area->width > W || area->y + area->height > H) return XIAOTAI_ERR_INVALID_ARG;
    for (size_t row = 0; row < area->height; ++row)
        memcpy(pixels + (area->y + row) * W + area->x, (const uint16_t *)data + row * area->width,
               area->width * sizeof(uint16_t));
    ++flushes;
    return XIAOTAI_OK;
}

static void step(uint32_t elapsed)
{
    now += elapsed;
    ui_driver_step(ui_display_at(0), now);
}

static void show(const xiaotai_view_t *view)
{
    ui_view_accept(view);
    step(20);
}

static size_t controls(xiaotai_ui_control_t out[CONTROLS])
{
    ui_display_t *display = ui_display_at(0);
    ui_lvgl_enter(display);
    const size_t count = xiaotai_theme_compact.controls(display->theme_state, out, CONTROLS);
    ui_lvgl_leave(display);
    return count < CONTROLS ? count : CONTROLS;
}

static const xiaotai_ui_control_t *find(const xiaotai_ui_control_t *c, size_t count, uint8_t layer, uint8_t element,
                                        uint16_t index, const char *text)
{
    for (size_t i = 0; i < count; ++i)
        if (c[i].layer == layer && c[i].element == element && c[i].index == index && (!text || !strcmp(c[i].text, text)))
            return &c[i];
    return NULL;
}

static int tap(const xiaotai_ui_control_t *control)
{
    CHECK(control && control->width > 0 && control->height > 0);
    CHECK(xiaotai_ui_tap(0, control->x + control->width / 2, control->y + control->height / 2) == XIAOTAI_OK);
    step(18);
    step(130);
    CHECK(drain() == 0);
    return 0;
}

/* Every control is on the screen and a fingertip wide (36 px at least). */
static int on_screen(size_t *count, xiaotai_ui_control_t out[CONTROLS])
{
    *count = controls(out);
    CHECK(*count > 0);
    for (size_t i = 0; i < *count; ++i) {
        const xiaotai_ui_control_t *c = &out[i];
        if (c->y + c->height <= 0 || c->y >= H) continue;   /* scrolled away */
        if (c->y + c->height >= H && c->height < 36) continue;   /* partly scrolled in at the foot */
        if (c->x < 0 || c->x + c->width > W || c->width < 36 || c->height < 36)
            fprintf(stderr, "control %u/%u/%u '%s' at %d,%d %ux%u\n", c->layer, c->element, c->index, c->text,
                    c->x, c->y, c->width, c->height);
        CHECK(c->x >= 0 && c->x + c->width <= W);
        /* Indicators are marks, not buttons; a slider reports its track, its touch area is taller. */
        CHECK(c->element == XIAOTAI_UI_ELEMENT_INDICATOR || (c->width >= 36 && c->height >= 36) ||
              (c->element == XIAOTAI_UI_ELEMENT_FIELD && c->width >= 200));
    }
    return 0;
}

/* The face's strokes on the orb (action 0 of a home or talk page): dark
 * pixels inside it, away from its rim. */
static int face_ink(size_t *ink)
{
    xiaotai_ui_control_t c[CONTROLS];
    const size_t n = controls(c);
    const xiaotai_ui_control_t *orb = find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_ACTION, 0, NULL);
    CHECK(orb && orb->width >= 100 && orb->width == orb->height);
    const int32_t cx = orb->x + orb->width / 2, cy = orb->y + orb->height / 2, r = orb->width / 2 - 12;
    *ink = 0;
    for (int32_t y = cy - r; y <= cy + r; ++y)
        for (int32_t x = cx - r; x <= cx + r; ++x) {
            if ((x - cx) * (x - cx) + (y - cy) * (y - cy) > r * r) continue;
            const uint16_t px = pixels[y * W + x];
            *ink += (px >> 11) <= 3 && ((px >> 5) & 0x3f) <= 16 && (px & 0x1f) <= 10;
        }
    return 0;
}

/* The next time the clock is `into` ms past a whole blink period (4.2 s). */
static void at_blink(uint32_t into)
{
    step(4200U - now % 4200U + into);
}

static int setup(void)
{
    xiaotai_display_desc_t desc = ui_fake_desc(W, H, XIAOTAI_PIXEL_RGB565);
    desc.touch = true;
    ui_fake_board_set_displays(&desc, 1);
    ((xiaotai_display_t *)ui_fake_display(0))->present = present;
    CHECK(xiaotai_hal_init() == XIAOTAI_OK && xiaotai_signal_init(&drained) == XIAOTAI_OK);
    ui_core_set_clock(test_clock);
    ui_driver_manual(true);
    static const xiaotai_module_t engine = {.name = "ui", .init = xiaotai_engine_ui_init,
                                            .start = xiaotai_engine_ui_start};
    static const xiaotai_application_t app = {.name = "fixture", .init = register_fixture};
    static const xiaotai_module_t *const modules[] = {&engine};
    static const xiaotai_application_t *const apps[] = {&app};
    const xiaotai_framework_config_t config = {.modules = modules, .module_count = 1,
                                               .applications = apps, .application_count = 1};
    CHECK(xiaotai_framework_start(&config) == XIAOTAI_OK && drain() == 0);
    return 0;
}

static int match_case(void)
{
    CHECK(xiaotai_theme_compact.backend == XIAOTAI_UI_BACKEND_LVGL);
    CHECK(xiaotai_theme_compact.clock_on_home);
    xiaotai_display_desc_t desc = {.width = 368, .height = 448, .pixel = XIAOTAI_PIXEL_RGB565};
    CHECK(xiaotai_theme_compact.match(&desc) == 90);
    desc.flags = XIAOTAI_DISPLAY_SLOW_REFRESH;
    CHECK(xiaotai_theme_compact.match(&desc) == 0);
    desc.flags = 0;
    desc.width = 448;
    desc.height = 368;   /* wider than tall: not its */
    CHECK(xiaotai_theme_compact.match(&desc) == 0);
    desc.width = 320;
    desc.height = 240;
    CHECK(xiaotai_theme_compact.match(&desc) == 0);
    desc.width = 466;
    desc.height = 466;
    CHECK(xiaotai_theme_compact.match(&desc) == 90);
    desc.width = 480;
    desc.height = 480;   /* the square AMOLED of ESP-Mosaico */
    CHECK(xiaotai_theme_compact.match(&desc) == 90);
    desc.height = 481;
    CHECK(xiaotai_theme_compact.match(&desc) == 0);
    desc.height = 480;
    desc.pixel = XIAOTAI_PIXEL_RGB888;
    CHECK(xiaotai_theme_compact.match(&desc) == 0);
    return 0;
}

static int home_case(void)
{
    static const xiaotai_view_action_t actions[] = {
        {.intent = "talk", .role = XIAOTAI_ROLE_PRIMARY},
        {.intent = "menu", .icon = "menu"},
        {.intent = "call", .icon = "phone"},
    };
    static const xiaotai_view_indicator_t wifi = {.icon = "wifi", .level = 3};
    xiaotai_view_t view = {.kind = XIAOTAI_VIEW_HOME, .id = "home", .title = "小钛", .status = "在线",
                           .text = "轻触唤醒对话", .actions = actions, .action_count = 3,
                           .indicators = &wifi, .indicator_count = 1};
    show(&view);
    CHECK(flushes > 0);
    xiaotai_ui_control_t c[CONTROLS];
    size_t n;
    CHECK(on_screen(&n, c) == 0);
    const size_t before = posts;
    CHECK(tap(find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_ACTION, 0, NULL)) == 0);
    CHECK(posts == before + 1U && !strcmp(post[before].intent, "talk"));
    /* The orb wears a face; it blinks for a moment every few seconds. */
    size_t open_eyes, shut, again, other;
    at_blink(400);
    CHECK(face_ink(&open_eyes) == 0 && open_eyes > 200);
    at_blink(30);
    CHECK(face_ink(&shut) == 0 && shut + 100 < open_eyes);
    step(300);
    CHECK(face_ink(&again) == 0 && again == open_eyes);
    /* Another emotion is another face; the same one again, the same face. */
    view.emotion = "surprised";
    show(&view);
    step(50);
    CHECK(face_ink(&other) == 0 && other > 200 && other != open_eyes);
    view.emotion = NULL;
    show(&view);
    step(50);
    CHECK(face_ink(&again) == 0 && again == open_eyes);
    /* The conversation: the orb grows rings, the caption shows the words. */
    view.kind = XIAOTAI_VIEW_TALK;
    view.id = "talk";
    view.phase = XIAOTAI_TALK_SPEAKING;
    view.speaker = XIAOTAI_SPEAKER_ASSISTANT;
    view.level = 2;
    view.text = "今天天气不错，适合出去走走。要不要我帮你看看附近有什么好玩的地方？";
    show(&view);
    CHECK(on_screen(&n, c) == 0);
    /* Speaking, the mouth opens with the voice. */
    size_t quiet, loud;
    at_blink(400);
    view.level = 0;
    show(&view);
    step(50);
    CHECK(face_ink(&quiet) == 0 && quiet > 150);
    view.level = 3;
    show(&view);
    step(50);
    CHECK(face_ink(&loud) == 0 && loud > quiet + 100);
    /* The standing clock. */
    view = (xiaotai_view_t){.kind = XIAOTAI_VIEW_CLOCK, .id = "clock", .text = "明天 09:00 开会"};
    show(&view);
    n = controls(c);
    for (size_t i = 0; i < n; ++i) CHECK(c[i].x >= 0 && c[i].x + c[i].width <= W);
    return 0;
}

static int keypad_case(void)
{
    static const xiaotai_view_action_t actions[] = {
        {.intent = "form.back", .icon = "back", .role = XIAOTAI_ROLE_BACK},
        {.label = "绑定", .intent = "form.submit", .role = XIAOTAI_ROLE_PRIMARY},
    };
    xiaotai_view_field_t field = {.kind = XIAOTAI_FIELD_DIGITS, .label = "设备码", .intent = "form.code", .max = 4};
    xiaotai_view_t view = {.kind = XIAOTAI_VIEW_FORM, .id = "code", .title = "输入设备码", .fields = &field,
                           .field_count = 1, .actions = actions, .action_count = 2};
    show(&view);
    xiaotai_ui_control_t c[CONTROLS];
    size_t n;
    CHECK(on_screen(&n, c) == 0);
    const xiaotai_ui_control_t *confirm = find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_ACTION, 1, NULL);
    CHECK(confirm);
    const size_t before = posts;
    CHECK(tap(confirm) == 0 && posts == before);   /* nothing typed: confirm does nothing */
    static const char *const keys[] = {"1", "9", "8", "4"};
    for (size_t i = 0; i < 4; ++i) {
        n = controls(c);
        CHECK(tap(find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_OTHER, 0, keys[i])) == 0);
    }
    CHECK(posts == before + 1U && !strcmp(post[before].intent, "form.code") && !strcmp(post[before].args.text, "1984"));
    field.text = "1984";
    show(&view);
    n = controls(c);
    CHECK(tap(find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_ACTION, 1, NULL)) == 0);
    CHECK(posts == before + 2U && !strcmp(post[before + 1U].intent, "form.submit"));
    return 0;
}

static int form_case(void)
{
    static const char *const options[] = {"1 分钟", "5 分钟", "永不"};
    xiaotai_view_field_t fields[] = {
        {.kind = XIAOTAI_FIELD_SWITCH, .label = "提示音", .intent = "set.switch", .value = 1},
        {.kind = XIAOTAI_FIELD_STEPPER, .label = "音量", .intent = "set.step", .min = 0, .max = 10, .value = 5},
        {.kind = XIAOTAI_FIELD_CHOICE, .label = "自动息屏", .intent = "set.choice", .options = options, .option_count = 3},
        {.kind = XIAOTAI_FIELD_SLIDER, .label = "亮度", .intent = "set.step", .min = 0, .max = 100, .value = 60},
        {.kind = XIAOTAI_FIELD_TEXT, .label = "版本", .text = "0.6.0"},
    };
    static const xiaotai_view_action_t back = {.intent = "form.back", .icon = "back", .role = XIAOTAI_ROLE_BACK};
    xiaotai_view_t view = {.kind = XIAOTAI_VIEW_FORM, .id = "settings", .title = "设置", .fields = fields,
                           .field_count = 5, .actions = &back, .action_count = 1};
    show(&view);
    xiaotai_ui_control_t c[CONTROLS];
    size_t n;
    CHECK(on_screen(&n, c) == 0);
    size_t before = posts;
    CHECK(tap(find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_FIELD, 0, NULL)) == 0);
    CHECK(posts == before + 1U && !strcmp(post[before].intent, "set.switch") && post[before].args.value == 0);
    /* The choice opens in place; its options are chips. */
    n = controls(c);
    before = posts;
    CHECK(tap(find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_FIELD, 2, NULL)) == 0 && posts == before);
    step(20);
    n = controls(c);
    const xiaotai_ui_control_t *never = find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_OTHER, 0, "永不");
    CHECK(never);
    CHECK(tap(never) == 0 && posts == before + 1U && !strcmp(post[before].intent, "set.choice") &&
          post[before].args.value == 2);
    step(20);
    n = controls(c);
    CHECK(!find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_OTHER, 0, "永不"));
    return 0;
}

static int list_case(void)
{
    static xiaotai_view_item_t items[14];
    static char labels[14][16];
    for (size_t i = 0; i < 14; ++i) {
        snprintf(labels[i], sizeof(labels[i]), "联系人 %u", (unsigned)i + 1U);
        items[i] = (xiaotai_view_item_t){.label = labels[i], .detail = i % 3 ? NULL : "在线", .intent = "list.open",
                                         .value = (int32_t)i, .icon = "person"};
    }
    static const xiaotai_view_action_t back = {.intent = "form.back", .icon = "back", .role = XIAOTAI_ROLE_BACK};
    xiaotai_view_t view = {.kind = XIAOTAI_VIEW_LIST, .id = "contacts", .title = "联系人", .items = items,
                           .item_count = 14, .actions = &back, .action_count = 1};
    show(&view);
    xiaotai_ui_control_t c[CONTROLS];
    size_t n;
    CHECK(on_screen(&n, c) == 0);
    const xiaotai_ui_control_t *row = find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_ITEM, 1, NULL);
    size_t before = posts;
    CHECK(tap(row) == 0 && posts == before + 1U && post[before].args.value == 1);
    /* Scrolled down, the same page shown again stays where it was. */
    ui_display_t *display = ui_display_at(0);
    lv_obj_t *screen = lv_display_get_screen_active(display->host.root);
    lv_obj_t *page = lv_obj_get_child(lv_obj_get_child(screen, 0), 0);
    lv_obj_t *box = lv_obj_get_child(page, 0);
    lv_obj_t *body = lv_obj_get_child(box, 1);
    CHECK(body && lv_obj_has_flag(body, LV_OBJ_FLAG_SCROLLABLE));
    lv_obj_scroll_to_y(body, 300, LV_ANIM_OFF);
    step(18);
    const int32_t scrolled = lv_obj_get_scroll_y(body);
    CHECK(scrolled > 100);
    items[0].detail = "忙碌";
    show(&view);
    CHECK(lv_obj_get_child(lv_obj_get_child(screen, 0), 0) == page && lv_obj_get_scroll_y(body) == scrolled);
    /* Another page is built anew. */
    view.id = "recent";
    show(&view);
    page = lv_obj_get_child(lv_obj_get_child(screen, 0), 0);
    body = lv_obj_get_child(lv_obj_get_child(page, 0), 1);
    CHECK(body && lv_obj_get_scroll_y(body) == 0);
    return 0;
}

static int pages_case(void)
{
    xiaotai_ui_control_t c[CONTROLS];
    size_t n;
    static const xiaotai_view_action_t back = {.intent = "form.back", .icon = "back", .role = XIAOTAI_ROLE_BACK};
    xiaotai_view_t code = {.kind = XIAOTAI_VIEW_CODE, .id = "bind", .title = "扫码绑定", .subtitle = "用微信扫一扫",
                           .text = "https://xiaotai.chat/b?d=0123456789", .flags = XIAOTAI_VIEW_QR,
                           .actions = &back, .action_count = 1, .timer_mode = XIAOTAI_TIMER_REMAINING, .timer_s = 300};
    show(&code);
    CHECK(on_screen(&n, c) == 0);
    xiaotai_view_t digits = {.kind = XIAOTAI_VIEW_CODE, .id = "otp", .title = "验证码", .text = "482913",
                             .actions = &back, .action_count = 1};
    show(&digits);
    CHECK(on_screen(&n, c) == 0);
    xiaotai_view_t progress = {.kind = XIAOTAI_VIEW_PROGRESS, .id = "upd", .title = "升级", .text = "正在下载",
                               .flags = XIAOTAI_VIEW_PERCENT, .progress = 42};
    show(&progress);
    progress.flags = 0;
    progress.id = "wait";
    show(&progress);
    step(200);
    static const xiaotai_view_action_t call_actions[] = {
        {.label = "接听", .intent = "call.answer", .icon = "phone", .role = XIAOTAI_ROLE_PRIMARY},
        {.label = "挂断", .intent = "call.end", .icon = "phone_off", .role = XIAOTAI_ROLE_BACK},
    };
    xiaotai_view_t call = {.kind = XIAOTAI_VIEW_CALL, .id = "call", .title = "来电", .subtitle = "妈妈",
                           .text = "邀请你语音通话", .actions = call_actions, .action_count = 2};
    show(&call);
    CHECK(on_screen(&n, c) == 0);
    size_t before = posts;
    CHECK(tap(find(c, n, XIAOTAI_LAYER_PAGE, XIAOTAI_UI_ELEMENT_ACTION, 0, NULL)) == 0);
    CHECK(posts == before + 1U && !strcmp(post[before].intent, "call.answer"));
    /* A dialog over it, and a toast over everything. */
    static const xiaotai_view_action_t answers[] = {
        {.label = "取消", .intent = "dialog.no"},
        {.label = "确定", .intent = "dialog.ok", .role = XIAOTAI_ROLE_PRIMARY},
    };
    xiaotai_view_t dialog = {.kind = XIAOTAI_VIEW_NOTICE, .layer = XIAOTAI_LAYER_OVERLAY, .title = "解除绑定",
                             .text = "解除后需要重新扫码绑定，确定吗？", .actions = answers, .action_count = 2};
    show(&dialog);
    xiaotai_view_t toast = {.kind = XIAOTAI_VIEW_NOTICE, .layer = XIAOTAI_LAYER_TOAST, .text = "已保存"};
    show(&toast);
    CHECK(on_screen(&n, c) == 0);
    CHECK(c[0].layer == XIAOTAI_LAYER_OVERLAY);
    const xiaotai_ui_control_t *ok = find(c, n, XIAOTAI_LAYER_OVERLAY, XIAOTAI_UI_ELEMENT_ACTION, 1, NULL);
    before = posts;
    CHECK(tap(ok) == 0 && posts == before + 1U && !strcmp(post[before].intent, "dialog.ok"));
    return 0;
}

int main(void)
{
    RUN(match_case);
    RUN(setup);
    RUN(home_case);
    RUN(keypad_case);
    RUN(form_case);
    RUN(list_case);
    RUN(pages_case);
    return 0;
}
