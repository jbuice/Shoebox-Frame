// SPDX-License-Identifier: MIT
// The whole firmware on a simulated board. Compiled in are the real files of fw/main and the real settings storage of ESP-IDF (nvs); simulated are
// the chip's functions below that, the tasks, the time, the panel, the flash chip, the button, the cable and a computer.
//
// Every start of the chip is a process of its own (fork), so that nothing survives but flash, RTC memory, the last watchdog and the panel, which live in shared memory.
// Time is counted, not waited for: it passes only when all tasks wait, or when something is done that takes long on the real frame (erasing, transfers).
// Times of flash and panel are the ones measured on the test unit. Not simulated: how long the processor needs for calculations (about 0.1 s per picture),
// interrupts, and that one task can interrupt another at any place.
#undef _FORTIFY_SOURCE       // the checked longjmp refuses to change to another stack
#define BOARD_ITSELF
#include "world.h"
#include "../../main/board.h"
#include "../../main/proto_core.h"
#include <errno.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <setjmp.h>
#include <ucontext.h>
#include <unistd.h>

world_t *W;
extern char __start_rtc_data[], __stop_rtc_data[], __start_rtc_noinit[], __stop_rtc_noinit[];
void app_main(void);
#define NEVER UINT64_MAX
#define V14 (FW_VERSION[0] > '1' || FW_VERSION[2] >= '4')         // from this version on the frame needs what the installer leaves there

// ---- one start and its end ----

static void wrong(const char *what) { if (!*W->error) snprintf(W->error, sizeof W->error, "%s (%.1f s after the beginning, %.3f s after the start)", what, W->now / 1e6, (W->now - W->boot) / 1e6); }
static void end_of_start(int end) __attribute__((noreturn));
static void panel_until(uint64_t t);
static void panel_reset(int level);
static int64_t ahead(void) { return (int64_t)(W->now - W->boot) * W->ppm / 1000000; }      // the slow clock of the crystal, in this start
static uint64_t light_from;              // in light sleep since then, 0 = not
static void end_of_start(int end)
{
    panel_until(W->now);
    if (end == END_RESET && W->visit) { panel_reset(0); panel_reset(1); }
    int64_t a = ahead(); W->power -= (uint64_t)a; if (end == END_SLEEP || end == END_RESTART) W->clock -= a;      // it stays ahead. Then ESP-IDF puts the system clock right, after a crash it cannot
    memcpy(W->rtc_data, __start_rtc_data, (size_t)(__stop_rtc_data - __start_rtc_data));
    memcpy(W->rtc_noinit, __start_rtc_noinit, (size_t)(__stop_rtc_noinit - __start_rtc_noinit));
    start_t *s = &W->start[W->starts];
    s->end = (uint8_t)end; s->awake = W->now - W->boot; s->light = W->light + (light_from ? W->now - light_from : 0); s->panel = W->panel_on; s->draws = (uint8_t)W->draws; s->erased = W->erased;
    s->host = W->host; s->alone = W->now - W->alone; s->flash = W->flash_us; s->flashes = (uint8_t)W->flashes;
    if (end == END_SLEEP) { s->timer = W->wake_timer; s->button = W->wake_pin; s->alarm = W->last.on && !W->last.stands ? W->last.at : 0; }
    if (++W->starts >= W->most) wrong("it starts again and again");
    fflush(stdout);
    _exit(0);
}

// ---- time and tasks ----

// swapcontext asks the system twice for every change of tasks, and there are millions of them. So it is used only to begin a task.
struct sim_task { ucontext_t c; jmp_buf at; bool begun; void (*fn)(void *); void *arg; const char *name; int prio; uint64_t wake; const void *waits_for; uint32_t notes; bool works, far; };
struct sim_timer { esp_timer_create_args_t a; uint64_t at, every; };
struct sim_queue { int size, cap, n; uint8_t *d; bool taken; };
static struct sim_task T[8], *me;
static struct sim_timer TM[8];
static int nT, nTM;
static jmp_buf scheduler;
static bool wdt_on;
static uint64_t wdt_fed, idle_at;
#define WDT_US (15 * SEC)

static int cable_now(void) { for (int i = 0; i < W->cables; i++) if (W->now >= W->cable[i].from && W->now < W->cable[i].to) return W->cable[i].kind; return NOTHING; }
static uint64_t light_until;
static uint64_t there_after(void) { return W->quick ? W->quick : 900000; }
bool connected(void) { return cable_now() == COMPUTER && W->now - W->boot > there_after() && W->now > light_until + 900000; }
static uint64_t contact_next(uint64_t t, int level)    // like button_next, but only the bad contact
{
    if (!W->contact_every || t >= W->contact_to) return level ? t : NEVER;
    if (t < W->contact_from) return level ? t : W->contact_from;
    const uint64_t in = (t - W->contact_from) % W->contact_every; const bool down = in < W->contact_for;
    if (level) return down ? t + W->contact_for - in : t;
    return down ? t : t + W->contact_every - in < W->contact_to ? t + W->contact_every - in : NEVER;
}
static int button_at(uint64_t t)      // 1 = down
{
    if (contact_next(t, 0) == t) return 1;
    int lo = 0, hi = W->presses;       // sorted by time
    while (lo < hi) { int m = (lo + hi) / 2; if (W->press[m].to <= t) lo = m + 1; else hi = m; }
    return lo < W->presses && t >= W->press[lo].from;
}
static uint64_t press_next(uint64_t t, int level)
{
    for (int i = 0; i < W->presses; i++) {
        if (W->press[i].to <= t) continue;
        if (level) { if (t < W->press[i].from) return t; t = W->press[i].to; } else return W->press[i].from > t ? W->press[i].from : t;
    }
    return level ? t : NEVER;
}
static uint64_t button_next(uint64_t t, int level)     // when will the button be up (1) or down (0) next? The pin is low while it is pressed
{
    if (!level) { const uint64_t a = press_next(t, 0), b = contact_next(t, 0); return a < b ? a : b; }
    for (uint64_t u;; t = u) if ((u = contact_next(press_next(t, 1), 1)) == t) return t;
}

static bool loading;                   // the chip's own loader is running, nothing of ours
static uint64_t drawing_over;          // this start ends then: world_t.drawing_ends
static void pass(uint64_t t)           // time passes until t, or until something ends this start
{
    while (W->now < t) {
        uint64_t stop = t; int end = 0;
        #define EARLIER(at, what) do { uint64_t a_ = (at); if (a_ > W->now && a_ <= stop) { stop = a_; end = what; } } while (0)
        EARLIER(W->until, END_STORY);
        EARLIER(W->cut_at, END_CUT);
        EARLIER(W->reset_at, END_RESET);
        for (int i = 0; i < W->strikes; i++) EARLIER(W->strike[i].at, W->strike[i].end);
        EARLIER(W->early_at, W->early_end);
        EARLIER(drawing_over, W->drawing_ends);
        if (wdt_on) { EARLIER(wdt_fed + WDT_US, END_WATCHDOG); EARLIER(idle_at + WDT_US, END_WATCHDOG); }
        if (W->last.on && !loading) EARLIER(W->last.at, END_LIMIT);
        if (W->crash_after && !loading && W->boot >= W->crash_from && W->boot < W->crash_to) EARLIER(W->boot + W->crash_after, W->crash_end ? W->crash_end : END_CRASH);
        W->now = stop; W->start[W->starts].early = end && stop == W->early_at;
        if (end == END_HANGS) { if (!loading) continue; W->now = W->boot + 9 * SEC; end = END_LIMIT; }      // CONFIG_BOOTLOADER_WDT_TIME_MS
        if (cable_now() == COMPUTER && W->now - W->boot > there_after()) { W->host = true; W->alone = W->now; W->flash_us = 0; }
        if (cable_now() == COMPUTER || cable_now() == HUB) W->start[W->starts].lines = true;
        if (V14 && W->now - W->alone > 725 * SEC) wrong("awake on battery for more than twelve minutes");       // whatever the story is. (Older versions: the stories say what they expect)
        if (W->verbose && end) printf("%12.3f  -- %s\n", W->now / 1e6, (const char *[])END_NAMES[end]);
        if (end) end_of_start(end);
    }
}
static void burn(uint64_t us) { pass(W->now + us); }                                                       // the processor is busy, no other task has its turn
static void wait_for(const void *what, uint64_t until) { me->waits_for = what; me->wake = until; if (!_setjmp(me->at)) _longjmp(scheduler, 1); }
static void work(uint64_t us) { me->works = true; wait_for(NULL, W->now + us); me->works = false; }        // takes long, others run meanwhile
static uint64_t deadline(TickType_t wait) { return wait == portMAX_DELAY ? NEVER : W->now + wait * (W->now >= W->slow_from && W->now < W->slow_to ? 1000ull * (unsigned)W->slow : 1000ull); }
static void ready(const void *what) { for (int i = 0; i < nT; i++) if (T[i].waits_for == what) { T[i].wake = W->now; T[i].waits_for = NULL; } }
void pause_us(uint64_t us) { wait_for(NULL, W->now + us); }

