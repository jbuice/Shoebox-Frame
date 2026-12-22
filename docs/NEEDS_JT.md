# Things only J.T. can do or see

## 1. URGENT, blocks all hardware work: press the button on the test frame once
- **Do:** with the frame (MAC AA:BB:CC:DD:EE:FF) still plugged into the machine by USB, press its button once, briefly.
- **Why:** I reset the unit to record its boot log. That took it out of the bootloader it had been parked in and started
  the stock firmware, which went into deep sleep and switched USB off. Its saved refresh interval is 24 h with motion
  wake off, so it may not wake by itself for up to a day.
- **Then:** nothing else. `tools/catch.sh` is watching for the port and parks the unit in the bootloader when it appears.
- **If the port does not appear:** unplug USB, hold the button, plug USB back in while holding, release after 2 seconds.
- **Status:** OPEN (asked 2026-12-22 22:30 UTC). Nothing has been written to the unit's flash by this project.
