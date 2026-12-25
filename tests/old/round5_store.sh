# SPDX-License-Identifier: MIT
# The list of photos: found by ourselves in this round, in no review; to be sourced by tests/on_old_code.sh. The parts of fw/test/test_store3.c with store_core.c of 1.4.0 and of today, on the same simulated flash.
# In each line of the table: "own", the part of that program, and what it has to say on 1.4.0. The list is lost although it was there twice: with all eight pairs of sectors in use, with two left, right after an update
# from 1.2. And after "delete all" was done, the old list comes back, or the new one takes no change any more.
store5() {
  store_cc() (   # NAME, the folder with the program [more gcc options]
    mkdir "$T/$1" && cp fw/test/*.[ch] "$T/$1/" && cd "$T/$1" && sed -i "s|\"\.\./main/|\"$2/|" ./*.[ch] &&
    cc=(limited gcc -std=gnu11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=all) &&
    "${cc[@]}" '-DRTC_DATA_ATTR=__attribute__((section("rtc")))' -c "$2/store_core.c" && "${cc[@]}" -Dcrc32_update=crc32_shipped -c "$2/proto_core.c" && "${cc[@]}" "${@:3}" test_store3.c fast_crc.c store_core.o proto_core.o -o test )
  job into "$T/cc14" store_cc store_then "$T/r4/fw/main" -DV14; job into "$T/cc15" store_cc store_now "$HERE/fw/main"; jobs_done; ready cc14 cc15 || return
  store_test() { timeout 600 "$T/store_$1/test" "$2"; }
  judged5 store_test <<'E'
own|half|the list was there twice, and it is lost
own|last_two|the list was there twice, and it is lost
own|unwritten|the list is in all the others, and lost
own|unseen|the old list is back
own|hidden|the new list does not work any more
E
}
