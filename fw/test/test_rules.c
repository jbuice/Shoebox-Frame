// SPDX-License-Identifier: MIT
#include "../main/guard_core.h"
#include "../main/power_core.h"
#include <assert.h>
#include <stdio.h>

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

    // an update is confirmed only when everything needed for repairing it has worked for half a second without a break
    health_t h = { true, true, true, true };
    trial_t t = { 0 };
    uint32_t ms = 0;
    for (; update_decide(&t, h, ms) == UPDATE_WAIT; ms += 20) assert(ms < TRIAL_MIN_MS + 20);
    assert(ms >= TRIAL_MIN_MS && update_decide(&t, h, ms) == UPDATE_KEEP);
    t = (trial_t){ 0 };                                                // one look and then a long silence is not half a second of health
    assert(update_decide(&t, h, 100) == UPDATE_WAIT && update_decide(&t, h, 5000) == UPDATE_WAIT);
    for (int i = 0; i < 4; i++) {
        health_t b = { i != 0, i != 1, i != 2, i != 3 };
        t = (trial_t){ 0 };
        for (ms = 0; ms <= TRIAL_MAX_MS; ms += 20) assert(update_decide(&t, b, ms) == UPDATE_WAIT);
        assert(update_decide(&t, b, ms) == UPDATE_GO_BACK);
        t = (trial_t){ 0 };                                            // it works now and then: never long enough
        for (ms = 0; ms <= TRIAL_MAX_MS; ms += 20) assert(update_decide(&t, ms % 400 ? h : b, ms) == UPDATE_WAIT);
        assert(update_decide(&t, b, ms) == UPDATE_GO_BACK);
        t = (trial_t){ 0 };                                            // it recovers in time
        for (ms = 0; ms < 5000; ms += 20) assert(update_decide(&t, b, ms) == UPDATE_WAIT);
        for (; ms < 5000 + TRIAL_MIN_MS; ms += 20) assert(update_decide(&t, h, ms) == UPDATE_WAIT);
        assert(update_decide(&t, h, ms) == UPDATE_KEEP);
    }
    puts("rules ok");
}
