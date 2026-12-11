// SPDX-License-Identifier: MIT
#pragma once
/* The mailbox between the device's events (owner task) and the character (UI
 * task), and the AT+CHARACTER command of the test bench. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "chr.h"
#include "xiaotai/port/err.h"

/* [init] Subscribes to the events and registers the command. */
xiaotai_err_t chr_director_init(void);
/* [any] The conditions that hold now (CHR_OFFLINE, ...). */
uint32_t chr_director_conditions(void);
/* [ui] The reaction to what has happened since the last call, as the bit of its chr_cue_t, none when it is
 * some seconds old; the greeting does not grow old. *value is the volume for CHR_CUE_VOLUME. `now_ms` is
 * the clock of the scene (xiaotai_time_us() in milliseconds). */
uint32_t chr_director_take_cues(int32_t *value, uint32_t now_ms);
/* [ui] True while the bench holds a mood: mood | phase << 8 | conditions << 16. */
bool chr_director_shown(uint32_t now_ms, uint32_t *packed);
/* The phase of an AI talk whose service is done (xiaotai_ai_talk_phase_t), as "ai_talk.state" carries it. */
enum { CHR_DIRECTOR_TALK_CONNECTING = 1, CHR_DIRECTOR_TALK_ENDING = 5 };
/* [owner] One event: its name, value and text. */
void chr_director_handle(const char *name, int32_t value, const char *text);
/* [any] What an event does, for callers that have no event (tests, the bench). */
void chr_director_cue(chr_cue_t cue, int32_t value);
void chr_director_set(uint32_t conditions, bool on);
/* [any] Her room's events (chr_scene.h): the device is bound and its platform online; the day she met you (days since
 * 1970, local; -1 never, -2 not read yet), stored when set; when the wake word was last heard (device ms, 0 never). */
bool chr_director_bound_online(void);
int32_t chr_director_met_day(void);
void chr_director_set_met(int32_t day);
/* The last day somebody was with her (days since 1970), as stored: -1 never, -2 not read yet; and storing it. */
int32_t chr_director_seen_day(void);
void chr_director_set_seen(int32_t day);
/* The last day she held up a card (-1 never, -2 not read yet); whether the first talk since she met you is over (-1 not
 * read yet; a device that met her before this was kept: over). Storing them. */
int32_t chr_director_card_day(void);
void chr_director_set_card(int32_t day);
int chr_director_talked(void);
void chr_director_set_talked(bool talked);
/* The bench: minutes of quiet to pretend, days since somebody was last there, the day count since she met you to
 * pretend (today the n-th); -1 when nothing was asked. Whether the card and the first talk's moment may come again. */
int chr_director_take_quiet(void);
int chr_director_take_seen_ago(void);
int chr_director_take_met_ago(void);
bool chr_director_take_again(void);
uint32_t chr_director_wake_word_ms(void);
/* [ui] The bench: a scene it asked for (chr_scene_t, 0 none; 0xFE the wave at the end of a talk; 0xFD her own time at
 * once), a light (its index,
 * -1 none, and in how many steps), and its own clock (false: none; the device's clock goes). */
unsigned chr_director_take_scene(void);
int chr_director_take_light(unsigned *steps);
bool chr_director_fake_clock(uint32_t now_ms, int *hour, int *minute);
/* The bench's day for her room (days since 1970-01-01), instead of the device's; false: none. */
bool chr_director_fake_day(int32_t *day);
/* The subscribed event names, for the test that holds them against the headers; NULL past the end. */
const char *chr_director_event(size_t index);
/* [ui] Microphone and speaker loudness, 0..32768 (with_media.c). False in a product that has no
 * loudness to follow (media_none.c). */
bool chr_director_loudness(uint16_t *microphone, uint16_t *speaker);
/* [ui] The speaker's loudness as it will be heard ahead_ms from now; false when that is not known (nothing written so
 * far ahead, or no loudness at all), *speaker is 0 then. */
bool chr_director_speaker_ahead(uint32_t ahead_ms, uint16_t *speaker);
/* [ui] The next sentence of an answer the application told of ("companion.sentence"), oldest first: where it
 * begins in the answer's voice (ms after its first sound; -1 unsaid; CHR_SENTENCE_NOW, CHR_SENTENCE_OWN: a face the AI
 * asked for begins, it is over) and the mood it shows. False when none waits; none of a talk that is over does. */
bool chr_director_take_sentence(int32_t *begin_ms, size_t *mood);
/* [any] Whether painting may be shared with a second core (the bench turns it off to measure). */
bool chr_director_share(void);
/* [ui] The sprite pack this firmware carries (esp-idf/ or host/), as the actor draws from it; NULL
 * when there is none. Closed when the actor stops. */
struct chr_pack;
const struct chr_pack *chr_pack_carried(void);
void chr_pack_carried_close(void);
/* [ui] Her room, where the build carries one behind her pack (chr_room.h), opened for a page this large: false when
 * there is none. Closed with the pack. */
bool chr_room_carried(uint16_t width, uint16_t height);
/* Adds what the pack's reader has to say to a diagnostic line. */
void chr_pack_carried_report(char *line, size_t capacity);
