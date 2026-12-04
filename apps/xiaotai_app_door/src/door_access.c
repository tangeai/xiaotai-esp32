// SPDX-License-Identifier: MIT
/* The access machine: the door station of a building or a company. Its home
 * screen is a keypad; the room typed there, or chosen from the door numbers
 * (门牌号), is looked for in the names of the contacts (door_rooms.h). The
 * contacts of one room are one household and are called one after the other.
 * Whoever has no room in the name follows the door numbers, each called
 * alone. The rows of that list are numbered from 701 (DOOR_NUMBER_FIRST),
 * which each row says: typed at the keypad, 701 calls the first row, 702
 * the second, as long as no room written in a name means those digits. The
 * keypad says so while anybody has no room, the numbers being all such a
 * person can be called by.
 *
 * Its page is the gate's once it has a management code of 4 to 6 digits (set
 * the first time its settings are opened): while it is the stored mode it
 * stays in front (no paging to the other pages, no network page) and its
 * settings are behind the code. Without a code it pages like any page, so a
 * page that only stayed in front for a while traps nobody. Unlocking in the
 * settings lets the pages be paged until the door goes to the background or
 * nobody touches it for a minute; AT+DOOR FORGET forgets the code. */
#include "door_internal.h"

#include "xiaotai/eventlog.h"
#include "xiaotai/modules/contacts.h"
#include "xiaotai/port/kv.h"
#include "xiaotai/port/os.h"
#include "xiaotai/ui.h"

#include <stdio.h>
#include <string.h>

#define CLEAR_MS 15000U
/* The rows of the door numbers: 701, 702, ... */
#define DOOR_NUMBER_FIRST 701U
#define CODE_SPACE "xt_door"
#define CODE_KEY "code"
#define CODE_MIN 4U
#define CODE_MAX 6U
/* Wrong codes in a row before the page waits. */
#define CODE_TRIES 5U
#define CODE_WAIT_MS 60000U

static struct {
    char typed[DOOR_ROOM_TYPED_MAX + 1U];
    char among[DOOR_ROOM_TYPED_MAX + 1U];   /* the list shows the rooms these digits mean; "": all */
    uint32_t timer, shown;
} keypad;

typedef enum { CODE_CHECK, CODE_SET, CODE_AGAIN } code_step_t;

static struct {
    char stored[CODE_MAX + 1U];     /* "": none set yet */
    char typed[CODE_MAX + 1U];
    char first[CODE_MAX + 1U];      /* a new code, until it is typed again */
    code_step_t step;
    bool from_settings;             /* changed from the settings: back leads there */
    uint8_t wrong;
    int64_t wait_until_us;
} code;

void door_access_reset(void)
{
    if (keypad.timer) xiaotai_timer_cancel(keypad.timer);
    memset(&keypad, 0, sizeof(keypad));
    memset(&code, 0, sizeof(code));
}

/* ------------------------------------------------------------- households */

typedef struct {
    xiaotai_contact_t contact;
    uint16_t index;
    uint8_t pass;       /* devices, then WeChat users */
} walk_t;

/* Every contact in memory, whatever page is selected. */
static bool next(walk_t *w)
{
    for (; w->pass < 2U; ++w->pass, w->index = 0) {
#ifndef XIAOTAI_DOOR_WITH_WECHAT
        if (w->pass) continue;
#endif
        const int kind = door_contact_kind(w->pass ? "wechat" : "device");
        if (kind == XIAOTAI_CONTACT_ANY ||
            xiaotai_contacts_at_kind(kind, w->index, XIAOTAI_CONTACTS_STALE_OK, &w->contact) != XIAOTAI_OK) continue;
        ++w->index;
        return true;
    }
    return false;
}

/* The households a visitor can choose, by room; with all of them (`among`
 * ""), whoever has no room after them, by name, one each. A contact without a
 * name is nobody a visitor could recognize. */
