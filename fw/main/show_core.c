// SPDX-License-Identifier: MIT
#include "show_core.h"
#include <string.h>

void show_init(show_t *w, store_t *st) { memset(w, 0, sizeof *w); w->st = st; }

void show_keep(const show_t *w, show_keep_t *k)
{
    bool ended = w->running && w->over;
    *k = (show_keep_t){ .missed = w->missed, .drawn = ended ? w->flight : 0, .no = ended ? w->no : 0, .ok = ended && w->ok };
}

void show_kept(show_t *w, const show_keep_t *k)
{
    w->missed = k->missed;
    if (!k->drawn) return;
    w->running = w->over = true;
    w->ok = k->ok;
    w->flight = k->drawn;
    w->no = k->no;
}

static void want(show_t *w, request_t rq, bool asked)
{
    w->rq = rq;
    w->steps = 1;
    w->orders = w->st->orders;
    w->force = w->back = w->looking = false;
    st_search(w->st);                            // what the last search has found out is over, too
    w->asked = asked;
    if (asked) w->not_before = w->now;           // somebody is waiting: no pause after what went wrong before
}
static bool here(const show_t *w, uint32_t id) { return st_index_of(w->st, id) >= 0; }
// Is the drawing that did not succeed worth repeating? A photo only while it is there, the welcome page only while there is no photo. The notice not at all: perhaps the
// photo can be read now. Nor the first one of a new round if the old round has got new photos since: they come first. Nor any if there is a new order since.
static bool repeat(const show_t *w)
{
    uint32_t id = w->st->glass.flight;
    st_how_t how = w->st->glass.how;
    if (id == SHOWN_NOTICE || how == HOW_ONCE || (how == HOW_FIRST && st_open(w->st))) return false;
    return id && (st_is_photo(id) ? here(w, id) : id != SHOWN_WELCOME || !w->st->count);
}

bool show_gave_up(const show_t *w) { return !w->once && show_stuck(&w->st->glass) >= SHOW_STUCK_MAX; }

void show_settle(show_t *w)
{
    const store_t *s = w->st;
    const st_glass_t *g = &s->glass;
    if (!s->ready || w->running) return;
    if (w->orders != s->orders) w->steps = 1;    // a new order: whatever has been asked for before, it begins with its first photo
    if (w->waits && !st_blocked(s)) { w->waits = 0; w->not_before = w->now; }               // photos have been sent, deleted or sorted, and now one can come: the pause was for those that cannot be read
    if (w->rq == RQ_PHOTO && !here(w, w->id)) w->rq = RQ_NONE;
    if (w->rq == RQ_AGAIN && (g->draw == DRAW_IDLE || !repeat(w))) w->rq = RQ_NONE;
    if (w->rq == RQ_WELCOME && s->count) w->rq = RQ_NONE;
    if (show_gave_up(w) && !w->asked) w->rq = RQ_NONE;
    if (w->rq != RQ_NONE || show_gave_up(w)) return;
    if (g->draw != DRAW_IDLE && repeat(w)) want(w, RQ_AGAIN, false);
    else if (g->draw != DRAW_IDLE || g->replace || !g->shown || g->shown == SHOWN_NOTICE || (st_is_photo(g->shown) && !here(w, g->shown))) want(w, s->count ? RQ_NEXT : RQ_WELCOME, false);
    else if (s->due && s->count) want(w, RQ_NEXT, false);
}

void show_next(show_t *w, bool button)
{
    const st_glass_t *g = &w->st->glass;
    if (!w->st->ready) return;                   // the photos are there, only unreadable just now: leave the screen alone
    if (!button && (w->rq != RQ_NONE || show_gave_up(w))) return;      // a planned change: something is about to be drawn anyway, or nothing by itself any more
    if (!w->st->count) { if (g->shown != SHOWN_WELCOME) want(w, RQ_WELCOME, button); return; }
    if (button && w->rq == RQ_NONE && !w->running && g->shown == SHOWN_INFO && here(w, g->photo)) { want(w, RQ_PHOTO, true); w->id = g->photo; w->back = true; return; }
    int before = w->rq == RQ_NEXT && w->asked && w->orders == w->st->orders ? w->steps : 0;       // presses add up. What the frame wanted by itself is not one more step
    want(w, RQ_NEXT, button);
    w->steps += before;
}