static void enter(void) { me->fn(me->arg); wait_for(NULL, NEVER); }
static struct sim_task *task_new(void (*fn)(void *), const char *name, void *arg, int prio)
{
    struct sim_task *t = &T[nT++];
    *t = (struct sim_task){ .fn = fn, .arg = arg, .name = name, .prio = prio, .wake = W->now };
    getcontext(&t->c);
    t->c.uc_stack.ss_size = 1 << 20; t->c.uc_stack.ss_sp = malloc(1 << 20);
    makecontext(&t->c, enter, 0);
    return t;
}
static void schedule(void)
{
    for (;;) {
        struct sim_task *t = NULL; struct sim_timer *m = NULL; bool works = false;
        for (int i = 0; i < nT; i++) {
            works |= T[i].works;
            if (!t || T[i].wake < t->wake || (T[i].wake == t->wake && T[i].prio > t->prio)) t = &T[i];
        }
        // among those whose time has come the most important one runs
        for (int i = 0; i < nT; i++) if (T[i].wake <= W->now && (t->wake > W->now || T[i].prio > t->prio)) t = &T[i];
        for (int i = 0; i < nTM; i++) if (TM[i].at && (!m || TM[i].at < m->at)) m = &TM[i];
        uint64_t next = m && m->at <= t->wake ? m->at : t->wake;
        if (next > W->now) { if (!works) idle_at = W->now; pass(next); if (!works) idle_at = W->now; }
        if (m && m->at <= W->now && m->at <= t->wake) {
            m->at = m->every ? m->at + m->every : 0;
            if (m->at && m->at <= W->now) m->at = W->now + m->every;
            me = NULL; m->a.callback(m->a.arg);
            continue;
        }
        me = t; me->waits_for = NULL;
        if (_setjmp(scheduler)) continue;
        if (me->begun) _longjmp(me->at, 1);
        me->begun = true;
        setcontext(&me->c);
    }
}

BaseType_t xTaskCreate(void (*fn)(void *), const char *name, uint32_t stack, void *arg, UBaseType_t prio, TaskHandle_t *out)
{ (void)stack; struct sim_task *t = task_new(fn, name, arg, (int)prio); if (out) *out = t; return pdPASS; }
void vTaskDelay(TickType_t t) { wait_for(NULL, deadline(t)); }
TickType_t xTaskGetTickCount(void) { return (TickType_t)((W->now - W->boot) / 1000); }
TaskHandle_t xTaskGetCurrentTaskHandle(void) { return me; }
uint32_t ulTaskNotifyTake(BaseType_t clear, TickType_t wait)
{
    struct sim_task *t = me; uint64_t end = deadline(wait);
    while (!t->notes && W->now < end) wait_for(t, end);
    uint32_t n = t->notes;
    if (n) t->notes = clear ? 0 : n - 1;
    return n;
}
BaseType_t xTaskNotifyGive(TaskHandle_t t) { t->notes++; ready(t); return pdPASS; }
QueueHandle_t xQueueCreate(UBaseType_t n, UBaseType_t size) { struct sim_queue *q = calloc(1, sizeof *q); q->size = (int)size; q->cap = (int)n; q->d = calloc(n, size); return q; }
BaseType_t xQueueSend(QueueHandle_t q, const void *item, TickType_t wait)
{
    (void)wait;
    if (q->n == q->cap) return pdFALSE;
    memcpy(q->d + q->n++ * q->size, item, (size_t)q->size); ready(q); return pdTRUE;
}
BaseType_t xQueueReceive(QueueHandle_t q, void *item, TickType_t wait)
{
    uint64_t end = deadline(wait);
    while (!q->n && W->now < end) wait_for(q, end);
    if (!q->n) return pdFALSE;
    memcpy(item, q->d, (size_t)q->size); memmove(q->d, q->d + q->size, (size_t)(--q->n * q->size)); return pdTRUE;
}
UBaseType_t uxQueueMessagesWaiting(QueueHandle_t q) { return (UBaseType_t)q->n; }
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return calloc(1, sizeof(struct sim_queue)); }
BaseType_t xSemaphoreTake(SemaphoreHandle_t s, TickType_t wait)
{
    uint64_t end = deadline(wait);
    while (s->taken && W->now < end) wait_for(s, end);
    if (s->taken) return pdFALSE;
    return s->taken = true;
}
BaseType_t xSemaphoreGive(SemaphoreHandle_t s) { s->taken = false; ready(s); return pdTRUE; }

int64_t esp_timer_get_time(void)       // asking costs time, or a loop that waits for the clock would never end
{
    burn(1);
    const uint64_t t = W->now >= W->frozen_from && W->now < W->frozen_to ? W->frozen_from > W->boot ? W->frozen_from : W->boot : W->now;
    return (int64_t)(t - W->boot);
}
esp_err_t esp_timer_create(const esp_timer_create_args_t *a, esp_timer_handle_t *out) { TM[nTM].a = *a; *out = &TM[nTM++]; return ESP_OK; }
esp_err_t esp_timer_start_once(esp_timer_handle_t t, uint64_t us) { if (t->at) return ESP_ERR_INVALID_STATE; t->at = W->now + us; t->every = 0; return ESP_OK; }
esp_err_t esp_timer_start_periodic(esp_timer_handle_t t, uint64_t us) { if (t->at) return ESP_ERR_INVALID_STATE; t->at = W->now + us; t->every = us; return ESP_OK; }
esp_err_t esp_timer_stop(esp_timer_handle_t t) { if (!t->at) return ESP_ERR_INVALID_STATE; t->at = 0; return ESP_OK; }
bool esp_timer_is_active(esp_timer_handle_t t) { return t->at != 0; }
esp_err_t esp_task_wdt_add(TaskHandle_t t) { (void)t; wdt_fed = W->now; wdt_on = true; return ESP_OK; }
esp_err_t esp_task_wdt_delete(TaskHandle_t t) { (void)t; wdt_on = false; return ESP_OK; }
esp_err_t esp_task_wdt_reset(void)
{
    static int n; wdt_fed = W->now;
    if (W->now >= W->stuck_from && W->now < W->stuck_to && ++n > 20) { if (W->stuck_dog) wdt_on = false; wait_for(NULL, NEVER); }        // (the main loop calls this every time, the way to sleep once or twice)
    return ESP_OK;
}

// ---- system ----

void sim_abort(void) { if (W->verbose) printf("%12.3f  -- abort()\n", W->now / 1e6); end_of_start(END_CRASH); }
void esp_restart(void) { end_of_start(END_RESTART); }
esp_reset_reason_t esp_reset_reason(void) { if (W->last.on && W->now >= W->first_from && W->now < W->first_to) { wdt_on = false; wait_for(NULL, NEVER); } return (esp_reset_reason_t)W->reason; }
uint32_t esp_get_minimum_free_heap_size(void) { return 100000; }
uint32_t esp_get_free_heap_size(void) { return 100000; }
#define MADE_UP_MAC "\x02\x00\x00\x00\x00\x01"          // no real frame can have this address
esp_err_t esp_efuse_mac_get_default(uint8_t *mac) { memcpy(mac, MADE_UP_MAC, 6); return ESP_OK; }
uint32_t esp_random(void) { return (uint32_t)rand() << 16 ^ (uint32_t)rand(); }
const char *esp_err_to_name(esp_err_t e) { static char t[16]; snprintf(t, sizeof t, "error 0x%x", (unsigned)e); return t; }

static vprintf_like_t log_to;
vprintf_like_t esp_log_set_vprintf(vprintf_like_t f) { vprintf_like_t old = log_to; log_to = f; return old; }
static int log_call(const char *fmt, ...) { va_list ap; va_start(ap, fmt); int n = log_to(fmt, ap); va_end(ap); return n; }
void sim_log(char level, const char *tag, const char *fmt, ...)
{
    char t[300]; va_list ap; va_start(ap, fmt); vsnprintf(t, sizeof t, fmt, ap); va_end(ap);
    if (W->verbose) printf("%12.3f  %c %s: %s\n", W->now / 1e6, level, tag, t);
    if (log_to && me) log_call("%c (%u) %s: %s\n", level, (unsigned)xTaskGetTickCount(), tag, t);
}
int esp_rom_printf(const char *fmt, ...) { va_list ap; va_start(ap, fmt); if (W->verbose) { printf("%12.3f  ROM ", W->now / 1e6); vprintf(fmt, ap); } va_end(ap); return 0; }

