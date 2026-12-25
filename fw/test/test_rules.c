// SPDX-License-Identifier: MIT
#include "../main/guard_core.h"
#include "../main/power_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

// An update is kept only after half a second in which every look was good, at least ten of them and never more than 250 ms apart; then the storage has to prove itself; then one more good
// look decides. And not later than after ten seconds. Here all looks are kept, and for each of them it is worked out anew from the whole list what may have been answered
typedef struct { uint32_t ms; bool good, proof; } look_t;       // proof: after this look the storage has proven itself, `ms` later is the next field
static look_t L[4000];
static int looks;
static update_t expected(uint32_t proven_ms)       // for the last look; proven_ms: when the proof after an earlier one was over, 0 = there was none
{
    const look_t *now = &L[looks - 1];
    if (now->ms > 10000) return UPDATE_GO_BACK;
    if (!now->good) return UPDATE_WAIT;
    int first = looks - 1;                         // of the good ones in a row
    bool proven = false;
    while (first > 0) {
        const uint32_t from = L[first - 1].proof ? proven_ms : L[first - 1].ms;                  // a proof takes its time, and nobody can look meanwhile
        if (!L[first - 1].good || L[first].ms - from > 250) break;
        proven |= L[--first].proof;
    }
    return looks - first < 10 || now->ms - L[first].ms < 500 ? UPDATE_WAIT : proven ? UPDATE_KEEP : UPDATE_PROVE;
}
static uint32_t dice(uint32_t n) { static uint32_t x = 1; x = x * 1103515245u + 12345u; return (x >> 8) % n; }
static void trials(void)
{
    long kept = 0, back = 0;
    for (int run = 0; run < 20000; run++) {
        trial_t t = { 0 };
        uint32_t ms = dice(1000), proven_ms = 0;
        const uint32_t step = 5 + dice(120), bad = dice(3) ? 1 + dice(dice(2) ? 9 : 60) : 0, slow = dice(3) ? 0 : 1 + dice(60);
        for (looks = 0;;) {
            assert(looks < (int)(sizeof L / sizeof *L));
            L[looks++] = (look_t){ .ms = ms, .good = !(bad && !dice(bad + 1)) };
            const update_t is = update_decide(&t, L[looks - 1].good, ms);
            assert(is == expected(proven_ms));
            if (is == UPDATE_KEEP || is == UPDATE_GO_BACK) { if (is == UPDATE_KEEP) kept++; else back++; break; }
            if (is == UPDATE_PROVE) {
                ms += dice(600);
                if (dice(4)) { L[looks - 1].proof = true; update_proven(&t, proven_ms = ms); } else t = (trial_t){ 0 }, L[looks - 1].good = false;       // it does not work: everything once more
            }
            ms += slow && !dice(slow) ? 200 + dice(slow > 50 ? 9800 : 120) : step;
        }
    }
    if (kept < 2000 || back < 2000) { printf("%ld kept, %ld went back: that is no test\n", kept, back); exit(1); }
    // The edges, by hand
    trial_t t = { 0 };
    uint32_t ms = 300;
    for (; ms < 800; ms += 20) assert(update_decide(&t, true, ms) == UPDATE_WAIT);
    assert(update_decide(&t, true, 800) == UPDATE_PROVE);
    update_proven(&t, 950);
    trial_t u = t;
    assert(update_decide(&u, true, 1200) == UPDATE_KEEP);                                         // 250 ms after the proof
    u = t; assert(update_decide(&u, true, 1201) == UPDATE_WAIT);                                  // later than that: from the beginning
    u = t; assert(update_decide(&u, false, 960) == UPDATE_WAIT && update_decide(&u, true, 980) == UPDATE_WAIT);
    u = t; u.last_ms = 9990; assert(update_decide(&u, true, 10001) == UPDATE_GO_BACK);            // good, proven, and too late
    u = t; u.last_ms = 9990; assert(update_decide(&u, true, 10000) == UPDATE_KEEP);
    t = (trial_t){ 0 };
    for (ms = 300; ms < 10000; ms += 250) assert(update_decide(&t, true, ms) == (ms < 300 + 9 * 250 ? UPDATE_WAIT : UPDATE_PROVE));       // few looks: ten are needed
}