void show_back(show_t *w)
{
    if (!w->st->ready || !w->st->count) return;
    if (w->st->glass.shown == SHOWN_INFO && !w->running) { show_next(w, true); return; }
    want(w, RQ_BACK, true);
}

void show_photo(show_t *w, uint32_t id) { want(w, RQ_PHOTO, true); w->id = id; }
void show_info(show_t *w) { want(w, RQ_INFO, true); }

uint32_t show_pending(const show_t *w)
{
    switch (w->rq) {
    case RQ_NONE: return 0;
    case RQ_NEXT: return st_peek(w->st, w->steps);
    case RQ_BACK: return st_back(w->st);
    case RQ_PHOTO: return w->id;
    case RQ_INFO: return SHOWN_INFO;
    case RQ_WELCOME: return SHOWN_WELCOME;
    case RQ_AGAIN: return w->st->glass.flight;
    }
    return 0;
}

static bool readable(show_t *w, uint32_t id, uint8_t *frame)
{
    for (int i = 0; i < SHOW_READS; i++) if (st_read_checked(w->st, id, frame) == ST_OK) return true;
    return false;
}

// Counts the photos missed in this search, if there are any
static void count(show_t *w)
{
    if (st_count_misses(w->st, w->clock - w->missed >= SHOW_OCCASION_US)) w->missed = w->clock;
}

static pick_t pick_next(show_t *w, uint8_t *frame, uint32_t *id, int tried)
{
    store_t *s = w->st;
    const st_glass_t *g = &s->glass;
    if (!w->looking) { st_search(s); w->looking = true; }
    for (; (*id = st_next(s, w->steps)); tried++) {
        if (tried >= SHOW_READS_MOST / SHOW_READS) return PICK_WAIT;
        if (readable(w, *id, frame)) return PICK_DRAW;
        st_missed(s, *id);
    }
    w->looking = false;
    bool waits = st_waits(s), mess = g->replace || g->draw != DRAW_IDLE || !g->shown;       // mess: what is on the screen has to go, or nobody knows what it is
    count(w);
    st_overdue(s, waits);
    if (!waits) { w->rq = RQ_NONE; return PICK_NOTHING; }                                  // the photo on the screen is the only one
    if (mess || (g->shown != SHOWN_NOTICE && (w->asked || st_occasions(s, st_blocked(s)) >= ST_MISSES))) { *id = SHOWN_NOTICE; return PICK_DRAW; }
    w->steps = 1;
    w->asked = false;                            // from now on the frame tries by itself
    return PICK_LATER;
}

pick_t show_pick(show_t *w, uint8_t *frame, uint32_t *id, st_how_t *how)
{
    store_t *s = w->st;
    st_glass_t *g = &s->glass;
    int tried = 0;
    if (!s->ready || s->suspect) return PICK_WAIT;
    if ((int32_t)(w->not_before - w->now) > 0) w->now = w->not_before;       // that time has come, otherwise nobody would call
    show_settle(w);
    *how = HOW_SHOW;
    *id = 0;
    switch (w->rq) {
    case RQ_NONE: return PICK_NOTHING;
    case RQ_INFO: *id = SHOWN_INFO; return PICK_DRAW;
    case RQ_WELCOME: *id = SHOWN_WELCOME; return PICK_DRAW;
    case RQ_AGAIN:
        if (!st_is_photo(g->flight) || readable(w, g->flight, frame)) { *id = g->flight; *how = g->how; return PICK_DRAW; }
        want(w, RQ_NEXT, w->asked);              // it cannot be read any more: a miss like any other, and the search for the next one has begun with it
        st_missed(s, g->flight);
        w->looking = true;
        tried++;
        break;
    case RQ_BACK: case RQ_PHOTO:
        *id = w->rq == RQ_BACK ? st_back(s) : w->id;
        if (w->rq == RQ_BACK || w->back) *how = HOW_BACK;
        if (*id && (*id != g->shown || w->force) && readable(w, *id, frame)) return PICK_DRAW;
        w->rq = RQ_NONE;                         // it is there already, or cannot be read; if the screen still needs something:
        show_settle(w);
        return w->rq == RQ_NONE ? PICK_NOTHING : PICK_WAIT;
    case RQ_NEXT: break;
    }
    if (s->count) return pick_next(w, frame, id, tried);
    if (g->shown == SHOWN_WELCOME && !g->replace) { w->rq = RQ_NONE; return PICK_NOTHING; }
    *id = SHOWN_WELCOME;
    return PICK_DRAW;
}

