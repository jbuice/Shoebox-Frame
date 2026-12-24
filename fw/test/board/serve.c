// SPDX-License-Identifier: MIT
// The simulated board as a frame at a USB port: tests/simulated.py lets the device tests talk to it instead of the real one. Its time only passes when
// somebody waits. Requests at descriptor 0: a letter, u32 a, u32 b, for 'w' then a bytes. Answers at descriptor 1: u64 time in microseconds, u32 value,
// u32 length, that many bytes. While the frame is awake the process of this start answers, while it sleeps the one that started them all.
//   s a    a microseconds pass            p      is the port there? (its number: another one after each start)      w a ..  send a bytes, b = port
//   r a b  read from port b, up to a microseconds until something comes          l a b  DTR, RTS                   f a b   b bytes of the flash from a
//   k a b  the button: down in a microseconds for b                            c a b  cable: 0 out, 1 computer, 2 hub, 3 charger, from now on
//   x a b  in a microseconds this waking period ends like b (END_* in world.h: 5 = the battery is out for a moment)
//   e a b  how often each of b sectors from number a on has been erased (u32 each). The value: how often the panel has begun to draw. tests/erases.py
// With WORLD=FILE in the environment the frame is left in FILE at the end. If FILE is there already, that frame goes on, and it has just been given this program. SAID=FILE: the last INFO of the version before,
// as the page has it when it installs an update: then it has got the installer's note as well.
// With the real loader (loader.h) it is what the loader finds in the flash that goes on: after a reset, with START=power after a power cut, with START=chosen right after the loader has chosen. Exit code 3:
// it has chosen a program that this one here cannot play; the last line of the log says which half, and when. FILE.erased: the sectors that somebody else has erased meanwhile (u32 each). tests/whole_life.sh
#define BOARD_ITSELF
#include "story.h"
#include "../../main/proto_core.h"
#include <unistd.h>

typedef struct { bool open; uint8_t op; uint32_t a, b; uint64_t until; } ask_t;
#define Q ((ask_t *)(void *)W->own)
static uint8_t data[1 << 16];
static int to = 1;