static void collect(const char *among)
{
    walk_t w = {.pass = 0};
    int best = among[0] ? 1 : 0;
    char found[DOOR_ROOM_SIZE];
    while (among[0] && next(&w)) {
        const int rank = door_room_of(w.contact.name, found) ? door_room_matches(found, among) : 0;
        if (rank > best) best = rank;
    }
    w = (walk_t){.pass = 0};
    door.row_count = 0;
    while (next(&w)) {
        const xiaotai_contact_t *c = &w.contact;
        char room[DOOR_ROOM_SIZE];
        const bool has = door_room_of(c->name, room);
        if (!c->name[0] || (among[0] && (!has || door_room_matches(room, among) < best))) continue;
        const bool online = !w.pass && c->online_known && c->online;
        size_t at = 0;
        while (has && at < door.row_count && strcmp(door.rows[at].room, room)) ++at;
        if (has && at < door.row_count) {
            door.rows[at].online = door.rows[at].online || online;
            door.rows[at].wechat = door.rows[at].wechat || w.pass;
            continue;
        }
        if (door.row_count >= DOOR_ROWS_MAX) continue;
        /* Rooms in order, before everybody without one. */
        for (at = 0; has && at < door.row_count; ++at) {
            if (!door.rows[at].room[0] || door_room_compare(room, door.rows[at].room) < 0) break;
        }
        if (!has) at = door.row_count;
        memmove(&door.rows[at + 1U], &door.rows[at], (door.row_count - at) * sizeof(door.rows[0]));
        ++door.row_count;
        door_row_t *row = &door.rows[at];
        *row = (door_row_t){.online = online, .wechat = w.pass != 0};
        if (has) memcpy(row->room, room, sizeof(row->room));
        (void)snprintf(row->id, sizeof(row->id), "%s", c->id);
        /* The door, not who lives behind it; without a room, the name. */
        if (has) door_room_plate(c->name, row->label, sizeof(row->label));
        else (void)snprintf(row->label, sizeof(row->label), "%s", c->name);
    }
}

/* 701 is the first row, 702 the second, ...; 0 for digits that are no row's number. */
static unsigned number_of(const char *typed)
{
    unsigned value = 0;
    for (size_t i = 0; typed[i]; ++i) {
        if (i >= 3U || typed[i] < '0' || typed[i] > '9') return 0;
        value = value * 10U + (unsigned)(typed[i] - '0');
    }
    if (typed[0] == '0' || value < DOOR_NUMBER_FIRST || value >= DOOR_NUMBER_FIRST + DOOR_ROWS_MAX) return 0;
    return value - DOOR_NUMBER_FIRST + 1U;
}

/* How many rows the door numbers have, counted up to three, and whether one
 * of them has no room; the list itself (door.rows) is left as it is. */
static unsigned rows_ahead(bool *roomless)
{
    char rooms[3][DOOR_ROOM_SIZE];
    unsigned count = 0, distinct = 0;
    walk_t w = {.pass = 0};
    *roomless = false;
    while (!(count >= 3U && *roomless) && next(&w)) {
        char room[DOOR_ROOM_SIZE];
        if (!w.contact.name[0]) continue;
        if (!door_room_of(w.contact.name, room)) {
            *roomless = true;
            ++count;
            continue;
        }
        unsigned k = 0;
        while (k < distinct && strcmp(rooms[k], room)) ++k;
        if (k < distinct) continue;         /* one more of a household */
        if (distinct < 3U) memcpy(rooms[distinct++], room, sizeof(room));
        ++count;
    }
    return count;
}

/* The row of that number in the door numbers, as the one row of the list. */
static bool numbered_row(unsigned number)
{
    if (!number) return false;
    collect("");
    if (number > door.row_count) {
        door.row_count = 0;
        return false;
    }
    if (number > 1U) door.rows[0] = door.rows[number - 1U];
    door.row_count = 1;
    return true;
}

