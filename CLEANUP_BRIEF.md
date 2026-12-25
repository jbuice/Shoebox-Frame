# Cleanup round: slim the repository (J.T., 2026-12-25)
"Let's reduce the lines of code back to 1.2 or 1.3 levels. We don't need all these test harnesses in the code base."
Runs right AFTER the safety loop's GO (or GO WITH FIXES once those fixes are in), BEFORE the Apple look is merged.

Measured at the start (C/H/JS/MJS/PY/SH, excluding licences and vendored code):
v1.2.0 total 9,889 (tests 3,453, product 6,436); v1.3.0 total 21,834 (tests 12,765, product 9,069);
fix round 5 total 43,642 (tests 31,166, product 12,476).

## Targets
1. **Tests: at most ~4,000 lines**, one command (`tests/all.sh`) under 10 minutes, no hardware. Keep: unit tests of
   the photo store, settings, rotation/no-repeat, protocol, page logic; ONE regression test per realistic failure on
   the AMENDMENT 3 "must be handled" list; the build-reproducibility and privacy/no-network checks; the short
   real-frame check `tests/frame_back.sh`. Remove from main: simulators beyond a small flash fake, random-life and
   million-run campaigns, formal models, mutation runners, reviewer probe collections, evidence generators.
2. **Product code: down toward ~10,000 lines** without dropping a feature J.T. asked for (photo page, public
   installer with backup/install/update/restore, rotation options, battery, no-repeat). Remove dev-only code from
   the firmware (e.g. bench.c if it is not used in a release build), dead paths, duplicated helpers, over-defensive
   layers that only served stacked-fault cases (AMENDMENT 3). Do not change behaviour for realistic cases.
3. **Docs:** cut docs/evidence/ and reviewer-era design notes from main; keep README, INSTALL, USER_GUIDE,
   OWNER_GUIDE, a short DESIGN.md (one page) and the version history.
4. **Nothing is lost:** before removing anything, tag the current state `pre-cleanup` and push everything removed to
   a branch `test-archive`. Never touch backups/ or owner-photos*.
5. **Proof the product didn't change:** for test/doc removals the firmware binary and both HTML pages must be
   byte-identical to the GO build (reproducible build). For product-code simplification, rebuild, run the slim suite,
   and run `tests/frame_back.sh` once (short check only, AMENDMENT 2). Report before/after line counts.
Time box: 3 hours. Then a 60-minute Astra check: behaviour unchanged, nothing realistic lost.
