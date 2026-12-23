// SPDX-License-Identifier: MIT
#pragma once
#include "store_core.h"
extern store_t g_store;
st_err_t store_init(void);      // mounts the photo area; on a reading error it tries a few times
void store_recover(void);       // mount again after an error; call now and then while !g_store.ready || g_store.suspect
bool store_works(void);
