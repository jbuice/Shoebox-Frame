#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Battery estimate for docs/REPORT.md: battery_estimate.py PROCESSOR_MS LIGHT_SLEEP_MS REFRESH_MS   (measured by tests/device.py wake)
Only the times are measured. Every current below is an assumption."""
import sys
SLEEP_UA = 39.18                 # deep sleep: measured by the picpak-tesserae-client project on this board, with its own firmware
CPU_MA, LIGHT_MA = 25, 0.4       # typical values of the chip
PANEL_MA = (5, 10, 20)           # a guess
USABLE_MAH = 400                 # of about 500; self-discharge ignored
cpu, light, refresh = (float(x) / 3.6e6 for x in sys.argv[1:4])       # hours
change = [cpu * CPU_MA + light * LIGHT_MA + refresh * p for p in PANEL_MA]
print("one change: " + " / ".join("%.3f" % c for c in change) + " mAh at a panel current of " + " / ".join(map(str, PANEL_MA)) + " mA\n")
print("| Rotation | mAh per day at %d / %d / %d mA | Days at %d / %d / %d mA |\n|---|---|---|" % (PANEL_MA * 2))
for name, n in (("Off", 0), ("Daily", 1), ("6 h", 4), ("4 h", 6), ("2 h", 12), ("1 h", 24)):
    day = [24 * SLEEP_UA / 1000 + n * c for c in change]
    print("| %s | %s | %s |" % (name, " / ".join("%.2f" % d for d in day), " / ".join("%.0f" % (USABLE_MAH / d) for d in day)))
