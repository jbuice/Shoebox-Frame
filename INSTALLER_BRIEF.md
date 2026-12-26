# Installer round: make it simple (version 1.7.0)

J.T. did the first real install himself (Windows laptop, new frame) and found the installer "super clunky".
He approved this flow (2026-12-26): **Connect → Back up → Install → Done**, and decided: **"we don't need two backup
copies, just saving one on the local computer will suffice."** He also asked why he has to "load the backup again".

BRIEF.md and FIX4_BRIEF.md (amendments 2-5) and FIX6_BRIEF.md still apply. The two installer invariants from 1.6.3
stay exactly as they are (nothing written or erased before a saved and verified full copy, except resuming a real
interrupted install proven by its receipt; Ready/Gift only when the frame reports healthy storage and settings), as do
the capability gate and every recovery path. This round changes the flow and words, not the safety rules.
Time box: **2 hours**. Plain American English, short sentences. Keep the approved Apple look.

## The new flow: four screens plus the browser's own port picker
1. **Connect.** The first screen is the welcome AND the connect step: one sentence on what Shoebox is, a Chrome/Edge
   notice only if needed, and one big "Connect my frame" button. Try the simple way first (frame plugged in, press
   the button once, connect). Show the hold-the-button-while-plugging-in instructions ONLY if the frame is not found
   or not answering, as a second try on the same screen. "Your frame has its original software" becomes a line of
   text on the next screen, not a screen with a Go on button. The "is the picture still changing?" question stays
   only where the page truly cannot know, and as one tap.
2. **Back up.** Start reading the frame right after connect (it changes nothing), with progress and the time left.
   Then ONE save: "Save the copy on this computer". Verify the saved file automatically through the same file handle,
   with no extra action, no second file picker and no wording that sounds like the user must load or open anything
   ("Checking the saved copy…" is enough). Ask the user to choose the file again only if the browser truly cannot
   read it back, and say why. Remove the second-copy step entirely; the Done screen and INSTALL.md may suggest
   copying the file to a USB stick later as optional advice, never as a step.
3. **Install.** One confirm button ("Install Shoebox"), then progress with the amber do-not-unplug box visible, then
   the frame's own confirmation.
4. **Done.** One screen: "Shoebox is on your frame" (confirmed by the frame), where the copy was saved, "Open the photo
   page" as the main button, and "Getting this frame ready as a gift?" as a small secondary link to the existing gift
   path. Only offered when the frame is healthy (invariant B).

Merge or delete every screen that is only a "Go on" click. Count screens and clicks before and after and report them.
Update/replace the browser tests for the new flow (ordinary tests), keep all cut/refusal tests green, retake the
installer screenshots, rewrite INSTALL.md's step by step to match (about 4 steps), and update the README install
section. Version 1.7.0. Report: docs/INSTALLER_REPORT.md (before/after screens and clicks, what moved where,
evidence the invariants still hold). Reply with a 6-line summary.
