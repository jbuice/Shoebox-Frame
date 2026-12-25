// SPDX-License-Identifier: MIT
#pragma once
#include "store_core.h"
extern store_t g_store;
st_err_t store_init(void);      // mounts the photo area; on a reading error it tries a few times. After settings_init, and only reads
void store_recover(void);       // mount again after an error; call now and then while !store_works()
// What the last look has shown. None of the three: nobody can say it just now (the flash does not answer, or the settings cannot be read), and it is looked at again
bool store_works(void);
bool store_is_new(void);        // it is certain that no list of photos has ever been begun here: the settings say so, and there is none. store_begin is next
bool store_lost(void);          // there has been one, and none proves to be the newest: nothing is touched until the owner has everything deleted
st_err_t store_begin(void);     // the first, empty list. ST_OK: the store works, and settings_photos_begun is next. Only after that a photo may be taken
// Before anything is said about the photos: mount again after an error, and write down what the next start might see differently. false: nothing can be said now
bool store_settle(void);
st_err_t store_start_over(void);        // deletes everything, whatever is there. Only on the owner's explicit request
// Has the settings remember from which number on a list counts: after the owner has deleted everything (asked), before they are told so. And now and then, for that may have been cut off,
// or the settings did not take it, or they know nothing of this list yet: then once, and never again as long as this list lasts
void store_keep_number(bool asked);
// Writing and erasing. Off after the start: a version on trial cannot change one byte of the photo area, whatever command arrives
// or whatever mistake it has. main.c switches it on when this version is confirmed.
void store_allow(bool on);
