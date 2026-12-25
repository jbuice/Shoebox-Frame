# What must always hold, and why it does

Written in fix round 4, before the changes. Four reviews each found new cases of the same few mistakes. So this file says first which rules must hold, then where version 1.3 could break them, then the design of 1.4,
in which they follow from how things are built and not from how many cases somebody has thought of. The formats and interfaces here are binding for firmware, pages and tools.

## 1. The rules
**Store**
- **S-A. A deleted photo never comes back.** Not after any row of restarts, power cuts, damaged or false readings, updates.
- **S-B. No photo is lost by our own doing.** What cannot be read is neither free space nor "not there".
- **S-C. Unknown is a state of its own.** A damaged, blank or changing reading is never "empty", "new", "never saved" or "the usual value". Whoever cannot know says so, changes nothing, and looks again later.
- **S-D. An answer holds.** What was confirmed to the computer is still true after the next restart; what was refused does not happen later.

**Rounds** (amendment 3)
- **R-A.** Within a round no photo is shown a second time by itself before every photo of the round has been shown. Only "previous" and "show now" may repeat one: somebody asked for that photo.
- **R-B.** A photo that cannot be read is not shown, not skipped and not given up: the round stays open until it has been shown or the owner has deleted it.
- **R-C.** A new order from the page begins the round anew, in that order, also when photos are mixed. The next round is mixed again.

**Settings**: S-C and S-D, for every value.

**Power** (amendment 2)
- **P-A.** On battery every waking period has an end that does not depend on the main program working as it should.
- **P-B.** Work that cannot be done now is no reason to stay awake. It goes to the timer.

**Programs on the frame**
- **F-A.** At every moment of every job, a program that is *proven to work* can start, or the job can be begun again from the loader in the chip, which nothing can change.
- **F-B.** *Proven* means: it has just said so itself, over USB (this frame, this half, this build, confirmed), or it is the original program byte for byte. A state in the loader's record proves nothing: it has no checksum.
- **F-C.** The original loader and partition table are never written. The original program on the frame, and with it the last copy besides the owner's file, is never erased before that file has been checked again.
- **F-D.** The frame is never taken into the loader while its panel is drawing.

## 2. Where 1.3 broke them
| Rule | 1.3 | Finding |
|---|---|---|
| S-A, S-C | "no list found, and nothing says that there was one" counted as a new frame, and photos were taken from the headers in the slots. The two witnesses can both read as blank | Q1 |
| S-A | the list of 1.2 was written once per change: when the newest one reads as blank, an older one looks like the newest | Q1 |
| R-A, R-B | after three misses a photo was set aside and the round ended without it; the misses were not even spaced over restarts | Q2 |
| S-C | settings: a sector that is damaged in two places was read as one of an older version, in which values may be missing, and missing meant "the usual value" | Q5 |
| S-D | a failed saving was reported as "nothing changed", which nobody can know | Q7 |
| P-A, P-B | a drawing that has to wait counted as work; the last fallback had no end | Q8 |
| F-B | the state "confirmed" in the loader's record was believed | Q3 |
| F-D | no answer was taken for "idle" | Q4 |

**Patch or rebuild?** Rebuilt where the rule could not follow from the design: *first use* and *taking over older versions* (now positive evidence only, sections 3 to 5), the *settings storage* (now three copies of which two
must agree, section 3), the *end of a round* (section 6), *what is proven* (section 7), *the end of a waking period* (section 8). Kept: the photo list of 1.3 with its ring of eight pairs. In it a blank or damaged place already is never taken for "nothing newer":
its first record goes into all pairs, and from then on the place after the newest record always has to show an older one. That is S-A by construction, and the reviews could not break it. Removed: the reader for the formats of 1.0 and 1.1, the taking over of photos from slot
headers, our reader and writer for ESP-IDF's settings format. None of our frames has 1.0 or 1.1; such a frame goes back to the original software and gets the present one from there.

## 3. Settings: three copies, two must agree
Three sectors of 4 KiB: 0x4C000, 0x4D000, 0x4E000. Each holds one complete record at its beginning, the rest is blank:

| Offset | Size | Content |
|---|---|---|
| 0 | 4 | `0x54534150` ("PAST"). Versions 1.2 and 1.3 take such a sector for one that no longer counts |
| 4 | 4 | `0x31535050` ("PPS1") |
| 8 | 4 | generation, from 1 |
| 12 | 2 | L, length of the content (144 now; later versions may append, up to 3820, and a reader ignores what it does not know) |
| 14 | 2 | 0 |
| 16 | L | content |
| 16 + L | 4 | CRC-32 (as zlib) of bytes 0 to 15 + L |

