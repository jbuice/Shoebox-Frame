// SPDX-License-Identifier: MIT
// What to draw next, and what became of it. No hardware access: main.c connects it to panel, button, timer and USB; the host
// tests run it with simulated flash and power cuts (fw/test/test_round.c).
//
// Requests are kept as requests ("the next one"), not as photo ids, until the panel is free. Several "next" in a row look
// further ahead in the round, and the photos skipped that way stay in line. A drawing is recorded before it begins and again when it
// has ended. Until a completed one is recorded, the round does not move and the request comes back by itself.
//
// A photo that is due, but cannot be read, stays due. If no other one of the round can come either, the picture on the screen stays, and there is another try with the next
// change, the next press, or when the timer for that ends. A photo that was shown already never takes its place. Instead a page says so (SHOWN_NOTICE, drawn by main.c for
// the photo st_blocked): when somebody has asked for the next photo, when that has been so on ST_MISSES occasions, or when what is on the screen has to go. Once, and not while
// it is on the screen.
#pragma once
#include "store_core.h"

typedef enum { RQ_NONE, RQ_NEXT, RQ_BACK, RQ_PHOTO, RQ_INFO, RQ_WELCOME, RQ_AGAIN } request_t;
typedef struct {
    store_t *st;
    request_t rq;
    int steps;               // RQ_NEXT: how far ahead
    uint16_t orders;         // store_t.orders when that was asked for
    uint32_t id;             // RQ_PHOTO
    bool force, back;        // RQ_PHOTO: also if it is on the screen; returning from the info page
    bool asked;              // the request comes from the button or from a command, not from the timer or the frame itself
    bool looking;            // the search for the next photo goes on with the next call of show_pick
    bool running, over, ok;  // a drawing has begun; the panel has finished it; how
    uint32_t flight;         // its id
    uint16_t no;             // and its number, see st_glass_t
    bool once;               // the time has come for one drawing by itself, although the panel has not ended SHOW_STUCK_MAX of them. main.c says so
    uint8_t failures;        // drawings, or records of them, that failed in a row since the start
    uint8_t waits;           // times in a row that no photo could be read, since the start
    uint32_t now;            // milliseconds since the start, as far as this program has been told
    uint32_t not_before;     // the next try. See show_time
    uint64_t clock;          // microseconds by the clock that goes on in deep sleep
    uint64_t missed;         // ... when photos that cannot be read were last counted. 0 = when that clock began
} show_t;
#define SHOW_OCCASION_US 900000000ull            // so far apart they are, at least

void show_init(show_t *w, store_t *st);
// What has to outlive deep sleep. The caller keeps it in memory that does, and gives it back after show_init; after a power failure all 0. If the panel has ended a drawing, and the
// flash takes no record of that before the frame has to sleep, the store still says that it is running, and the photo would be drawn again before others have had their turn. So the
// end is recorded after the next start. But only if the store speaks of the very same drawing, by its number
typedef struct { uint64_t missed; uint32_t drawn; uint16_t no; bool ok; } show_keep_t;     // drawn: 0 = there is no such drawing
void show_keep(const show_t *w, show_keep_t *k);
void show_kept(show_t *w, const show_keep_t *k); // the store need not be mounted yet. show_record does the rest, as for any drawing that is over
void show_settle(show_t *w);                     // after mounting and after changes of the photos: does the screen need something?
void show_next(show_t *w, bool button);          // the button on the info page: back to the photo
void show_back(show_t *w);
void show_photo(show_t *w, uint32_t id);
void show_info(show_t *w);
uint32_t show_pending(const show_t *w);          // for INFO: 0 = nothing is waiting

typedef enum { PICK_NOTHING, PICK_DRAW, PICK_WAIT,
               PICK_LATER } pick_t;              // a photo is due, but none of those left in this round can be read now. The round stays open and the request stays
// Which one exactly? A photo is read into frame, checked, and tried up to SHOW_READS times: a short disturbance does not cost it its turn. Those that cannot be
// read are left out for now. Nothing to do: the request is over. One call reads at most SHOW_READS_MOST pictures, because a watchdog and perhaps a computer are
// waiting. If that is not enough it says PICK_WAIT, and the next call goes on from there, unless something else has been asked for. Only when show_time allows it.
#define SHOW_READS      4
#define SHOW_READS_MOST 24
pick_t show_pick(show_t *w, uint8_t *frame, uint32_t *id, st_how_t *how);
bool show_begin(show_t *w, uint32_t id, st_how_t how, uint32_t now_ms, bool host);   // false: could not be recorded, do not draw
bool show_time(show_t *w, uint32_t now_ms, uint64_t clock_us);           // has the time for the next try come? To be asked all the time, also when nothing is to be drawn
void show_drop(show_t *w);                       // the battery does not allow it
void show_ended(show_t *w, bool ok);             // the panel is done
bool show_record(show_t *w, uint32_t now_ms, bool host);     // call until true: the end is recorded
bool show_wants(const show_t *w);                // the screen is not as it should be, or a photo is overdue: do not sleep without a timer
// Pauses are for a frame at a computer, which never sleeps. On battery there are none: one more try at once or none at all, and then the timer (show_retry_s)
void show_later(show_t *w, uint32_t now_ms, bool host);      // after PICK_LATER: when may the next try be? 1, 5, then every 15 minutes at a computer
void show_unplugged(show_t *w, uint32_t now_ms); // the computer has gone, and its pauses with it: one try now. Also while a drawing is running
// The panel has not ended SHOW_STUCK_MAX drawings in a row. From then on no planned change draws, and the screen is not put in order; a press of the button or a command
// draws once, and so does the frame by itself after 6 hours, then once a day (draw_again in awake_core.h). A drawing that succeeds ends this.
#define SHOW_STUCK_MAX 3
bool show_gave_up(const show_t *w);
// So many of them in a row. The record counts each one before it begins (st_glass_t); the one that is running does not count here, it may still succeed
static inline unsigned show_stuck(const st_glass_t *g) { return g->stuck && g->draw == DRAW_RUNNING ? g->stuck - 1u : g->stuck; }
// Seconds until the next try after `tries` waking periods without success: 15 minutes, 1 hour, 6 hours, then once a day
static inline uint32_t show_retry_s(unsigned tries) { static const uint32_t T[] = { 900, 3600, 21600, 86400 }; return T[tries < 3 ? tries : 3]; }
#define SHOW_TRIES 2                             // on battery: so many attempts per waking period