// The copy of the count that the settings have (guard_note, guard_calm). Whatever makes the count go up and down, a bad contact or a reason that comes and goes: as long as the memory stays that outlives restarts it is saved four
// times in any 24 hours at most. Each time that this memory is lost makes that five more; but if it is lost again and again, sooner than after 50 minutes, the copy only goes up, and that ends at 20. And it is as good as the count
// itself for what it is there for: after a loss of that memory a row of crashes is still one
static void notes(void)
{
    for (int lost = 0; lost < 2; lost++) for (int was = 0; was < 256; was++) for (int count = 0; count < 256; count++) {
        const int now = guard_note((uint8_t)count, (uint8_t)was, lost, false), calm = guard_note((uint8_t)count, (uint8_t)was, lost, true);
        assert(now == was || (now > was && now <= (lost ? GUARD_NOTED_MOST : GUARD_LIMIT) && (lost || now > 1)));      // without a calm time it only goes up, and only so far
        assert(calm == now || (!calm && !count && was > 1));
    }
    enum { NEVER_LOST, AGAIN_AND_AGAIN, NOW_AND_THEN, DAY_S = 24 * 3600 };
    for (int how = 0; how < 3; how++) {
        uint64_t now = 0, us = 0, at = 0, saved[5] = { 0 }; long n = 0, since = 0, most = 0; uint8_t is = 0, count = 0; bool lost = true; int seen = 0;      // us, lost: what guard.c keeps in S. at, since: the last loss, and so many savings from then on
        for (long i = 0; i < 2000000; i++) {
            const uint32_t step = dice(60) ? dice(30) : dice(2 * DAY_S);
            now += how == AGAIN_AND_AGAIN ? step % 2999 : step; count = !dice(30) ? 0 : !dice(30) ? (uint8_t)dice(30) : count < 255 ? count + 1 : count;
            const bool loses = how == AGAIN_AND_AGAIN || (how == NOW_AND_THEN && !dice(200)); if (loses) { us = at = now; lost = true; since = 0; }
            const uint8_t next = guard_note(count, is, loses, guard_calm((now - us) * 1000000, lost));
            if (next == is) continue;
            is = next; us = now; lost = loses; n++; since++;
            for (int k = 4; k; k--) saved[k] = saved[k - 1];
            saved[0] = now; int day = 0; while (day < n && day < 5 && now - saved[day] < DAY_S) day++;
            if (day > seen) seen = day;
            if (now - at < DAY_S && since > most) most = since;
            assert(since <= 5 + 4 * (long)((now - at) / DAY_S));                // from one loss to the next one
        }
        if (how == NEVER_LOST) assert(seen == 4); else if (how == AGAIN_AND_AGAIN) assert(n == GUARD_NOTED_MOST && is == GUARD_NOTED_MOST); else assert(most == 5);
    }
    for (int lost = 0; lost < 2; lost++) for (int count = 1, is = 0; count < 40; count++) {        // one row of crashes: what is counted after it if nothing is left but the settings?
        is = guard_note((uint8_t)count, (uint8_t)is, lost, false); const guard_result_t r = guard_decide((uint8_t)is, BOOT_CRASH);
        assert(r.safe == (count >= GUARD_LIMIT - 1) && r.count == 1 + (lost ? count < GUARD_NOTED_MOST ? count : GUARD_NOTED_MOST : count < 2 ? 0 : count < GUARD_LIMIT ? count : GUARD_LIMIT));
    }
}

int main(void)
{
    guard_result_t r = { 0 };
    for (int i = 1; i <= GUARD_LIMIT; i++) { r = guard_decide(r.count, BOOT_CRASH); assert(r.safe == (i == GUARD_LIMIT)); }
    assert(guard_decide(r.count, BOOT_NORMAL).safe);                   // a USB reset does not leave safe mode
    r = guard_decide(r.count, BOOT_POWER_ON);                          // power cycle, or a press: one attempt
    assert(!r.safe && guard_decide(r.count, BOOT_CRASH).safe);
    assert(guard_decide(255, BOOT_CRASH).count == 255);
    assert(guard_decide(0, BOOT_NORMAL).count == 0);
    // a panel that never comes back: however often, this alone does not lead to safe mode, but it does not hide other crashes either
    r = (guard_result_t){ 0 };
    for (int i = 0; i < 20; i++) { r = guard_decide(r.count, BOOT_DRAWING); assert(!r.safe && r.count <= GUARD_LIMIT - 1); }
    assert(guard_decide(r.count, BOOT_CRASH).safe && guard_decide(GUARD_LIMIT, BOOT_DRAWING).safe);
    // S3: time alone proves nothing on battery. At a computer it has to be longer than whatever may hang, and no picture change may be open
    for (uint32_t t = 0; t < 1000000; t += 1000) assert(!guard_proven(false, false, t, false) && !guard_proven(false, true, t, true));
    assert(guard_proven(true, false, 0, false) && !guard_proven(false, true, GUARD_PROOF_MS - 1, false) && guard_proven(false, true, GUARD_PROOF_MS, false));

    int last = 0;
    for (int mv = 2800; mv <= 4400; mv++) { int p = batt_percent(mv); assert(p >= last && p <= 100); last = p; }
    assert(batt_percent(-1) == -1 && batt_percent(3300) == 0 && last == 100);

    bool lock = false;
    assert(power_may_refresh(3400, false, 0, &lock) && !lock);
    assert(!power_may_refresh(BATT_CRITICAL_MV - 1, false, 0, &lock) && lock);
    assert(!power_may_refresh(3400, false, 0, &lock) && lock);         // bounces back a little: stays locked
    assert(!power_may_refresh(-1, false, 0, &lock));
    assert(power_may_refresh(BATT_RESUME_MV, false, 0, &lock) && !lock);
    assert(!power_may_refresh(-1, false, 0, &lock) && !lock);          // unknown is never good enough on battery ...
    assert(power_may_refresh(4000, false, 0, &lock));                  // ... and does not lock the frame either
    assert(!power_may_refresh(3600, false, 2, &lock));                 // power dipped during refreshes: needs more charge
    assert(power_may_refresh(3750, false, 2, &lock));
    lock = true;
    assert(power_may_refresh(3000, true, 9, &lock) && !lock);          // on USB always

    // waiting for a computer: only with evidence, and never for long
    assert(!host_wait(false, false, 0, 0) && !host_wait(false, true, 0, 0));
    assert(host_wait(true, false, HOST_WAIT_MS - 1, 9999) && !host_wait(true, false, HOST_WAIT_MS, 0));
    assert(host_wait(true, true, 99999, HOST_LOST_MS - 1) && !host_wait(true, true, 99999, HOST_LOST_MS));

    trials();
    notes();
    puts("rules ok");
}
