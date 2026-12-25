#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""How long the battery may last: battery_estimate.py WAKE_LOG PANEL_LOG     (logs of `tests/device.py wake` and `tests/device.py panel`)

Only the times are measured, by the frame itself. Every current below is an assumption, so this is no measurement of the battery, and nothing here is a promise. Everything that
goes into the result is printed with it: which logs, which numbers out of them, which assumptions, and which constants from the firmware's source."""
import hashlib, os, re, sys
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SLEEP_UA = 39.18                 # deep sleep: measured by the picpak-tesserae-client project on this board, with its own firmware, not with ours
CPU_MA, LIGHT_MA = 25, 0.4       # typical values of the chip, not measured
PANEL_MA = (5, 10, 20)           # while it refreshes: a guess
USABLE_MAH = 400                 # of about 500; self-discharge ignored

if len(sys.argv) != 3: sys.exit(__doc__)
def number(what, path, pattern):
    """the last number in the file that the pattern finds, and a line about where it comes from"""
    text = open(path, encoding="utf-8").read(); found = re.findall(pattern, text)
    if not found: sys.exit("%s: not found: %s" % (path, what))
    print("- %s: %s   (%s)" % (what, found[-1], os.path.relpath(path, ROOT)))
    return float(found[-1])
def limit(name, path, form=r"(\d+)"): return int(re.search(r"#define %s\s+%s" % (name, form), open(os.path.join(ROOT, "fw/main", path)).read()).group(1))

wake, panel = sys.argv[1:]
print("Logs:")
for path in (wake, panel):
    data = open(path, "rb").read(); head = [re.sub(r"^\s*[\d.]+ ", "", x) for x in data.decode().splitlines() if re.match(r"\s*[\d.]+ (commit|frame) ", x)][:2]
    print("\n  ".join(["- %s, SHA-256 %s" % (os.path.relpath(path, ROOT), hashlib.sha256(data).hexdigest())] + head))
print("Measured, in milliseconds, for one planned picture change on battery:")
row = r"\| timer, picture changes \| \d+ \| \d+ \| %s \| %s \| 1 \|"
light = number("chip in light sleep", wake, row % (r"(\d+)", r"\d+"))
cpu = number("processor running, from the wake-up on", wake, row % (r"\d+", r"(\d+)"))
refresh = number("panel refreshing", panel, r"'ok': True.*'refresh_ms': (\d+)")
print("Assumed: deep sleep %.2f uA, processor %g mA, light sleep %g mA, panel %s mA while it refreshes, %d mAh usable, no self-discharge\n" %
      (SLEEP_UA, CPU_MA, LIGHT_MA, " / ".join(map(str, PANEL_MA)), USABLE_MAH))

cost = lambda cpu_s, light_s, panel_s: [(cpu_s * CPU_MA + light_s * LIGHT_MA + panel_s * p) / 3600 for p in PANEL_MA]
three = lambda form, values: " / ".join(form % v for v in values)
change = cost(cpu / 1000, light / 1000, refresh / 1000)
print("One change: %s mAh at a panel current of %s mA\n" % (three("%.3f", change), three("%d", PANEL_MA)))
print("| Rotation | mAh per day at %s mA | Days at %s mA |\n|---|---|---|" % ((three("%d", PANEL_MA),) * 2))
for name, n in (("Off", 0), ("Daily", 1), ("6 h", 4), ("4 h", 6), ("2 h", 12), ("1 h", 24)):
    day = [24 * SLEEP_UA / 1000 + n * c for c in change]
    print("| %s | %s | %s |" % (name, three("%.2f", day), three("%.0f", [USABLE_MAH / d for d in day])))

# What the times in the firmware come to, with the same currents (panel: the highest one). Only the last watchdog does not depend on the program: all others hold as long as that works
quiet, most = limit("AWAKE_QUIET_MS", "awake_core.h") / 1000, limit("AWAKE_MOST_MS", "awake_core.h") / 1000
allow, grows = limit("ALLOW_MOST_MS", "awake_core.h") / 1000, limit("ALLOW_GROWS", "awake_core.h")
end = limit("AWAKE_END_MS", "awake_core.h") / 1000
stuck, watch, scrub = limit("SHOW_STUCK_MAX", "show_core.h"), (limit("EPD_MAX_MS", "epd.h") + limit("DISPLAY_MAX_MS", "display.h", r"\(EPD_MAX_MS \+ (\d+)\)")) / 1000, limit("SCRUB_MS", "main.c") / 1000
# A look is a whole start, by the last watchdog: 0.3 s for the loader and the system, as the simulated board has it (not measured), and 11 ms for our program (there: 1,422 starts and 16 s a day, story "each_minute" in test_promises.c)
looks, look = 86400000 // limit("ALARM_MS", "sleep.c"), 0.311
print("\nWhat it costs when something goes wrong and the program does what it is meant to do (times from fw/main/*.h; panel at %d mA; estimates, no limits, except the first line):\n\n| What | Awake | mAh |\n|---|---|---|" % PANEL_MA[-1])
for what, awake, mah in (
    ("one waking period in which the program does nothing right any more: a watchdog of the chip ends it", "%d s, once" % end, cost(end, 0, end)[-1]),
    ("nobody presses any more, and something keeps it awake", "%d s, once" % quiet, cost(quiet, 0, 0)[-1]),
    ("somebody goes on pressing, and a drawing is under way at the end of the time for that", "%d s, once" % (most + watch), cost(most + watch, 0, watch)[-1]),
    ("the button is pressed all the time: the allowance, processor and panel at work", "%d s, once" % allow, cost(allow, 0, allow)[-1]),
    ("... and what grows again, as long as that goes on", "%d s a day" % (86400 / grows), cost(86400 / grows, 0, 86400 / grows)[-1]),
    ("the panel hangs at every drawing: the first ones", "%d x %d s, once" % (stuck, watch), cost(stuck * watch, 0, stuck * watch)[-1]),
    ("... and then one more each day", "%d s a day" % watch, cost(watch, 0, watch)[-1]),
    ("all 404 places for photos have to be erased, %d s at a time" % scrub, "about 135 s, once", cost(135, 0, 0)[-1]),          # with 404 photos on the simulated board
    ("neither timer nor button can wake it: deep sleep, and a look at the button every minute", "%d x %.3f s a day" % (looks, look), cost(looks * look, 0, 0)[-1])):
    print("| %s | %s | %.1f |" % (what, awake, mah))
