// SPDX-License-Identifier: MIT
#pragma once
/* How a call ended, in the words every application shows for it: the same
 * ending reads the same on the companion's result page, on the door's pages
 * and in its toasts, for a device call and for a WeChat call alike.
 *
 * The call modules say how a call ended (xiaotai_call_end_t,
 * xiaotai_wechat_end_t); an application turns that and the call's direction
 * into an outcome (an ending "here" is a hang-up, a cancel or a refusal by
 * whether the call was answered and which side placed it) and shows the
 * outcome's title, with its hint where there is room. Header only, with no
 * dependency on the call modules: any application includes it. */
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Appended, never renumbered. */
typedef enum {
    XIAOTAI_CALL_OUTCOME_ENDED = 0,      /* hung up here after it was answered; or ended for no reason to tell */
    XIAOTAI_CALL_OUTCOME_CANCELLED,      /* this side's own call, given up here before it was answered */
    XIAOTAI_CALL_OUTCOME_REJECTED,       /* a call to this side, refused here */
    XIAOTAI_CALL_OUTCOME_PEER_HUNG_UP,   /* answered, then ended by the other side */
    XIAOTAI_CALL_OUTCOME_PEER_REJECTED,  /* this side's call, refused there */
    XIAOTAI_CALL_OUTCOME_PEER_CANCELLED, /* a call to this side, given up by the caller before it was answered */
    XIAOTAI_CALL_OUTCOME_NO_ANSWER,      /* this side's call rang out there */
    XIAOTAI_CALL_OUTCOME_MISSED,         /* a call to this side rang out here */
    XIAOTAI_CALL_OUTCOME_BUSY,           /* the other side is in another call */
    XIAOTAI_CALL_OUTCOME_FAILED,         /* the service refused or did not answer; the other side may be offline */
    XIAOTAI_CALL_OUTCOME_NETWORK,        /* the connection could not be made or broke */
    XIAOTAI_CALL_OUTCOME_DEVICE_BUSY,    /* this device had no room for the call just now */
    XIAOTAI_CALL_OUTCOME_AUDIO,          /* the sound could not start */
    XIAOTAI_CALL_OUTCOME_INTERRUPTED,    /* something more urgent here took over (another call, the door) */
    XIAOTAI_CALL_OUTCOME_AUTHORIZATION,  /* WeChat no longer lets this device call that person */
    XIAOTAI_CALL_OUTCOME_COUNT
} xiaotai_call_outcome_t;

typedef struct {
    const char *title;  /* short: a toast says only this */
    const char *hint;   /* a second line where a page has room; "" when there is none */
    const char *page;   /* title and hint on two lines (a line break between), or the title alone */
    bool failed;        /* the call did not happen as asked: shown even where a plain ending leaves no page */
} xiaotai_call_outcome_words_t;

/* All in read-only data: no buffer anywhere joins the two lines. */
#define XIAOTAI_CALL_OUTCOME_SAY(title, failed) {title, "", title, failed}
#define XIAOTAI_CALL_OUTCOME_SAY2(title, hint, failed) {title, hint, title "\n" hint, failed}

/* [any] The words for an outcome; an unknown outcome reads as ENDED. */
static inline const xiaotai_call_outcome_words_t *xiaotai_call_outcome_words(xiaotai_call_outcome_t outcome)
{
    static const xiaotai_call_outcome_words_t words[XIAOTAI_CALL_OUTCOME_COUNT] = {
        [XIAOTAI_CALL_OUTCOME_ENDED] = XIAOTAI_CALL_OUTCOME_SAY("通话已结束", false),
        [XIAOTAI_CALL_OUTCOME_CANCELLED] = XIAOTAI_CALL_OUTCOME_SAY("已取消呼叫", false),
        [XIAOTAI_CALL_OUTCOME_REJECTED] = XIAOTAI_CALL_OUTCOME_SAY("已拒接", false),
        [XIAOTAI_CALL_OUTCOME_PEER_HUNG_UP] = XIAOTAI_CALL_OUTCOME_SAY("对方已挂断", false),
        [XIAOTAI_CALL_OUTCOME_PEER_REJECTED] =
            XIAOTAI_CALL_OUTCOME_SAY2("对方已拒接", "对方现在不方便接听，可以过一会儿再拨", true),
        [XIAOTAI_CALL_OUTCOME_PEER_CANCELLED] = XIAOTAI_CALL_OUTCOME_SAY("对方已取消呼叫", false),
        [XIAOTAI_CALL_OUTCOME_NO_ANSWER] = XIAOTAI_CALL_OUTCOME_SAY2("无人接听", "可以过一会儿再拨", true),
        [XIAOTAI_CALL_OUTCOME_MISSED] = XIAOTAI_CALL_OUTCOME_SAY("未接来电", true),
        [XIAOTAI_CALL_OUTCOME_BUSY] = XIAOTAI_CALL_OUTCOME_SAY2("对方正忙", "对方在通话中，可以过一会儿再拨", true),
        [XIAOTAI_CALL_OUTCOME_FAILED] =
            XIAOTAI_CALL_OUTCOME_SAY2("没有打通", "对方可能不在线，或网络不稳，请稍后再拨", true),
        [XIAOTAI_CALL_OUTCOME_NETWORK] = XIAOTAI_CALL_OUTCOME_SAY2("网络中断", "请检查网络后再拨", true),
        [XIAOTAI_CALL_OUTCOME_DEVICE_BUSY] = XIAOTAI_CALL_OUTCOME_SAY2("设备正忙", "请过几秒再拨", true),
        [XIAOTAI_CALL_OUTCOME_AUDIO] = XIAOTAI_CALL_OUTCOME_SAY2("声音没有启动", "请再拨一次", true),
        [XIAOTAI_CALL_OUTCOME_INTERRUPTED] = XIAOTAI_CALL_OUTCOME_SAY2("通话被打断", "有更要紧的事占用了设备", true),
        [XIAOTAI_CALL_OUTCOME_AUTHORIZATION] = XIAOTAI_CALL_OUTCOME_SAY2("微信授权失效",
            "请让对方在“小钛”小程序里重新给这台设备授权微信通话", true),
    };
    return (unsigned)outcome < XIAOTAI_CALL_OUTCOME_COUNT ? &words[outcome] : &words[XIAOTAI_CALL_OUTCOME_ENDED];
}

/* An ending here, by the call's direction and whether it was answered. */
static inline xiaotai_call_outcome_t xiaotai_call_outcome_local(bool outgoing, bool answered)
{
    return answered ? XIAOTAI_CALL_OUTCOME_ENDED :
           outgoing ? XIAOTAI_CALL_OUTCOME_CANCELLED : XIAOTAI_CALL_OUTCOME_REJECTED;
}

#ifdef __cplusplus
}
#endif
