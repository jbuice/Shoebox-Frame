// SPDX-License-Identifier: MIT
// The simulated world around the firmware: battery, button, cable, computer, panel, flash, time. See board.c.
#pragma once
#include "esp.h"
#include "../formats.h"

enum { NOTHING, COMPUTER, HUB, CHARGER };                             // at the other end of the cable; HUB: a hub or computer that never talks to the frame
enum { END_SLEEP = 1, END_RESTART, END_CRASH, END_WATCHDOG, END_CUT, END_RESET, END_GO_BACK, END_STORY, END_DIP, END_LIMIT, END_OTHER, END_HANGS };     // DIP: the supply has broken down for a moment
                                                                      // (brown-out). LIMIT: the watchdog that runs on the slow clock and needs nothing of the program. OTHER: loader.h. HANGS: only for
                                                                      // `strike`: the loader does not go on from there, until its own watchdog of that kind comes
#define END_NAMES { "?", "sleep", "restart", "crash", "watchdog", "power cut", "reset", "goes back", "end", "brown-out", "the last watchdog", "another program", "the loader hangs" }

typedef struct {                       // one waking period: from a start to the end of it
    uint64_t at, awake, light, panel;  // when; microseconds awake, of it in light sleep, with the panel's high voltage on
    uint64_t timer, alarm;             // the timer it armed for its deep sleep, 0 = none; when the last watchdog will end that sleep, 0 = it is off
    uint64_t alone, flash;             // microseconds awake since a computer was last there; in these the flash chip was at work, writing or erasing
    uint64_t listed;                   // when it has written into the list of photos the last time, 0 = not at all
    uint32_t erased;                   // flash sectors erased
    uint8_t reason, end, draws;        // esp_reset_reason_t, END_*, refreshes begun
    uint8_t flashes;                   // so often the light has gone on
    bool button, by_button, host;      // armed the button; woke up by it; a computer was there
    bool lines;                        // a computer or a hub was at the cable: the data lines say that a computer may be there
    bool early;                        // the chance of the story has ended it in its first tenth of a second (world_t.early)
} start_t;
// A completed refresh. photo: number in the picture's first bytes, 0 = a page of the frame. page: the colour of the bar at its top tells which one. wrong: so many of its bytes are not as
// the computer has sent them
// missed: the panel was dead for a moment, and has not heard all that it was told. Then the one in pic[] is an old picture once more. And the one in deemed[] nobody has seen: the command to draw it was lost (given at
// `from`), or the picture itself. But whoever sees only the BUSY line has to take it for complete at that time: a panel that is ready again so soon looks like a slow one
enum { PAGE_INFO, PAGE_BLANK, PAGE_NOTICE, PAGE_WELCOME };
typedef struct { uint64_t at, from; uint32_t photo; bool host, missed; uint8_t page; uint16_t wrong; } picture_t;
// What the flash says is not what it holds: only blank cells, something else each time, or an error. LIE_DEAD: nothing can be written or erased there either. LIE_CRASH: the program crashes from what it reads there.
// LIE_DIP: when it reads there the supply breaks down
enum { LIE_BLANK = 1, LIE_NOISE, LIE_ERROR, LIE_DEAD, LIE_CRASH, LIE_DIP };
typedef struct {
    uint64_t from, to; uint32_t at, n; int what;       // in this time, for this part of the flash
    int after;                         // ... but not the first so many times
    int times;                         // ... and only so many times, if it is not 0
    bool until_photos;                 // ... and only until the first photo is read
} lie_t;