The last 256 bytes of a sector never belong to a record (see "one dead sector" below).

Content: 0 `settings_t` as in `settings.h` (104 bytes); 104 `photos` (1 byte: 1 = NONE YET, no list of photos has ever been begun on this frame; 2 = IN USE); 105 crashes in a row (1 byte); 106 two bytes 0; 108 `app`, 16 characters of the program's SHA-256 that counted them, and a zero
(20 bytes); 128 the **mark**, two numbers of 4 bytes that say where these settings come from; 136 eight bytes 0. The first number is the checksum of the note (its bytes 160 to 163) with which they were taken over from 1.2 or 1.3, or 0: they began
with three copies from an installer. `0xFFFFFFFF`: the owner has started over, and no note could be read. The second one is 0, or a random number, a new one each time the owner starts over because nobody knows the settings; if the source of random
numbers gives one that a sector already shows, the next one that none shows. An installer writes zeros. Every saving and every update takes the mark over as it is.

- **Reading.** A copy counts if its CRC is right. **Two good copies with the same mark are needed**; the one with the higher generation is in force. With fewer the settings are *unavailable*: no value is known, nothing is written, it is tried again later, and only the owner's reset ends it for good.
  Two good copies with the same generation and different content are unavailable, too.
- **Why a mark.** The values do not always come from the copies that are there: after an update of 1.2 or 1.3 they come from the note, and after a reset from nowhere. Then the mark is a new one. What was there before, and could not be read just then or not be erased, never finds a second copy
  that agrees with it, whenever it comes to light, and whatever its generation is: a copy of an earlier trial, or one from before the reset.
- **Saving.** The new generation is written into all three sectors, one after the other, each time into the one that is needed least (a bad one first, else the oldest), and read back. It is reported as saved if at least two of them hold it then. So of any two good copies at least one is the newest that was ever
  reported: an older value can never be taken for it. A sector that is still needed is never erased as long as there is another way. All three, and not only two: with an older copy in the third one nobody could say what is in force as soon as one of the two others does not answer for a moment, for that one might have the older copy as well.
- **One dead sector** (it takes nothing any more, and shows its old content, nothing, or now this, now that) **hides nothing**: the two others have what is in force. But then both of them are needed. And a sector that does not answer or takes nothing may do so again a moment later. If one of the two others had been written over
  meanwhile and the power had failed, the settings would be gone for something that has passed. So what the owner sends (SETTINGS, TIME, SETTINGS_RESET) is refused at first and writes over nothing that is needed, until the frame has slept and woken up four times after the waking period in which the trouble began, and it is still this one sector.
  A restart, another sector, and three copies that are right again begin the count anew. The frame wakes up for that by itself, after 15 minutes and then every hour, so it takes about three hours, with every interval (sooner with the button); and after the fourth time it does not wake up for this sector any more.
  From then on the sector is taken for broken, and what the owner sends is saved: first both others have to show that they take something (one more bit at each end of a word in their last 256 bytes), or it is not one sector but the supply, and saving is refused. Then they are written over one after the other, the older one first.
  The first photo does not wait for that: there is little to lose yet. What the frame notes for itself is not worth that risk and is refused as long as the sector is bad.
  What becomes of the change in which the sector turns out to be bad depends on its turn. If it is the last one the change is saved, if it is the first one it is refused. If it is the one in the middle, one of the two others has the new settings and the other one still has the old ones: then nobody knows the settings until the fourth
  wake-up, and from then on the new ones are in force. (If the dead sector still shows an older copy with the same mark, nothing of all this is needed: next to it each of the two others can be spared, and every change is saved.)
  The new generation is above all that any sector claims, also a damaged one, and one more if there is a dead one.
- **A sector that claims something newer** than the two good ones, and is damaged, is never ignored: it may be the copy of a saving that was cut off, and may read right the next time. While that is so nobody knows the settings. If it cannot be written anew, the two good ones get a generation above it, in the same way, and no sooner than at the fourth
  wake-up either. So it is with a dead sector that shows nothing, while only one of the two others has the newest generation and the other one an older (that is what a saving leaves that was cut off): there might be a second older copy in it.