static uint32_t digest(void)
{
    uint32_t hash = 2166136261U;
    for (size_t i = 0; i < door.row_count; ++i) {
        const char *const parts[] = {door.rows[i].id, door.rows[i].room};
        for (size_t k = 0; k < 2U; ++k) {
            for (const char *p = parts[k]; *p; ++p) hash = (hash ^ (uint8_t)*p) * 16777619U;
            hash = (hash ^ '|') * 16777619U;
        }
    }
    return hash;
}

void door_access_list_render(void)
{
    collect(keypad.among);
    const uint32_t now = digest();
    if (now != keypad.shown) door_rows_invalidate();
    keypad.shown = now;
    xiaotai_view_item_t *items = door.items;
    for (uint32_t i = 0; i < door.row_count; ++i) {
        door_row_t *row = &door.rows[i];
        const char *state = row->online ? "在线" : row->wechat ? "微信" : "离线";
        /* All of them: each row says its number. */
        if (keypad.among[0]) (void)snprintf(row->detail, sizeof(row->detail), "%s", state);
        else (void)snprintf(row->detail, sizeof(row->detail), "%u · %s", DOOR_NUMBER_FIRST + (unsigned)i, state);
        items[i] = (xiaotai_view_item_t){
            .label = row->label, .detail = row->detail,
            .intent = XIAOTAI_INTENT_APP_DOOR_DIAL, .icon = XIAOTAI_ICON_PHONE,
            .value = (int32_t)(DOOR_ROW_TOKEN_BASE + door.row_generation * DOOR_ROWS_MAX + i),
        };
    }
    const xiaotai_view_action_t back = {
        .label = "返回", .role = XIAOTAI_ROLE_BACK, .intent = XIAOTAI_INTENT_APP_DOOR_BACK,
    };
    xiaotai_view_t view = {
        .kind = XIAOTAI_VIEW_CUSTOM, .id = XIAOTAI_APP_DOOR_PAGE_DIRECTORY, .custom = XIAOTAI_APP_DOOR_TEMPLATE_DEVICES,
        .title = keypad.among[0] ? "请选择" : "门牌号", .actions = &back, .action_count = 1,
        .items = door.items, .item_count = door.row_count,
    };
    if (!door.row_count) {
        xiaotai_contacts_status_t status;
        xiaotai_contacts_status(&status);
        if (status.loading) view.text = "正在同步通讯录";
        else if (!status.generation || status.error != XIAOTAI_OK) view.text = "通讯录暂不可用，请返回重试";
        else {
            view.subtitle = "还没有可以呼叫的住户";
            view.text = "请在小程序里添加住户，备注里写房号";
        }
    }
    door_show_list(&view);
}

/* Devices that are online first, then WeChat; a device known to be offline
 * only where there is nothing else. */
static void call_room(const char *room, const char *label)
{
    door_target_t targets[DOOR_TARGETS_MAX];
    uint8_t count = 0;
    for (unsigned turn = 0; turn < 3U && !(turn == 2U && count); ++turn) {
        walk_t w = {.pass = 0};
        char found[DOOR_ROOM_SIZE];
        while (count < DOOR_TARGETS_MAX && next(&w)) {
            const bool online = w.contact.online_known && w.contact.online;
            if (turn == 1U ? !w.pass : (w.pass || online != (turn == 0U))) continue;
            if (!door_room_of(w.contact.name, found) || strcmp(found, room)) continue;
            targets[count].wechat = w.pass != 0;
            (void)snprintf(targets[count++].id, sizeof(targets[0].id), "%s", w.contact.id);
        }
    }
    /* The door plate is what the visitor is told about, too. */
    if (!count) xiaotai_view_toast("没有这个房号", 0);
    else door_hunt_targets(targets, count, label, label[0] ? label : room);
}