// The clock keeps running in deep sleep and over every restart but a power cut
time_t sim_time(time_t *t) { time_t s = (time_t)(((int64_t)(W->now - W->power) + W->clock) / 1000000); if (t) *t = s; return s; }
int sim_gettimeofday(struct timeval *t, void *z) { (void)z; int64_t u = (int64_t)(W->now - W->power) + W->clock; t->tv_sec = u / 1000000; t->tv_usec = u % 1000000; return 0; }
int sim_settimeofday(const struct timeval *t, const void *z) { (void)z; W->clock = t->tv_sec * 1000000ll + t->tv_usec - (int64_t)(W->now - W->power); return 0; }
#define CAL 3855059u                   // microseconds per tick of the slow clock (136 kHz), 19 fractional bits
uint64_t rtc_time_get(void) { return (uint64_t)((unsigned __int128)(W->now - W->power + (uint64_t)ahead()) * (1 << 19) / CAL); }
uint64_t rtc_cntl_ll_get_rtc_time(void) { return rtc_time_get(); }
uint64_t rtc_time_slowclk_to_us(uint64_t ticks, uint32_t cal) { return (uint64_t)((unsigned __int128)ticks * cal >> 19); }
uint64_t rtc_time_us_to_slowclk(uint64_t us, uint32_t cal) { return (uint64_t)(((unsigned __int128)us << 19) / cal); }
uint32_t rtc_clk_cal(int src, uint32_t cycles) { (void)src; burn(cycles * 1000 / 136); return CAL; }
uint32_t esp_clk_slowclk_cal_get(void) { return CAL; }
uint64_t esp_rtc_get_time_us(void) { return W->now - W->power + (uint64_t)ahead(); }
uint32_t esp_cpu_get_cycle_count(void) { return (uint32_t)(W->now * ESP_ROM_TICKS); }
void esp_rom_delay_us(uint32_t us) { burn(us); }

// ---- the last watchdog: RWDT. The loader and the system start have switched it off before the program begins ----
rwdt_dev_t RWDT_ON_CHIP;
static bool last_open;                 // its registers take something. Otherwise what is written goes nowhere, and nobody says so
void wdt_hal_init(wdt_hal_context_t *w, wdt_inst_t inst, uint32_t prescaler, bool interrupt)
{ (void)prescaler; (void)interrupt; if (inst != WDT_RWDT) wrong("a watchdog that belongs to the system"); *w = (wdt_hal_context_t)RWDT_HAL_CONTEXT_DEFAULT(); memset(&W->last, 0, sizeof W->last); W->last.stands = true; last_open = false; }
void wdt_hal_write_protect_disable(wdt_hal_context_t *w) { (void)w; last_open = true; }
void wdt_hal_write_protect_enable(wdt_hal_context_t *w) { (void)w; last_open = false; }
void wdt_hal_config_stage(wdt_hal_context_t *w, wdt_stage_t stage, uint32_t ticks, wdt_stage_action_t what)
{ (void)w; if (last_open && stage == WDT_STAGE0 && what >= WDT_STAGE_ACTION_RESET_SYSTEM) { W->last.ticks = ticks; W->last.whole = what == WDT_STAGE_ACTION_RESET_RTC; } }
void rwdt_ll_set_pause_in_sleep_en(rwdt_dev_t *hw, bool on) { (void)hw; if (last_open) W->last.stands = on; }
void wdt_hal_feed(wdt_hal_context_t *w)
{ (void)w; if (last_open) W->last.at = W->now + (uint64_t)((double)rtc_time_slowclk_to_us(W->last.ticks, CAL) / (1 + W->ppm / 1e6)); }
void wdt_hal_enable(wdt_hal_context_t *w) { if (last_open) { wdt_hal_feed(w); W->last.on = W->last.ticks; } }
void wdt_hal_disable(wdt_hal_context_t *w) { (void)w; if (last_open) W->last.on = false; }

// ---- flash: measured on the test unit, 0.28 s for the eight sectors of a slot ----
// With SLOWFLASH in the environment every step takes as long as the data sheets of such chips allow at most, at the end of their life: 3 ms to write a page, 0.4 s to erase a sector
static uint32_t fl_time(uint32_t usual, uint32_t most) { static int slow = -1; if (slow < 0) slow = getenv("SLOWFLASH") != NULL; return slow ? most : usual; }

// What is being written or erased when the power fails, or when something else ends the start, stays as it is at that moment: some of the bits have been done and others not,
// and some cells are between 0 and 1. So before each command the flash is brought into such a state, and after it into the right one. The chip programs 64 bytes at once.
#define WEAK (int)(sizeof W->weak / sizeof W->weak[0])
static uint32_t noise(void) { uint32_t x = W->noise; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return W->noise = x; }      // numbers of its own: whatever else happens by chance stays the same
static uint32_t some(uint32_t far)     // of 32 bits: none, an eighth, a quarter, half, ... all
{
    uint32_t a = noise(), b = noise(), c = noise();
    return (const uint32_t[]){ 0, a & b & c, a & b, a, a, a | b, a | b | c, UINT32_MAX }[far % 8];
}
static int fl_between(uint32_t at, uint32_t n, const uint8_t *data)       // some cells in there, or only one. data: what is being written, NULL = erasing
{
    for (int k = 0; k < WEAK; k++) {
        if (W->weak[k].n) continue;
        uint32_t len = noise() % 3 ? 1 + noise() % n : 1;
        W->weak[k].at = at + noise() % (n - len + 1); W->weak[k].n = len;
        for (uint32_t i = 0; i < 64; i++) W->weak[k].bits[(at + i) % 64] = (uint8_t)noise() & (data ? i < n ? (uint8_t)~data[i] : 0 : 0xFF);
        return k;
    }
    return -1;
}
static bool fl_worn(uint32_t at) { W->cfg_work += at >= CFG_OFFSET && at < CFG_OFFSET + CFG_SIZE; return W->worn && at / 4096 == W->worn && W->now >= W->worn_from; }      // (asked before each command)

