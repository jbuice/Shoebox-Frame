#!/bin/bash
# PICPAK stock backup, READ-ONLY. Reads the 16 MiB flash in 1 MiB chunks, twice, with retries,
# so a USB dropout costs one chunk, not the whole run. Never writes or erases the device.
ET=$HOME/.local/share/espenv/bin/esptool
D=$HOME/workspace/projects/picpak/backups/AABBCCDDEEF0; mkdir -p $D/chunks; cd $D
waitdev(){ local end=$((SECONDS+3600)); while [ ! -e /dev/ttyACM0 ]; do [ $SECONDS -gt $end ] && { echo "TIMEOUT waiting for device $(date -u +%H:%MZ)"; exit 2; }; sleep 3; done; sleep 2; }
for pass in 1 2; do
  for i in $(seq 0 15); do
    f=chunks/p${pass}_$(printf %02d $i).bin; [ -s $f ] && [ $(stat -c %s $f) -eq 1048576 ] && continue
    for try in 1 2 3 4 5 6 7 8; do
      waitdev
      $ET --chip esp32c3 -p /dev/ttyACM0 -b 921600 --no-stub --after no-reset read-flash $((i*1048576)) 1048576 $f.tmp >> read.log 2>&1 \
        && [ "$(stat -c %s $f.tmp 2>/dev/null)" = 1048576 ] && { mv $f.tmp $f; break; }
      rm -f $f.tmp; echo "pass $pass chunk $i try $try failed $(date -u +%H:%MZ)" >> retries.log; sleep 5
    done
    [ -s $f ] || { echo "FAILED pass $pass chunk $i after 8 tries"; tail -4 read.log; exit 1; }
    echo "pass $pass chunk $i ok $(date -u +%H:%M:%SZ)" >> progress.log
  done
  cat chunks/p${pass}_*.bin > stock_backup_$pass.bin; echo "pass $pass done $(date -u +%H:%MZ)"
done
sha256sum stock_backup_*.bin | tee SHA256SUMS
echo "retries: $(cat retries.log 2>/dev/null | wc -l)"
if cmp -s stock_backup_1.bin stock_backup_2.bin; then echo "BACKUP OK: both copies identical"; chmod a-w stock_backup_*.bin SHA256SUMS; else echo "BACKUP MISMATCH: $(cmp stock_backup_1.bin stock_backup_2.bin | head -1)"; fi