void door_access_call_row(const door_row_t *row)
{
    char label[XIAOTAI_SETTING_TEXT_MAX], room[DOOR_ROOM_SIZE];
    memcpy(label, row->label, sizeof(label));
    memcpy(room, row->room, sizeof(room));
    if (room[0]) {
        call_room(room, label);
        return;
    }
    door_target_t target = {.wechat = row->wechat};
    memcpy(target.id, row->id, sizeof(target.id));
    door_hunt_targets(&target, 1, label, label);
}

/* ------------------------------------------------------------------- lock */

bool door_access_guarded(void)
{
    return code.stored[0] != '\0';
}

bool door_access_locked(void)
{
    return door.access && door_access_guarded() && !door.shown && !door.unlocked && !door.setup;
}

static bool code_valid(const char *text, size_t length)
{
    if (length < CODE_MIN || length > CODE_MAX) return false;
    for (size_t i = 0; i < length; ++i) {
        if (text[i] < '0' || text[i] > '9') return false;
    }
    return true;
}

void door_access_load(void)
{
    char stored[CODE_MAX + 1U] = {0};
    size_t size = CODE_MAX;
    const xiaotai_err_t err = xiaotai_kv_get_blob_strict(CODE_SPACE, CODE_KEY, stored, &size, XIAOTAI_KV_WAIT_MAX_MS);
    code.stored[0] = '\0';
    if (err == XIAOTAI_OK && code_valid(stored, size)) memcpy(code.stored, stored, size + 1U);
    else if (err != XIAOTAI_ERR_NOT_FOUND) xiaotai_eventlog_warn("door", "code.load", 0, err);
}

static void clear_typed(void);

void door_access_forget(void)
{
    const xiaotai_kv_op_t erase = {.kind = XIAOTAI_KV_OP_ERASE, .key = CODE_KEY};
    const xiaotai_err_t err = xiaotai_kv_commit_async(CODE_SPACE, &erase, 1, NULL, NULL);
    if (err != XIAOTAI_OK) xiaotai_eventlog_warn("door", "code.forget", 0, err);
    memset(&code, 0, sizeof(code));
    door.unlocked = true;
    xiaotai_eventlog_note("door", "unlocked", 0, 0);
    if (door.foreground && door.page == DOOR_CODE) {
        clear_typed();
        door_page(DOOR_HOME);
    } else {
        door_idle_restart();        /* locked again once nobody touched it for a minute */
        door_render();
    }
}

/* ----------------------------------------------------------------- keypad */

static bool typing(void)
{
    return door.foreground && door.access && (door.page == DOOR_HOME || door.page == DOOR_CODE) && !door.overlay &&
           !door.setup && !door_busy();
}

static char *typed_now(size_t *capacity)
{
    const bool secret = door.page == DOOR_CODE;
    *capacity = secret ? CODE_MAX : DOOR_ROOM_TYPED_MAX;
    return secret ? code.typed : keypad.typed;
}

static void clear_typed(void)
{
    if (keypad.timer) xiaotai_timer_cancel(keypad.timer);
    keypad.timer = 0;
    keypad.typed[0] = '\0';
    code.typed[0] = '\0';
}

void door_access_clear(void) { clear_typed(); }

static void left(void *ctx)
{
    (void)ctx;
    keypad.timer = 0;
    keypad.typed[0] = '\0';
    code.typed[0] = '\0';
    if (door.foreground && (door.page == DOOR_HOME || door.page == DOOR_CODE)) door_render();
}

static void digit(const xiaotai_args_t *args, void *ctx)
{
    (void)ctx;
    if (!typing() || args->value < 0 || args->value > 9) return;
    size_t capacity;
    char *typed = typed_now(&capacity);
    size_t length = strlen(typed);
    if (memchr(args->text, '\0', sizeof(args->text)) && args->text[0]) {
        (void)snprintf(typed, capacity + 1U, "%.*s", (int)capacity, args->text);     /* a form: all of them */
    } else if (length < capacity) {
        typed[length] = (char)('0' + args->value);
        typed[length + 1U] = '\0';
    }
    door_sound_key();
    if (keypad.timer) xiaotai_timer_cancel(keypad.timer);
    if (xiaotai_timer_start(CLEAR_MS, left, NULL, &keypad.timer) != XIAOTAI_OK) keypad.timer = 0;
    door_render();
}