void world_lie(uint64_t from, uint64_t to, uint32_t at, uint32_t n, int what) { W->lie[W->lies++] = (lie_t){ .from = from, .to = to, .at = at, .n = n, .what = what }; }
void sim_abort(void) __attribute__((noreturn));
static esp_err_t fl_lie(uint32_t at, uint8_t *b, uint32_t n)      // b NULL: writing, erasing
{
    for (lie_t *l = W->lie; l < W->lie + W->lies; l++) {
        if (l->until_photos && at >= PHOTOS_OFFSET + 0x10000) l->to = 0;
        if (W->now < l->from || W->now >= l->to || at >= l->at + l->n || at + n <= l->at || (!b && l->what != LIE_DEAD)) continue;
        if (l->after) { l->after--; continue; }
        if (l->times && !--l->times) l->to = W->now;
        if (l->what == LIE_CRASH) sim_abort();
        if (l->what == LIE_DIP) end_of_start(END_DIP);
        if (l->what >= LIE_ERROR) return ESP_FAIL;
        for (uint32_t i = l->at > at ? l->at : at; i < at + n && i < l->at + l->n; i++) b[i - at] = l->what == LIE_BLANK ? 0xFF : b[i - at] ^ (uint8_t)(noise() & noise() & noise());
    }
    return ESP_OK;
}
static esp_err_t fl_read(uint32_t at, uint8_t *b, uint32_t n)
{
    if (at + n > sizeof W->flash) return ESP_ERR_INVALID_SIZE;
    burn(5 + n / 10);
    bool cfg = at >= CFG_OFFSET && at < CFG_OFFSET + CFG_SIZE, index = at >= PHOTOS_OFFSET && at < PHOTOS_OFFSET + 0x10000, change = false;
    if (W->chance_in && W->now >= W->chance_at && n >= 16 && (W->chance_in % 3 == 1 ? cfg : index)) {
        change = W->chance_in < 3; if (!change && W->flash[at + W->chance / 8 % n] != 0xFF) W->flash[at + W->chance / 8 % n] ^= (uint8_t)(1 << W->chance % 8);
        if (change || W->flash[at + W->chance / 8 % n] != 0xFF) W->chance_in = 0;
    }
    memcpy(b, W->flash + at, n);
    for (int k = 0; k < WEAK; k++) if (W->weak[k].n && W->weak[k].at < at + n && W->weak[k].at + W->weak[k].n > at)
        for (uint32_t i = W->weak[k].at > at ? W->weak[k].at : at; i < at + n && i < W->weak[k].at + W->weak[k].n; i++) b[i - at] ^= W->weak[k].bits[i % 64] & (uint8_t)noise();
    if (change) b[W->chance / 8 % n] ^= (uint8_t)(1 << W->chance % 8);
    if (cfg && W->now >= W->cfg_from && W->now < W->cfg_to) return ESP_FAIL;
    if (cfg && W->now >= W->gone_from && W->now < W->gone_to) memset(b, 0xFF, n);
    if (W->flip_at && W->now >= W->flip_at && W->flip / 8 >= at && W->flip / 8 < at + n) { b[W->flip / 8 - at] ^= (uint8_t)(1 << W->flip % 8); if (!W->flip_stays) W->flip_at = 0; }
    if (W->bad_photo && W->now >= W->bad_from && W->now < W->bad_to && at >= PHOTOS_OFFSET + 0x10000) {
        uint32_t slot = at - (at - PHOTOS_OFFSET) % 0x8000;
        if (at - slot < 30000 && !memcmp(W->flash + slot, &W->bad_photo, 4)) b[n / 2] ^= 0x10;
    }
    return fl_lie(at, b, n);
}
// ESP-IDF's driver counts how long the flash has kept everybody else from running. Before a command that would make it more than 20 ms it waits for one tick.
static uint64_t fl_from, fl_to;
static void fl_command(uint64_t us)
{
    W->flash_us += us;
    if (loading) { burn(us); return; }          // the loader has no tasks
    if (W->now >= fl_to + 1000) fl_from = W->now;
    else if (W->now >= fl_from + 20000) { vTaskDelay(1); fl_from = W->now; }
    work(us);
    fl_to = W->now;
}
static esp_err_t fl_write(uint32_t at, const uint8_t *b, uint32_t n)
{
    if (at + n > sizeof W->flash) return ESP_ERR_INVALID_SIZE;
    if (fl_lie(at, NULL, n)) return ESP_FAIL;
    if (fl_worn(at)) { fl_command(fl_time(600, 3000)); return ESP_OK; }
    for (uint32_t o = at, end; o < at + n; o = end) {              // 256 bytes at a time, and which 64 of them are being programmed when the power fails is left to chance
        end = o - o % 256 + 256; if (end > at + n) end = at + n;
        uint32_t piece = o / 64 + noise() % ((end - 1) / 64 - o / 64 + 1), from = piece * 64 > o ? piece * 64 : o, to = piece * 64 + 64 < end ? piece * 64 + 64 : end, far = noise();
        for (uint32_t i = o; i < from; i++) W->flash[i] &= b[i - at];
        for (uint32_t i = from; i < to; i++) W->flash[i] &= b[i - at] | (uint8_t)~some(far);
        int k = fl_between(from, to - from, b + (from - at));
        fl_command(fl_time(600, 3000));
        if (k >= 0) W->weak[k].n = 0;
        for (uint32_t i = from; i < end; i++) W->flash[i] &= b[i - at];
        for (k = 0; k < WEAK; k++) if (W->firm && W->weak[k].n && W->weak[k].n <= 64)
            for (uint32_t i = W->weak[k].at > o ? W->weak[k].at : o; i < end && i < W->weak[k].at + W->weak[k].n; i++) W->weak[k].bits[i % 64] &= b[i - at];
    }
    if (at >= PHOTOS_OFFSET && at < PHOTOS_OFFSET + 0x10000) W->start[W->starts].listed = W->now;
    return ESP_OK;
}
static esp_err_t fl_erase(uint32_t at, uint32_t n)
{
    if (at % 4096 || n % 4096) return ESP_ERR_INVALID_ARG;
    if (at + n > sizeof W->flash) return ESP_ERR_INVALID_SIZE;
    for (uint32_t s = at; s < at + n; s += 4096) {
        if (fl_lie(s, NULL, 4096)) return ESP_FAIL;
        W->wear[s / 4096]++; W->erased++;
        if (fl_worn(s) && !W->worn_erases) { fl_command(fl_time(35000, 400000)); continue; }
        uint32_t far = noise(), first = noise() % 4 ? 0 : 1 + noise() % 1024;                   // some chips begin with programming all cells to 0
        for (uint32_t i = 0, x; i < 1024; i++) { memcpy(&x, W->flash + s + 4 * i, 4); x = first ? i < first ? 0 : x : x | some(far); memcpy(W->flash + s + 4 * i, &x, 4); }
        fl_between(s, 4096, NULL);
        fl_command(fl_time(35000, 400000));
        memset(W->flash + s, 0xFF, 4096);
        if (W->dead_cell && W->dead_cell / 8 / 4096 == s / 4096) W->flash[W->dead_cell / 8] &= (uint8_t)~(1 << W->dead_cell % 8);
        for (int k = 0; k < WEAK; k++) if (W->weak[k].n && W->weak[k].at / 4096 == s / 4096) W->weak[k].n = 0;
    }
    return ESP_OK;
}
static esp_partition_t P[3] = { { .type = ESP_PARTITION_TYPE_DATA, .subtype = ESP_PARTITION_SUBTYPE_DATA_SPIFFS, .address = PHOTOS_OFFSET, .size = 0x1CB0000, .erase_size = 4096, .label = "storage" } };
static int nP = 1;
const esp_partition_t *esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t sub, const char *label)
{
    for (int i = 0; i < nP; i++) if ((type == ESP_PARTITION_TYPE_ANY || type == P[i].type) && (sub == ESP_PARTITION_SUBTYPE_ANY || sub == P[i].subtype) && (!label || !strcmp(label, P[i].label))) return &P[i];
    return NULL;
}
esp_err_t esp_partition_register_external(esp_flash_t *chip, size_t off, size_t size, const char *label, esp_partition_type_t type, esp_partition_subtype_t sub, const esp_partition_t **out)
{
    (void)chip;
    P[nP] = (esp_partition_t){ .type = type, .subtype = sub, .address = (uint32_t)off, .size = (uint32_t)size, .erase_size = 4096 };
    snprintf(P[nP].label, sizeof P[nP].label, "%s", label);
    if (out) *out = &P[nP];
    nP++;
    return ESP_OK;
}
#define INSIDE(p, o, n) do { if ((o) > (p)->size || (n) > (p)->size - (o)) return ESP_ERR_INVALID_SIZE; } while (0)
esp_err_t esp_partition_read(const esp_partition_t *p, size_t o, void *b, size_t n) { INSIDE(p, o, n); return fl_read(p->address + (uint32_t)o, b, (uint32_t)n); }
esp_err_t esp_partition_read_raw(const esp_partition_t *p, size_t o, void *b, size_t n) { return esp_partition_read(p, o, b, n); }
esp_err_t esp_partition_write(const esp_partition_t *p, size_t o, const void *b, size_t n) { if (p->readonly) return ESP_ERR_NOT_ALLOWED; INSIDE(p, o, n); return fl_write(p->address + (uint32_t)o, b, (uint32_t)n); }
esp_err_t esp_partition_write_raw(const esp_partition_t *p, size_t o, const void *b, size_t n) { return esp_partition_write(p, o, b, n); }
esp_err_t esp_partition_erase_range(const esp_partition_t *p, size_t o, size_t n) { if (p->readonly) return ESP_ERR_NOT_ALLOWED; INSIDE(p, o, n); return fl_erase(p->address + (uint32_t)o, (uint32_t)n); }
uint32_t esp_partition_get_main_flash_sector_size(void) { return 4096; }
esp_err_t esp_flash_read(esp_flash_t *chip, void *b, uint32_t at, uint32_t n) { (void)chip; return fl_read(at, b, n); }
esp_err_t esp_flash_write(esp_flash_t *chip, const void *b, uint32_t at, uint32_t n) { (void)chip; return fl_write(at, b, n); }
esp_err_t esp_flash_erase_region(esp_flash_t *chip, uint32_t at, uint32_t n) { (void)chip; return fl_erase(at, n); }
uint32_t esp_rom_crc32_le(uint32_t crc, const uint8_t *b, uint32_t n) { return crc32_update(crc, b, n); }

// ---- the two programs and the loader's records, in the simplest form ----

// Nothing of the running program is in the flash except its first byte (by that the firmware sees that the flash tells the truth) and the installer's note, and of the one in the
// other half only its name
#define HALF(h) (0x50000u + (h) * 0x180000u)
#define NAME_AT 0x50
#define NOTE_AT 0x17F000
#ifdef BOARD_LOADER
#include BOARD_LOADER                  // a real one: tests/whole_life.sh
#else
const esp_app_desc_t *esp_app_get_description(void) { static const esp_app_desc_t d = { FW_VERSION, "picpak_family" }; return &d; }
#ifndef BUILD
#define BUILD "0123456789abcdef"       // no two programs have the same one: where another one follows (test_versions.c) it needs its own
#endif
int esp_app_get_elf_sha256(char *dst, size_t size) { snprintf(dst, size, "%s", BUILD); return (int)strlen(dst); }
static const esp_partition_t *half(int h)
{
    static const esp_partition_t p[2] = { { .type = ESP_PARTITION_TYPE_APP, .subtype = ESP_PARTITION_SUBTYPE_APP_OTA_0, .address = HALF(0), .size = 0x180000, .erase_size = 4096, .label = "ota_0" },
                                          { .type = ESP_PARTITION_TYPE_APP, .subtype = ESP_PARTITION_SUBTYPE_APP_OTA_0 + 1, .address = HALF(1), .size = 0x180000, .erase_size = 4096, .label = "ota_1" } };
    return &p[h];
}
const esp_partition_t *esp_ota_get_running_partition(void) { return half(W->half); }
const esp_partition_t *esp_ota_get_next_update_partition(const esp_partition_t *from) { (void)from; return half(!W->half); }
const esp_partition_t *esp_ota_get_boot_partition(void) { return W->no_records ? NULL : esp_ota_get_running_partition(); }
esp_err_t esp_ota_get_state_partition(const esp_partition_t *p, esp_ota_img_states_t *st) { (void)p; if (W->no_records) return ESP_FAIL; *st = (esp_ota_img_states_t)W->ota; if (W->misread_at && W->now >= W->misread_at) { W->misread_at = 0; *st ^= 1u << W->misread; } return ESP_OK; }
esp_err_t esp_ota_mark_app_valid_cancel_rollback(void) { if (W->no_records) return ESP_FAIL; work(36000); W->ota = ESP_OTA_IMG_VALID; return ESP_OK; }
esp_err_t esp_ota_mark_app_invalid_rollback_and_reboot(void) { if (W->no_other) return ESP_FAIL; W->ota = ESP_OTA_IMG_INVALID; end_of_start(END_GO_BACK); }
#endif
esp_err_t esp_ota_get_partition_description(const esp_partition_t *p, esp_app_desc_t *d) { memset(d, 0, sizeof *d); esp_err_t e = fl_read(p->address + NAME_AT, (uint8_t *)d->project_name, sizeof d->project_name); return e ? e : d->project_name[0] == (char)0xFF ? ESP_ERR_NOT_FOUND : ESP_OK; }
void world_other(const char *project) { uint8_t *p = W->flash + HALF(!W->half) + NAME_AT; memset(p, project ? 0 : 0xFF, 32); if (project) strcpy((char *)p, project); }

