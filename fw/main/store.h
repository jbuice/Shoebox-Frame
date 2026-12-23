// SPDX-License-Identifier: MIT
#pragma once
#include "store_core.h"
extern store_t g_store;
bool store_has_list(void);      // before anything else: has a version of ours ever used the photo area? Looks only at the first word of each index sector
st_err_t store_init(void);      // mounts the photo area; on a reading error it tries a few times
void store_recover(void);       // mount again after an error; call now and then while !g_store.ready || g_store.suspect
bool store_works(void);
// Before anything is said about the photos: mount again after an error, and write down what the next start might see differently. false: nothing can be said now
bool store_settle(void);
bool store_lost(void);          // the photo list is damaged beyond doubt (ST_ERR_LOST at the last try): nothing is touched until the owner has everything deleted
st_err_t store_start_over(void);        // ... which is this. Only on the owner's explicit request
// Writing and erasing. Off after the start: a version on trial cannot change one byte of the photo area, whatever command arrives
// or whatever mistake it has. main.c switches it on when this version is confirmed.
void store_allow(bool on);