/* One digit back. */
static void clear(const xiaotai_args_t *args, void *ctx)
{
    (void)args;
    (void)ctx;
    if (!typing()) return;
    door_sound_key();
    size_t capacity;
    char *typed = typed_now(&capacity);
    const size_t length = strlen(typed);
    if (length > 1U) typed[length - 1U] = '\0';
    else clear_typed();
    door_render();
}

bool door_access_call(const char *typed)
{
    char room[DOOR_ROOM_TYPED_MAX + 1U];
    size_t length = 0;
    for (; typed[length] && length < DOOR_ROOM_TYPED_MAX; ++length) {
        if (typed[length] < '0' || typed[length] > '9') return false;
        room[length] = typed[length];
    }
    room[length] = '\0';
    if (!typing() || door.page != DOOR_HOME || typed[length]) return false;
    const xiaotai_app_door_state_t state = door_home_state();
    const char *why = !room[0] ? "请输入房号" : state == XIAOTAI_APP_DOOR_NO_NETWORK ? "网络未连接" :
                      state == XIAOTAI_APP_DOOR_NOT_READY ? "设备尚未就绪" : NULL;
    xiaotai_contacts_status_t status;
    xiaotai_contacts_status(&status);
    if (!why && !status.generation) {
        (void)xiaotai_contacts_refresh();
        why = "通讯录还没有同步好，请稍后再试";
    }
    if (!why) {
        collect(room);
        /* A room written in a name comes before a number. */
        if (!door.row_count) (void)numbered_row(number_of(room));
        if (!door.row_count) why = "没有这个房号";
    }
    if (why) {
        xiaotai_view_toast(why, 0);
        return false;
    }
    clear_typed();
    if (door.row_count == 1U) {
        door_render();
        door_access_call_row(&door.rows[0]);
        return door_hunt_active();
    }
    memcpy(keypad.among, room, sizeof(keypad.among));
    door_page(DOOR_DIRECTORY);
    return true;
}

void door_access_list(void)
{
    keypad.among[0] = '\0';
    (void)xiaotai_contacts_refresh();
    door_rows_invalidate();
    door_page(DOOR_DIRECTORY);
}

/* ------------------------------------------------------- management code */

void door_access_code_begin(bool change)
{
    clear_typed();
    code.first[0] = '\0';
    code.from_settings = change;
    code.step = change || !code.stored[0] ? CODE_SET : CODE_CHECK;
    door_page(DOOR_CODE);
}

static void code_check(const char *typed)
{
    const int64_t now = xiaotai_time_us();
    if (code.wait_until_us && now < code.wait_until_us) {
        xiaotai_view_toast("错误次数太多，请稍后再试", 0);
    } else if (!typed[0]) {
        xiaotai_view_toast("请输入管理密码", 0);
    } else if (strcmp(typed, code.stored)) {
        code.wait_until_us = 0;
        if (++code.wrong >= CODE_TRIES) {
            code.wrong = 0;
            code.wait_until_us = now + (int64_t)CODE_WAIT_MS * 1000;
            xiaotai_view_toast("错误次数太多，请 1 分钟后再试", 0);
        } else {
            xiaotai_view_toast("密码不对，请重新输入", 0);
        }
        xiaotai_eventlog_warn("door", "code.wrong", 0, code.wrong);
    } else {
        code.wrong = 0;
        code.wait_until_us = 0;
        door_page(DOOR_SETTINGS);
        return;
    }
    door_render();
}

