# The logs of this version

Written by `tools/evidence.py`; `tools/evidence.py check` compares it with the logs. `MANIFEST.json` has the same with all checksums in full.
It says of each log that the command has passed with this program and these pages. What the command tests, and what not, stands at its beginning and in `README.md`.

111 logs, 6 of them from the real test frame. Every one has passed.

- device-unplugged.txt was NOT RUN: it needs somebody at the frame (tests/frame_back.sh)

- program: 1.5.0, build d7edcd813, sha256 9cd356f7cee61376d6fecbcf198b645dc7a143f784d49f3b0de31c8dcebec667
- picpak.html: sha256 f027df64203d00d151917f40cdeffafd3c6f0af81843e8af4073c90ac9e53d62
- install.html: sha256 582b4615bc455d4811d20ba0312373bfee95fda257dad8967542299c538b0149

| Log | Command | Frame | Result | Seconds | Began | Commit | SHA-256 of the log |
|---|---|---|---|---|---|---|---|
| [backups.txt](backups.txt) | `bash -c 'cd backups/90649Bxxxxxx && ls -l --time-style=long-iso SHA256SUMS stock_backup_1.bin stock_backup_2.bin \| cut -d" " -f1,5- && sha256sum -c SHA256SUMS && echo "files of backups/ in the repository: $(git ls-files . \| wc -l)"'` | none | passed | 0 | 2026-12-25 16:11:06 | c167bc46 | 8f30e438364b |
| [board-battery.txt](board-battery.txt) | `python3 tests/simulated.py wake cable lowbatt stuck crash sleep` | simulated | passed | 18 | 2026-12-25 15:50:07 | efb9f03d | 0c1ed42d3047 |
| [board-damaged.txt](board-damaged.txt) | `python3 tests/simulated.py damaged` | simulated | passed | 18 | 2026-12-25 15:50:30 | efb9f03d | c0a54bf0c385 |
| [board-endless.txt](board-endless.txt) | `python3 tests/simulated.py endless` | simulated | passed | 15 | 2026-12-25 15:51:06 | efb9f03d | 83d818eb39be |
| [board-erased.txt](board-erased.txt) | `python3 tests/simulated.py -release erased` | simulated | passed | 15 | 2026-12-25 15:49:51 | efb9f03d | 5c7d240c189f |
| [board-faults.txt](board-faults.txt) | `python3 tests/simulated.py failures doubts gate miss arming gone limit` | simulated | passed | 18 | 2026-12-25 15:49:53 | efb9f03d | 387c47a11b24 |
| [board-full.txt](board-full.txt) | `python3 tests/simulated.py full` | simulated | passed | 19 | 2026-12-25 15:51:21 | efb9f03d | c5aac84962d0 |
| [board-hangs.txt](board-hangs.txt) | `python3 tests/simulated.py hangs` | simulated | passed | 16 | 2026-12-25 15:50:42 | efb9f03d | c7e382d1ac99 |
| [board-notice.txt](board-notice.txt) | `python3 tests/simulated.py notice` | simulated | passed | 16 | 2026-12-25 15:50:25 | efb9f03d | 3655756a1d98 |
| [board-release-again.txt](board-release-again.txt) | `python3 tests/simulated.py -release release storage` | simulated | passed | 20 | 2026-12-25 15:51:31 | efb9f03d | 64d5f6d9e20c |
| [board-release.txt](board-release.txt) | `python3 tests/simulated.py -release release storage schedule panel offscreen loader` | simulated | passed | 19 | 2026-12-25 15:49:31 | efb9f03d | c23b1a4f8a26 |
| [board-resort.txt](board-resort.txt) | `python3 tests/simulated.py resort` | simulated | passed | 16 | 2026-12-25 15:50:49 | efb9f03d | c827ca2ecd0c |
| [board-rotation.txt](board-rotation.txt) | `python3 tests/simulated.py -release rotation` | simulated | passed | 27 | 2026-12-25 15:48:50 | efb9f03d | b37aecee4f62 |
| [board-rounds-release.txt](board-rounds-release.txt) | `python3 tests/simulated.py -release rounds` | simulated | passed | 17 | 2026-12-25 15:49:35 | efb9f03d | a0b0dc25b86c |
| [board-rounds.txt](board-rounds.txt) | `python3 tests/simulated.py rounds` | simulated | passed | 17 | 2026-12-25 15:50:12 | efb9f03d | 8e6b9ba6d52e |
| [board-shortwakes.txt](board-shortwakes.txt) | `python3 tests/simulated.py shortwakes` | simulated | passed | 16 | 2026-12-25 15:50:59 | efb9f03d | 61e4ed08e98b |
| [board-twelve.txt](board-twelve.txt) | `python3 tests/simulated.py twelve` | simulated | passed | 15 | 2026-12-25 15:51:15 | efb9f03d | c0bde956eed6 |
| [board-unplugged.txt](board-unplugged.txt) | `python3 tests/simulated.py -release unplugged` | simulated | passed | 17 | 2026-12-25 15:49:17 | efb9f03d | 7510b9190b7b |
| [device-migration-140-150.txt](device-migration-140-150.txt) | `node web/test/browser/install_device.mjs update backups/90649Bxxxxxx/stock_backup_1.bin` | real | passed | 25 | 2026-12-25 15:51:40 | 640842de | 32d7d1996a3b |
| [device-owner-back.txt](device-owner-back.txt) | `~/.local/share/espenv/bin/python tests/owner.py save owner-photos-fix5` | real | passed | 0 | 2026-12-25 16:09:35 | c167bc46 | e199da312f86 |
| [device-owner-kept.txt](device-owner-kept.txt) | `~/.local/share/espenv/bin/python tests/owner.py save owner-photos-fix5` | real | passed | 0 | 2026-12-25 15:52:06 | 640842de | 4e48f4876df7 |
| [device-owner-save.txt](device-owner-save.txt) | `~/.local/share/espenv/bin/python tests/owner.py save owner-photos-fix5` | real | passed | 0 | 2026-12-25 15:51:38 | 640842de | 0e65d01d24a8 |
| [device-page.txt](device-page.txt) | `~/.local/share/espenv/bin/python tests/device.py page` | real | passed | 72 | 2026-12-25 16:07:32 | c167bc46 | acd8dbb6b677 |
| [device-rotation.txt](device-rotation.txt) | `~/.local/share/espenv/bin/python tests/device.py rotation` | real | passed | 19 | 2026-12-25 16:08:45 | c167bc46 | 3658b573ccf0 |
| [firmware-build.txt](firmware-build.txt) | `bash fw/build.sh compare` | none | passed | 196 | 2026-12-25 15:25:17 | c10e4b03 | e8c71d9ed4b7 |
| [firmware-lives-early.txt](firmware-lives-early.txt) | `bash tests/lives.sh 240 early` | simulated | passed | 700 | 2026-12-25 15:25:19 | c10e4b03 | 3999f47d0e63 |
| [firmware-lives.txt](firmware-lives.txt) | `bash tests/lives.sh` | simulated | passed | 702 | 2026-12-25 15:25:19 | c10e4b03 | 2b82a5ce5f04 |
| [firmware-model.txt](firmware-model.txt) | `bash fw/test/model/run.sh` | none | passed | 744 | 2026-12-25 15:35:19 | c10e4b03 | 00a03bddee82 |
| [firmware-parts.txt](firmware-parts.txt) | `bash fw/test/run.sh parts` | simulated | passed | 1702 | 2026-12-25 15:25:17 | c10e4b03 | 6dc1257f376f |
| [firmware-settings.txt](firmware-settings.txt) | `bash fw/test/run.sh settings` | simulated | passed | 2730 | 2026-12-25 15:25:16 | c10e4b03 | 69f3ab916ea2 |
| [firmware-store.txt](firmware-store.txt) | `bash fw/test/run.sh store` | simulated | passed | 1215 | 2026-12-25 15:28:34 | c10e4b03 | 446932516045 |
| [firmware-trouble.txt](firmware-trouble.txt) | `bash fw/test/run.sh trouble` | simulated | passed | 781 | 2026-12-25 15:25:17 | c10e4b03 | cc64d3ed61b8 |
| [firmware-versions.txt](firmware-versions.txt) | `bash fw/test/run.sh versions` | simulated | passed | 126 | 2026-12-25 15:33:13 | c10e4b03 | 9f8ef22f30a3 |
| [heic-build.txt](heic-build.txt) | `bash web/heic-wasm/build.sh check` | none | passed | 9 | 2026-12-25 16:15:58 | 4df76834 | 7fca7800ae28 |
| [interrupted-broken-original_3.txt](interrupted-broken-original_3.txt) | `python3 tests/test_interrupted.py broken_original_3:before` | simulated | passed | 258 | 2026-12-25 15:49:50 | efb9f03d | 77c944bc9b4a |
| [interrupted-broken-original_8.txt](interrupted-broken-original_8.txt) | `python3 tests/test_interrupted.py broken_original_8:after` | simulated | passed | 279 | 2026-12-25 15:50:19 | efb9f03d | 47b9473d4161 |
| [interrupted-broken-updates_5.txt](interrupted-broken-updates_5.txt) | `python3 tests/test_interrupted.py broken_updates_5:before` | simulated | passed | 104 | 2026-12-25 15:48:34 | efb9f03d | 99af6f8a6386 |
| [interrupted-broken-updates_9.txt](interrupted-broken-updates_9.txt) | `python3 tests/test_interrupted.py broken_updates_9:after` | simulated | passed | 120 | 2026-12-25 15:49:20 | efb9f03d | f44db74aaaf9 |
| [interrupted-left_alone.txt](interrupted-left_alone.txt) | `python3 tests/test_interrupted.py left_alone` | simulated | passed | 46 | 2026-12-25 15:48:33 | efb9f03d | ce300d9ff4c3 |
| [interrupted-original_0.txt](interrupted-original_0.txt) | `python3 tests/test_interrupted.py original_0` | simulated | passed | 183 | 2026-12-25 15:45:29 | efb9f03d | 9901f5dba687 |
| [interrupted-original_1.txt](interrupted-original_1.txt) | `python3 tests/test_interrupted.py original_1` | simulated | passed | 189 | 2026-12-25 15:46:40 | efb9f03d | 82e8b768840f |
| [interrupted-updates.txt](interrupted-updates.txt) | `python3 tests/test_interrupted.py updates` | simulated | passed | 80 | 2026-12-25 15:45:19 | efb9f03d | c7be02a47f57 |
| [licences.txt](licences.txt) | `python3 tools/make_notices.py check` | none | passed | 0 | 2026-12-25 15:25:16 | c10e4b03 | a005e6e16f8f |
| [migration-from-1.2.0.txt](migration-from-1.2.0.txt) | `bash tests/migration.sh 4a006b4` | simulated | passed | 49 | 2026-12-25 15:32:22 | c10e4b03 | 3a71f49b5cec |
| [migration-from-1.3.0.txt](migration-from-1.3.0.txt) | `bash tests/migration.sh cb4f887` | simulated | passed | 51 | 2026-12-25 15:41:38 | c10e4b03 | 3addb468ea0c |
| [migration-from-1.4.0.txt](migration-from-1.4.0.txt) | `bash tests/migration.sh 0b73c45` | simulated | passed | 52 | 2026-12-25 15:33:12 | c10e4b03 | f70a3f5bd4e3 |
| [observer.txt](observer.txt) | `bash fw/test/board/observer.sh` | simulated | passed | 1771 | 2026-12-25 15:25:19 | c10e4b03 | 2fbeca9431b3 |
| [old-code-board3.txt](old-code-board3.txt) | `bash tests/on_old_code.sh board3` | simulated | passed | 114 | 2026-12-25 15:54:50 | 640842de | 25f1cd6d6c3f |
| [old-code-board4.txt](old-code-board4.txt) | `bash tests/on_old_code.sh board4` | simulated | passed | 772 | 2026-12-25 15:56:59 | 640842de | 1c079518142a |
| [old-code-board5.txt](old-code-board5.txt) | `bash tests/on_old_code.sh board5` | simulated | passed | 242 | 2026-12-25 15:59:51 | 640842de | 1eb352443012 |
| [old-code-every5.txt](old-code-every5.txt) | `bash tests/on_old_code.sh every5` | simulated | passed | 0 | 2026-12-25 15:25:16 | c10e4b03 | dd81357f4d58 |
| [old-code-firmware.txt](old-code-firmware.txt) | `bash tests/on_old_code.sh firmware` | simulated | passed | 55 | 2026-12-25 15:51:07 | efb9f03d | bf7fe6807f3c |
| [old-code-firmware2.txt](old-code-firmware2.txt) | `bash tests/on_old_code.sh firmware2` | simulated | passed | 54 | 2026-12-25 15:52:35 | 640842de | 30a66b47f7dd |
| [old-code-installer.txt](old-code-installer.txt) | `bash tests/on_old_code.sh installer` | simulated | passed | 32 | 2026-12-25 15:52:03 | 640842de | 95b7812c4bf5 |
| [old-code-installer3.txt](old-code-installer3.txt) | `bash tests/on_old_code.sh installer3` | simulated | passed | 50 | 2026-12-25 15:56:44 | 640842de | 8e3d5529bbf3 |
| [old-code-installer4.txt](old-code-installer4.txt) | `bash tests/on_old_code.sh installer4` | simulated | passed | 68 | 2026-12-25 15:57:35 | 640842de | 3d0eed182e06 |
| [old-code-loader5.txt](old-code-loader5.txt) | `bash tests/on_old_code.sh loader5` | simulated | passed | 219 | 2026-12-25 16:03:54 | 1cc306b8 | a7e1be3a8565 |
| [old-code-page.txt](old-code-page.txt) | `bash tests/on_old_code.sh page` | simulated | passed | 42 | 2026-12-25 15:29:33 | c10e4b03 | ec2bb0ae9d06 |
| [old-code-page2.txt](old-code-page2.txt) | `bash tests/on_old_code.sh page2` | simulated | passed | 141 | 2026-12-25 15:27:14 | c10e4b03 | 7d6067a502eb |
| [old-code-page3.txt](old-code-page3.txt) | `bash tests/on_old_code.sh page3` | simulated | passed | 309 | 2026-12-25 15:30:16 | c10e4b03 | 80d7a510a9fe |
| [old-code-page4.txt](old-code-page4.txt) | `bash tests/on_old_code.sh page4` | simulated | passed | 166 | 2026-12-25 15:29:35 | c10e4b03 | 48e915c86592 |
| [old-code-page5.txt](old-code-page5.txt) | `bash tests/on_old_code.sh page5` | simulated | passed | 520 | 2026-12-25 15:53:47 | 640842de | cfca85d7d7f3 |
| [old-code-settings3.txt](old-code-settings3.txt) | `bash tests/on_old_code.sh settings3` | simulated | passed | 165 | 2026-12-25 15:54:04 | 640842de | 053022914715 |
| [old-code-settings4.txt](old-code-settings4.txt) | `bash tests/on_old_code.sh settings4` | simulated | passed | 37 | 2026-12-25 15:58:44 | 640842de | 3f1681e42e1a |
| [old-code-settings5.txt](old-code-settings5.txt) | `bash tests/on_old_code.sh settings5` | simulated | passed | 476 | 2026-12-25 15:25:16 | c10e4b03 | 6bdb6ab483a2 |
| [old-code-store3.txt](old-code-store3.txt) | `bash tests/on_old_code.sh store3` | simulated | passed | 27 | 2026-12-25 15:53:37 | 640842de | c59fca000cf9 |
| [old-code-store4.txt](old-code-store4.txt) | `bash tests/on_old_code.sh store4` | simulated | passed | 7 | 2026-12-25 15:59:21 | 640842de | c4b0ebffb2cc |
| [old-code-store5.txt](old-code-store5.txt) | `bash tests/on_old_code.sh store5` | simulated | passed | 54 | 2026-12-25 16:04:00 | 1cc306b8 | 20d5b607e34d |
| [old-code-tests2.txt](old-code-tests2.txt) | `bash tests/on_old_code.sh tests2` | simulated | passed | 6 | 2026-12-25 15:53:30 | 640842de | 227477c11efc |
| [old-code-tools3.txt](old-code-tools3.txt) | `bash tests/on_old_code.sh tools3` | simulated | passed | 9 | 2026-12-25 15:56:49 | 640842de | f8ebfd60a745 |
| [old-code-tools4.txt](old-code-tools4.txt) | `bash tests/on_old_code.sh tools4` | simulated | passed | 22 | 2026-12-25 15:59:29 | 640842de | ebb7dcaaed70 |
| [owner-from-1.2.0.txt](owner-from-1.2.0.txt) | `python3 tests/test_owner.py 4a006b4` | simulated | passed | 53 | 2026-12-25 15:43:48 | efb9f03d | 38c79d4b3edc |
| [owner-from-1.3.0.txt](owner-from-1.3.0.txt) | `python3 tests/test_owner.py cb4f887` | simulated | passed | 53 | 2026-12-25 15:44:25 | efb9f03d | 45616a822cb8 |
| [owner-from-1.4.0.txt](owner-from-1.4.0.txt) | `python3 tests/test_owner.py 0b73c45` | simulated | passed | 47 | 2026-12-25 15:44:41 | efb9f03d | 82a63d8910c9 |
| [page-browser-1.txt](page-browser-1.txt) | `env PART=1/9 bash web/test/browser/run.sh` | simulated | passed | 388 | 2026-12-25 15:46:18 | efb9f03d | 518ec3ab276a |
| [page-browser-2.txt](page-browser-2.txt) | `env PART=2/9 bash web/test/browser/run.sh` | simulated | passed | 436 | 2026-12-25 15:46:18 | efb9f03d | 4f3bdc9b11fd |
| [page-browser-3.txt](page-browser-3.txt) | `env PART=3/9 bash web/test/browser/run.sh` | simulated | passed | 427 | 2026-12-25 15:52:47 | 640842de | 0681db5c01e1 |
| [page-browser-4.txt](page-browser-4.txt) | `env PART=4/9 bash web/test/browser/run.sh` | simulated | passed | 353 | 2026-12-25 15:53:35 | 640842de | cee5e3e2e6ff |
| [page-browser-5.txt](page-browser-5.txt) | `env PART=5/9 bash web/test/browser/run.sh` | simulated | passed | 446 | 2026-12-25 15:59:54 | 640842de | 1c2a6fcb0498 |
| [page-browser-6.txt](page-browser-6.txt) | `env PART=6/9 bash web/test/browser/run.sh` | simulated | passed | 493 | 2026-12-25 15:59:28 | 640842de | 294bd9065a25 |
| [page-browser-7.txt](page-browser-7.txt) | `env PART=7/9 bash web/test/browser/run.sh` | simulated | passed | 338 | 2026-12-25 16:07:21 | c167bc46 | 405dfdefd8de |
| [page-browser-8.txt](page-browser-8.txt) | `env PART=8/9 bash web/test/browser/run.sh` | simulated | passed | 379 | 2026-12-25 16:07:42 | c167bc46 | bae4979be783 |
| [page-browser-9.txt](page-browser-9.txt) | `env PART=9/9 bash web/test/browser/run.sh` | simulated | passed | 331 | 2026-12-25 16:12:59 | c167bc46 | 65b8b2296355 |
| [page-parts-1.txt](page-parts-1.txt) | `env PART=1/3 bash web/test/run.sh` | simulated | passed | 1394 | 2026-12-25 15:25:20 | c10e4b03 | 5cad88b3f05a |
| [page-parts-2.txt](page-parts-2.txt) | `env PART=2/3 bash web/test/run.sh` | simulated | passed | 1145 | 2026-12-25 15:25:20 | c10e4b03 | 315dda1fd115 |
| [page-parts-3.txt](page-parts-3.txt) | `env PART=3/3 bash web/test/run.sh` | simulated | passed | 1107 | 2026-12-25 15:25:20 | c10e4b03 | 16d63446990d |
| [page-photos-sides.txt](page-photos-sides.txt) | `env PY=tests/simulated_bridge.py UPRIGHT=1,3 node web/test/browser/device.mjs photos` | simulated | passed | 40 | 2026-12-25 16:07:11 | c167bc46 | 6ab8e10e6f63 |
| [page-photos.txt](page-photos.txt) | `env PY=tests/simulated_bridge.py node web/test/browser/device.mjs photos` | simulated | passed | 45 | 2026-12-25 16:06:26 | c167bc46 | e8ccfd14e138 |
| [page-served.txt](page-served.txt) | `node tests/served.mjs` | none | passed | 6 | 2026-12-25 15:46:12 | efb9f03d | e6decbabef03 |
| [page-settings.txt](page-settings.txt) | `bash web/test/settings.sh` | simulated | passed | 286 | 2026-12-25 15:38:18 | c10e4b03 | 95e41254a27d |
| [page-trouble-1.txt](page-trouble-1.txt) | `node web/test/browser/board.mjs calm lost settings row` | simulated | passed | 121 | 2026-12-25 15:51:45 | 640842de | 8e05ca833170 |
| [page-trouble-2.txt](page-trouble-2.txt) | `node web/test/browser/board.mjs picture cable erase unread` | simulated | passed | 170 | 2026-12-25 15:43:21 | c10e4b03 | 221ad5306ca0 |
| [page-trouble-3.txt](page-trouble-3.txt) | `env SLOWFLASH=1 node web/test/browser/board.mjs lost` | simulated | passed | 62 | 2026-12-25 15:36:38 | c10e4b03 | 4bcdd269fe4b |
| [page-update.txt](page-update.txt) | `node web/test/browser/device.mjs rehearsal` | simulated | passed | 8 | 2026-12-25 15:43:12 | c10e4b03 | f3ccd428df09 |
| [privacy.txt](privacy.txt) | `python3 tools/privacy_check.py` | none | passed | 28 | 2026-12-25 15:47:44 | efb9f03d | 8bcab89fa587 |
| [reviewer-probes-4-pages.txt](reviewer-probes-4-pages.txt) | `bash tests/reviewer_probes4.sh proof turns drawcheck installer receipt upload media queue-race postcheck` | simulated | passed | 257 | 2026-12-25 15:25:15 | c10e4b03 | 3e5debe710b3 |
| [reviewer-probes-4.txt](reviewer-probes-4.txt) | `bash tests/reviewer_probes4.sh hold unplug idle rapid extended low readback bits migration combined board-settings migrate-clear settings store orders battery rotation more batch zone health audit` | simulated | passed | 1453 | 2026-12-25 15:25:17 | c10e4b03 | 6bca3a24bf31 |
| [reviewer-probes-5.txt](reviewer-probes-5.txt) | `bash tests/reviewer_probes5.sh` | simulated | passed | 118 | 2026-12-25 15:25:15 | c10e4b03 | 7fbc4feb105b |
| [tools-device.txt](tools-device.txt) | `python3 tests/test_device.py` | none | passed | 4 | 2026-12-25 15:51:26 | efb9f03d | 5ff21c84fbd2 |
| [tools-docs.txt](tools-docs.txt) | `python3 tests/test_docs.py` | none | passed | 1 | 2026-12-25 16:13:53 | 4df76834 | 7cb044d0803a |
| [tools-elsewhere.txt](tools-elsewhere.txt) | `bash tests/test_elsewhere.sh` | simulated | passed | 5 | 2026-12-25 15:51:34 | efb9f03d | 1d55e39fa27a |
| [tools-evidence.txt](tools-evidence.txt) | `python3 tests/test_evidence.py` | none | passed | 31 | 2026-12-25 16:13:48 | 4df76834 | d0d99b954dfe |
| [tools-judge-lives.txt](tools-judge-lives.txt) | `bash fw/test/board/broken.sh` | simulated | passed | 914 | 2026-12-25 15:51:40 | 640842de | de6190bfb307 |
| [tools-judge-settings.txt](tools-judge-settings.txt) | `bash fw/test/settings_mutants.sh` | simulated | passed | 401 | 2026-12-25 15:43:06 | c10e4b03 | 3fa617f78b7b |
| [tools-judge-store.txt](tools-judge-store.txt) | `bash fw/test/mutants.sh` | simulated | passed | 489 | 2026-12-25 15:54:09 | 640842de | 0a3c8b03d815 |
| [tools-judge.txt](tools-judge.txt) | `bash tests/test_judge.sh` | none | passed | 2 | 2026-12-25 15:51:31 | efb9f03d | 8a042dfdca7e |
| [tools-port.txt](tools-port.txt) | `python3 tests/test_port.py` | none | passed | 6 | 2026-12-25 15:51:20 | efb9f03d | 13e67ac36771 |
| [tools-privacy.txt](tools-privacy.txt) | `python3 tests/test_privacy.py` | none | passed | 5 | 2026-12-25 16:13:48 | 4df76834 | 0f47c0aa4482 |
| [tools-release.txt](tools-release.txt) | `python3 tests/test_release.py` | none | passed | 72 | 2026-12-25 16:13:48 | 4df76834 | 48ea9de3a644 |
| [whole-life-more.txt](whole-life-more.txt) | `bash tests/whole_life.sh 11-30` | simulated | passed | 1619 | 2026-12-25 15:37:01 | c10e4b03 | bcd7b5d13467 |
| [whole-life.txt](whole-life.txt) | `bash tests/whole_life.sh plain damage old13 old14 1-10` | simulated | passed | 848 | 2026-12-25 15:36:59 | c10e4b03 | 1c540a8a4128 |

What the runs of the reviewers' programs say at the end:

- reviewer-probes-4-pages.txt: AS EXPECTED: 1.3.0 shows each of the findings, this version none of them. On this version 8 of 9 were the reviewer's own programs; tests of ours have taken the place of: postcheck
- reviewer-probes-4.txt: AS EXPECTED: 1.3.0 shows each of the findings, this version none of them. On this version 20 of 22 were the reviewer's own programs; tests of ours have taken the place of: settings health
- reviewer-probes-5.txt: AS EXPECTED: 1.4.0 shows each of the findings, this version none of them except for held, which is meant to be so. On this version 14 of 15 were the reviewer's own programs; tests of ours have taken the place of: savelater
