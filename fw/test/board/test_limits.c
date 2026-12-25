// SPDX-License-Identifier: MIT
// What this firmware does not promise, on the simulated board. docs/REPORT.md names these limits under "Known limits", and its numbers have to come from somewhere. Nothing here fails because a limit
// is there; it fails if what follows after it is not as usual again, or if it reaches further than the report says. usage: limits [-v] [STORY ...]
#include "story.h"

// The button has a bad contact, and the cable leads to a computer that is switched off, or to a hub without power. How long the frame is awake then is limited (test_promises.c, bad_contact and dead_hub). But do the
// planned pictures still come? Each time that it wakes up it may have to wait for that computer, and the allowance for that is soon used up
static void planned(int part)
{
    static const struct { uint32_t every, closed; } HOW[] = { { 350000, 50000 }, { 70000, 20000 }, { 1100000, 100000 }, { 10 * SEC, 200000 }, { 30 * SEC, 3 * SEC } };
    computer = NULL; begin(8, "interval=3600"); W->most = 39900; plug(ALONE + 60 * SEC, HOUR + DAY, HUB);
    W->contact_from = HOUR; W->contact_to = HOUR + DAY; W->contact_every = HOW[part].every; W->contact_for = HOW[part].closed; run(HOUR + DAY + 12 * HOUR); sound();
    const sum_t a = sum(HOUR, HOUR + DAY); const int after = pictures(HOUR + DAY, HOUR + DAY + 12 * HOUR);
    SAID("  the contact closes every %5.2f s for %4.2f s, at a dead hub, a picture every hour: %3d pictures on that day, by the plan or by the contact; awake for %5.0f s\n", HOW[part].every / 1e6, HOW[part].closed / 1e6, a.draws, a.awake);
    EXPECT(after >= 11 && after <= 13, "%d pictures in the twelve hours after it", after);
}

// From which moment on is a start counted that comes to grief? Only then a row of them ends in a rest. As long as the memory for that stays it is from the first one on (test_wake.c, any_moment). But if the supply is gone altogether, that
// memory is gone as well, and nobody can count but the photo memory: right before the panel is let out of its reset. What ends sooner than that begins at once again, for as long as the reason lasts
static void counted(int part)
{
    static const struct { const char *what; int end, from; } HOW[] = { { "it crashes", END_CRASH, 0 }, { "the supply breaks down for a moment", END_DIP, 0 }, { "nothing is left of the supply", END_CUT, 160 } };
    static const int MS[] = { 2, 5, 8, 10, 15, 25, 50, 100, 130, 160, 200, 300 }; const uint64_t t = ALONE + 60 * SEC;
    computer = NULL; begin(3, "interval=3600"); run(t); sound(); world_keep(10); W->crash_end = HOW[part].end; SAID("  a picture is due, and in each start %s after\n   ", HOW[part].what);
    for (unsigned i = 0; i < sizeof MS / sizeof *MS; i++) {
        world_back(); const int before = W->starts; W->most = before + 60; W->crash_end = HOW[part].end; W->crash_after = (uint64_t)MS[i] * 1000; W->crash_from = t; W->crash_to = t + 6 * HOUR; run(W->crash_to);
        const bool again = *W->error; const int n = W->starts - before; SAID("%s %d ms: ", i ? "," : "", MS[i]); if (again) SAID("again and again"); else SAID("%d starts in six hours", n);
        EXPECT(!again || MS[i] < HOW[part].from, "%s %d ms after each start, and it starts again and again", HOW[part].what, MS[i]); EXPECT(again || n <= 20, "%d starts in six hours", n);
    }
    SAID("\n");
}
static const story_t STORY[] = { TOLD(planned, 5), TOLD(counted, 3) };
int main(int n, char **v) { return tell(n, v, STORY, (int)(sizeof STORY / sizeof STORY[0])); }
