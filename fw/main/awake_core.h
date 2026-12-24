// SPDX-License-Identifier: MIT
// On battery: how long does the frame stay awake at most, when does it come back by itself, and what must it not forget? No hardware access (host tested).
#pragma once
#include "schedule_core.h"
#include "show_core.h"

// ---- staying awake ----
// While a computer is there the frame stays awake for it. Everything else has a limit.
#define AWAKE_QUIET_MS  240000   // after the last press, or the last computer, nothing keeps it awake for longer ...
#define AWAKE_MOST_MS   600000   // ... and after the start, or the last computer, not even somebody who goes on pressing
#define AWAKE_RECORD_MS 12000    // so long it tries to write down how a picture change ended
#define AWAKE_END_MS    720000   // after the start, or the last computer: the end, whatever this program does or does not do. A watchdog sees to that (sleep_watch)
typedef struct {
    uint32_t now, host, press;   // milliseconds since the start; the last computer, the last press: 0 = none so far
    bool here, expected;         // a computer is there; one is being waited for (host_wait in power_core.h, a few seconds)
    bool spent;                  // the allowance is used up, see below
    bool drawing;                // the panel is at work. That is never interrupted, and ends by itself or by the watch in display.c
    bool recording;              // the end of it is not written down yet, for AWAKE_RECORD_MS at most
    bool button;                 // it is held down, or a press has not been acted upon
    bool to_draw;                // a picture change begins now. One that has to wait for something is no reason to stay awake: the timer brings it (come_back)
} awake_t;
typedef enum { SLEEP_NOW, AWAKE_COMPUTER, AWAKE_DRAWING, AWAKE_RECORDING, AWAKE_EXPECTED, AWAKE_BUTTON, AWAKE_TO_DRAW } awake_why_t;

// The time is up: nothing new is begun, and what is not a drawing or its record does not count any more.
static inline bool awake_over(const awake_t *a)
{
    const uint32_t host = a->now - a->host, press = a->now - a->press;       // how long ago. The times themselves cannot be compared: at a computer they begin anew after 49 days
    return !a->here && (a->spent || host >= AWAKE_MOST_MS || (press < host ? press : host) >= AWAKE_QUIET_MS);
}
static inline awake_why_t awake_why(const awake_t *a)
{
    if (a->here) return AWAKE_COMPUTER;
    if (a->drawing) return AWAKE_DRAWING;
    if (a->recording) return AWAKE_RECORDING;
    if (awake_over(a)) return SLEEP_NOW;
    return a->expected ? AWAKE_EXPECTED : a->button ? AWAKE_BUTTON : a->to_draw ? AWAKE_TO_DRAW : SLEEP_NOW;
}

// ---- the allowance ----
// Each press alone is limited, but nobody knows who presses: a child, or the bag that the frame has been put into. So the time awake on battery is taken from an
// allowance of half an hour, enough for ninety pictures in a row. It grows again while the frame sleeps, one minute in twelve. When it is used up nothing new
// is begun, and a press only makes the light flash; some minutes later it brings a picture again. A picture that has begun is always finished: what it takes too
// much is a debt, below 0, and has to grow back as well. So does the time until the last watchdog has ended a start that hangs. A start by the timer always gets the time
// for one picture. At a computer nothing is counted.
#define ALLOW_MOST_MS  1800000
#define ALLOW_LEAST_MS (-AWAKE_END_MS)
#define ALLOW_NEED_MS  30000
#define ALLOW_GROWS    12
#define ALLOW_START_MS 45        // each start: 30 ms until our program begins (measured), and the way into the sleep
static inline int32_t allow_after_sleep(int32_t ms, uint64_t slept_us, bool by_timer)
{
    int64_t now = ms - ALLOW_START_MS + (int64_t)(slept_us / 1000 / ALLOW_GROWS);
    if (now > ALLOW_MOST_MS) now = ALLOW_MOST_MS;
    if (now < ALLOW_LEAST_MS) now = ALLOW_LEAST_MS;
    return by_timer && now < ALLOW_NEED_MS ? ALLOW_NEED_MS : (int32_t)now;
}
static inline int32_t allow_after_waking(int32_t ms, uint64_t awake_us)
{
    return awake_us / 1000 >= (uint64_t)(ms - ALLOW_LEAST_MS) ? ALLOW_LEAST_MS : ms - (int32_t)(awake_us / 1000);
}

// Somebody has played with the button until the allowance was used up, and then wants to connect the frame: it is plugged in and the button pressed once, and that has to do. The data lines
// say that a computer may be there. But one that is switched off looks the same, and so does a hub without power, with a bad contact at the button. So the computer gets its seconds
// (HOST_WAIT_MS) all the same, only not at every press. They are taken from the allowance like all others, and so seldom they come to less than what grows again.
#define WAIT_AGAIN_US (120 * 1000000ull)
static inline bool may_wait_for_it(uint64_t now_us, uint64_t waited_us) { return !waited_us || now_us < waited_us || now_us - waited_us >= WAIT_AGAIN_US; }

