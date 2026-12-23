// SPDX-License-Identifier: MIT
#include "../main/guard_core.h"
#include "../main/power_core.h"
#include <assert.h>
#include <stdio.h>

int main(void)
{
    guard_result_t r = { 0 };
    for (int i = 1; i <= GUARD_LIMIT; i++) { r = guard_decide(r.count, BOOT_CRASH, false); assert(r.safe == (i == GUARD_LIMIT)); }
    assert(guard_decide(r.count, BOOT_NORMAL, false).safe);            // a USB reset does not leave safe mode
    r = guard_decide(r.count, BOOT_POWER_ON, false);                   // power cycle: one attempt
    assert(!r.safe && guard_decide(r.count, BOOT_CRASH, false).safe);
    r = guard_decide(9, BOOT_NORMAL, true);                            // new firmware starts clean
    assert(!r.safe && r.count == 0);
    assert(guard_decide(255, BOOT_CRASH, false).count == 255);
    assert(guard_decide(0, BOOT_NORMAL, false).count == 0);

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

    // an update is confirmed only when everything needed for repairing it works
    health_t h = { true, true, true, true };
    assert(update_decide(h, 0, false) == UPDATE_WAIT && update_decide(h, TRIAL_MIN_MS, false) == UPDATE_KEEP && update_decide(h, 0, true) == UPDATE_KEEP);
    for (int i = 0; i < 4; i++) {
        health_t b = { i != 0, i != 1, i != 2, i != 3 };
        assert(update_decide(b, 2000, false) == UPDATE_WAIT && update_decide(b, 10001, false) == UPDATE_GO_BACK && update_decide(b, 100, true) == UPDATE_GO_BACK);
    }
    puts("rules ok");
}