- **After anything but success** the storage is read again, and what a restart would find is in force from now on, also in memory. The answer is "not saved", and the caller asks what is in force.
- **Putting right.** As soon as this version may write: if the three copies are not (g, g, g), what is not right is written anew, before anything is said about the settings, also if it is only an older copy. That includes a sector that does not answer just then: a newer copy
  may be in it that nobody has been told of. If it does not work, it is tried three times in that waking period, then after 1, 2, 4, 8, 16, 32 and every further 32 waking periods: a sector that had a bad moment gets its copy back, and one that takes nothing any more does not cost the battery much.
- **Blank is never "never saved".** A frame gets its first three copies from the installer, together with our program (section 5).

## 4. The note of the installer
Every program that an installer puts on a frame brings a note in the last sector of its half (half + 0x17F000), written before the program's first sector, so a program without its note never starts:

| Offset | Size | Content |
|---|---|---|
| 0 | 4 | `0x31555050` ("PPU1") |
| 4 | 2 | 160, where the CRC is |
| 6 | 2 | kind: 1 = first installation, 2 = update |
| 8 | 6 | address (MAC) of the frame; two bytes 0 |
| 16 | 16 | build of the program it belongs to, as INFO gives it, filled up with zeros |
| 32 | 4 | `records`: the generation of the photo list, from the last INFO of the version before. 0 for a first installation |
| 36 | 4 | `photos` of that INFO |
| 40 | 4 | `erasing` of that INFO |
| 44 | 1 | spare: the settings sector (0 to 2) that the version before does not need; 255 = the settings have the format of section 3 already |
| 45 | 1 | witness: another settings sector (0 to 2), not blank, that still holds the old format; 255 = as above |
| 46 | 2 | 0 |
| 48 | 4 | CRC-32 of all 4096 bytes of the witness |
| 52 | 4 | generation of the settings if they have the present format, else 0 |
| 56 | 104 | `settings_t`, from that INFO |
| 160 | 4 | CRC-32 of bytes 0 to 159 |

**A version on trial keeps itself only if** it finds its note (this frame, this build), and everything is at least as new as the note says: the settings are in force; the photo list proves itself and has a generation of at least `records` (first installation: the settings say NONE YET, and the
flash answers); USB and tasks work; and the storage has proven itself (below). Otherwise it goes back within ten seconds. So an update can never go on with an older list or older settings than the version before had.

**Taking over the settings of 1.2 and 1.3.** Their format is not read any more. The version before has just told its settings to the page, with "settings in order", and the note carries them. The new version uses them from there while it is on trial. The storage proves itself in the *spare* sector: erase, write, read back, and
the same once more. What is written is the first copy of the new record, and 1.3 sees a sector that no longer counts, if it has to come back. When the version is confirmed the second copy goes into the sector that is neither spare nor witness. If the power fails in between: as long as fewer than two good copies are there
**with the mark of this note, and the first copy and the witness are still what the note says**, nothing has ever been saved since the update, because a saving writes over one of the two. So the values in the note are exactly the ones in force. Not a guess: the two prove it. A blank sector is never a witness.
(While the version is on trial it cannot save anything, and the witness alone is enough.) Two copies with this mark count more than the witness, whatever that shows: its sector may be the one that takes nothing any more. As long as the note is there, copies with the mark of another note do not count at all. If the very same note
comes twice it does no harm: a trial leaves nothing but a first copy, and that says what the note says. If the note cannot be read, two copies with the same mark still count, and one next to the witness does not.

The storage of the present format proves itself in the same way in the copy that is needed least, and leaves a good copy there. If that place does not take it: in another one that is not needed. If one place has no copy and takes none, and both others are needed, it is enough that these two take something (as above) and read
well four times in a row: when an update comes, only a broken sector looks like that, and the update may be what helps this frame.

## 5. The photo list
Format PPI4 of 1.3, unchanged. What can be found at a start:

| Found | Then |
|---|---|
| a list that proves to be the newest (ring of pairs) | it counts |
| a list of 1.2 (PPI3) whose number is at least the note's `records`, and nothing newer in the place after it | it counts, and is written anew in the present format before any change is reported as done |
| no list that proves itself, and the settings say **NONE YET** | the store may begin an empty one, once the version is confirmed. When it is complete the settings say IN USE; before that no photo is accepted. Slots are FOREIGN: bytes of the original software |
| anything else, whatever it looks like | the list is LOST (or the flash does not answer). Nothing is listed, written or erased. It is read again every few seconds. Only the owner's "delete all" ends it |