// ---- the installer: docs/DESIGN.md, sections 3 and 4, with the formats as ../formats.h has written them down once more ----

static void leave_note(fmt_note_t *n)
{
    char build[17] = ""; esp_app_get_elf_sha256(build, sizeof build);
    n->build = build; memcpy(n->mac, MADE_UP_MAC, 6); format_note(W->flash + HALF(W->half) + NOTE_AT, n);
}
// The settings of a new frame: in the format in which this program keeps them. Or as version 1.4 had them, for a frame that comes from there
static void first_settings(bool as_log)
{
    const fmt_record_t r = { .generation = 1, .photos = 1, .settings = FMT_USUAL };
    for (int k = 0; k < 3; k++) if (as_log) format_place(W->flash + CFG_OFFSET + 4096 * k, k, &r); else format_settings(W->flash + CFG_OFFSET + 4096 * k, &r);
    leave_note(&(fmt_note_t){ .kind = 1, .spare = 255, .witness = 255, .settings_gen = 1, .settings = FMT_USUAL });
}
#ifdef SETTINGS_LOG
void install_first(void) { first_settings(true); }
#else
void install_first(void) { first_settings(false); }
#endif
void install_first_of_14(void) { if (V14) first_settings(false); }
// The newest entry of the log that has its seal, in whatever place, and its settings. (The real installer hears both from the frame. In the first moments after an update from 1.4 the places differ)
static const uint8_t *newest_entry(uint32_t *gen)
{
    const uint8_t *settings = NULL;
    for (int i = 0; i < 3 * 16; i++) {
        const uint8_t *p = W->flash + CFG_OFFSET + 256 * i;
        if (i % 16 < 15 && rd32(p) == 0x54534150 && rd32(p + 4) == 0x32535050 && !rd32(p + 252) && crc32_update(0, p, 176) == rd32(p + 176) && rd32(p + 8) > *gen) { *gen = rd32(p + 8); settings = p + 32; }
    }
    return settings;
}
bool install_update(uint32_t records, uint32_t photos, uint32_t erasing, const uint8_t *settings)
{
    fmt_note_t n = { .kind = 2, .spare = 255, .witness = 255, .records = records, .photos = photos, .erasing = erasing }; uint8_t *note = W->flash + HALF(W->half) + NOTE_AT; uint32_t last = 0;
    const uint8_t *there = newest_entry(&n.settings_gen);
    for (int k = 0; k < 3; k++) {
        const uint8_t *p = W->flash + CFG_OFFSET + 4096 * k; const uint32_t state = rd32(p);
        if (state == 0x54534150 && rd32(p + 4) == 0x31535050) { if (rd32(p + 8) > n.settings_gen) { n.settings_gen = rd32(p + 8); there = p + 16; } }      // the format of 1.4
        else if (state == UINT32_MAX || state == 0x54534150) { if (n.spare == 255) n.spare = k; }                                                     // not used by the version before
        else if ((state == 0xFFFFFFFE || state == 0xFFFFFFFC || state == 0xFFFFFFF8) && crc32_update(UINT32_MAX, p + 4, 24) == rd32(p + 28) && (n.witness == 255 || rd32(p + 4) >= last)) { n.witness = k; last = rd32(p + 4); }       // ESP-IDF's
    }
    if (n.settings_gen) n.spare = n.witness = 255; else if (n.spare == 255 || n.witness == 255 || !settings) return false;
    else n.witness_crc = crc32_update(0, W->flash + CFG_OFFSET + 4096 * n.witness, 4096);
    leave_note(&n); memcpy(note + 56, settings ? settings : there, 104); wr32(note + 160, crc32_update(0, note, 160));
    return true;
}

// ---- the panel, at its pins and its bus ----

static void panel_until(uint64_t t)    // a refresh is over when its time has passed, whoever looks
{
    static uint64_t since; static int64_t start = -1;
    if (start != (int64_t)W->boot) { start = (int64_t)W->boot; since = W->boot; }
    if (W->panel.powered) W->panel_on += t - since;
    since = t;
    if (!W->panel.done || t < W->panel.done) return;
    W->panel.screen = W->panel.data; memcpy(W->panel.image, W->panel.sent, sizeof W->panel.image);
    int wrong = 0; static uint8_t sent[30000];
    if ((W->panel.data & 0xFF000000u) == PHOTO_MARK) { picture(W->panel.data - PHOTO_MARK, sent); for (int i = 0; i < 30000; i++) wrong += sent[i] != W->panel.image[i]; }
    if (W->pics < 3000) W->pic[W->pics++] = (picture_t){ .at = W->panel.done, .photo = W->panel.data, .host = connected(), .page = W->panel.image[299 * 100] >> 6, .wrong = (uint16_t)wrong, .missed = W->panel.old };     // the bottom row comes first
    if (W->verbose) printf("%12.3f  == on the screen: %u\n", W->panel.done / 1e6, W->panel.data);
    W->panel.done = 0;
}
static bool panel_dead(void) { return W->now >= W->dead_from && W->now < W->dead_to; }
static bool panel_busy(void) { panel_until(W->now); return panel_dead() || !W->panel.reset || W->panel.asleep || W->panel.hung || W->now < W->panel.busy; }       // reset is the level of the pin: low = held in reset
static void panel_reset(int level)
{
    panel_until(W->now);
    if (!level) { if (W->panel.done) W->panel.screen = UINT32_MAX; W->panel.done = 0; W->panel.asleep = W->panel.powered = W->panel.hung = W->panel.missed = false; }     // in the middle of a refresh: nobody knows what is visible
    else if (!W->panel.reset) W->panel.busy = W->now + 5000;
    W->panel.reset = level;
}
static void deem(uint64_t at) { if (W->deems < 64) W->deemed[W->deems++] = (picture_t){ .at = at, .from = W->now, .photo = W->panel.meant, .page = W->panel.page, .missed = true }; }
static void panel_bytes(const uint8_t *b, uint32_t n)
{
    panel_until(W->now);
    const bool data = W->panel.dc, dead = panel_dead();
    if (dead) W->panel.missed = true;            // what a dead panel is told is lost, and nobody hears that from it
    if (!data) W->panel.when[W->panel.told = b[0]] = W->now; else if (W->panel.told == 0x10 && n == sizeof W->panel.sent) { memcpy(&W->panel.meant, b, 4); W->panel.page = b[299 * 100] >> 6; W->panel.old = panel_busy() || W->panel.cmd != 0x10; }
    if (!data && b[0] == 0x12 && W->now >= W->drawing_from && W->now < W->drawing_to) drawing_over = W->now + 5 * SEC;
    if (!data && b[0] == 0x12) { W->draws++; if (dead && W->dead_to < W->now + 46000000) deem(W->dead_to); }      // (the driver waits for 45 seconds)
    if (panel_busy()) return;                    // the controller takes nothing before it is ready again. What follows a command (its parameters) is not looked at here
    if (W->panel.dc) { if (W->panel.cmd == 0x10) { if (!W->panel.got) memcpy(&W->panel.data, b, 4); if (W->panel.got + n <= sizeof W->panel.sent) memcpy(W->panel.sent + W->panel.got, b, n); W->panel.got += n; } return; }
    W->panel.cmd = b[0]; W->panel.got = 0;
    switch (b[0]) {
    case 0x04: W->panel.powered = true; W->panel.busy = W->now + 100000; break;
    case 0x12:
        if (!W->panel.powered) { if (!W->panel.missed) wrong("refresh without power"); break; }                 // if it has not heard that it should switch its power on it does nothing
        if (W->now >= W->busy_from && W->now < W->busy_to) W->panel.hung = true;
        else { W->panel.busy = W->panel.done = W->now + (W->now >= W->cold_from && W->now < W->cold_to ? 47000000 : 17880000); if (W->panel.old) deem(W->panel.done); }
        break;
    case 0x02: W->panel.powered = false; W->panel.busy = W->now + 40000; break;
    case 0x07: break;
    }
    if (b[0] == 0x07) W->panel.asleep = true;
}

