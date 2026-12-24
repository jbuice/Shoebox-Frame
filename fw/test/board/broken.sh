#!/bin/bash
# SPDX-License-Identifier: MIT
# Does the judge of the random lives (test_chance.c) notice it when a promise is broken? Each time one line of the firmware is spoilt, in a copy, and then he has to find something in one of
# these lives, and say it with these words. A line that is not there any more is a failure, too: then this file is out of date.
#   broken.sh [NAME ...]
cd "$(dirname "$0")" || exit 1
. ../limits.sh
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT; ONLY=" $* "; bad=0; names=()

# one life after the other, until he says it
hunt() {
  local d=$1 words=$2 l
  for ((l = $3; l <= $4; l++)); do
    "$d/chance" $l $l 2>&1 | grep "^REASON" > "$d/said"
    grep -E "$words" "$d/said" > "$d/found" && { echo $l > "$d/life"; return; }
    cat "$d/said" >> "$d/other"
  done
}
# NAME | FILE | FROM TO, the lives | what he has to say | then the line as it is, and the spoilt one
spoilt() {
  local name=$1 file=$2 lives=$3 words=$4 old=$5 new=$6
  [ "$ONLY" = "  " ] || [[ $ONLY == *" $name "* ]] || return
  mkdir -p "$T/$name/fw" && cp -r ../../main ../../version.txt "$T/$name/fw/" || exit 1
  python3 -I - "$T/$name/fw/main/$file" "$old" "$new" <<'P' || { echo "FAILED: $name: this line is not in $file, or not once: $old"; bad=1; return; }
import sys
name, old, new = sys.argv[1:]; text = open(name).read()
if text.count(old) != 1: sys.exit(1)
open(name, "w").write(text.replace(old, new))
P
  names+=("$name"); job try "$T/$name" "$words" $lives
}
try() { STORY=test_chance.c bash build.sh "$1/chance" "$1/fw/main" -Wno-error -w > "$1/other" 2>&1 && hunt "$@"; }

spoilt unreadable-counts store_core.c "1 24" "came again|the next photo cannot be read|twice|first one of the next" \
  's->mark[slot] |= M_MISSED;' 's->mark[slot] |= M_MISSED; round_saw(s, slot);'
spoilt older-list store_core.c "1 48" "is in the list again|must be|has another number|the frame says that photo" \
  'if (!proves_itself(s, best)) return ST_ERR_LOST;' ''
spoilt end-forgotten main.c "1 96" "came again|first one of the next" \
  'if (!s_show.running && s_confirmed && store_works() && g->draw == DRAW_RUNNING && display_complete(g->no))' 'if (0)'
spoilt no-watchdog sleep.c "1 48" "awake on battery" \
  '    if (ms) wdt_hal_init(&w, WDT_RWDT, 0, false);' '    ms = 0;'
spoilt order-ignored store_core.c "1 48" "by the order that was confirmed|came again|first one of the next" \
  'memcpy(s->round, s->order, k * sizeof s->order[0]);' ''
spoilt loader-not-held commands.c "1 48" "held for the loader" \
  'if (app_held() && !way_out && f->type != CMD_LIST && f->type != CMD_READ) { fail(RSP_STATE, "held for the loader"); return; }' ''
spoilt settings-not-saved commands.c "1 48" "other settings than the ones that were confirmed|it takes no settings" \
  'if (memcmp(&old, &g_settings, sizeof old) && !settings_save()) { not_confirmed("not confirmed: the settings could not be saved"); return; }' 'if (memcmp(&old, &g_settings, sizeof old)) settings_save();'
spoilt deletion-not-done commands.c "1 24" "in the list again|must be|not there any more" \
  'st_err_t e = st_delete(&g_store, rd32(s_f->payload));' 'st_err_t e = st_delete(&g_store, rd32(s_f->payload)); e = ST_OK;'
spoilt deleted-stays show_core.c "1 48" "still on (its|the) screen" \
  'else if (g->draw != DRAW_IDLE || g->replace || !g->shown || g->shown == SHOWN_NOTICE || (st_is_photo(g->shown) && !here(w, g->shown)))' 'else if (!g->shown)'
spoilt planned-by-computer main.c "1 48" "another picture, but in" \
  'else if (P.every == PLAN_OPEN ||' 'else if ((P.every == PLAN_OPEN && host_now()) ||'
spoilt count-believed guard.c "840 860" "again and again|does not sleep|in a day" \
  'return (s_ram >= 0 || s_noted) && !s_again;' 'return true;'
jobs_done
for name in "${names[@]}"; do
  if [ -s "$T/$name/life" ]; then printf '%-20s life %s: %s\n' "$name" "$(cat "$T/$name/life")" "$(head -1 "$T/$name/found" | sed 's/^REASON //; s/   \[.*//' | cut -c1-170)"
  else echo "FAILED: the judge does not notice $name. He says: $(head -1 "$T/$name/other" | cut -c1-170)"; bad=1; fi
done
[ $bad = 0 ] && echo "the judge notices all of them"; exit $bad