static bool get(void *b, size_t n) { for (size_t o = 0; o < n;) { ssize_t k = read(0, (uint8_t *)b + o, n - o); if (k <= 0) return false; o += (size_t)k; } return true; }
static void put(const void *b, size_t n) { for (size_t o = 0; o < n;) { ssize_t k = write(to, (const uint8_t *)b + o, n - o); if (k <= 0) _exit(0); o += (size_t)k; } }
static void done(uint32_t value, const void *b, uint32_t n)
{
    uint8_t h[16]; uint64_t t = W->now; memcpy(h, &t, 8); wr32(h + 8, value); wr32(h + 12, n);
    put(h, 16); put(b, n); Q->open = false;
}
static bool next(void)
{
    uint8_t h[9];
    if (Q->open) return true;
    if (!get(h, 9)) return false;
    Q->open = true; Q->op = h[0]; Q->a = rd32(h + 1); Q->b = rd32(h + 5); Q->until = W->now + (Q->op == 's' || Q->op == 'r' ? Q->a : 0);
    return Q->op != 'w' || (Q->a <= sizeof data && get(data, Q->a));
}
static uint32_t port(void) { return connected() ? (uint32_t)W->starts + 1 : 0; }
static bool any(void)                 // what does not depend on whether the frame is awake
{
    switch (Q->op) {
    case 'f': done(0, W->flash + Q->a, Q->b); return true;
    case 'k': press(W->now + Q->a, Q->b); done(0, NULL, 0); return true;
    case 'c': W->cables = 0; if (Q->a) plug(W->now, UINT64_MAX, (int)Q->a); done(0, NULL, 0); return true;
    case 'e': { uint32_t d = W->sleeping ? 0 : W->draws; for (int i = 0; i < W->starts; i++) d += W->start[i].draws; done(d, W->wear + Q->a, 4 * Q->b); return true; }
    case 'x': W->strike[0].at = W->now + Q->a; W->strike[0].end = (int)Q->b; W->strikes = Q->b ? 1 : 0; done(0, NULL, 0); return true;
    }
    return false;
}
static void awake(void)
{
    for (;;) {
        if (!next()) { Q->until = W->now; leave_now(); }
        if (any()) continue;
        switch (Q->op) {
        case 's': while (W->now < Q->until) pause_us(Q->until - W->now); done(0, NULL, 0); break;
        case 'p': done(port(), NULL, 0); break;
        case 'w': if (port() && port() == Q->b) { line_send(data, Q->a); done(1, NULL, 0); } else done(0, NULL, 0); break;
        case 'r':
            while (port() == Q->b && Q->b && !W->line_n && W->now < Q->until) line_wait(Q->until);
            if (!Q->b || port() != Q->b) { done(0, NULL, 0); break; }
            done(1, W->line, W->line_n); W->line_n = 0; break;
        case 'l': if (!Q->a && Q->b) { done(0, NULL, 0); hard_reset_now(); } done(0, NULL, 0); break;
        default: Q->until = W->now; leave_now();
        }
    }
}
static bool asleep(uint64_t wake)
{
    if (!next()) { Q->until = W->now; W->now = W->until; return false; }
    if (any()) return true;
    if (Q->op == 's' || Q->op == 'r') {
        if (Q->op == 'r') Q->until = W->now;                          // the port has gone
        if (Q->until > wake) { W->now = wake; return false; }
        W->now = Q->until;
    }
    done(0, NULL, 0); return true;
}
#ifdef BOARD_LOADER
static void erased(const char *world)     // no cell in there is between 0 and 1 any more
{
    char name[300]; uint32_t s; snprintf(name, sizeof name, "%s.erased", world); FILE *f = fopen(name, "rb");
    while (f && fread(&s, 4, 1, f) == 1) for (size_t k = 0; k < sizeof W->weak / sizeof W->weak[0]; k++) if (W->weak[k].n && W->weak[k].at / 4096 == s) W->weak[k].n = 0;
    if (f) fclose(f);
}
#endif
int main(int n, char **v)
{
    const char *world = getenv("WORLD"); FILE *f = world ? fopen(world, "rb") : NULL;
    world_new();
    if (f) {
        if (fread(W, sizeof *W, 1, f) != 1) { fprintf(stderr, "%s is not a frame\n", world); return 1; }
        fclose(f); W->stub = NULL; Q->open = false; W->ota = ESP_OTA_IMG_PENDING_VERIFY; W->sleeping = false; W->reason = ESP_RST_USB; W->causes = 0; W->strikes = 0;
#ifdef BOARD_LOADER
        const char *start = getenv("START"); W->ota = ESP_OTA_IMG_VALID; if (!start || strcmp(start, "chosen")) W->chosen = false; if (start && !strcmp(start, "power")) power_on();      // the state is in the flash
        erased(world);
#endif
        const char *said = getenv("SAID"); FILE *i = said ? fopen(said, "rb") : NULL; uint8_t told[104];
        if (said) {
            answer_len = i ? (int)fread(answer, 1, sizeof answer, i) : 0; if (i) fclose(i);
            settings_told(told);
            if (*W->error || !install_update((uint32_t)number("records"), (uint32_t)number("photos"), (uint32_t)number("erasing"), told)) { fprintf(stderr, "the installer refuses the update: %s\n", W->error); return 1; }
        }
    }
    W->verbose = n > 1 && !strcmp(v[1], "-v"); W->most = 2990;
    to = dup(1); dup2(2, 1);                                         // what the frame says goes to the other output
    W->cables = 0; plug(W->now, UINT64_MAX, COMPUTER); outside = awake; outside_asleep = asleep;
    run(1000 * DAY);
    if (*W->error) { fprintf(stderr, "THE SIMULATED BOARD: %s\n", W->error); return 1; }
    const bool other = W->starts && W->start[W->starts - 1].end == END_OTHER;
    if (other) fprintf(stderr, "\nthe loader has chosen half %d at %llu\n", W->half, (unsigned long long)W->now); else W->now = Q->until;      // when the last request came
    if (world && (!(f = fopen(world, "wb")) || fwrite(W, sizeof *W, 1, f) != 1 || fclose(f))) { fprintf(stderr, "cannot write %s\n", world); return 1; }
    return other ? 3 : 0;
}