struct sim_spi { int cs, cmd_bits; spi_transaction_t *queued; uint64_t ends; };
esp_err_t spi_bus_initialize(spi_host_device_t h, const spi_bus_config_t *c, int dma) { (void)h; (void)c; (void)dma; return ESP_OK; }
esp_err_t spi_bus_add_device(spi_host_device_t h, const spi_device_interface_config_t *c, spi_device_handle_t *out)
{ (void)h; struct sim_spi *d = calloc(1, sizeof *d); d->cs = c->spics_io_num; d->cmd_bits = c->command_bits; *out = d; return ESP_OK; }
esp_err_t spi_bus_remove_device(spi_device_handle_t d) { free(d); return ESP_OK; }
static void spi_do(spi_device_handle_t d, spi_transaction_t *t)
{
    const uint8_t *tx = t->flags & SPI_TRANS_USE_TXDATA ? t->tx_data : t->tx_buffer;
    if (d->cs == PIN_EPD_CS) { if (tx && t->length) panel_bytes(tx, (uint32_t)t->length / 8); if (t->flags & SPI_TRANS_USE_RXDATA) memcpy(t->rx_data, "\x01\x02\x03", 4); }
    else if (t->flags & SPI_TRANS_USE_RXDATA) t->rx_data[0] = t->cmd == 0x8F ? 0x6A : W->sensing ? 0x40 : 0;        // the motion sensor: its name, how fast it measures
    else if (t->cmd == 0x12 && tx && tx[0] == 1 && W->now >= W->deaf) W->sensing = false;
}
esp_err_t spi_device_polling_start(spi_device_handle_t d, spi_transaction_t *t, TickType_t wait)
{
    if (wait != portMAX_DELAY) return ESP_ERR_INVALID_ARG;
    if (d->cs == PIN_EPD_CS && W->now >= W->hang_from && W->now < W->hang_to) wait_for(NULL, NEVER);
    burn((t->length + t->rxlength + (size_t)d->cmd_bits) + 20); spi_do(d, t); return ESP_OK;
}
esp_err_t spi_device_polling_end(spi_device_handle_t d, TickType_t wait) { (void)d; (void)wait; return ESP_OK; }
esp_err_t spi_device_polling_transmit(spi_device_handle_t d, spi_transaction_t *t) { return spi_device_polling_start(d, t, portMAX_DELAY); }
esp_err_t spi_device_queue_trans(spi_device_handle_t d, spi_transaction_t *t, TickType_t wait) { (void)wait; d->queued = t; d->ends = W->now + t->length; return ESP_OK; }
esp_err_t spi_device_get_trans_result(spi_device_handle_t d, spi_transaction_t **t, TickType_t wait)
{
    if (d->ends > W->now + wait * 1000ull) { wait_for(NULL, W->now + wait * 1000ull); return ESP_ERR_TIMEOUT; }
    if (d->ends > W->now) wait_for(NULL, d->ends);
    spi_do(d, d->queued); *t = d->queued; return ESP_OK;
}
esp_err_t spi_device_acquire_bus(spi_device_handle_t d, TickType_t wait) { (void)d; (void)wait; return ESP_OK; }
void spi_device_release_bus(spi_device_handle_t d) { (void)d; }

// ---- pins ----

static int out[32]; static bool is_out[32];
static int light_wake[32];              // level + 1 that ends light sleep
esp_err_t gpio_config(const gpio_config_t *c)
{
    for (int i = 0; i < 22; i++) if (c->pin_bit_mask >> i & 1) { is_out[i] = c->mode >= GPIO_MODE_OUTPUT; if (i == PIN_EPD_RST && is_out[i]) panel_reset(out[i]); if (i == PIN_EPD_DC) W->panel.dc = out[i]; }
    return ESP_OK;
}
esp_err_t gpio_reset_pin(int pin) { is_out[pin] = false; return ESP_OK; }
esp_err_t gpio_set_direction(int pin, gpio_mode_t m) { is_out[pin] = m >= GPIO_MODE_OUTPUT; return ESP_OK; }
esp_err_t gpio_set_level(int pin, uint32_t level)
{
    if (pin == PIN_EPD_RST && level && is_out[pin] && !W->panel.reset && W->now >= W->dip_from && W->now < W->dip_to) { burn(3000); W->dips = W->dips > 9 ? W->dips / 10 : W->dip; end_of_start(W->dips % 10 == 4 ? END_CUT : W->dips % 10 == 3 ? END_CRASH : END_DIP); }
    W->flashes += pin == PIN_LED && level && !out[pin];
    out[pin] = level != 0; if (pin == PIN_EPD_DC) W->panel.dc = level; if (pin == PIN_EPD_RST && is_out[pin]) panel_reset((int)level);
    return ESP_OK;
}
int gpio_get_level(int pin)
{
    burn(1);
    if (pin == PIN_BUTTON) return !button_at(W->now);
    if (pin == PIN_EPD_BUSY) return !panel_busy();
    return is_out[pin] ? out[pin] : 1;
}
esp_err_t gpio_set_pull_mode(int pin, gpio_pull_mode_t m) { (void)pin; (void)m; return ESP_OK; }
esp_err_t gpio_sleep_sel_dis(int pin) { (void)pin; return ESP_OK; }
esp_err_t gpio_sleep_sel_en(int pin) { (void)pin; return ESP_OK; }
esp_err_t gpio_wakeup_enable(int pin, gpio_int_type_t t) { if (W->now >= W->numb_from && W->now < W->numb_to) return ESP_ERR_INVALID_ARG; light_wake[pin] = t == GPIO_INTR_HIGH_LEVEL ? 2 : 1; return ESP_OK; }
esp_err_t gpio_wakeup_disable(int pin) { light_wake[pin] = 0; return ESP_OK; }
esp_err_t gpio_hold_en(int pin) { (void)pin; return ESP_OK; }
esp_err_t gpio_hold_dis(int pin) { (void)pin; return ESP_OK; }
void gpio_deep_sleep_hold_en(void) { }
void gpio_deep_sleep_hold_dis(void) { }

esp_err_t adc_oneshot_new_unit(const adc_oneshot_unit_init_cfg_t *c, adc_oneshot_unit_handle_t *o) { (void)c; *o = NULL; return ESP_OK; }
esp_err_t adc_oneshot_del_unit(adc_oneshot_unit_handle_t u) { (void)u; return ESP_OK; }
esp_err_t adc_oneshot_config_channel(adc_oneshot_unit_handle_t u, int ch, const adc_oneshot_chan_cfg_t *c) { (void)u; (void)ch; (void)c; return ESP_OK; }
esp_err_t adc_oneshot_read(adc_oneshot_unit_handle_t u, int ch, int *raw) { (void)u; (void)ch; burn(30); int mv = W->now >= W->low_from && W->now < W->low_to ? 3300 : W->mv; if (!mv) return ESP_ERR_TIMEOUT; *raw = button_at(W->now) ? 0 : mv * 100 / 145; return ESP_OK; }
esp_err_t adc_cali_create_scheme_curve_fitting(const adc_cali_curve_fitting_config_t *c, adc_cali_handle_t *o) { (void)c; *o = NULL; return ESP_OK; }
esp_err_t adc_cali_delete_scheme_curve_fitting(adc_cali_handle_t h) { (void)h; return ESP_OK; }
esp_err_t adc_cali_raw_to_voltage(adc_cali_handle_t h, int raw, int *mv) { (void)h; *mv = raw; return ESP_OK; }

// ---- USB: the data lines, the serial port, the computer ----

static uint32_t conf0 = USB_SERIAL_JTAG_USB_PAD_ENABLE | USB_SERIAL_JTAG_DP_PULLUP, mux18, mux19;
uint32_t sim_reg_read(uint32_t r)
{
    switch (r) {
    case USB_SERIAL_JTAG_CONF0_REG: return conf0;
    case IO_MUX_GPIO18_REG: return mux18;
    case IO_MUX_GPIO19_REG: return mux19;
    case RTC_SLOW_CLK_CAL_REG: return CAL;
    case GPIO_IN_REG: {
        bool low = cable_now() == COMPUTER || cable_now() == HUB;       // 15 kOhm to ground on both lines; the chip's 1.5 kOhm wins on D+, its weak pull-up does not
        bool dm = !low && mux18 & FUN_PU, dp = conf0 & USB_SERIAL_JTAG_DP_PULLUP || (!low && mux19 & FUN_PU);
        return (uint32_t)dm << PIN_USB_DM | (uint32_t)dp << PIN_USB_DP;
    }
    }
    wrong("a register nobody told the simulation about"); return 0;
}
void sim_reg_write(uint32_t r, uint32_t v)
{
    if (r == USB_SERIAL_JTAG_CONF0_REG) conf0 = v; else if (r == IO_MUX_GPIO18_REG) mux18 = v; else if (r == IO_MUX_GPIO19_REG) mux19 = v;
    else if (r != GPIO_ENABLE_W1TC_REG) wrong("a register nobody told the simulation about");
}