- Photos are never put into the list from what the slots hold. The only way into the list is an upload.
- Every change is a whole new list, written twice, into the two sectors of the next of eight pairs. A pair that does not take its record two times in a row is left out from then on, and all others are filled anew. Two pairs always stay in use.
- A place for a photo is given up only for its own fault: at three starts one or two of its sectors could not be erased, three times in a row each time, while the one beside them could. If the whole memory takes nothing for a while no place is
  given up. After three places in a row the others are left for the next start, and an upload is answered with a flash error, not with "full".
- "Delete all" is only reported as done when no older list could prove itself any more, even if the new one could not be read one day. That matters when the new list has got into other pairs than the old one is in.
- After "delete all" of a lost list, and for a first list, photo numbers begin at a random place far away from all known ones, so a number is not given twice.

## 6. Rounds
- A photo that cannot be read goes behind the others of the round, and **the round stays open for it**. When it is the last one, the picture on the screen stays, and the frame tries again at the next change or press, or when its timer for that ends. There is no number of misses after which it is given up.
- Misses are counted per occasion: occasions are 15 minutes apart, by the clock that runs through deep sleep. They decide nothing about the round. After the third one, or when somebody presses the button for the next photo, or when a deleted photo has to go from the screen, the frame draws a **notice** instead
  (`SHOWN_NOTICE`): the next photo cannot be read, the others are safe, connect the frame and delete it or send it again. Once; not again while it is on the screen. A photo that was shown already is never drawn in its place.
- INFO names the photo that keeps the round open (`blocked`), and the page shows it.
- The record that a photo was shown is written after its drawing. Until it is there, the drawing is remembered in memory that outlives sleep, crashes and resets: its end from the moment on in which the panel says that the picture is complete, before the panel is switched off. It is written down before any command that changes
  the list. Only when the power fails in that moment the photo comes once more: nobody can know then that it was shown. That is about a second, or up to a quarter of an hour if the photo memory did not take the record: it is tried for twelve seconds, then at the next wake-up.
- A new order from the page begins the round anew in that order, mixed or not. If its first photo is the one on the screen, that was its turn.

## 7. Programs: what is proven
- `running` evidence: INFO of the frame, taken while it is held for the loader (section 9): address, half, build, "confirmed", not in safe mode. Update and going back need it. It has to agree with the loader's records and with the program found in that half.
- Or the original program, byte for byte as in the owner's checked copy, in one of the halves.
- A way back that was begun also goes on where another version of the original starts than the one in the copy (it was begun with an older copy of the same frame): that one stays until the one of this copy can start.
- Neither? Then nothing is written, and the installer says what helps. If nothing on the frame starts any more, the installer offers the **rescue** as a job of its own: write the whole original back from the owner's copy of this very frame, with loader and table compared before. That can be repeated until it is through: a frame that does not start cannot lose anything by it.
- Without the copy Shoebox can only be written **once more into its own half**: the one that is ours by the description of its program or by its note, and only next to a complete original, which is not written to. If ours has just said that it works, this is refused; if the loader would still start it, a person has to have seen that the frame does nothing. If the power fails meanwhile, the original starts. It then finds what is left of our photos where its own were; nobody has tried that on a frame.
- Whoever puts ours on a frame anew next to the original (an installation that is begun again, or the way without the copy) first erases what is left of a list of ours, if there is any (0x350000 to 0x360000): a whole one would bring its photos back, and with a part of one the store says
  LOST (section 5), and the new version would never keep itself. Where there is none, the photos of the original stay untouched until ours has proven itself.
- The photo page can only update, and only a frame whose other half holds our own software. If the original is still there it says that the installer page does it. The code for everything else is not in that file.
- The installer erases the original program on the frame (with the first update) only after it has checked the owner's copy again, against the receipt on the frame.
- **Which copy counts.** Whatever gives up something that cannot be had again (the first update erases the original program) takes only the copy that the receipt names. Going back and the rescue put a whole state of this frame back, so another complete copy that names this very frame itself will do as well, but only after
  a person has said that the named one is gone: it is the original software as it was on another day. A copy that names no frame, or another one, never takes the place of the one in the receipt.

