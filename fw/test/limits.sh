# SPDX-License-Identifier: MIT
# Limits for everything the host tests start. To be sourced by their scripts:
#   job CMD ...    runs CMD in the background, as soon as fewer than $PLACES jobs of this script are running
#   jobs_done      waits for all of them; false if one has failed
#   alone NAME [N]  from here to the end of the script, no other script on this computer that says the same runs at the same time. N: not more than so many of them
#
# Why: on 2026-12-23 some eleven builds ran at the same time, each with 34 compilers at once. 150 compilers wanted 14 GB, and the whole session was killed.
# The victim was a test with the address sanitizer. Its 21 TB are only reserved addresses, as always with that sanitizer, not memory; it used 350 MB, because
# freed memory is kept for a while (quarantine), 256 MB by default.
PLACES=${PICPAK_JOBS:-$(($(nproc) < 8 ? $(nproc) : 8))}
# Programs with the address sanitizer cannot start under ulimit -v, so they get their limits in another way. All others: 3 GB of addresses.
export ASAN_OPTIONS=quarantine_size_mb=16:hard_rss_limit_mb=1024:max_allocation_size_mb=512${ASAN_OPTIONS:+:$ASAN_OPTIONS}
limited() ( ulimit -v 3000000; "$@" )
# If memory runs out nevertheless, the tests go first, not whoever has started them.
command -v choom > /dev/null && choom -n 1000 -p $$ > /dev/null 2>&1

pids=()
job() { while [ "$(jobs -rp | wc -l)" -ge "$PLACES" ]; do wait -n; done; "$@" & pids+=($!); }
jobs_done() { local p rc=0; for p in "${pids[@]}"; do wait "$p" || rc=1; done; pids=(); return $rc; }
alone() { local k=0; while k=$((k % ${2:-1} + 1)); do exec 9> "${TMPDIR:-/tmp}/picpak-$1-$(id -u)$([ $k = 1 ] || echo "-$k").lock" || return 1; ! flock -w 1 9 || return 0; done; }