static uint8_t rx[65536]; static size_t rx_n;       // computer -> frame
static size_t tx_full;                              // frame -> nobody
static proto_parser_t heard;
void (*computer)(void), (*outside)(void); bool (*outside_asleep)(uint64_t wake);
uint8_t answer[4300]; int answer_len;
static int answer_status = -1; static uint16_t answer_seq;
bool usb_serial_jtag_is_connected(void) { return connected() || W->now < W->boot + 4000; }       // as ESP-IDF does: yes, until it is sure of the opposite
esp_err_t usb_serial_jtag_driver_install(usb_serial_jtag_driver_config_t *c) { (void)c; if (W->now >= W->usb_from && W->now < W->usb_to) sim_abort(); return ESP_OK; }
esp_err_t usb_serial_jtag_wait_tx_done(TickType_t wait) { (void)wait; return ESP_OK; }
int usb_serial_jtag_read_bytes(void *b, uint32_t n, TickType_t wait)
{
    uint64_t end = deadline(wait);
    while (!rx_n && W->now < end) wait_for(&rx_n, end);
    if (n > rx_n) n = (uint32_t)rx_n;
    memcpy(b, rx, n); memmove(rx, rx + n, rx_n - n); rx_n -= n;
    if (n) wait_for(NULL, W->now + n);              // about 1 MB/s; the processor waits for it
    return (int)n;
}
static void got(void *ctx, const proto_frame_t *f) { (void)ctx; if (f->seq == answer_seq && f->len) { answer_status = f->payload[0]; answer_len = f->len - 1; memcpy(answer, f->payload + 1, (size_t)answer_len); ready(answer); } }
int usb_serial_jtag_write_bytes(const void *b, size_t n, TickType_t wait)
{
    if (!connected()) {                             // the buffer fills up, then nothing goes any more
        if (tx_full + n <= 8192) { tx_full += n; return (int)n; }
        if (wait) wait_for(NULL, W->now + wait * 1000ull);
        return 0;
    }
    tx_full = 0; burn(n);
    if (outside) { if (W->line_n + n <= sizeof W->line) { memcpy(W->line + W->line_n, b, n); W->line_n += (uint32_t)n; } ready(W->line); return (int)n; }
    proto_feed(&heard, b, n, got, NULL);
    return (int)n;
}
void line_send(const void *b, uint32_t n) { if (rx_n + n <= sizeof rx) { memcpy(rx + rx_n, b, n); rx_n += n; ready(&rx_n); } }
bool line_wait(uint64_t until) { if (!W->line_n) wait_for(W->line, until); return W->line_n; }
void hard_reset_now(void) { W->line_n = 0; end_of_start(END_RESET); }
void leave_now(void) { W->now = W->until; end_of_start(END_STORY); }
void end_now(int end) { end_of_start(end); }
int ask(uint8_t type, const void *payload, int len)
{
    static uint8_t f[PROTO_MAX_FRAME];
    if (!connected()) return -1;
    size_t n = proto_build(f, sizeof f, type, ++answer_seq, payload, (size_t)len);
    answer_status = -1;
    memcpy(rx + rx_n, f, n); rx_n += n; ready(&rx_n);
    for (uint64_t end = W->now + 12 * SEC; answer_status < 0 && W->now < end && connected();) wait_for(answer, W->now + 100000 < end ? W->now + 100000 : end);
    return answer_status;
}
uint32_t picture(uint32_t number, uint8_t *p)
{
    uint32_t x = number;
    for (int i = 0; i < 30000; i++) { x = x * 1664525u + 1013904223u; p[i] = (uint8_t)(x >> 24); }
    wr32(p, PHOTO_MARK + number);
    return crc32_update(0, p, 30000);
}
static uint8_t pixels[30000];
int upload_end(uint32_t number)
{
    uint8_t h[10]; uint32_t crc = picture(number, pixels);
    wr16(h, (uint16_t)number); wr32(h + 2, crc); wr32(h + 6, number);
    int s = ask(0x12, h, 10);
    return s == 0 && (answer_len != 8 || rd32(answer + 4) != crc) ? -2 : s;
}
int upload_begin(uint32_t number)
{
    uint8_t h[80]; char title[24]; int k = snprintf(title, sizeof title, "photo %u", (unsigned)number);
    uint32_t crc = picture(number, pixels);
    memset(h, 0, sizeof h); wr32(h, 30000); wr32(h + 4, crc); wr32(h + 12, number); h[18] = (uint8_t)k; memcpy(h + 19, title, (size_t)k); wr16(h + 19 + k, (uint16_t)number);
    return ask(0x10, h, 21 + k);
}
int upload_data(uint32_t number)
{
    uint8_t d[4 + 4096]; int s = 0; picture(number, pixels);
    for (int o = 0; o < 30000 && !s; o += 4096) { int n = 30000 - o > 4096 ? 4096 : 30000 - o; wr32(d, (uint32_t)o); memcpy(d + 4, pixels + o, (size_t)n); s = ask(0x11, d, 4 + n); }
    return s;
}
int upload(uint32_t number) { int s = upload_begin(number); if (!s) s = upload_data(number); return s ? s : upload_end(number); }
static void outside_task(void *arg) { (void)arg; outside(); }
static void computer_task(void *arg) { (void)arg; do { while (!connected()) pause_us(W->quick ? 1000 : 100000); pause_us(W->quick ? 1000 : 200000); } while (!connected()); if (computer) computer(); }

// ---- sleep ----

static uint64_t timer_us; static bool pin_on; static int pin_level;
static void (*stub)(void);
uint32_t esp_sleep_get_wakeup_causes(void) { return W->causes; }
esp_err_t esp_sleep_enable_timer_wakeup(uint64_t us)
{
    if (W->now >= W->arm_from && W->now < W->arm_to) { if (W->arm_times && us != 1000000 && !--W->arm_times) W->arm_to = 0; return ESP_ERR_INVALID_ARG; }     // (1 s: light sleep)
    timer_us = us; return ESP_OK;
}
esp_err_t esp_sleep_enable_gpio_wakeup(void) { return ESP_OK; }
esp_err_t esp_deep_sleep_enable_gpio_wakeup(uint64_t mask, esp_deepsleep_gpio_wake_up_mode_t mode)
{
    if (mask != 1ull << PIN_BUTTON) { wrong("another wake-up pin than the button"); return ESP_ERR_INVALID_ARG; }
    if (W->now >= W->pin_from && W->now < W->pin_to) return ESP_ERR_INVALID_ARG;
    pin_on = true; pin_level = mode == ESP_GPIO_WAKEUP_GPIO_HIGH; return ESP_OK;
}
esp_err_t esp_sleep_disable_wakeup_source(esp_sleep_source_t s) { (void)s; timer_us = 0; pin_on = false; return ESP_OK; }
esp_err_t esp_light_sleep_start(void)
{
    if (W->now >= W->refuse_from && W->now < W->refuse_to) return ESP_FAIL;
    uint64_t t = timer_us ? W->now + timer_us : NEVER;
    if (light_wake[PIN_EPD_BUSY] == 2 && !(W->panel.asleep || W->panel.hung || !W->panel.reset)) { uint64_t r = W->panel.busy > W->now ? W->panel.busy : W->now; if (r >= W->dead_from && r < W->dead_to) r = W->dead_to; if (r < t) t = r; }
    if (light_wake[PIN_BUTTON]) { uint64_t r = button_next(W->now, light_wake[PIN_BUTTON] - 1); if (r < t) t = r; }
    if (t == NEVER) { if (!light_wake[PIN_BUTTON]) wrong("light sleep, and nothing ends it"); t = W->until; }
    W->causes = timer_us && t == W->now + timer_us ? BIT(ESP_SLEEP_WAKEUP_TIMER) : BIT(ESP_SLEEP_WAKEUP_GPIO);
    uint64_t d = t - W->now;
    wdt_fed += d; idle_at += d;                      // the watchdog and the tasks stand still, the last watchdog only if it was told to
    if (W->last.stands) W->last.at += d;
    for (int i = 0; i < nT; i++) if (&T[i] != me && !T[i].far && T[i].wake != NEVER) T[i].wake += d;
    light_from = W->now; pass(t); W->light += d; light_from = 0; burn(300);
    light_until = W->now;
    return ESP_OK;
}
void esp_default_wake_deep_sleep(void) { }
void esp_set_deep_sleep_wake_stub(void (*f)(void)) { stub = f; }
void esp_deep_sleep_start(void)
{
    panel_until(W->now);
    if (W->panel.powered && W->panel.reset && !W->panel.missed) wrong("deep sleep while the panel's high voltage is on");
    if (W->last.on && !W->last.stands && !W->last.whole) wrong("a watchdog that would reset only a part of the chip that has no power");
    if (!timer_us && !pin_on && !(W->last.on && !W->last.stands)) wrong("deep sleep without any way to wake up");
    if (W->sensing && W->now > W->deaf) wrong("deep sleep with the motion sensor running");
    W->wake_timer = timer_us ? W->now + timer_us : 0; W->wake_pin = pin_on; W->wake_level = pin_level; W->stub = stub;
    if (W->verbose) printf("%12.3f  -- deep sleep, %s%s%s\n", W->now / 1e6, timer_us ? "timer " : "no timer", pin_on ? pin_level ? ", button up" : ", button" : "", W->last.on ? ", the last watchdog" : "");
    end_of_start(END_SLEEP);
}