## 8. Awake on battery
One place decides (`awake_core.h`), and the watchdog of the chip that runs on its own clock (RWDT) enforces it. It is set with the start and at the loss of the computer, and runs on in light sleep. When it ends the waking period, that counts as a crash, and after eight of those in a row the frame sleeps at once. A start that goes to sleep as it should ends such a row. So a program that hung at every planned picture, together with the watchdog of ESP-IDF, would be tried again at each picture: with one an hour up to 5.2 hours awake in a day, twelve minutes at a time (story `each_time`). No fault like that is known.

| Limit | Value | Enforced by |
|---|---|---|
| nothing to do | asleep at once | main loop |
| waiting for a computer, only while the data line shows one | 4 s after a start or a press, 3 s after the last contact | main loop |
| after the last press or the last computer | 240 s | main loop |
| in one piece, whoever presses | 600 s, a drawing that has begun is finished (76 s) and recorded (12 s) | main loop |
| all waking time on battery together | an allowance of 30 minutes, which grows again by 1 minute in 12 of sleep. A start by the timer always gets the time for one picture | main loop, in memory that outlives sleep and resets |
| **every waking period on battery, whatever happens** | **720 s** | **RWDT, not the program** |
| in its loader, after the last word from a page | 720 s | RWDT, set and fed by the page |

- With the allowance used up a press only makes the light flash. But if the data lines show that a computer may be there, it gets its 4 s all the same, every two minutes at most: otherwise nobody could connect a frame that somebody has played with.
- What decides about an end is counted in differences and in 64 bits: at a computer the frame runs for months, and something that is over must not begin again when a counter does.
- When the computer goes, every pause that was meant for a computer ends. What can be done now is tried once; everything else goes to the timer (P-B).
- If neither timer nor button can be set for deep sleep: a few tries of light sleep, then deep sleep with the RWDT as the alarm clock. It restarts the chip every minute, which looks at the button for some milliseconds and sleeps again. *How to get out: hold the button for a minute.* The same look is made with every other start after a sleep for which the button could not be switched on.
- How often it has crashed in a row is counted in memory that outlives sleep, and in the settings. If neither can tell, that is not the same as "never": then the frame sleeps once before it draws by itself.
- A failure of the supply that takes the memory along is counted by nothing, and the panel may be the reason for it, each time that it is let out of its reset. So a start after any failure of the supply lets the panel out only for a picture change, which is written down before. If there is none, the panel is not
  sent to sleep in that start, nor in a restart that follows it: the timer brings the frame back for that within an hour. Until then the panel stands by.
- The panel's high voltage counts as switched off only when the panel was ready to take that command. Before deep sleep it is asked again, reset if it does not answer, and held in its reset if that does not help either. That ends when the chip sleeps, because no pin is held then: a panel that was only reset stands by, with its high voltage off.
- A frame that somebody has put into its loader by hand, and that no page has touched there, stays there: nothing of ours runs in it that could end that.

## 9. Commands and INFO (additions in 1.4)
- `LOADER` (0x61), one byte: seconds, 1 to 60; 0 = let go. The frame ends what it is doing. If a drawing runs, or something is being stored, the answer is RSP_STATE and the page asks again. With RSP_OK the panel is off, everything is written down, and for that many seconds nothing begins: no drawing, no erasing, no
  change; button and timer wait. Only INFO, LIST, READ and LOADER are answered. It ends by itself after that time, or when the computer goes.
- The way into the loader: LOADER → RSP_OK → INFO (`held` > 0): this is the evidence of section 7 → reset into the loader at once. No answer, or not idle in time: stop, and nothing happens to the frame.
  Versions before 1.4 do not know LOADER (RSP_UNKNOWN): there the page wants two INFO in a row with `busy` false and `pending` 0, and resets at once after the second.
- A frame that says nothing at all (the original software, or a program that does not work): only after a person has said that the picture on it stands still.
- In the loader the panel is held in its reset, by the pin, as long as the frame stays there. That wakes it up, so the program sends it to sleep again after a start that may have come from there.
- INFO gets: `held` (seconds left, 0), `other` (what the other half holds: `shoebox`, `original`, `none`, `unknown`), `blocked` (photo id or 0), `settings_gen`, and `store` can be `new` (a first list is about to be begun; that takes about a second after the confirmation). While `settings_ok` is false the fields
  `name`, `interval`, `shuffle`, `battery_mark`, `daily_at` and `zone` are **left out**: nobody knows them. Then nothing is planned by them either; a change that was planned before stays planned.
- A failed SETTINGS, TIME or SETTINGS_RESET (RSP_FLASH) does not say that nothing has changed. The page asks INFO, and shows what is in force.

