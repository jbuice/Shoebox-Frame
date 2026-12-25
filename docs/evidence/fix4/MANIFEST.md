# The logs of this version

Written by `tools/evidence.py`; `tools/evidence.py check` compares it with the logs. `MANIFEST.json` has the same with all checksums in full.

95 logs, 22 of them from the real test frame. Every one has passed.

- program: 1.4.0, build 9eb103cd1, sha256 e6e116ffbd2dd04166292efeb198b5aed51ed4c7984c263bdcdce443a7d84aa1
- picpak.html: sha256 1f0cf2bbb8d13136a6e2b038b4f33252a838ec9f7e8e6e96fabeb29649bd440f
- install.html: sha256 f66c7d4d98571050e25fff4f6b207d0c4fb93c77b504493cdab2e4e5975305c4

| Log | Command | Frame | Result | Seconds | Began | Commit | SHA-256 of the log |
|---|---|---|---|---|---|---|---|
| [backups.txt](backups.txt) | `bash -c 'cd backups/90649Bxxxxxx && ls -l --time-style=long-iso SHA256SUMS stock_backup_1.bin stock_backup_2.bin \| cut -d" " -f1,5- && sha256sum -c SHA256SUMS && echo "files of backups/ in the repository: $(git ls-files . \| wc -l)"'` | none | passed | 0 | 2026-12-24 22:37:13 | e9d31b46 | d6d95c057178 |
| [battery-estimate.txt](battery-estimate.txt) | `python3 -I tools/battery_estimate.py docs/evidence/fix4/device-battery.txt docs/evidence/fix4/device-release.txt` | none | passed | 0 | 2026-12-24 22:37:51 | 870871d3 | 79aa61d47c36 |
| [board-battery.txt](board-battery.txt) | `python3 tests/simulated.py wake cable lowbatt stuck crash sleep` | simulated | passed | 4 | 2026-12-24 23:58:35 | c009b78b | 099c94fe3d6f |
| [board-damaged.txt](board-damaged.txt) | `python3 tests/simulated.py damaged` | simulated | passed | 3 | 2026-12-24 23:58:48 | c009b78b | fa41f2d89a0c |
| [board-endless.txt](board-endless.txt) | `python3 tests/simulated.py endless` | simulated | passed | 3 | 2026-12-24 23:59:04 | c009b78b | c2b2319e9867 |
| [board-erased.txt](board-erased.txt) | `python3 tests/simulated.py -release erased` | simulated | passed | 3 | 2026-12-24 23:58:26 | c009b78b | 3fc30c857946 |
| [board-faults.txt](board-faults.txt) | `python3 tests/simulated.py failures doubts gate miss arming gone limit` | simulated | passed | 4 | 2026-12-24 23:58:30 | c009b78b | c24b22ba319c |
| [board-full.txt](board-full.txt) | `python3 tests/simulated.py full` | simulated | passed | 5 | 2026-12-24 23:59:12 | c009b78b | e4b82d022cba |
| [board-hangs.txt](board-hangs.txt) | `python3 tests/simulated.py hangs` | simulated | passed | 4 | 2026-12-24 23:58:51 | c009b78b | 729c08b45fcd |
| [board-notice.txt](board-notice.txt) | `python3 tests/simulated.py notice` | simulated | passed | 3 | 2026-12-24 23:58:44 | c009b78b | 6cc961b591b4 |
| [board-release-again.txt](board-release-again.txt) | `python3 tests/simulated.py -release release storage` | simulated | passed | 3 | 2026-12-24 23:59:17 | c009b78b | 0859f6351ee2 |
| [board-release.txt](board-release.txt) | `python3 tests/simulated.py -release release storage schedule panel offscreen loader` | simulated | passed | 4 | 2026-12-24 23:58:17 | c009b78b | 9f6c4c29881a |
| [board-resort.txt](board-resort.txt) | `python3 tests/simulated.py resort` | simulated | passed | 4 | 2026-12-24 23:58:56 | c009b78b | 74f302d6cb8f |
| [board-rotation.txt](board-rotation.txt) | `python3 tests/simulated.py -release rotation` | simulated | passed | 6 | 2026-12-24 23:58:11 | c009b78b | 110775a6a0fe |
| [board-rounds-release.txt](board-rounds-release.txt) | `python3 tests/simulated.py -release rounds` | simulated | passed | 4 | 2026-12-24 23:58:22 | c009b78b | cc4ad244c209 |
| [board-rounds.txt](board-rounds.txt) | `python3 tests/simulated.py rounds` | simulated | passed | 4 | 2026-12-24 23:58:39 | c009b78b | 2224838b04af |
| [board-shortwakes.txt](board-shortwakes.txt) | `python3 tests/simulated.py shortwakes` | simulated | passed | 3 | 2026-12-24 23:59:00 | c009b78b | acba54da383c |
| [board-twelve.txt](board-twelve.txt) | `python3 tests/simulated.py twelve` | simulated | passed | 4 | 2026-12-24 23:59:08 | c009b78b | 46d3ecfada76 |
| [device-battery.txt](device-battery.txt) | `~/.local/share/espenv/bin/python tests/device.py wake cable lowbatt stuck crash sleep` | real | passed | 794 | 2026-12-24 22:14:48 | 4f15d741 | 1ff82cccdd31 |
| [device-damaged.txt](device-damaged.txt) | `~/.local/share/espenv/bin/python tests/device.py damaged` | real | passed | 190 | 2026-12-24 22:40:55 | b9f8a756 | f42e007358bc |
| [device-erased.txt](device-erased.txt) | `~/.local/share/espenv/bin/python tests/device.py erased` | real | passed | 380 | 2026-12-24 21:39:38 | 10a8163c | 4888566c3e4b |
| [device-faults.txt](device-faults.txt) | `~/.local/share/espenv/bin/python tests/device.py failures doubts gate miss arming gone limit` | real | passed | 1260 | 2026-12-24 21:53:48 | 2a206311 | a3569b416611 |
| [device-hangs.txt](device-hangs.txt) | `~/.local/share/espenv/bin/python tests/device.py hangs` | real | passed | 480 | 2026-12-24 22:44:06 | b9f8a756 | df3b99d893b6 |
| [device-left-alone.txt](device-left-alone.txt) | `~/.local/share/espenv/bin/python tests/left_alone.py` | real | passed | 144 | 2026-12-24 21:51:09 | 2a206311 | 11bad6af34b3 |
| [device-migration-130-140.txt](device-migration-130-140.txt) | `node web/test/browser/install_device.mjs update backups/90649Bxxxxxx/stock_backup_1.bin` | real | passed | 21 | 2026-12-24 21:22:56 | 3895432d | c7b4a3a0a2c4 |
| [device-notice.txt](device-notice.txt) | `~/.local/share/espenv/bin/python tests/device.py notice` | real | passed | 273 | 2026-12-24 22:36:22 | e9d31b46 | b80dfcd88ac6 |
| [device-owner-back.txt](device-owner-back.txt) | `~/.local/share/espenv/bin/python tests/owner.py save owner-photos-fix4` | real | passed | 0 | 2026-12-25 00:02:50 | c009b78b | 10d7352ee167 |
| [device-owner-empty.txt](device-owner-empty.txt) | `~/.local/share/espenv/bin/python tests/owner.py empty owner-photos-fix4` | real | passed | 140 | 2026-12-24 21:23:18 | 3895432d | 0fce9a31a847 |
| [device-owner-kept.txt](device-owner-kept.txt) | `~/.local/share/espenv/bin/python tests/owner.py save owner-photos-fix4` | real | passed | 0 | 2026-12-24 21:23:18 | 3895432d | 3637a6a0940a |
| [device-owner-restore.txt](device-owner-restore.txt) | `~/.local/share/espenv/bin/python tests/owner.py restore owner-photos-fix4` | real | passed | 21 | 2026-12-24 23:15:21 | 4139e419 | 3cc76591f115 |
| [device-owner-save.txt](device-owner-save.txt) | `~/.local/share/espenv/bin/python tests/owner.py save owner-photos-fix4` | real | passed | 0 | 2026-12-24 21:22:55 | 3895432d | 5248d3441a2f |
| [device-page-update.txt](device-page-update.txt) | `node web/test/browser/device.mjs update` | real | passed | 12 | 2026-12-24 23:15:53 | 4139e419 | dbdb4659a6b2 |
| [device-page.txt](device-page.txt) | `~/.local/share/espenv/bin/python tests/device.py page` | real | passed | 54 | 2026-12-24 21:30:58 | 738d30d8 | 5384e0720629 |
| [device-release.txt](device-release.txt) | `~/.local/share/espenv/bin/python tests/device.py release storage schedule panel offscreen loader` | real | passed | 318 | 2026-12-24 21:25:39 | 738d30d8 | a6ae4b373578 |
| [device-resort.txt](device-resort.txt) | `~/.local/share/espenv/bin/python tests/device.py resort` | real | passed | 361 | 2026-12-24 22:52:06 | b9f8a756 | 9c100441ac4d |
| [device-rotation.txt](device-rotation.txt) | `~/.local/share/espenv/bin/python tests/device.py rotation` | real | passed | 589 | 2026-12-24 23:52:45 | c009b78b | 639caafa0afe |
| [device-rounds-release.txt](device-rounds-release.txt) | `~/.local/share/espenv/bin/python tests/device.py rounds` | real | passed | 465 | 2026-12-24 21:31:53 | 738d30d8 | a39cbeaf826c |
| [device-rounds.txt](device-rounds.txt) | `~/.local/share/espenv/bin/python tests/device.py rounds` | real | passed | 499 | 2026-12-24 22:28:02 | 8bcb92fa | 31e3c9d47a94 |
| [device-shortwakes.txt](device-shortwakes.txt) | `~/.local/share/espenv/bin/python tests/device.py shortwakes` | real | passed | 242 | 2026-12-24 22:58:08 | 6d1f2ff7 | 47ebc8829a66 |
| [device-to-bench.txt](device-to-bench.txt) | `node tools/ppflash.mjs update backups/90649Bxxxxxx/stock_backup_1.bin --app fw/build-bench/picpak_family.bin` | real | passed | 14 | 2026-12-24 21:53:33 | 2a206311 | 5bb587d118a7 |
| [firmware-build.txt](firmware-build.txt) | `bash fw/build.sh compare` | none | passed | 76 | 2026-12-24 23:50:03 | c009b78b | dbe7bbe293bb |
| [firmware-lives.txt](firmware-lives.txt) | `bash tests/lives.sh` | simulated | passed | 73 | 2026-12-24 23:43:06 | c009b78b | a5584e4bc0fa |
| [firmware-parts.txt](firmware-parts.txt) | `bash fw/test/run.sh` | simulated | passed | 412 | 2026-12-24 23:51:19 | c009b78b | 019c6ec887c1 |
| [interrupted-broken.txt](interrupted-broken.txt) | `python3 tests/test_interrupted.py broken_updates_5:before broken_updates_9:after broken_original_3:before broken_original_8:after` | simulated | passed | 520 | 2026-12-25 00:02:36 | c009b78b | 3de7221225be |
| [interrupted-left_alone.txt](interrupted-left_alone.txt) | `python3 tests/test_interrupted.py left_alone` | simulated | passed | 24 | 2026-12-25 00:02:19 | c009b78b | 2cadbf2b1a95 |
| [interrupted-original_0.txt](interrupted-original_0.txt) | `python3 tests/test_interrupted.py original_0` | simulated | passed | 114 | 2026-12-25 00:00:24 | c009b78b | ccbebcb96494 |
| [interrupted-original_1.txt](interrupted-original_1.txt) | `python3 tests/test_interrupted.py original_1` | simulated | passed | 117 | 2026-12-25 00:00:38 | c009b78b | 39ff3a827e37 |
| [interrupted-updates.txt](interrupted-updates.txt) | `python3 tests/test_interrupted.py updates` | simulated | passed | 47 | 2026-12-24 23:59:37 | c009b78b | b23ac1bde6c7 |
| [licences.txt](licences.txt) | `python3 tools/make_notices.py check` | none | passed | 0 | 2026-12-25 00:06:56 | c009b78b | 8b4af00c4560 |
| [migration-from-1.2.0.txt](migration-from-1.2.0.txt) | `bash tests/migration.sh 4a006b4` | simulated | passed | 33 | 2026-12-25 00:34:36 | f6c88cf2 | d5fdfd19f1ff |
| [migration-from-1.3.0.txt](migration-from-1.3.0.txt) | `bash tests/migration.sh cb4f887` | simulated | passed | 33 | 2026-12-25 00:35:10 | f6c88cf2 | c3360944b843 |
| [observer-lives.txt](observer-lives.txt) | `bash fw/test/board/observer.sh lives 241 2400 tttwwppd` | simulated | passed | 994 | 2026-12-24 22:06:14 | f3256664 | 0778b9eec3cf |
| [observer.txt](observer.txt) | `bash fw/test/board/observer.sh` | simulated | passed | 194 | 2026-12-24 23:43:06 | c009b78b | 9657fd88340a |
| [old-code-board3.txt](old-code-board3.txt) | `bash tests/on_old_code.sh board3` | simulated | passed | 32 | 2026-12-24 23:47:32 | c009b78b | 0cc71147c0ad |
| [old-code-board4.txt](old-code-board4.txt) | `bash tests/on_old_code.sh board4` | simulated | passed | 220 | 2026-12-24 23:48:22 | c009b78b | 7b5428ce608e |
| [old-code-firmware.txt](old-code-firmware.txt) | `bash tests/on_old_code.sh firmware` | simulated | passed | 21 | 2026-12-24 23:46:20 | c009b78b | 2a7d2b063700 |
| [old-code-firmware2.txt](old-code-firmware2.txt) | `bash tests/on_old_code.sh firmware2` | simulated | passed | 22 | 2026-12-24 23:46:52 | c009b78b | 36b2da1e562f |
| [old-code-installer.txt](old-code-installer.txt) | `bash tests/on_old_code.sh installer` | simulated | passed | 9 | 2026-12-24 23:46:42 | c009b78b | 861e8a8e26bb |
| [old-code-installer3.txt](old-code-installer3.txt) | `bash tests/on_old_code.sh installer3` | simulated | passed | 11 | 2026-12-24 23:48:04 | c009b78b | 4d29e13b5a72 |
| [old-code-installer4.txt](old-code-installer4.txt) | `bash tests/on_old_code.sh installer4` | simulated | passed | 30 | 2026-12-24 23:48:58 | c009b78b | 19ff0ab29be8 |
| [old-code-page.txt](old-code-page.txt) | `bash tests/on_old_code.sh page` | simulated | passed | 24 | 2026-12-25 00:25:19 | f6c88cf2 | beace042300c |
| [old-code-page2.txt](old-code-page2.txt) | `bash tests/on_old_code.sh page2` | simulated | passed | 131 | 2026-12-25 00:25:43 | f6c88cf2 | 7a45a525a6fd |
| [old-code-page3.txt](old-code-page3.txt) | `bash tests/on_old_code.sh page3` | simulated | passed | 255 | 2026-12-25 00:27:55 | f6c88cf2 | 6d50fdc81911 |
| [old-code-page4.txt](old-code-page4.txt) | `bash tests/on_old_code.sh page4` | simulated | passed | 145 | 2026-12-25 00:32:10 | f6c88cf2 | a56c8c60f0da |
| [old-code-settings3.txt](old-code-settings3.txt) | `bash tests/on_old_code.sh settings3` | simulated | passed | 92 | 2026-12-24 23:47:25 | c009b78b | d9be65259180 |
| [old-code-settings4.txt](old-code-settings4.txt) | `bash tests/on_old_code.sh settings4` | simulated | passed | 18 | 2026-12-24 23:49:29 | c009b78b | 78a463503146 |
| [old-code-store3.txt](old-code-store3.txt) | `bash tests/on_old_code.sh store3` | simulated | passed | 8 | 2026-12-24 23:47:17 | c009b78b | 534d2958016e |
| [old-code-store4.txt](old-code-store4.txt) | `bash tests/on_old_code.sh store4` | simulated | passed | 2 | 2026-12-24 23:49:47 | c009b78b | bc4ae171a763 |
| [old-code-tests2.txt](old-code-tests2.txt) | `bash tests/on_old_code.sh tests2` | simulated | passed | 2 | 2026-12-24 23:47:14 | c009b78b | 15dd00ab28dc |
| [old-code-tools3.txt](old-code-tools3.txt) | `bash tests/on_old_code.sh tools3` | simulated | passed | 5 | 2026-12-24 23:48:16 | c009b78b | 90022a5d3817 |
| [old-code-tools4.txt](old-code-tools4.txt) | `bash tests/on_old_code.sh tools4` | simulated | passed | 12 | 2026-12-24 23:49:50 | c009b78b | 7583bdbdd27e |
| [owner-from-1.2.0.txt](owner-from-1.2.0.txt) | `python3 tests/test_owner.py 4a006b4` | simulated | passed | 8 | 2026-12-24 23:59:21 | c009b78b | 26ef040a3f76 |
| [owner-from-1.3.0.txt](owner-from-1.3.0.txt) | `python3 tests/test_owner.py cb4f887` | simulated | passed | 8 | 2026-12-24 23:59:29 | c009b78b | db68adbc9307 |
| [page-browser.txt](page-browser.txt) | `bash web/test/browser/run.sh` | simulated | passed | 2185 | 2026-12-24 23:43:06 | c009b78b | 50ed8288cf79 |
| [page-parts-long.txt](page-parts-long.txt) | `env LONG=1 bash web/test/run.sh` | simulated | passed | 1021 | 2026-12-24 22:36:46 | e9d31b46 | 86f39b7e82f9 |
| [page-parts.txt](page-parts.txt) | `bash web/test/run.sh` | simulated | passed | 515 | 2026-12-24 23:52:02 | c009b78b | 4a1fc923001a |
| [page-photos-sides.txt](page-photos-sides.txt) | `env PY=tests/simulated_bridge.py UPRIGHT=1,3 node web/test/browser/device.mjs photos` | simulated | passed | 35 | 2026-12-25 00:36:19 | f6c88cf2 | 54b460bbdd34 |
| [page-photos.txt](page-photos.txt) | `env PY=tests/simulated_bridge.py node web/test/browser/device.mjs photos` | simulated | passed | 35 | 2026-12-25 00:35:43 | f6c88cf2 | 41ffbd6657ea |
| [page-served.txt](page-served.txt) | `node tests/served.mjs` | none | passed | 3 | 2026-12-25 00:40:01 | f6c88cf2 | d12ec7d50ba0 |
| [page-trouble-1.txt](page-trouble-1.txt) | `node web/test/browser/board.mjs calm lost settings` | simulated | passed | 49 | 2026-12-25 00:37:02 | f6c88cf2 | e176c8891100 |
| [page-trouble-2.txt](page-trouble-2.txt) | `node web/test/browser/board.mjs picture cable erase` | simulated | passed | 73 | 2026-12-25 00:37:51 | f6c88cf2 | 6d1e6e005ea9 |
| [page-trouble-3.txt](page-trouble-3.txt) | `env SLOWFLASH=1 node web/test/browser/board.mjs lost` | simulated | passed | 56 | 2026-12-25 00:39:05 | f6c88cf2 | ef4f3e42e43f |
| [page-update.txt](page-update.txt) | `node web/test/browser/device.mjs rehearsal` | simulated | passed | 6 | 2026-12-25 00:36:55 | f6c88cf2 | 648d10e83044 |
| [privacy.txt](privacy.txt) | `python3 tools/privacy_check.py` | none | passed | 3 | 2026-12-25 00:06:53 | c009b78b | 350e7fd9fea9 |
| [reviewer-probes.txt](reviewer-probes.txt) | `bash tests/reviewer_probes4.sh` | simulated | passed | 347 | 2026-12-25 00:19:32 | f6c88cf2 | 252538dc7dba |
| [tools-device.txt](tools-device.txt) | `python3 tests/test_device.py` | none | passed | 1 | 2026-12-25 00:02:49 | c009b78b | 0d379ce6e2cc |
| [tools-docs.txt](tools-docs.txt) | `python3 tests/test_docs.py` | none | passed | 0 | 2026-12-25 00:03:58 | c009b78b | 2671b3f7b4b7 |
| [tools-evidence.txt](tools-evidence.txt) | `python3 tests/test_evidence.py` | none | passed | 10 | 2026-12-25 00:02:50 | c009b78b | e2a51264997b |
| [tools-judge-lives.txt](tools-judge-lives.txt) | `bash fw/test/board/broken.sh` | simulated | passed | 60 | 2026-12-25 00:04:01 | c009b78b | 14520eeb61e0 |
| [tools-judge-store.txt](tools-judge-store.txt) | `bash fw/test/mutants.sh` | simulated | passed | 110 | 2026-12-25 00:05:02 | c009b78b | ea84fa8fb09c |
| [tools-judge.txt](tools-judge.txt) | `bash tests/test_judge.sh` | none | passed | 2 | 2026-12-25 00:03:59 | c009b78b | 0f83ceba9af2 |
| [tools-port.txt](tools-port.txt) | `python3 tests/test_port.py` | none | passed | 5 | 2026-12-25 00:02:43 | c009b78b | f677cbe84989 |
| [tools-privacy.txt](tools-privacy.txt) | `python3 tests/test_privacy.py` | none | passed | 4 | 2026-12-25 00:03:01 | c009b78b | 2853a3e215f2 |
| [tools-release.txt](tools-release.txt) | `python3 tests/test_release.py` | none | passed | 51 | 2026-12-25 00:03:06 | c009b78b | c2bdc7aed30e |
| [whole-life.txt](whole-life.txt) | `bash tests/whole_life.sh` | simulated | passed | 192 | 2026-12-24 23:44:19 | c009b78b | 493284c8310f |