typedef struct {
    uint64_t now, until;               // microseconds since the story began
    // what the story decides
    struct { uint64_t from, to; int kind; } cable[64];
    struct { uint64_t from, to; } press[16384];
    int cables, presses;
    uint64_t contact_from, contact_to; uint32_t contact_every, contact_for;       // in this time the button is down, too, for so long at the beginning of every so many microseconds: a bad contact
    int mv;                            // battery; 0 = cannot be measured
    uint64_t busy_from, busy_to;       // a refresh begun in this time never ends: the panel stays busy
    uint64_t cold_from, cold_to;       // a refresh begun in this time takes 47 s, longer than any driver waits, but then it is over
    uint64_t drawing_from, drawing_to; int drawing_ends;     // a refresh begun in this time ends the start after five seconds, in this way (END_...)
    uint64_t hang_from, hang_to;       // in this time the SPI driver never comes back from a short transfer to the panel
    uint64_t dead_from, dead_to;       // in this time the panel is dead, or its cable is loose: it says that it is busy, whatever it is told, also after a reset
    uint64_t arm_from, arm_to;         // in this time the timer cannot be armed ...
    int arm_times;                     // ... but not more often than this for a deep sleep, if it is not 0
    uint64_t pin_from, pin_to;         // ... and the button cannot
    uint64_t refuse_from, refuse_to;   // in this time the chip refuses to go to light sleep ...
    uint64_t numb_from, numb_to;       // ... and in this time no pin can be armed for it
    uint64_t frozen_from, frozen_to;   // in this time the clock that the program asks stands still: none of its own time limits ever comes
    uint64_t stuck_from, stuck_to;     // in this time the main program stops in the middle of its work and never goes on
    bool stuck_dog;                    // ... and nor does the watchdog that ESP-IDF has for that
    uint64_t first_from, first_to;     // in this time it does that in its very first steps, when it asks for the reason of its start, and again nothing but the last watchdog notices
    int limit_takes;                   // what the last watchdog takes with it when it resets the chip. 0: the slow clock, which begins anew, but not the memory for deep sleep
                                       // (measured on the test unit); 1: both; 2: neither
    uint64_t crash_after, crash_from, crash_to; int crash_end;       // every start in this time crashes so many microseconds after the program has begun, or ends like this (END_CUT ...)
    uint64_t usb_from, usb_to;         // in this time the program crashes when it wants to use USB: a normal start and safe mode both do
    struct { uint64_t from, to; int place, times, end; bool again, hangs; } trap;     // in this time every start crashes when it comes to this place of the program, but not more often than so many times, if that is not 0.
                                       // end: or it ends like this (END_DIP ...). again: only those that come after a crash. hangs: it stands still there, and nothing but the last watchdog notices (test_wake.c)
    uint64_t cut_at, reset_at;         // the battery is taken out for a moment; a hard reset by the USB lines
    struct { uint64_t at; int end; } strike[64]; int strikes;                // more of these (END_CUT, END_RESET, END_CRASH ...), in any order
    uint64_t quick;                    // a computer is there so long after the start of the program, 0 = 0.9 s. It can be sooner than the program looks for it: the USB part of the chip works while the loader is running, too
    int early; uint32_t early_rnd;     // one start in so many comes to grief before a tenth of a second of our program is over, 0 = none; where its chance comes from
    uint64_t early_at; int early_end;  // ... in this start: when and how
    uint64_t low_from, low_to;         // in this time the battery has 3.3 V
    uint64_t deaf;                     // until then the motion sensor takes no orders
    uint64_t bad_from, bad_to;         // in this time ...
    uint32_t bad_photo;                // ... the picture with this number cannot be read
    uint64_t cfg_from, cfg_to;         // ... and in this time no byte of the settings
    uint32_t worn; uint64_t worn_from; // this sector of the flash chip (its number, 0 = none) takes nothing any more from then on, and nobody says so
    bool worn_erases;                  // ... but it can still be erased. If not, it keeps what it holds
    uint64_t gone_from, gone_to;       // in this time the settings look erased: every byte reads FF, and nobody says that this is wrong
    lie_t lie[8]; int lies;            // more of these, for any place
    uint64_t flip_at; uint32_t flip;   // one wrong bit (its number in the flash chip): at the next read of this place after that time ...
    bool flip_stays;                   // ... or at every read
    uint32_t dead_cell;                // this cell (its number in the flash chip, 0 = none) is 0 after every erase as well
    int chance_in; uint64_t chance_at; uint32_t chance;    // one wrong bit wherever the next read after that time takes place: 1 in the settings, 2 in the photo index;
                                       // 3: a written bit of the index has changed for good, 4: the same in the settings
    uint64_t dip_from, dip_to; int dip;              // in this time the supply breaks down, 3 ms after the panel has been let out of its reset; dip = 1: the memory for
                                                     // deep sleep survives that, 2: it does not, 3: it is no brown-out but a crash, 4: nothing is left of the supply, so the
                                                     // next start is a power-on, 5: as 1, but the clock of the chip begins anew. Several digits: one after the other, the last one first
    int dips;                                        // the rest of them; the last digit is what has just happened
    uint64_t visit; bool left;                       // a reset by the USB lines leads into the loader of the chip, for so long. There the page holds the panel in its reset (flasher.js,
                                                     // _quiet). Then it starts the program; left: it has gone away, and the watchdog that it has set does that
    uint64_t unseen_from, unseen_to;                 // in this time the sleeping chip does not notice that the button is let go
    uint64_t misread_at; int misread;                // the first look at the loader's records after that time has this wrong bit in the state
    int ppm;                                         // so many millionths the slow clock, which counts the time asleep, runs faster than the crystal, which counts the time awake
    uint64_t slow_from, slow_to; int slow;           // in this time every pause of the program lasts so many times as long: months at a computer in a few seconds
    bool verbose;
    // the chip
    int reason; uint32_t causes;
    uint64_t boot, power;              // when this start and the clock began
    uint64_t wake_timer; bool wake_pin; int wake_level;
    void (*stub)(void);
    uint8_t rtc_data[4096], rtc_noinit[4096];
    int64_t clock;                     // system clock minus time since power on
    struct { bool on, stands, whole; uint32_t ticks; uint64_t at; } last;      // the last watchdog: stands: not while the chip sleeps; whole: it resets the part that never sleeps, too
    bool sensing;                      // the motion sensor is running, as the original software may have left it
    int half;                          // the program runs from this half of the flash. -1: nothing starts (only with loader.h)
    bool chosen;                       // loader.h: the loader has chosen a program that this one here cannot play. The next one goes on from there
    int ota;                           // state of the running version in the loader's records; PENDING_VERIFY = on trial: a second start is one too many
    bool no_records;                   // the loader's records cannot be read
    bool no_other;                     // there is nothing else that the loader could start, and it cannot write down that a new copy has failed: it starts it again, each time with PENDING_VERIFY
    int step;                          // for the computer's part of a story: survives restarts of the frame
    // what was being written or erased in the flash when a start ended: cells between 0 and 1, which say something else at each reading, until the sector has been erased
    struct { uint32_t at, n; uint8_t bits[64]; } weak[16]; uint32_t noise;
    bool firm;                         // ... or only until a 0 has been written there once more. Nobody has measured which of the two it is: the stories have to stand both
    // the panel lives on when the chip restarts
    struct { bool reset, asleep, powered, hung, dc; uint64_t busy, done; uint32_t data, screen; uint8_t cmd; uint32_t got; uint8_t sent[30000], image[30000];
        uint8_t told, page; uint32_t meant; bool missed, old; uint64_t when[256]; } panel;       // the last command and the last picture that it was told, whether it has heard them or not; it has missed something since
                                       // its reset; that picture; when each command was given the last time
    // what has been seen
    uint64_t light, panel_on, alone, flash_us, awake_with_host;
    uint32_t erased, draws, flashes;
    bool host;
    start_t start[40000]; int starts, most;    // more starts than `most` are an error: 1000, unless the story says otherwise
    picture_t pic[3000]; int pics;
    picture_t deemed[64]; int deems;
    bool sleeping;                     // now
    uint32_t wear[0x1000000 / 0x1000];
    uint32_t cfg_work, notes; uint8_t noted;       // so many commands have written or erased something where the settings are; so often the count of the crashes has been saved there, and what (test_wake.c)
    uint8_t line[1 << 16]; uint32_t line_n;     // what the frame has sent and nobody has read yet (only with `outside`)
    char error[200];                   // something that must never happen, whatever the story is
    _Alignas(16) uint8_t own[65536];                // what a story wants to remember over the starts of the frame
    uint8_t flash[0x1000000];
} world_t;
extern world_t *W;