## 10. Known limits of this design
- If two of the three settings sectors are damaged at the same time, the settings are gone, and the owner chooses them again. The frame says so; it does not guess.
- If two of them take nothing any more they cannot be chosen again: the button and the photos on the frame still work, but there is no change by the timer, no new photo and no setting. The owner can go on using it by the button, or go back to the original software.
- With one dead sector the frame refuses the owner's changes for about three hours (section 3), and goes on with the settings that it has. A frame that stays awake at a computer does not count on: it has to sleep and wake up. After that there is a fraction of a second in each change in which only one copy is there. If the power fails right
  then, or the other sectors have a bad moment, too, nobody knows the settings, and the owner chooses them again. The frame says so, and invents nothing. A fault of one sector that passes sooner costs the settings only if several more things go wrong at just the wrong wake-ups: the frame goes on counting until all
  three copies are right, another sector is bad, or it restarts, also if that sector has worked in between. That was so in 15 of 1,000,000 random lives with trouble at most of their starts (`silent_lives`, seeds 270001 to 1270000), and nothing else was lost in any of them. The owner then chooses them again.
  Next version: the count ends as soon as that sector holds a good copy once more, also an older one (that helps in 11 of the 15), and wake-ups in which nobody knows the settings do not count (the other 4). Which sector is in trouble is asked at a start, not again after a change: that belongs to the same change.
- The frame takes that risk by itself only where the settings would stay unknown otherwise, and only at the fourth wake-up: the sector has died in the middle of a saving, or before the frame could put right what a power failure had left of one, so that only one of the two others has the newest copy; or a damaged copy in it claims to be newer.
  Until then nobody knows the settings, for about three hours. The button works, and a change of the picture that was planned already is made. And it takes that risk where they would be lost with the next update: one was dead already when 1.2 or 1.3 was updated (at the fourth wake-up after that, over the entry of the older version).
- If the flash stops working in the middle of a saving, for good or for a moment, that saving may come to light later, although it was said not to be done and the old settings were in force in between. That ends with the next saving.
- Two power failures, each in the very last moment of a saving, can leave one cell between 0 and 1 in two sectors. Then the settings are known at one start and not at the next, until something is saved (9 of 850,000 of the same lives). Next version: after a saving that was cut off, write the copy that was written last once more, too.
- With a settings sector that takes nothing any more, but still shows something, going back to the original software never says that it is done, although the original is back and works: the check at the end finds that sector different.
- The mark that settings get when the owner starts over is a random number of the chip. If it gave the same number twice, and one sector showed nonsense from before the second time until after it, the older settings could come back.
- An update of 1.2 or 1.3 goes back if the spare sector takes nothing.
- A crash between `plan_recall()` and the first `plan_keep()` of a start, that is in its first 0.05 s after a press, or 0.01 s after a wake-up by the timer, and only after more than half an hour of sleep: the time of the last look is still the one from before the sleep, so the whole sleep counts as time awake. The allowance for presses is used up, and
  for up to two and a half hours the button may only make the light flash. Changes by the timer go on (one that was due just then comes 15 minutes late), and a computer can connect. Next version: `plan_keep()` right after `plan_recall()`, with the long run of random lives that this needs.
- If both copies of the newest photo list are damaged for good, or both sectors of the pair after it, which have to show that nothing newer was there, the list is lost, and the photos have to be sent again.
- If six of the eight pairs of the list are out of use, and then a sector of the last two wears out, the frame keeps its picture, takes no change any more, and mostly cannot list its photos. "Delete all" makes it work again, though sometimes not at the first try.
- If the only pairs of the list that are left in use break for good at the same time and keep what they hold, "delete all" is never reported as done.
- A place for a photo with three or more sectors that are broken for good is never given up, because that looks like a memory that takes nothing just now. It is tried again at each start, and the page goes on saying that something is still to be erased.
- A photo that can never be read again stops the automatic change until somebody deletes it. That follows from R-B. The notice on the screen says so.
- Whether the original program works is known from the time before the installation only: it ran, and the copy was made from it.
- After a failure of the supply, for instance when the battery is put in, the panel can stand by for up to an hour before it is sent to sleep. (What it takes then has not been measured.)
- If the supply fails each time that the panel starts, the frame goes on trying as long as that lasts: about three starts an hour, half a second each at most.
- With neither timer, button nor watchdog working the chip cannot be made to sleep and wake up again. Nothing in the program can help there.