// ---- the story ----

static void main_task(void *arg) { (void)arg; app_main(); }
static uint32_t early(void) { uint32_t x = W->early_rnd; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return W->early_rnd = x; }
static void one_start(void)
{
    fflush(stdout);
    pid_t p = fork();
    if (p < 0) { perror("fork"); exit(2); }
    if (p) {
        int st; while (waitpid(p, &st, 0) < 0 && errno == EINTR) { }
        if (!WIFEXITED(st) || WEXITSTATUS(st)) { snprintf(W->error, sizeof W->error, "the program itself died: status %d, %.3f s after the start", st, (W->now - W->boot) / 1e6); W->now = W->until; }
        return;
    }
    memcpy(__start_rtc_noinit, W->rtc_noinit, (size_t)(__stop_rtc_noinit - __start_rtc_noinit));
    bool slept = W->reason == ESP_RST_DEEPSLEEP;
    if (slept) memcpy(__start_rtc_data, W->rtc_data, (size_t)(__stop_rtc_data - __start_rtc_data));
    W->boot = W->now; W->light = W->panel_on = 0; W->erased = W->draws = W->flashes = W->line_n = 0; W->host = false; W->alone = W->now; W->flash_us = 0;
    W->last.on = false;
    start_t *s = &W->start[W->starts]; memset(s, 0, sizeof *s);
    s->at = W->boot; s->reason = (uint8_t)W->reason; s->by_button = slept && !(W->causes & BIT(ESP_SLEEP_WAKEUP_TIMER));      // before the loader: it may not get further than that
    W->early_at = 0;
    if (W->early && early() % (unsigned)W->early == 0) {
        static const int HOW[] = { END_CRASH, END_CRASH, END_CRASH, END_CRASH, END_WATCHDOG, END_RESET, END_DIP, END_HANGS };
        W->early_at = W->now + 1 + early() % (slept ? 130000 : 400000); W->early_end = HOW[early() % 8]; if (W->early_end == END_DIP) W->dips = 1;
    }
    loading = true; if (slept && W->stub) W->stub();
    srand((unsigned)(W->now / 1000) + 7);
    pass(W->now + (slept ? 30000 : 300000));        // loader and system start
#ifdef BOARD_LOADER
    if (!loader()) end_of_start(END_OTHER);
#endif
    loading = false;
    if (W->verbose) printf("%12.3f  ** start %d, reason %d%s\n", W->now / 1e6, W->starts, W->reason, slept ? s->by_button ? " (button)" : " (timer)" : "");
    W->boot = W->now;                               // the program's own clock begins here
    s->at = W->boot;
    idle_at = W->now; wdt_on = true; wdt_fed = NEVER / 2;       // the idle task is watched from the beginning
    task_new(main_task, "main", NULL, 1);
    if (outside) task_new(outside_task, "outside", NULL, 0)->far = true; else task_new(computer_task, "computer", NULL, 0);
    schedule();
}

void press(uint64_t at, uint64_t for_us) { W->press[W->presses].from = at; W->press[W->presses++].to = at + for_us; }
void plug(uint64_t from, uint64_t to, int kind) { W->cable[W->cables].from = from; W->cable[W->cables].to = to; W->cable[W->cables++].kind = kind; }

void world_new(void)
{
    if (!W) W = mmap(NULL, sizeof *W, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    memset(W, 0, offsetof(world_t, flash));
    memset(W->flash, 0xFF, sizeof W->flash);
    W->flash[HALF(0)] = 0xE9; world_other("picpak_family");
    for (size_t i = 0; i < sizeof W->rtc_noinit; i++) W->rtc_noinit[i] = (uint8_t)rand();
    W->noise = 2463534242u; W->most = 1000; W->mv = 4000; W->ota = ESP_OTA_IMG_VALID; W->reason = ESP_RST_POWERON; W->panel.reset = W->sensing = true; W->panel.screen = UINT32_MAX;
    if (V14) install_first();
    computer = NULL;
}

// A photo area of n slots is as good as the whole one for this, and 50 times faster. The two programs and the loader's records belong to it as well
static world_t *kept; static int kept_slots;
static void world_copy(world_t *to, const world_t *from)
{
    const uint32_t part[][2] = { { CFG_OFFSET, CFG_SIZE }, { 0x49000, 0x2000 }, { HALF(0), 0x1000 }, { HALF(0) + NOTE_AT, 0x1000 }, { HALF(1), 0x1000 }, { HALF(1) + NOTE_AT, 0x1000 },
                                 { PHOTOS_OFFSET, 0x10000 + (uint32_t)kept_slots * 0x8000 } };
    memcpy(to, from, offsetof(world_t, flash));
    for (size_t i = 0; i < sizeof part / sizeof part[0]; i++) memcpy(to->flash + part[i][0], from->flash + part[i][0], part[i][1]);
}
void world_keep(int slots) { if (!kept) kept = malloc(sizeof *kept); kept_slots = slots; world_copy(kept, W); }
void world_back(void) { world_copy(W, kept); }

void power_on(void)
{
    for (size_t i = 0; i < sizeof W->rtc_noinit; i++) W->rtc_noinit[i] = (uint8_t)rand();
    W->power = W->now; W->clock = 0; W->reason = ESP_RST_POWERON;
    if (W->panel.done) W->panel.screen = UINT32_MAX;
    W->panel.done = 0; W->panel.powered = W->panel.asleep = W->panel.hung = W->panel.missed = false; W->panel.reset = true;
}

void limit_reached(void)
{
    W->reason = ESP_RST_WDT; W->causes = 0;
    if (W->limit_takes < 2) { W->power = W->now; W->clock = 0; }
    if (W->limit_takes == 1) for (size_t i = 0; i < sizeof W->rtc_noinit; i++) W->rtc_noinit[i] = (uint8_t)rand();
}

static uint64_t enough;
void run_until_asleep(uint64_t from, uint64_t until) { enough = from; run(until); enough = 0; }
void run(uint64_t until)
{
    W->until = until;
    while (W->now < until && !*W->error) {
        if (W->sleeping) {
            const uint64_t alarm = W->last.on && !W->last.stands ? W->last.at : NEVER;
            uint64_t t = W->wake_timer ? W->wake_timer : NEVER, b = W->wake_pin && !(W->wake_level && W->now >= W->unseen_from && W->now < W->unseen_to) ? button_next(W->now, W->wake_level) : NEVER, w = t < b ? t : b;
            if (alarm < w) w = alarm;
            uint64_t cut = W->cut_at > W->now ? W->cut_at : NEVER;      // a sleeping chip notices no reset by the USB lines, but the battery being taken out
            for (int i = 0; i < W->strikes; i++) if (W->strike[i].end == END_CUT && W->strike[i].at > W->now && W->strike[i].at < cut) cut = W->strike[i].at;
            if (cut < w && cut < until) { W->now = cut + 1000; W->sleeping = false; W->causes = 0; power_on(); continue; }
            if (outside_asleep && outside_asleep(w < until ? w : until)) continue;      // something may have changed
            if (enough && w > enough) { if (W->now < enough) W->now = enough; return; }
            if (w >= until) { W->now = until; return; }
            W->now = w; W->sleeping = false; W->reason = ESP_RST_DEEPSLEEP;
            W->causes = (b <= t ? BIT(ESP_SLEEP_WAKEUP_GPIO) : 0) | (t <= b ? BIT(ESP_SLEEP_WAKEUP_TIMER) : 0);
            if (w == alarm) limit_reached();
        }
        one_start();
        if (*W->error || W->now >= until) return;
        if (W->ota == ESP_OTA_IMG_PENDING_VERIFY && !W->no_other) { W->ota = ESP_OTA_IMG_ABORTED; W->now = until; return; }      // the loader gives a new version one try
        W->causes = 0;
        switch (W->start[W->starts - 1].end) {
        case END_SLEEP: W->sleeping = true; break;
        case END_RESTART: W->reason = ESP_RST_SW; break;
        case END_WATCHDOG: W->reason = ESP_RST_TASK_WDT; break;
        case END_LIMIT: limit_reached(); break;
        case END_RESET: W->reason = ESP_RST_USB; W->now += W->visit; if (W->visit && W->left) limit_reached(); break;
        case END_OTHER: return;
        case END_GO_BACK: W->now = until; return;             // the version before is back: not this story's any more
        case END_CUT: power_on(); break;
        case END_DIP: W->reason = ESP_RST_BROWNOUT; if (W->dips % 10 == 5) { W->power = W->now; W->clock = 0; } if (W->dips % 10 == 2) for (size_t i = 0; i < sizeof W->rtc_noinit; i++) W->rtc_noinit[i] = (uint8_t)rand(); break;
        default: W->reason = ESP_RST_PANIC;
        }
    }
}