/* A new code: typed twice, then stored. */
static void code_set(const char *typed)
{
    const size_t length = strlen(typed);
    if (!code_valid(typed, length)) {
        xiaotai_view_toast("请输入 4 到 6 位数字", 0);
    } else if (code.step == CODE_SET) {
        memcpy(code.first, typed, length + 1U);
        code.step = CODE_AGAIN;
    } else if (strcmp(typed, code.first)) {
        code.first[0] = '\0';
        code.step = CODE_SET;
        xiaotai_view_toast("两次输入不一样，请重新设置", 0);
    } else if (xiaotai_kv_set_async(CODE_SPACE, CODE_KEY, typed, length) != XIAOTAI_OK) {
        code.first[0] = '\0';
        code.step = CODE_SET;
        xiaotai_view_toast("密码没有保存，请重试", 0);
    } else {
        memcpy(code.stored, typed, length + 1U);
        code.first[0] = '\0';
        code.step = CODE_CHECK;
        xiaotai_eventlog_note("door", "code.set", 0, 0);
        door_page(DOOR_SETTINGS);
        xiaotai_view_toast("管理密码已设置", 0);
        return;
    }
    door_render();
}

static void call(const xiaotai_args_t *args, void *ctx)
{
    (void)args;
    (void)ctx;
    if (!typing()) return;
    door_sound_key();
    if (door.page != DOOR_CODE) {
        (void)door_access_call(keypad.typed);
        return;
    }
    char typed[CODE_MAX + 1U];
    memcpy(typed, code.typed, sizeof(typed));
    clear_typed();
    if (code.step == CODE_CHECK) code_check(typed);
    else code_set(typed);
}

bool door_access_code_back(void)
{
    if (!door.access || door.page != DOOR_CODE) return false;
    const bool settings = code.from_settings;
    clear_typed();
    code.first[0] = '\0';
    door_page(settings ? DOOR_SETTINGS : DOOR_HOME);
    return true;
}

/* From the settings: a new code; the pages may be paged for now. */
static void code_intent(const xiaotai_args_t *args, void *ctx)
{
    (void)args;
    (void)ctx;
    if (!door.foreground || !door.access || door.page != DOOR_SETTINGS || door.overlay || door.setup || door_busy()) return;
    door_access_code_begin(true);
}

static void paging_intent(const xiaotai_args_t *args, void *ctx)
{
    (void)args;
    (void)ctx;
    if (!door.foreground || !door.access || door.page != DOOR_SETTINGS || door.overlay || door.setup || door_busy()) return;
    door.unlocked = true;
    xiaotai_eventlog_note("door", "unlocked", 0, 1);
    door_page(DOOR_HOME);
    xiaotai_view_toast("已解除锁定，可以左右滑动换页", 0);
}

/* ------------------------------------------------------------------ pages */

