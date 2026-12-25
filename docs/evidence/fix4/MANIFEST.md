# The logs of this version

Written by `tools/evidence.py`; `tools/evidence.py check` compares it with the logs. `MANIFEST.json` has the same with all checksums in full.

95 logs, 22 of them from the real test frame. Every one has passed.

- program: 1.4.0, build 9eb103cd1, sha256 e6e116ffbd2dd04166292efeb198b5aed51ed4c7984c263bdcdce443a7d84aa1
- picpak.html: sha256 1f0cf2bbb8d13136a6e2b038b4f33252a838ec9f7e8e6e96fabeb29649bd440f
- install.html: sha256 f66c7d4d98571050e25fff4f6b207d0c4fb93c77b504493cdab2e4e5975305c4

| Log | Command | Frame | Result | Seconds | Began | Commit | SHA-256 of the log |
|---|---|---|---|---|---|---|---|
| [backups.txt](backups.txt) | `bash -c 'cd backups/90649Bxxxxxx && ls -l --time-style=long-iso SHA256SUMS stock_backup_1.bin stock_backup_2.bin \| cut -d" " -f1,5- && sha256sum -c SHA256SUMS && echo "files of backups/ in the repository: $(git ls-files . \| wc -l)"'` | none | passed | 0 | 2026-12-25 01:52:56 | 6a69c5cd | fd81a68aa4d8 |
| [battery-estimate.txt](battery-estimate.txt) | `python3 -I tools/battery_estimate.py docs/evidence/fix4/device-battery.txt docs/evidence/fix4/device-release.txt` | none | passed | 0 | 2026-12-25 01:52:56 | 6a69c5cd | 459b7bc4657f |
| [board-battery.txt](board-battery.txt) | `python3 tests/simulated.py wake cable lowbatt stuck crash sleep` | simulated | passed | 3 | 2026-12-25 01:40:08 | 6a69c5cd | 86c6cac5b14c |
| [board-damaged.txt](board-damaged.txt) | `python3 tests/simulated.py damaged` | simulated | passed | 3 | 2026-12-25 01:40:20 | 6a69c5cd | 1f02600da96c |
| [board-endless.txt](board-endless.txt) | `python3 tests/simulated.py endless` | simulated | passed | 4 | 2026-12-25 01:40:36 | 6a69c5cd | f0893e684441 |
| [board-erased.txt](board-erased.txt) | `python3 tests/simulated.py -release erased` | simulated | passed | 3 | 2026-12-25 01:39:59 | 6a69c5cd | a4161a7909c5 |
| [board-faults.txt](board-faults.txt) | `python3 tests/simulated.py failures doubts gate miss arming gone limit` | simulated | passed | 4 | 2026-12-25 01:40:03 | 6a69c5cd | 68fce0dd86ab |
| [board-full.txt](board-full.txt) | `python3 tests/simulated.py full` | simulated | passed | 5 | 2026-12-25 01:40:45 | 6a69c5cd | 95aac83599f0 |
| [board-hangs.txt](board-hangs.txt) | `python3 tests/simulated.py hangs` | simulated | passed | 4 | 2026-12-25 01:40:24 | 6a69c5cd | d381d5fcf1b4 |
| [board-notice.txt](board-notice.txt) | `python3 tests/simulated.py notice` | simulated | passed | 3 | 2026-12-25 01:40:16 | 6a69c5cd | 031c623b4be0 |
| [board-release-again.txt](board-release-again.txt) | `python3 tests/simulated.py -release release storage` | simulated | passed | 3 | 2026-12-25 01:40:50 | 6a69c5cd | c26418afc969 |
| [board-release.txt](board-release.txt) | `python3 tests/simulated.py -release release storage schedule panel offscreen loader` | simulated | passed | 4 | 2026-12-25 01:39:51 | 6a69c5cd | 30b70a479fae |
| [board-resort.txt](board-resort.txt) | `python3 tests/simulated.py resort` | simulated | passed | 3 | 2026-12-25 01:40:28 | 6a69c5cd | 462fb6e2fb81 |
| [board-rotation.txt](board-rotation.txt) | `python3 tests/simulated.py -release rotation` | simulated | passed | 7 | 2026-12-25 01:39:44 | 6a69c5cd | afafcdcf68a5 |
| [board-rounds-release.txt](board-rounds-release.txt) | `python3 tests/simulated.py -release rounds` | simulated | passed | 3 | 2026-12-25 01:39:55 | 6a69c5cd | 6317c858e5d0 |
| [board-rounds.txt](board-rounds.txt) | `python3 tests/simulated.py rounds` | simulated | passed | 4 | 2026-12-25 01:40:12 | 6a69c5cd | 00a3b57949d8 |
| [board-shortwakes.txt](board-shortwakes.txt) | `python3 tests/simulated.py shortwakes` | simulated | passed | 4 | 2026-12-25 01:40:32 | 6a69c5cd | 6ab38a8e922a |
| [board-twelve.txt](board-twelve.txt) | `python3 tests/simulated.py twelve` | simulated | passed | 3 | 2026-12-25 01:40:41 | 6a69c5cd | 9cf1b883fa7b |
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
| [firmware-build.txt](firmware-build.txt) | `bash fw/build.sh compare` | none | passed | 71 | 2026-12-25 01:32:12 | 6a69c5cd | 993ea0ef4a1c |
| [firmware-lives.txt](firmware-lives.txt) | `bash tests/lives.sh` | simulated | passed | 84 | 2026-12-25 01:25:31 | 6a69c5cd | e6fd00f0e692 |
| [firmware-parts.txt](firmware-parts.txt) | `bash fw/test/run.sh` | simulated | passed | 380 | 2026-12-25 01:33:23 | 6a69c5cd | 6316703a129b |
| [interrupted-broken.txt](interrupted-broken.txt) | `python3 tests/test_interrupted.py broken_updates_5:before broken_updates_9:after broken_original_3:before broken_original_8:after` | simulated | passed | 516 | 2026-12-25 01:44:05 | 6a69c5cd | af18b3aaa2b1 |
| [interrupted-left_alone.txt](interrupted-left_alone.txt) | `python3 tests/test_interrupted.py left_alone` | simulated | passed | 24 | 2026-12-25 01:43:49 | 6a69c5cd | f1f9a1b7112d |
| [interrupted-original_0.txt](interrupted-original_0.txt) | `python3 tests/test_interrupted.py original_0` | simulated | passed | 113 | 2026-12-25 01:41:55 | 6a69c5cd | b9b5187602d3 |
| [interrupted-original_1.txt](interrupted-original_1.txt) | `python3 tests/test_interrupted.py original_1` | simulated | passed | 116 | 2026-12-25 01:42:08 | 6a69c5cd | 4d8b1739b8d1 |
| [interrupted-updates.txt](interrupted-updates.txt) | `python3 tests/test_interrupted.py updates` | simulated | passed | 46 | 2026-12-25 01:41:08 | 6a69c5cd | a1b729cd4c5f |
| [licences.txt](licences.txt) | `python3 tools/make_notices.py check` | none | passed | 0 | 2026-12-25 01:48:22 | 6a69c5cd | e7a89b8ce83f |
| [migration-from-1.2.0.txt](migration-from-1.2.0.txt) | `bash tests/migration.sh 4a006b4` | simulated | passed | 33 | 2026-12-25 01:42:40 | 6a69c5cd | 226bb6c69b04 |
| [migration-from-1.3.0.txt](migration-from-1.3.0.txt) | `bash tests/migration.sh cb4f887` | simulated | passed | 33 | 2026-12-25 01:43:13 | 6a69c5cd | 0042d4aaafda |
| [observer-lives.txt](observer-lives.txt) | `bash fw/test/board/observer.sh lives 241 2400 tttwwppd` | simulated | passed | 994 | 2026-12-24 22:06:14 | f3256664 | 0778b9eec3cf |
| [observer.txt](observer.txt) | `bash fw/test/board/observer.sh` | simulated | passed | 200 | 2026-12-25 01:25:31 | 6a69c5cd | c3bf987a98c9 |
| [old-code-board3.txt](old-code-board3.txt) | `bash tests/on_old_code.sh board3` | simulated | passed | 26 | 2026-12-25 01:29:53 | 6a69c5cd | 26e4f40aa75b |
| [old-code-board4.txt](old-code-board4.txt) | `bash tests/on_old_code.sh board4` | simulated | passed | 204 | 2026-12-25 01:30:36 | 6a69c5cd | 31caab9354f2 |
| [old-code-firmware.txt](old-code-firmware.txt) | `bash tests/on_old_code.sh firmware` | simulated | passed | 19 | 2026-12-25 01:28:51 | 6a69c5cd | 08ce8241dece |
| [old-code-firmware2.txt](old-code-firmware2.txt) | `bash tests/on_old_code.sh firmware2` | simulated | passed | 21 | 2026-12-25 01:29:18 | 6a69c5cd | fc7b58dbc800 |
| [old-code-installer.txt](old-code-installer.txt) | `bash tests/on_old_code.sh installer` | simulated | passed | 7 | 2026-12-25 01:29:10 | 6a69c5cd | abc0c45f21b1 |
| [old-code-installer3.txt](old-code-installer3.txt) | `bash tests/on_old_code.sh installer3` | simulated | passed | 10 | 2026-12-25 01:30:20 | 6a69c5cd | 08512bbed5a0 |
| [old-code-installer4.txt](old-code-installer4.txt) | `bash tests/on_old_code.sh installer4` | simulated | passed | 29 | 2026-12-25 01:31:10 | 6a69c5cd | 0561392cf940 |
| [old-code-page.txt](old-code-page.txt) | `bash tests/on_old_code.sh page` | simulated | passed | 36 | 2026-12-25 01:32:45 | 6a69c5cd | 6d1c57d2a678 |
| [old-code-page2.txt](old-code-page2.txt) | `bash tests/on_old_code.sh page2` | simulated | passed | 136 | 2026-12-25 01:33:21 | 6a69c5cd | 7bb219f5d6d3 |
| [old-code-page3.txt](old-code-page3.txt) | `bash tests/on_old_code.sh page3` | simulated | passed | 273 | 2026-12-25 01:35:38 | 6a69c5cd | 5699b66d8efb |
| [old-code-page4.txt](old-code-page4.txt) | `bash tests/on_old_code.sh page4` | simulated | passed | 147 | 2026-12-25 01:40:11 | 6a69c5cd | 77399270a990 |
| [old-code-settings3.txt](old-code-settings3.txt) | `bash tests/on_old_code.sh settings3` | simulated | passed | 81 | 2026-12-25 01:29:48 | 6a69c5cd | 3399d54d344b |
| [old-code-settings4.txt](old-code-settings4.txt) | `bash tests/on_old_code.sh settings4` | simulated | passed | 17 | 2026-12-25 01:31:40 | 6a69c5cd | 54a6ac93d426 |
| [old-code-store3.txt](old-code-store3.txt) | `bash tests/on_old_code.sh store3` | simulated | passed | 7 | 2026-12-25 01:29:41 | 6a69c5cd | 4f36ab4c1089 |
| [old-code-store4.txt](old-code-store4.txt) | `bash tests/on_old_code.sh store4` | simulated | passed | 2 | 2026-12-25 01:31:57 | 6a69c5cd | d916f1cd221b |
| [old-code-tests2.txt](old-code-tests2.txt) | `bash tests/on_old_code.sh tests2` | simulated | passed | 2 | 2026-12-25 01:29:39 | 6a69c5cd | 1bee869b090d |
| [old-code-tools3.txt](old-code-tools3.txt) | `bash tests/on_old_code.sh tools3` | simulated | passed | 5 | 2026-12-25 01:30:30 | 6a69c5cd | 3c6a60bd941d |
| [old-code-tools4.txt](old-code-tools4.txt) | `bash tests/on_old_code.sh tools4` | simulated | passed | 11 | 2026-12-25 01:32:00 | 6a69c5cd | 042f57c2f7b4 |
| [owner-from-1.2.0.txt](owner-from-1.2.0.txt) | `python3 tests/test_owner.py 4a006b4` | simulated | passed | 7 | 2026-12-25 01:40:54 | 6a69c5cd | 5c5ecc9ce6d7 |
| [owner-from-1.3.0.txt](owner-from-1.3.0.txt) | `python3 tests/test_owner.py cb4f887` | simulated | passed | 6 | 2026-12-25 01:41:01 | 6a69c5cd | 8d339d00d003 |
| [page-browser.txt](page-browser.txt) | `bash web/test/browser/run.sh` | simulated | passed | 2185 | 2026-12-24 23:43:06 | c009b78b | 50ed8288cf79 |
| [page-parts-long.txt](page-parts-long.txt) | `env LONG=1 bash web/test/run.sh` | simulated | passed | 1021 | 2026-12-24 22:36:46 | e9d31b46 | 86f39b7e82f9 |
| [page-parts.txt](page-parts.txt) | `bash web/test/run.sh` | simulated | passed | 487 | 2026-12-25 01:34:01 | 6a69c5cd | a77159069544 |
| [page-photos-sides.txt](page-photos-sides.txt) | `env PY=tests/simulated_bridge.py UPRIGHT=1,3 node web/test/browser/device.mjs photos` | simulated | passed | 35 | 2026-12-25 01:44:22 | 6a69c5cd | dec81b50ae44 |
| [page-photos.txt](page-photos.txt) | `env PY=tests/simulated_bridge.py node web/test/browser/device.mjs photos` | simulated | passed | 35 | 2026-12-25 01:43:47 | 6a69c5cd | 29cc2f0df143 |
| [page-served.txt](page-served.txt) | `node tests/served.mjs` | none | passed | 3 | 2026-12-25 01:48:14 | 6a69c5cd | 44f88b52f824 |
| [page-trouble-1.txt](page-trouble-1.txt) | `node web/test/browser/board.mjs calm lost settings` | simulated | passed | 54 | 2026-12-25 01:45:04 | 6a69c5cd | e647440f55bd |
| [page-trouble-2.txt](page-trouble-2.txt) | `node web/test/browser/board.mjs picture cable erase` | simulated | passed | 78 | 2026-12-25 01:45:59 | 6a69c5cd | 84759307509f |
| [page-trouble-3.txt](page-trouble-3.txt) | `env SLOWFLASH=1 node web/test/browser/board.mjs lost` | simulated | passed | 56 | 2026-12-25 01:47:17 | 6a69c5cd | 0d2c3c15fc0a |
| [page-update.txt](page-update.txt) | `node web/test/browser/device.mjs rehearsal` | simulated | passed | 6 | 2026-12-25 01:44:58 | 6a69c5cd | aad06c7bd9f7 |
| [privacy.txt](privacy.txt) | `python3 tools/privacy_check.py` | none | passed | 4 | 2026-12-25 01:48:17 | 6a69c5cd | 8a2aefd95d40 |
| [reviewer-probes.txt](reviewer-probes.txt) | `bash tests/reviewer_probes4.sh` | simulated | passed | 434 | 2026-12-25 01:25:31 | 6a69c5cd | c5023133426c |
| [tools-device.txt](tools-device.txt) | `python3 tests/test_device.py` | none | passed | 0 | 2026-12-25 01:44:19 | 6a69c5cd | 61b0ee8430af |
| [tools-docs.txt](tools-docs.txt) | `python3 tests/test_docs.py` | none | passed | 0 | 2026-12-25 01:45:38 | 6a69c5cd | c284809e35ea |
| [tools-evidence.txt](tools-evidence.txt) | `python3 tests/test_evidence.py` | none | passed | 14 | 2026-12-25 01:44:20 | 6a69c5cd | 361cb03df9d0 |
| [tools-judge-lives.txt](tools-judge-lives.txt) | `bash fw/test/board/broken.sh` | simulated | passed | 64 | 2026-12-25 01:45:42 | 6a69c5cd | 51afc81bec13 |
| [tools-judge-store.txt](tools-judge-store.txt) | `bash fw/test/mutants.sh` | simulated | passed | 104 | 2026-12-25 01:46:46 | 6a69c5cd | b17216c4957d |
| [tools-judge.txt](tools-judge.txt) | `bash tests/test_judge.sh` | none | passed | 2 | 2026-12-25 01:45:39 | 6a69c5cd | 78d2668e2830 |
| [tools-port.txt](tools-port.txt) | `python3 tests/test_port.py` | none | passed | 5 | 2026-12-25 01:44:13 | 6a69c5cd | cbaa77db27aa |
| [tools-privacy.txt](tools-privacy.txt) | `python3 tests/test_privacy.py` | none | passed | 4 | 2026-12-25 01:44:35 | 6a69c5cd | a406be2c00d6 |
| [tools-release.txt](tools-release.txt) | `python3 tests/test_release.py` | none | passed | 58 | 2026-12-25 01:44:39 | 6a69c5cd | 15cbb31b9f87 |
| [whole-life.txt](whole-life.txt) | `bash tests/whole_life.sh` | simulated | passed | 178 | 2026-12-25 01:26:55 | 6a69c5cd | b6035666af7d |