static void failed(show_t *w, uint32_t now_ms, bool host)
{
    if (w->failures < 255) w->failures++;
    w->not_before = now_ms + (!host ? 0 : w->failures < 2 ? 5000 : w->failures < 4 ? 30000 : 600000);
}

bool show_begin(show_t *w, uint32_t id, st_how_t how, uint32_t now_ms, bool host)
{
    w->now = now_ms;
    count(w);                                    // recorded together with this drawing
    if (st_draw_begin(w->st, id, how) != ST_OK) { failed(w, now_ms, host); return false; }     // the request stays
    w->rq = RQ_NONE;
    w->looking = w->asked = w->once = false;
    w->running = true;
    w->over = false;
    w->flight = id;
    w->no = w->st->glass.no;
    w->waits = 0;
    return true;
}

bool show_time(show_t *w, uint32_t now_ms, uint64_t clock_us)
{
    w->now = now_ms;
    w->clock = clock_us;
    if (w->missed > clock_us) w->missed = 0;     // that clock has begun anew
    if ((int32_t)(now_ms - w->not_before) < 0) return false;
    w->not_before = now_ms;                      // moves along, or it would seem to lie ahead again after 24 days at a computer that never sleeps
    return true;
}

void show_drop(show_t *w) { w->rq = RQ_NONE; w->asked = false; }

void show_later(show_t *w, uint32_t now_ms, bool host)
{
    w->now = now_ms;
    w->not_before = now_ms + (!host ? 0 : !w->waits ? 60000 : w->waits < 2 ? 300000 : 900000);
    if (w->waits < 255) w->waits++;
}

void show_unplugged(show_t *w, uint32_t now_ms)
{
    w->now = w->not_before = now_ms;
    w->waits = 0;
    if (w->failures >= SHOW_TRIES) w->failures = SHOW_TRIES - 1;
}

void show_ended(show_t *w, bool ok) { w->over = true; w->ok = ok; }

bool show_record(show_t *w, uint32_t now_ms, bool host)
{
    if (!w->running || !w->over) return true;
    const st_glass_t *g = &w->st->glass;
    w->now = now_ms;
    if (!w->st->ready || w->st->suspect) return false;                       // mounted again by the caller, then once more
    if (g->draw == DRAW_RUNNING) {
        bool this_one = g->flight == w->flight && g->no == w->no;
        if (this_one ? st_draw_end(w->st, w->ok) : st_draw_cut(w->st, CUT_RESTART)) return false;
        w->ok &= this_one;
    } else if (st_settle(w->st)) return false;   // it has been recorded, although an error was reported. But only when that is settled will every later start find it
    w->running = w->over = false;
    if (w->ok) { w->failures = 0; w->not_before = now_ms; } else failed(w, now_ms, host);
    show_settle(w);
    return true;
}

bool show_wants(const show_t *w)
{
    const store_t *s = w->st;
    const st_glass_t *g = &s->glass;
    if (!s->ready || s->suspect || w->running) return true;
    return !show_gave_up(w) && (s->due || g->draw != DRAW_IDLE || g->replace || !g->shown || g->shown == SHOWN_NOTICE);
}