// ---- coming back ----
// Besides the planned picture changes only these reasons set the timer. "Later and later" is show_retry_s: 15 minutes, 1 hour, 6 hours, then once a day,
// counted in waking periods in a row that ended without success.
//   the settings or the list of photos cannot be read, or cannot be begun   after 15 minutes, then every hour: a look takes a tenth of a second, and without it nothing goes on
//   one of the three places of the settings does not work                   the same, but only four times: then it is taken for broken, and the settings can be changed again without it
//   the screen is unfinished, or no photo that is due can be read           later and later
//   the panel did not end a drawing                                         after 15 minutes, then after 1 hour, then never: from the third time on only
//                                                                           the button or a command draws (show_gave_up)
//   the battery gave way during a drawing                                   later and later, counted by the photo memory: a power failure clears `tries`
//   deleted photos are left to be erased                                    after 15 minutes as long as there is progress, otherwise later and later
// As long as a drawing has not succeeded the planned changes wait for this alarm as well: a panel that does not work is not driven at every one of them.
#define ERASE_AGAIN_S 900
#define READ_AGAIN_S  3600
typedef struct {
    bool unread;                 // settings, list of photos. Or one place of the settings, see settings_waiting
    bool screen;                 // it is not as it should be, or a photo is overdue
    bool failed;                 // the last drawing did not succeed
    uint8_t stuck, cut_off;      // drawings in a row that the panel did not end, that the battery ended (st_glass_t)
    bool erase, progress;        // deleted photos are left; fewer than at the beginning of this waking period
    uint8_t tries;
} unfinished_t;
typedef struct {
    uint32_t retry_s;            // 0 = no alarm
    bool only;                   // planned changes set no timer of their own
    uint8_t tries;
} comeback_t;
static inline comeback_t come_back(const unfinished_t *u)
{
    bool gave_up = u->stuck >= SHOW_STUCK_MAX, screen = u->screen && !gave_up;
    comeback_t c = { .only = gave_up || (screen && u->failed) };
    if (u->unread || screen || (u->erase && !u->progress)) {
        unsigned n = u->tries;
        if (screen && u->stuck > n + 1) n = u->stuck - 1u;
        if (screen && u->cut_off > n + 1) n = u->cut_off - 1u;
        c.retry_s = show_retry_s(n);
        if (u->unread && c.retry_s > READ_AGAIN_S) c.retry_s = READ_AGAIN_S;
        c.tries = (uint8_t)(n < 255 ? n + 1 : 255);
    }
    if (u->erase && u->progress && (!c.retry_s || c.retry_s > ERASE_AGAIN_S)) c.retry_s = ERASE_AGAIN_S;
    return c;
}
static inline uint64_t wake_time(uint64_t now_us, uint64_t due_us, comeback_t c)      // 0 = no timer, only the button
{
    uint64_t retry = c.retry_s ? now_us + c.retry_s * 1000000ull : 0;
    if (c.only || !due_us) return retry;
    return retry && retry < due_us ? retry : due_us;
}

// ---- what outlives deep sleep and crashes ----
// Otherwise a crash would begin the row of retries, and the time to the next change, anew.
typedef struct {
    uint64_t seen_us;            // the clock (sleep_now_us) when this was written
    uint64_t due_us;             // next automatic change, 0 = off
    uint64_t wake_us;            // for this moment the timer was set, 0 = for none
    int64_t made_us;             // the last planned change, 0 = none since the plan was new. Before the beginning of the clock if that has begun anew meanwhile
    uint32_t deferred;           // picture changes left out in a row because of the battery
    uint64_t waited_us;          // the last time that a computer got its seconds although the allowance was used up (may_wait_for_it), 0 = never
    int32_t allow_ms;            // what is left of the allowance
    uint16_t day;                // "daily": due_us is the change for this day, see next_change
    uint16_t daily_min;          // the settings that due_us was made with. If others are in force now, for whatever reason, it is planned anew
    uint32_t every;              // ... interval_s, or PLAN_OPEN: there is nothing planned yet, or nobody knew the settings when the plan had to be made or put right
    uint8_t tries;               // waking periods in a row that ended without success
    bool planned;                // an automatic change is due; stays so until its drawing begins
    bool locked;                 // battery too low for picture changes, see power_may_refresh
    bool stuck;                  // something held the button down when the frame fell asleep
    bool enough;                 // nothing more is drawn by itself before the next sleep, however often the chip restarts until then
} plan_t;
#define PLAN_OPEN UINT32_MAX
#define PLAN_MAX_US (50 * 3600 * 1000000ull)      // "daily": this day has had its change in the first minute, and the next one, with the clocks put back, gets it in the last

// Some resets begin the clock anew as well: then the distances count, not the times. false = the next change has to be planned anew.
static inline bool plan_check(plan_t *p, uint64_t now_us)
{
    if (now_us < p->seen_us) {
        uint64_t back = p->seen_us - now_us;
        if (p->due_us) p->due_us = p->due_us > p->seen_us ? p->due_us - back : now_us;
        if (p->wake_us) p->wake_us = p->wake_us > p->seen_us ? p->wake_us - back : now_us;
        if (p->made_us) p->made_us -= (int64_t)back;
        p->waited_us = 0;
    }
    p->seen_us = now_us;
    return p->due_us < now_us + PLAN_MAX_US && p->wake_us < now_us + PLAN_MAX_US && p->made_us <= (int64_t)now_us && p->allow_ms >= ALLOW_LEAST_MS && p->allow_ms <= ALLOW_MOST_MS;
}