static void keys(const char *back_label, const char *enter_label)
{
    static const char *const labels[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", NULL, "0", NULL};
    for (size_t i = 0; i < 12U; ++i) {
        door.items[i] = (xiaotai_view_item_t){.label = i == 9U ? back_label : i == 11U ? enter_label : labels[i],
            .intent = i == 9U ? XIAOTAI_INTENT_APP_DOOR_KEY_CLEAR : i == 11U ? XIAOTAI_INTENT_APP_DOOR_KEY_CALL :
                      XIAOTAI_INTENT_APP_DOOR_KEY_DIGIT,
            .value = i == 10U ? 0 : i < 9U ? (int32_t)i + 1 : 0};
    }
}

void door_access_home_render(const xiaotai_view_indicator_t *network)
{
    const xiaotai_app_door_state_t state = door_home_state();
    const bool locked = door_access_locked();
    xiaotai_view_action_t actions[XIAOTAI_VIEW_ACTIONS_MAX];
    size_t count = 0;
    actions[count++] = (xiaotai_view_action_t){.label = "门牌号", .intent = XIAOTAI_INTENT_APP_DOOR_DIRECTORY,
        .icon = XIAOTAI_ICON_GROUP};
    if (door.peer_count)
        actions[count++] = (xiaotai_view_action_t){.label = "管理处", .intent = XIAOTAI_INTENT_APP_DOOR_RING,
            .icon = XIAOTAI_ICON_PHONE};
    if (!locked) {
        actions[count++] = (xiaotai_view_action_t){.intent = XIAOTAI_INTENT_APP_DOOR_HOME,
            .trigger = XIAOTAI_TRIGGER_SWIPE_LEFT, .value = 1, .icon = door_pager_icon(1)};
        actions[count++] = (xiaotai_view_action_t){.intent = XIAOTAI_INTENT_APP_DOOR_HOME,
            .trigger = XIAOTAI_TRIGGER_SWIPE_RIGHT, .value = -1, .icon = door_pager_icon(-1)};
    }
    actions[count++] = (xiaotai_view_action_t){.intent = XIAOTAI_INTENT_APP_DOOR_SETTINGS,
        .trigger = XIAOTAI_TRIGGER_LONG_PRESS};
    keys("退格", "呼叫");
    xiaotai_app_door_keypad_view_t custom = {.ready = state != XIAOTAI_APP_DOOR_NO_NETWORK && state != XIAOTAI_APP_DOOR_NOT_READY};
    memcpy(custom.typed, keypad.typed, sizeof(keypad.typed));
    /* How the numbers go, while somebody can be called by a number only. */
    bool roomless = false;
    const unsigned rows = rows_ahead(&roomless);
    const int at = roomless ? snprintf(custom.hint, sizeof(custom.hint), "%u 是第 1 个联系人", DOOR_NUMBER_FIRST) : 0;
    if (rows > 1U && at > 0 && (size_t)at < sizeof(custom.hint))
        (void)snprintf(custom.hint + at, sizeof(custom.hint) - (size_t)at, "，%u 是第 2 个%s", DOOR_NUMBER_FIRST + 1U,
                       rows > 2U ? "…" : "");
    /* The gate's network mark only shows: the network page is the administrator's. */
    xiaotai_view_indicator_t mark = *network;
    if (locked) mark.intent = NULL;
    xiaotai_view_t view = {
        .kind = XIAOTAI_VIEW_CUSTOM, .id = XIAOTAI_APP_DOOR_PAGE_KEYPAD, .custom = XIAOTAI_APP_DOOR_TEMPLATE_KEYPAD,
        .title = door_title(), .subtitle = keypad.typed,
        .status = state == XIAOTAI_APP_DOOR_NO_NETWORK ? "网络未连接" : state == XIAOTAI_APP_DOOR_NOT_READY ? "设备尚未就绪" : NULL,
        .text = "请输入房号", .custom_data = &custom, .custom_size = sizeof(custom),
        .indicators = &mark, .indicator_count = 1, .items = door.items, .item_count = 12,
        .actions = actions, .action_count = count,
        .flags = XIAOTAI_VIEW_TIME | (!door_busy() ? XIAOTAI_VIEW_MAY_SLEEP : 0),
    };
    const xiaotai_view_field_t field = {.kind = XIAOTAI_FIELD_DIGITS, .label = "房号", .max = 6, .text = keypad.typed,
                                        .intent = XIAOTAI_INTENT_APP_DOOR_KEY_DIGIT};
    if (!door_station_template()) {
        view.kind = XIAOTAI_VIEW_FORM;
        view.custom = NULL;
        if (custom.hint[0]) view.text = custom.hint;
        view.items = NULL;
        view.item_count = 0;
        view.fields = &field;
        view.field_count = 1;
        actions[count++] = (xiaotai_view_action_t){.label = "呼叫", .intent = XIAOTAI_INTENT_APP_DOOR_KEY_CALL,
            .icon = XIAOTAI_ICON_PHONE, .role = XIAOTAI_ROLE_PRIMARY, .style = XIAOTAI_STYLE_POSITIVE};
        view.action_count = count;
    }
    door_register_view(&view);
}

/* The keypad again, for the code: what is typed shows as stars. */
void door_access_code_render(void)
{
    const int64_t now = xiaotai_time_us();
    const bool waiting = code.step == CODE_CHECK && code.wait_until_us && now < code.wait_until_us;
    xiaotai_app_door_keypad_view_t custom = {.ready = !waiting};
    const size_t length = strlen(code.typed);
    for (size_t i = 0; i < length && i + 1U < sizeof(custom.typed); ++i) custom.typed[i] = '*';
    xiaotai_view_action_t actions[2];
    size_t count = 0;
    actions[count++] = (xiaotai_view_action_t){.label = "返回", .intent = XIAOTAI_INTENT_APP_DOOR_BACK,
        .role = XIAOTAI_ROLE_BACK, .icon = XIAOTAI_ICON_BACK};
    keys("退格", "确定");
    xiaotai_view_t view = {
        .kind = XIAOTAI_VIEW_CUSTOM, .id = XIAOTAI_APP_DOOR_PAGE_CODE, .custom = XIAOTAI_APP_DOOR_TEMPLATE_KEYPAD,
        .title = code.step == CODE_CHECK ? "管理密码" : "设置管理密码", .subtitle = custom.typed,
        .status = waiting ? "错误次数太多，请稍后再试" : NULL,
        .text = code.step == CODE_AGAIN ? "请再输入一次" :
                code.step == CODE_SET ? (code.stored[0] ? "请输入新的管理密码，4 到 6 位数字" :
                                         "第一次进入设置，请设置 4 到 6 位管理密码") : "请输入管理密码",
        .custom_data = &custom, .custom_size = sizeof(custom),
        .items = door.items, .item_count = 12, .actions = actions, .action_count = count,
        .flags = XIAOTAI_VIEW_TIME,
    };
    const xiaotai_view_field_t field = {.kind = XIAOTAI_FIELD_DIGITS, .label = "管理密码", .max = CODE_MAX,
                                        .flags = XIAOTAI_FIELD_MASKED, .text = code.typed,
                                        .intent = XIAOTAI_INTENT_APP_DOOR_KEY_DIGIT};
    if (!door_station_template()) {
        view.kind = XIAOTAI_VIEW_FORM;
        view.custom = NULL;
        view.subtitle = view.text;
        view.items = NULL;
        view.item_count = 0;
        view.fields = &field;
        view.field_count = 1;
        actions[count++] = (xiaotai_view_action_t){.label = "确定", .intent = XIAOTAI_INTENT_APP_DOOR_KEY_CALL,
            .role = XIAOTAI_ROLE_PRIMARY, .style = XIAOTAI_STYLE_POSITIVE};
        view.action_count = count;
    }
    door_register_view(&view);
}

xiaotai_err_t door_init_access(void)
{
    xiaotai_err_t err = xiaotai_intent_handle(XIAOTAI_INTENT_APP_DOOR_KEY_DIGIT, digit, NULL);
    if (err == XIAOTAI_OK) err = xiaotai_intent_handle(XIAOTAI_INTENT_APP_DOOR_KEY_CLEAR, clear, NULL);
    if (err == XIAOTAI_OK) err = xiaotai_intent_handle(XIAOTAI_INTENT_APP_DOOR_KEY_CALL, call, NULL);
    if (err == XIAOTAI_OK) err = xiaotai_intent_handle(XIAOTAI_INTENT_APP_DOOR_CODE, code_intent, NULL);
    if (err == XIAOTAI_OK) err = xiaotai_intent_handle(XIAOTAI_INTENT_APP_DOOR_PAGING, paging_intent, NULL);
    return err;
}