#define SEC 1000000ull
#define HOUR (3600 * SEC)
#define DAY (24 * HOUR)
void world_other(const char *project); // the name of the program in the other half: at first it is ours. NULL = there is nothing
void world_new(void);                  // a frame with our software, confirmed, nothing stored, full battery; it starts at time 0. From 1.4 on with what the installer leaves there
// What the installer leaves on the frame besides the program (docs/DESIGN.md, sections 3 and 4). For a first installation: the first settings, and its note. For an update: only its note, with what the version
// before has said last. settings: 104 bytes, or NULL = as they are on the frame, which then has to have the present format. false: the installer would have refused, the frame's settings are not in order
void install_first(void);              // the settings of a new frame, in the format of the program that is on it, and the note for a first installation
void install_first_of_14(void);        // the same as version 1.4 had them: for a frame that begins there and has had an update
#define MUST __attribute__((warn_unused_result))      // nobody may overlook this answer, it does not compile then: whatever is refused would quietly make another story of it
MUST bool install_update(uint32_t records, uint32_t photos, uint32_t erasing, const uint8_t *settings);
void world_lie(uint64_t from, uint64_t to, uint32_t at, uint32_t n, int what);
void power_on(void);                   // the battery is put in: nothing is left but the flash and what is on the screen
void limit_reached(void);              // the last watchdog has reset the whole chip, but nothing has lost its power. The one that a page has set in the chip's loader does the same
void run(uint64_t until);              // may be continued only if the frame sleeps then: what a running program knows is lost at the end
void run_until_asleep(uint64_t from, uint64_t until);      // until it sleeps at or after the first time; W->sleeping is false if it does not before the second
void world_keep(int slots);            // remember this moment, with so many photo slots, ...
void world_back(void);                 // ... and return to it
void press(uint64_t at, uint64_t for_us);
void plug(uint64_t from, uint64_t to, int kind);
extern void (*computer)(void);         // what the computer does each time it has recognised the frame; may block

// Instead of `computer`: somebody outside this program (serve.c). Runs as a task while the frame is awake; asleep: called again and again until it returns false = it
// is time to wake up, W->now has been moved there.
extern void (*outside)(void); extern bool (*outside_asleep)(uint64_t wake);
void line_send(const void *b, uint32_t n);
bool line_wait(uint64_t until);        // is there something to read? Waits until then
void hard_reset_now(void); void leave_now(void); void end_now(int end);      // end: this start is over at this moment (END_DIP ...)

// for the computer: one request, its answer in answer[]. The status byte, or -1 without any answer
extern uint8_t answer[4300]; extern int answer_len;
MUST int ask(uint8_t type, const void *payload, int len);
void pause_us(uint64_t us);
bool connected(void);
uint32_t picture(uint32_t number, uint8_t *to);     // the 30000 bytes of this photo; its checksum
MUST int upload(uint32_t number);      // photo with this number in its first bytes, title "photo <number>"; the status
MUST int upload_begin(uint32_t number);
MUST int upload_data(uint32_t number);
MUST int upload_end(uint32_t number);  // only the end of it, once more: 0 = it is on the frame
#define PHOTO_MARK 0x6A000000u         // + number: the first four bytes of a picture. The pages of the frame begin with white: 0x55555555
