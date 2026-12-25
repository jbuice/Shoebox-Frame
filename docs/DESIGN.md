# What must always hold, and why it does

Begun in fix round 4 and changed in round 5, each time before the program was changed. Every review had found new cases of the same few mistakes. So this file says first which rules must hold, then where versions 1.3 and 1.4 could break them, then the design of 1.5,
in which they follow from how things are built and not from how many cases somebody has thought of. The formats and interfaces here are binding for firmware, pages and tools.

## 1. The rules
**Store**
- **S-A. A deleted photo never comes back.** Not after any row of restarts, power cuts, damaged or false readings, updates.
- **S-B. No photo is lost by our own doing.** What cannot be read is neither free space nor "not there".
- **S-C. Unknown is a state of its own.** A damaged, blank or changing reading is never "empty", "new", "never saved" or "the usual value". Whoever cannot know says so, changes nothing, and looks again later.
- **S-D. An answer holds.** What was confirmed to the computer is still true after the next restart; what was refused does not happen later.
- **S-E. A doubt is ended by a record in the storage, never by a number of tries or restarts.** Until there is one, the answer is "unknown".
- **S-F. What only could not be read is not touched.** It may be the best copy there is, one moment later.

**Rounds** (amendment 3)
- **R-A.** Within a round no photo is shown a second time by itself before every photo of the round has been shown. Only "previous" and "show now" may repeat one: somebody asked for that photo.
- **R-B.** A photo that cannot be read is not shown, not skipped and not given up: the round stays open until it has been shown or the owner has deleted it.
- **R-C.** A new order from the page begins the round anew, in that order, also when photos are mixed. The next round is mixed again.

**Settings**: S-C and S-D, for every value.

**Power** (amendment 2)
- **P-A.** On battery every waking period has an end that does not depend on the main program working as it should.
- **P-B.** Work that cannot be done now is no reason to stay awake. It goes to the timer.
- **P-C.** Sleep is not time awake. Being active, light sleep and deep sleep are counted each for itself, and no crash turns one into another.
- **P-D.** A frame that has given up says so, and goes on trying by itself, later and later.

**Programs on the frame**
- **F-A.** At every moment of every job, a program that is *proven to work* can start, or the job can be begun again from the loader in the chip, which nothing can change.
- **F-B.** *Proven* means: it has just said so itself, over USB (this frame, this half, this build, confirmed), or it is the original program byte for byte. A state in the loader's record proves nothing: it has no checksum.
- **F-C.** The original loader and partition table are never written. The original program on the frame, and with it the last copy besides the owner's file, is never erased before that file has been checked again.
- **F-D.** The frame is never taken into the loader while its panel is drawing. What it has allowed for a time is only used within that time: that is looked at right before each reset, not before what may take long.
  There is one exception, the last way of the installer page to a frame with the original software. Section 9 says why it exists, and what bounds it.
- **F-E.** As long as a page has a frame in its loader, a watchdog of the chip runs that has been read back, until the frame has started again. Where that cannot be had nothing is written, and the frame is started at once. No step of the way out depends on one more word from the computer.
- **F-F.** A file that the owner has saved is never deleted, emptied or replaced by us.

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

### Where 1.4 broke them (fifth review)
| Rule | 1.4 | Finding |
|---|---|---|
| S-D, S-E | a saving in which one sector stopped answering was taken as "not done" after four wake-ups. When that sector answered again, the new settings came to light, for instance "never change the picture" | F1 |
| S-F | a sector whose reads failed for a moment was written anew, and its good copy was gone | F5 |
| S-E | the count of these wake-ups began anew with each restart: savings were refused for ever, and each start erased once more | F8 |
| F-A | the proof of the storage had a way out: a version could stay although no sector could be erased | F4 |
| F-E | when the watchdog could not be set in the loader the job went on; and on the way out it was switched off before the reset that starts the frame | F2 |
| F-D | the time for which the frame holds still was looked at before the port was opened, and that can take long | F3 |
| F-F | when a saved copy could not be read back the page deleted the file, also one that had been there before | F6 |
| P-C, P-D | after a crash right behind a wake-up the whole sleep counted as time awake; and after a row of crashes only the button could wake the frame | F7 |
| P-D, P-C | after three drawings that the panel did not end the frame never drew by itself again; and after a restart that hung, its clock and the time awake jumped ahead by as much as the chip's clock said | found while 1.5 was tested |

**Patch or rebuild?** The settings storage is rebuilt (section 3): "two of three records agree" cannot tell a saving that was cut off from one that never was, and to write a sector anew it has to be erased first. Now every saving has two steps, nothing is written over, and a place is only erased after a record says so. The way out of the loader is turned round (section 7).
The rest are repairs of the same design. Settings of 1.2, 1.3 and 1.4 are taken over (section 4).

## 3. Settings: a log in three places
Three sectors of 4 KiB, called *places*: 0x4C000, 0x4D000, 0x4E000. Each has 16 pages of 256 bytes. Pages 0 to 14 hold **entries**, one in each, in the order of time and without a gap. Page 15 never belongs to an entry: there the place has its text, by which it shows that it can be read (see "Hands off"). A saving only appends, and saving what is in force already writes nothing. Nothing is written over or erased except by a renewal.

| Offset in the page | Size | Content |
|---|---|---|
| 0 | 4 | `0x54534150` ("PAST"). Versions 1.2 and 1.3 take such a sector for one that no longer counts |
| 4 | 4 | `0x32535050` ("PPS2") |
| 8 | 4 | generation, from 1 |
| 12 | 2 | L, length of the content (144 now; later versions may append, up to 204, and a reader ignores what it does not know) |
| 14 | 1 | `sole`: 0, or 1 to 3: the word of this place alone is enough (see "Only two places left") |
| 15 | 1 | 0 |
| 16 | 12 | `given`: for each place 4 bytes: the generation with which its older content was given up. 0 = never |
| 28 | 3 | `tries`: for each place, how often in a row a renewal of it has been begun and not come to its end. 0 = none is open |
| 31 | 1 | 0 |
| 32 | L | content, as below |
| 32 + L | 4 | CRC-32 (as zlib) of bytes 0 to 31 + L |
| 252 | 4 | the **seal**: 0xFFFFFFFF = only prepared, 0 = sealed. Read as sealed from 24 zero bits on; an orderly one has all 32 |

What is between the CRC and the seal stays blank, so each piece of 16 bytes is programmed only once.

Content, as in 1.4 but for `list_from`: 0 `settings_t` as in `settings.h` (104 bytes); 104 `photos` (1 byte: 1 = NONE YET, no list of photos has ever been begun on this frame; 2 = IN USE); 105 crashes in a row (1 byte); 106 two bytes 0; 108 `app`, 16 characters of the program's SHA-256 that counted them, and a zero (20 bytes); 128 the **mark**,
two numbers of 4 bytes that say where these settings come from; 136 `list_from` (4 bytes): from which number on a list of photos counts (section 5), 0 = not known, as it always is up to 1.4 and from an installer; 140 four bytes 0.
The first number of the mark is the checksum of the note (its bytes 160 to 163) with which they were taken over from 1.2 or 1.3, or 0: they began with three copies from an installer. `0xFFFFFFFF`: the owner has started over, and no note could be read. The second one is 0, or a
random number, a new one each time the owner starts over. Every saving and every update takes the mark over as it is.

**The format of 1.4** (`0x31535050`, "PPS1", one record at the beginning of the sector: 0 "PAST", 4 "PPS1", 8 generation, 12 L, 14 two bytes 0, 16 content, 16 + L CRC-32) is read as a sealed entry in page 0 with `sole`, `given` and `tries` 0. It is only written on trial, see section 4.

### What a place says
- It is read completely, twice, in two different ways (pieces of different size and position), and up to three times more. Only what two readings of different kind have in common counts. If there is no such agreement, or the flash reports an error, the place is **silent**.
- A page that has read as anything but blank once is not blank, and a good sealed entry that could be read once and then no more is lost, not gone. Otherwise a disturbance that begins in the middle of all this would make an older, orderly state of the place: its first pages read well, and the later ones are blank.
- Its **word** is the last good sealed entry, by position. It is **clean** if nothing follows it and its seal is complete. A prepared entry or a piece of one behind the word was never told to anybody.
- Something sealed behind the word that cannot be read, or a gap behind it (a blank page before one that is not): the place **has lost** something. What is damaged or missing *before* a good sealed entry was older than that one, and costs nothing.
- **A few wrong bits in the blank part cost nothing.** A page with at most 64 zeros among its 2048 bits has never been an entry (each has far more, also without its seal). It is as good as blank, only nothing can be written there: it does not count as free, it is no gap, and the place stays clean.
  Before an entry goes behind such a page something is written into it, or it could look blank one day, and be a gap. The same with every page right before the new entry that has shown nothing good when the place was looked at last, and reads as blank now or as good as blank: it may have been read wrongly just once.
- A page of 0 to 14 that is all zeros (at most 64 of its 2048 bits are ones: an entry has more than 500, and a single cell that sticks must not cost the place) says: this place was about to be erased (see "Renewal"). Then nothing in it counts, it has no word, and it has lost something.
- **What has been given up stays given up.** If any good entry, in whatever place, names a `given` for a place that is newer than the word of that place, this word does not count: not as the newest one, not as one of two, not as `sole`. An entry that is only prepared counts for this as well, except for what it announces itself (a `given` equal to its own generation).
- A place **may know something newer** than an entry w if it is silent, or has lost something, or its word does not count and was given up after w, or it has no word of its own; except in this last case if it shows by itself since when it has been begun anew: its page 0 is a good entry that is not newer than w, or w and its own entries name the same `given` for it.

### Which entry is in force
Let w be the newest word that counts, of all places. If a sealed entry newer than w can be read anywhere, also in a place that does not count any more, w is an old one, whatever it says about itself: then the pages alone say that nobody knows the settings (3).
The same if a place says by its own words that it was given up by an entry later than w and has been begun anew since: nobody does that before such an entry is settled.
1. **Settled**: w is the clean word of two places, or of the one that it names as `sole`. Then it may be told, and is what a restart finds.
2. **In force, but not settled**: otherwise, if at most one place may know something newer, no two words have the same generation and different content, the place that w names as `sole` shows it, and no place that may know something newer is named as `sole` by a later entry that was only prepared, with another content. (With the same content it makes no difference whether that one was sealed.)
   Also if w names a place as `sole` that shows it, has lost nothing and still has a free page: nothing can have been settled since without this place, whatever the others look like. Then w is right, but it has to be settled first, see "Settling".
   And, whatever the pages look like, if the frame remembers that nothing newer than w has ever been told, see below.
   Only a confirmed version does that, before anything is said about the settings. Until it has worked nobody knows them.
3. Otherwise nobody knows the settings. Nothing is written, and it is tried again later.

Words with different marks: two places that agree win over one with another mark; without two that agree nobody knows. The mark of a place is that of its word, whatever is behind it without a seal. Where the mark changes within a place the owner has started over, and the numbers began anew: what was said there before that, and which places it gave up, counts for nothing any more. As long as the note is there that brought settings of 1.2 or 1.3, only entries with its mark count (or `0xFFFFFFFF`).

**What was told last is remembered**: the generation that was settled last is kept in the memory that outlives sleep and crashes. Only a failure of the supply clears it, and a version on trial begins without it, for another one has had the settings since.
- *Never older than that.* If something older seems to be in force, nobody knows the settings (3): what is newer is only not to be seen just now. Only when all three places agree on it, each with a clean word, are they believed: then somebody has put back an older copy of all of them.
  (When the owner starts over, or an update brings its settings, the new generation is above the remembered one anyway.) This is for an "only I count" that has outlived its time (see "Renewal") because its place took nothing, not even zeros, when both others cannot be seen; and for a place that does not show its last pages just then, when another one had not taken them and the third is being erased.
  The flash looks then as it does with one dead place and a renewal that was cut off, and only this memory knows the difference.
- *Nothing newer than that.* If w is not older than what was told last, nothing newer has ever been told, even if the pages alone cannot say so. So w is in force, and has to be settled (2). Without this a frame that has had its power all the time could lose its settings for good, when a place failed in the moment in which another one was being renewed. (Two different entries of the same generation, or marks that do not agree: nobody knows, all the same.)

*Why this is right:* something is only told when it is settled. So the newest entry ever told is on two places, or on the one that it names. Whoever does not see it any more has lost both, and then two places may know something newer, or the one that is named: from the pages alone nobody knows, and nothing is told. **No number of restarts or tries stands for a proof**, as it did in 1.4.

### Commit: the only way to change anything
1. Read everything anew. The members are all places that answer, have a free page, and show something good without a gap and without a page of zeros; at least two, and the one named as `sole` always. Fewer: nothing is begun. A place that was given up may be a member as long as no erase has touched it (its old word still does not count),
   but not the second carrier of the entry that ends the state "only one counts": it is about to be erased.
2. The generation is above everything that is there, by so much more (16 for each damaged page, 256 for each place that does not answer or shows nothing good) that what may still come to light is normally below it; and above everything that was tried since the frame has got its power. That number is kept in the memory that outlives sleep and crashes, and is written down there before the flash is.
3. **Prepare**: the entry without its seal goes behind the last page that is not blank, on one member after the other, and is read back. The one that is needed least comes first: one that does not show the entry in force, then one that shows it, then one that shows it as a clean word, last the one that counts alone. A second try goes into the next page, or into the same one if that is still blank.
   As soon as two cannot be had any more it stops, so that no page is used up for nothing. Fewer than two have it: nothing is sealed, and the saving has not happened. A place that did not take an entry is not asked again in the same work.
4. **Seal**: the `sole` one first, then the others; read back.
5. Read everything anew. The answer is "saved" only if the entry that is settled now is this one. If the old one is settled: "not saved", and it stays so. If neither: what is in force is settled first, by another commit, and only then something is said; until then the settings are unknown, also for the plan of the next picture change and for INFO.

**Settling** what is in force, one after the other, until something works:
- *Finish*: if the same prepared entry, with the content in force, is the very last thing on two places (or on the only one that counts, naming itself), and nothing anywhere is later, the same bytes are programmed once more over themselves, read back and sealed. That costs no page. It may not work: nobody has measured whether a cell that a power cut has left between 0 and 1 becomes firm when it is programmed once more. Then it is left as it is, and a new entry goes behind it, as below; the place is as good as before for that.
- If only two places show it and one of them has 2 free pages or fewer: a commit of the same content that announces the renewal of that one as well, with the other one as `sole`.
- If w announces a renewal itself and only its seal has stayed undecided, the same announcement once more. (Settled first and announced again it would cost two pages.)
- A commit of the same content.
- *On one place alone*, which the entry then names as `sole`. Only if whatever happens to this place, nobody can ever tell anything else: this place counts alone already; or no good entry anywhere that is later than w has another content, and besides this place shows w and another one does too, or the answer was the same without it and it has just been erased,
  or the only one that counted is full and nothing behind its word was ever sealed (anything later would have been sealed there first).
- One place that *can go* is erased and taken in: it cannot take an entry, it is not needed (the answer would be the same without it), and it is no riddle: it shows something good, or a page of zeros, or somebody has given it up, or else it has to answer first, see "Hands off".
- *Once more on one place alone, without saying that it is enough*: if nobody else has a free page, the entry goes on the one that has, and is sealed there. That settles nothing, and nothing is told by it. But if that place shows it as the latest, one of the others may not be needed any more, and then that one can be erased and taken in. It is only done if one of the others can go then: otherwise it would use up a page at every start, for nothing.
- *Making room*: if nobody has a free page, though all three show something good, and only one of them shows the entry in force and has lost something itself, then each of them seems to be needed. So the one that shows the oldest entry is erased and takes it in. (If the power fails in that tenth of a second nobody knows the settings any more. Without this rule it would stay like that for good.
  If one of them shows nothing good it is not done: that one may only read badly just now, and have the entry that all this is about.)

A place that fails in the middle of this does not matter: the two others are enough, at once and without waiting. If it comes back with whatever it has, its generation is below the one that is settled.

### Renewal: the only way to erase
A place is renewed when it has 5 free pages or fewer (an ordinary saving needs 4 on two places), when it still has the format of 1.4, or when it is damaged.
- **Announce, erase, take in, close.** First a commit of the same content that says so: `tries` of this place one higher, `given` = the generation of this commit. The place itself is a member too, if it can be. Only when that is settled, and both others are clean with it, the place is erased and found blank.
  Then one more commit takes it in again, with it as the first member, and closes the renewal: its `tries` are 0. So `tries` above 0 says: begun, and not come to its end. If it was cut off it is done once more.
- **Written over before it is erased.** Before every erase, whatever the reason, all pages 0 to 14 of the place that are not blank are programmed to zeros, the first one first, and read back. Those that look blank are left out only if the place gives back its text: else it is not certain that they are blank. A page that does not take the zeros keeps the place from being erased. So an erase that fails or is cut off can leave anything behind, but never an older entry that looks right, whole and last. (It costs no wear and a few hundredths of a second.)
  After an erase that was cut off a large part of the sector can be undecided: these cells say now this, now that, whatever is written, until the next erase has come to its end, and several such erases add up. So a page is read up to 16 times. A cell that has taken the zero says so sooner or later: at most 64 cells may be ones in all of these readings. In pure noise that would be so as well, but there no cell is certain: so enough others have to be zeros in all of them. And none of them may show an entry. A stricter rule would keep a healthy place from ever being erased again.
- One at a time, before it is needed: the fullest first. One that has had four tries in a row and waits for the next one, or that has just failed, does not hold up the others.
- **Every erase is counted, once.** One that was announced and has visibly not begun (the place is whole) needs no second announcement; every other one does. If only one of the two others has a free page, it announces alone and is the `sole` one from then on. If none has one, but both are clean, the place is erased without a word before.
  Such an erase, which nobody can write down, is counted in the memory that outlives sleep and crashes. If an announcement was needed and could not be written, nothing is erased.
- **After four tries in a row that failed** the next one comes after 8 starts of the frame, then after 16, 32 and so on, at most 1024. A restart does not begin that anew: the four tries are counted in the entries, or for an erase that nobody can write down in the memory that outlives sleep and crashes, and there the pauses are as well. A failure of the supply clears that memory: then a place whose four tries stand in the entries gets one more, an erase that nobody could write down gets its four again, and the pauses begin with 8.
  So a place that is broken for good is erased less and less often (with a new picture every hour, in the end about every six weeks), and one that was only in trouble for a while comes back by itself. As long as nobody is told the settings no place waits longer than 8 starts for its next try: the frame comes back at least once an hour then. If the owner changes a setting and it cannot be saved, the places that wait get their next try at once, and it is saved after all if one of them has recovered. A place that waits but is blank needs no erase, and is taken in as it is.
- **Only two places left.** If the third one is out of order when one of the two has 4 free pages or fewer, that one is renewed all the same, both being clean: the announcement also names the other one as `sole`. It is sealed there first; from then on this place takes part in every commit, until one without `sole` is sealed on it. So one place alone is enough for that moment, and a power cut in it loses nothing.
  As long as only one counts nothing else can be saved. So a second one is looked for at once: one that is in order; else the one that was given up last; else the other one, with the same count and the same pauses. One that is blank needs no erase and is taken in as it is.
- **One takes nothing, and another one has to be taken in.** If one place still shows the entry in force but takes nothing any more, and another one is out of order as well, that one cannot be given up in two places. As long as nobody wants anything it stays like that: the settings are known, and on two places. But if the owner wants to change them, and there is no other way,
  the third place says it alone, counts alone while the other one is erased and taken in, and then these two have the new settings. Without that nothing could ever be saved again, and as the settings are known the owner could not start over either.
- **What was prepared and never sealed must not stand in the way.** Something later with another content forbids that a place says anything alone, unless it counts alone already. If it lies in the place that is out of order, and one of the two others has no free page left, nothing could ever be saved again. So then that place is erased without a word before: both others have what is in force.
- **"Only I count" must not outlive its time.** That word proves itself, so nothing else may be saved while it stands somewhere and something later is in force elsewhere. The place that it names takes part in every commit, so normally it is told. If it has no page left for that, the entry in force moves to the new place, which counts alone from then on, and the old one is written over with zeros before anything else is saved.

### Hands off
- **A place that is silent is not written to and not erased**, whatever else happens. It is looked at again with each start and before each commit.
- **The same for one whose reading fails now and then.** If a place has an entry in it, or something like one (its first 64 bits with at most 16 wrong ones, and mostly ones where every entry is blank), and has said two different things, each of its cells is asked 16 times. A cell that was left undecided says about as often this as that, and a write that was cut off leaves such cells in one page only. But if there are cells in four pages or more that say something else only a few times, nothing is wrong with them, and it is the reading that fails.
  Then what can be read there still counts, but nothing is written there and nothing is erased, and INFO does not count the place as in order. That is found out anew each time the places are read, so it takes part again as soon as it can be read. (An erase of ours leaves nothing that looks like an entry, wherever it is cut off: there were zeros before. So this cannot keep a healthy place away.)
- One that answers and is only behind (or has a prepared entry or a piece of one at its end) gets the entry in force appended. That takes nothing away.
- One that shows nothing good (blank, nonsense), without an open renewal: it may be a fault of reading, and its copy may still be good. Nothing is done to it in the first three waking periods in a row in which it looks like that (one with a page of zeros needs no waiting: that was our own doing). Then it has to give back its **text**, in both ways of reading: otherwise it does not answer, and is left as it is. Then it is renewed as above.
- The text is "This is place 1." (2, 3), the last 16 bytes of page 15. The installer writes it with the first copies, the program after every erase, and into every place in order that has none (one that 1.4 has written). The whole page has to come back as it was left: with the text, and nothing before it, or zeros from its beginning on. If only the text is missing it is written, once in a waking period.
  It is no random word, because writing it once more where it stands already changes nothing: so as long as only the reading of a place fails no byte of it changes, however often it is asked. It is asked before a place that shows nothing good, and that nobody has given up, is touched; before the proof on trial in such a place; and before pages that look blank are left out when a place is written over with zeros.
- **Page 15 can be undecided** after an erase that was cut off, and then no text ever comes back. So the starts in a row in which such a place shows nothing good are counted on, and after 64 of them (8 as long as nobody is told the settings) less is enough: the first half of page 15 is programmed to zeros, once in a waking period. In 16 readings at least 24 of the 1024 cells there have to be zeros each time and at most 24 ones each time, and in the second half, where the text belongs, at least 24 ones each time. (After five such erases on top of each other 32 are still certain; in noise none is.)
  That is only asked if page 15 is undecided, or damaged in a place that has nothing like an entry. A place that gives an error, that looks blank, all zeros or like noise, or that reads with wrong bits, others each time or always the same ones, is never asked so: as long as only its reading fails not one byte of it changes, however long that lasts.
- Nothing here waits for a wake-up: with one place out of order everything can be saved at once.

INFO says how many places are in order (`settings_places`, 0 to 3).

*Checked before it was built:* the rules alone, without our program, are in `fw/test/model/rules.h`, and `fw/test/model/run.sh` lets them live on a flash memory that is only a drawing of one: trouble comes and goes at every access and may move to another place, and the power is cut at every step. Then one place is dead for good, in all 35 ways,
with two power cuts at every step of what follows; two are in trouble at the same time, each in its own way; a single page reads wrongly, once or for a while; a version is on trial, or has just taken over the settings of an older one; and one place can only not be read, for a hundred starts. A cell that a power cut has left between 0 and 1 becomes firm when it is written once more in one part of these lives, and in the other part it does not. The run also leaves out twenty-three of the rules, one after the other, each in a life that needs it: something wrong is told then, or nothing can be saved any more, or a place is erased again and again for nothing, or one that could only not be read, or many more lives end with settings that nobody knows.
The last large run of it (968,000 lives with 21 million savings, a part of them with places of half the size): nothing wrong was told. In one life of 450, with one bad place and power cuts, nobody knew the settings for a while. 160,000 times two places were in trouble at once: nothing wrong was told, and when all was well again nobody knew the settings 313 times. And 327,000 cases with one dead place and two power cuts: always saved again, and the dead place erased seven times at most.
The model knows places and pages, but neither cells nor wrong bits. So what is said above about a reading that fails now and then, about undecided cells and how zeros are read back, and that a new version on trial has a second look at an undecided page 15, is only in the program and in its tests (`fw/test/test_settings.c`: `blind`, `undecided`, `halted`).
The program is tested in the same way, on a simulated flash.

### The storage proves itself (on trial)
A new version has to erase, write and read back **one place, twice**, or it does not stay. It takes the one that is not in order, else the fullest one, but never one that counts alone. The two others must be clean with the entry in force before; and a place that shows nothing good must first give back its text, or, if its page 15 is undecided, take the half page of zeros, here at once, because there is only this one start. (Else a frame whose older version was cut off while it erased that place could never be updated.) A place whose reading fails now and then does not do. Before each of the two erases every page 0 to 14 has to take the zeros and give them back, also those that look blank. (If that does not work because an erase that was cut off has left cells between 0 and 1, the place is erased once before.) What it writes there is that entry, byte for byte, as the version before knows it, so that nothing is different for that one if it comes back. It takes these bytes from one of the two others, and only as their checksum has found them right.
There is no other proof: if no place can do that, or the only one that may be erased does not work, the new version goes back within ten seconds, and the page says that the frame's storage for the settings is not in order. Such a frame keeps the version that it has, which goes on working with the two other places.

**Blank is never "never saved".** The installer writes the first entry into all three places, together with our program (section 5): generation 1, NONE YET, and in each place its text in page 15.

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
| 44 | 1 | spare: the settings sector (0 to 2) that the version before does not need; 255 = the settings have a format of section 3 already, that of 1.4 or the present one |
| 45 | 1 | witness: another settings sector (0 to 2), not blank, that still holds the old format; 255 = as above |
| 46 | 2 | 0 |
| 48 | 4 | CRC-32 of all 4096 bytes of the witness |
| 52 | 4 | generation of the settings if they have a format of section 3, else 0 |
| 56 | 104 | `settings_t`, from that INFO |
| 160 | 4 | CRC-32 of bytes 0 to 159 |

**A copy that its loader starts for the first time has not crashed yet**, whatever is left in the memory that outlives resets, or in the settings: also not if it is the same version as the one before (a repair, or installed once more), and not if the watchdog of the loader has started it. If its record says PENDING_VERIFY it is taken for the first start: the loader takes a copy that it finds like that for one that has failed, and starts the other one, also if it cannot write that down (ESP-IDF v5.5.7, component bootloader_support, where the program to start is selected). With any other record on trial, one that is torn or still says NEW, a crash before counts.
There is one exception: if the loader can neither write it down nor find anything else that starts, it brings the same copy again and again. So the number of starts that did not come far enough to count (section 8) goes on as long as the copy is on trial, whatever its record says, and such a frame comes to rest as well: after 38 starts in three days in the simulation (story `bad_copy`).

**A version on trial keeps itself only if** it finds its note (this frame, this build), and everything is at least as new as the note says: the settings are in force; the photo list proves itself and has a generation of at least `records` (first installation: the settings say NONE YET, and the
flash answers); USB and tasks work; and the storage has proven itself (below). Otherwise it goes back within ten seconds. So an update can never go on with an older list or older settings than the version before had.

**Taking over the settings of 1.4.** They have the same content and the older format, and count as they are. On trial nothing changes, except that one place is erased and written with the same bytes, twice. Once the version is confirmed, it renews the three places one after the other, in the same second, as section 3 says: from then on they have the present format,
and 1.4 would say of them that nobody knows them, and not take an older setting for the present one.

**Taking over the settings of 1.2 and 1.3.** Their format is not read any more. The version before has just told its settings to the page, with "settings in order", and the note carries them. The new version uses them from there while it is on trial, as long as the witness is what the note says. The storage proves itself in the *spare* sector: erase, write, read back, and
the same once more. What is written is the first entry, sealed, with the mark of this note, `sole` = the spare one, and the two other places given up, with `tries` 1 for both: so their renewal is begun, and nobody waits with it; 1.3 sees a sector that no longer counts, if it has to come back. When the version is confirmed the two others are renewed, first the one that is neither spare nor witness, and the witness right after it: as long as that is there the old version, if it came back, would tell the settings from before, whatever has been saved since. Until the first of them is done, a tenth of a second later,
the entry in the spare sector alone has the settings. A blank sector is never a witness. As long as the note is there, entries with the mark of another note do not count at all. If the very same note comes twice it does no harm: a trial leaves nothing but a first entry, and that says what the note says.
If there is more with the mark of the note than a first entry, this version has been confirmed before, and it only looks like a trial because the record of the loader cannot be read: then the places speak for themselves, and the note says nothing. (Else it would tell the settings from before the update again, as long as the witness is not renewed.)

## 5. The photo list
Format PPI4 of 1.3, unchanged. What can be found at a start:

| Found | Then |
|---|---|
| a list that proves to be the newest (ring of pairs), and has at least the number that the settings (`list_from`) and the note (`records`) name | it counts |
| a list of 1.2 (PPI3), if one of the two names a number and it has at least that one, and nothing newer in the place after it | it counts, and is written anew in the present format before any change is reported as done |
| no list that proves itself, and the settings say **NONE YET** | the store may begin an empty one, once the version is confirmed. When it is complete the settings say IN USE; before that no photo is accepted. Slots are FOREIGN: bytes of the original software |
| anything else, whatever it looks like | the list is LOST (or the flash does not answer). Nothing is listed, written or erased. It is read again every few seconds. Only the owner's "delete all" ends it |

- Photos are never put into the list from what the slots hold. The only way into the list is an upload.
- Every change is a whole new list, written twice, into the two sectors of the next of eight pairs. A pair that does not take its record two times in a row is left out from then on, and all others are filled anew. Two pairs always stay in use.
- Both sectors of a pair are read once more before it is written over. If neither of them shows a valid older record, the new one goes into the other pairs first, and then into all. If they show nothing at all, and only two pairs are in use or another one is silent as well, nothing is written:
  the next start could not tell any more which list is the newest. For the same reason a silent pair is not written over as long as there are places that have never been written, that is until all pairs have had their first record after an update from 1.2.
- Every list has a higher number than the one before. The empty one after "delete all", and the first one of a frame, is even a million above everything that can be read and that the settings or the note name. If a lost list is given up, and no more than two pairs show a number, these may be left from a list long before it: then it is 16 to 31 millions.
  In the upper half of the numbers the steps are small, so that nobody comes to their end by deleting everything again and again (tested 400 times in a row with a list that nobody can see, and 400 times near the end).
- A place for a photo is given up only for its own fault: at three starts one or two of its sectors could not be erased, three times in a row each time, while the one beside them could. If the whole memory takes nothing for a while no place is
  given up. After three places in a row the others are left for the next start, and an upload is answered with a flash error, not with "full".
- "Delete all" is only reported as done when no older list could prove itself any more, even if the new one could not be read one day. That matters when the new list has got into other pairs than the old one is in.
- The ring cannot know what nobody can see just then and what can be read again one day. So **the settings remember from which number on a list counts** (`list_from`). After "delete all" the number of the empty list is saved before the answer, and it never goes down. From then on nothing with a lower number counts, whatever can be read,
  and it does not keep the new list from being settled either.
  - If the settings do not take it the answer is "done" all the same: what the owner has asked for has happened, the ring's own rule holds, and a frame whose settings are broken must not lose its only way out of a list that is lost.
  - That is made good, and so is a power cut between the list and the settings: every five seconds, but not more than three times in a waking period, if the settings know no number, or one that is a million or more below that of the list, and the list is settled. A frame that comes from 1.4 gets it in the same way. So it is one entry in the settings in the life of a list, and none for its changes.
  - While nobody knows the settings, what they have said last holds as long as the frame only sleeps and wakes up. Starting over with the settings takes it along. If they are known again and name a higher number than the list that was found without them, that one does not count any more, and the frame looks once more.
- After "delete all" of a lost list, and for a first list, photo numbers begin at a random place far away from all known ones. If nothing is left of the list, not even that proves that a number is new; it is only very unlikely to come twice.

## 6. Rounds
- A photo that cannot be read goes behind the others of the round, and **the round stays open for it**. When it is the last one, the picture on the screen stays, and the frame tries again at the next change or press, or when its timer for that ends. There is no number of misses after which it is given up.
- Misses are counted per occasion: occasions are 15 minutes apart, by the clock that runs through deep sleep. They decide nothing about the round. After the third one, or when somebody presses the button for the next photo, or when a deleted photo has to go from the screen, the frame draws a **notice** instead
  (`SHOWN_NOTICE`): the next photo cannot be read, the others are safe, connect the frame and delete it or send it again. Once; not again while it is on the screen. A photo that was shown already is never drawn in its place.
- INFO names the photo that keeps the round open (`blocked`), and the page shows it.
- The record that a photo was shown is written after its drawing. Until it is there, the drawing is remembered in memory that outlives sleep, crashes and resets: its end from the moment on in which the panel says that the picture is complete, before the panel is switched off. It is written down before any command that changes
  the list. In two cases the photo comes once more, because nobody can know then that it was shown. The power fails before the record is there: that is about a second, or up to a quarter of an hour if the photo memory did not take the record (it is tried for twelve seconds, then at the next wake-up).
  Or the program is stopped before it has seen the panel's word: by a crash or a reset in the last third of a second before it (the panel comes to its end alone while the chip starts again), or in the few thousandths of a second after it; or by a hang during the refresh, after which the panel comes to its end alone as well.
- A new order from the page begins the round anew in that order, mixed or not. If its first photo is the one on the screen, that was its turn.
  A photo whose picture change is still under way when the new order comes counts as shown in the new round. Under way means: until the panel has been switched off again, which takes a moment, or longer with a panel that does not answer.

## 7. Programs: what is proven
- `running` evidence: INFO of the frame, taken while it is held for the loader (section 9): address, half, build, "confirmed", not in safe mode. Update and going back need it. It has to agree with the loader's records and with the program found in that half.
- Or the original program, byte for byte as in the owner's checked copy, in one of the halves.
- A way back that was begun also goes on where another version of the original starts than the one in the copy (it was begun with an older copy of the same frame): that one stays until the one of this copy can start.
- Neither? Then nothing is written, and the installer says what helps. If nothing on the frame starts any more, the installer offers the **rescue** as a job of its own: write the whole original back from the owner's copy of this very frame, with loader and table compared before. That can be repeated until it is through: a frame that does not start cannot lose anything by it.
- Without the copy Shoebox can only be written **once more into its own half**: the one that is ours by the description of its program or by its note, and only next to a complete original, which is not written to. If ours has just said that it works, this is refused; if the loader would still start it, a person has to have seen that the frame does nothing. If the power fails meanwhile, the original starts. It then finds what is left of our photos where its own were; nobody has tried that on a frame.
- Whoever puts ours on a frame anew next to the original (an installation that is begun again, or the way without the copy) first erases what is left of a list of ours, if there is any (0x350000 to 0x360000): a whole one would bring its photos back, and with a part of one the store says
  LOST (section 5), and the new version would never keep itself. Where there is none, the photos of the original stay untouched until ours has proven itself.
- The photo page can only update, and only a frame whose other half holds our own software. If the original is still there it says that the installer page does it. The code for everything else is not in that file.
- **The watchdog in the loader** (RWDT, the one on the chip's slow clock; a reset over USB does not touch it).
  - *In:* the first thing after the chip has said what it is, before its address is read: the watchdog is set to 720 s and read back. If that is refused twice nothing is written, the job ends, and the frame is started by the lines. From 1.4 on the frame's own one runs already when it is reset, so there is no moment without.
  - *Meanwhile* it is fed with everything that is read or written, and by a timer while the page waits for somebody.
  - *Out:* it is **never switched off**. It is set to 5 s and read back, and then the lines of the port start the frame. If the cable is out by then, or the lines do nothing, the frame starts by itself after these 5 s. If the short time cannot be set the 720 s go on. Every program made with ESP-IDF sets this watchdog anew in the first tenth of a second of its start.
  - The panel is held in its reset, and that is read back, before the first write. If it cannot be held nothing is written.
  - *What is left:* the original software, 1.2 and 1.3 have no watchdog running. If the cable comes out in the first tenths of a second after the reset, before the page has set one (up to half a second, and 1.3 s if the page is in a tab in the background, where browsers look after timers only once a second), the frame waits in its loader with a dead button. The page says what helps: plug it in again and open the page. It finds the frame waiting, sets the watchdog, and starts it.
- **The time that the frame has allowed.** From 1.4 on it holds still for 30 s, but lets go 3 s after the last sign of life of its computer, as when that one falls asleep: so an answer is good for 2.5 s. Older versions have just said twice that nothing is going on, and that is good for 4 s; a person's "the picture stands still" for 60 s, and only for a frame that was there when they were asked. The port stays open from the last answer to the reset if the browser allows it. Right before *each* reset, also a repeated one, there have to be 5 s left (older versions: 1 s).
  If not, no line is touched: the frame is asked to hold still once more, or the person is asked again, twice at most.
  (A command with which the frame goes into its loader by itself would need no such time. It is not used: it depends on a bit of the chip that nobody has tried on such a frame, which could keep it in the loader; and trying that out is no work for a frame that is a gift.)
- **The owner's copy is a file that nobody can make again.** The page never deletes, empties or replaces one. Each saving gets a name of its own, with a number if there may be one already, and the page says to choose a new name if the browser asks about replacing. If the file cannot be read back, or is not the same, the page says so, leaves it as it is, and offers to read it once more, or to save under
  another name or in another place. What has been read from the frame is kept in the page until one copy has been read back whole.
- **Repair without a copy** says first, before anybody agrees, what will be lost: the photos on the frame, and the way back to the original for good if the original on it does not work. The frame is started once more and asked who it is; what does not add up ends the job. Nothing is erased on "probably".
- The installer erases the original program on the frame (with the first update) only after it has checked the owner's copy again, against the receipt on the frame.
- **Which copy counts.** Whatever gives up something that cannot be had again (the first update erases the original program) takes only the copy that the receipt names. Going back and the rescue put a whole state of this frame back, so another complete copy that names this very frame itself will do as well, but only after
  a person has said that the named one is gone: it is the original software as it was on another day. A copy that names no frame, or another one, never takes the place of the one in the receipt.

## 8. Awake on battery
One place decides (`awake_core.h`), and the watchdog of the chip that runs on its own clock (RWDT) enforces it. It is set with the start and at the loss of the computer, and runs on in light sleep. When it ends the waking period, that counts as a crash, and after eight of those in a row the frame sleeps at once, and tries again later and later (below). A start that goes to sleep as it should ends such a row. So a program that hung at every planned picture, together with the watchdog of ESP-IDF, would be tried again at each picture: with one an hour up to 5.2 hours awake in a day, twelve minutes at a time (story `each_time`). No fault like that is known.

| Limit | Value | Enforced by |
|---|---|---|
| nothing to do | asleep at once | main loop |
| waiting for a computer, only while the data line shows one | 4 s after a start or a press, 3 s after the last contact | main loop |
| after the last press or the last computer | 240 s | main loop |
| in one piece, whoever presses | 600 s, a drawing that has begun is finished (76 s) and recorded (12 s) | main loop |
| all waking time on battery together | an allowance of 30 minutes, which grows again by 1 minute in 12 of sleep. A start by the timer always gets the time for one picture | main loop, in memory that outlives sleep and resets |
| **every waking period on battery, whatever happens** | **720 s** | **RWDT, not the program** |
| in its loader, after the last word from a page | 720 s | RWDT, set and fed by the page |

- **Asleep or awake is written down, not concluded.** What outlives a sleep says as its last word before it: asleep since then, and until when. The first thing that a start does, before anything that can fail or take long, is to settle the account for that sleep and to write: awake since now. So whatever ends this start, the next one knows which time was sleep.
  If a start does not even come to that, all the time since the record is sleep, except what the last watchdog says that it has waited. In these first steps it waits only 9 s, as long as the loader's own: the next start cannot tell which of the two has come. The plan of the next picture change stays what it was in every one of these cases.
- **After a row of crashes** (safe mode from 4 on, at rest from 8 on) the frame on battery does not only wait for the button. The timer brings one normal start after 15 minutes, then after 1 hour, after 6 hours, and then once a day. If it comes to its proper end the row is over, and everything goes on as planned. If not, the next one comes later. The button does the same at once.
  A press in this state makes the light flash five times, so that it can be told from a flash of the allowance; INFO says `again_s`; and the pages and the guide say what helps.
- **Every start is counted, from its first statement on.** The count of the crashes needs the account of the time and the plan. A start that crashes before that, or later on its way to the rest, would be counted by nobody, and if every start did it there would be no end. So the first statement of the program writes down that a start has begun, and that is taken back when it has come past these places or goes to
  sleep. After eight in a row that have not come so far the frame rests at once, with the timer and the button and nothing else: no flash, no account, and of the panel only its reset pin, if it is not known to sleep. The same after a row that was counted, if the way to its rest crashes two times in a row. If this rest is cut off as well, the next one waits for nothing any more.
  The pauses and the five flashes are the same as above, one start each time, also at a computer; after a hundred presses within one pause only the timer ends it. So a row has an end wherever its crashes come: in the simulation, with every start cut off 0 to 200 ms after its beginning, after 5 starts at most from 10 ms on, and after 11 at most before that (at a hub 16 and 19), then three starts a day
  (story `any_moment`). If they come just where a picture change begins there are two rows, first one of picture changes that come to nothing and then one of crashes, each with its own pauses: that makes one later day with up to 13 starts.
- **How long such a start takes,** on the simulated board and from its first statement on: the settings are known after 3 ms, a safe start sleeps after 23 ms if it has saved the count of the crashes, and after 12 ms if there is nothing to save, a start at rest after 9 ms. A usual saving of the settings takes 10 ms, and about every fifth one, which renews the places, 192 ms: 105 for three erases, 50 for programming and 37 for reading. Measured on the test unit is only the
  erase, 35 ms a sector. That a page is programmed in 0.6 ms is a usual number for such chips; that reading takes 0.1 µs a byte and 5 µs a call is assumed, for what a call of ESP-IDF's driver costs on the chip has not been measured. No rule depends on these times.
- **After three drawings in a row that the panel did not end** (a crash during a drawing counts as well) no planned change draws, and the screen is not put in order: such a panel is not driven at every occasion. But the timer brings one drawing after 6 hours, then one a day, until one succeeds. So a picture comes a day at most after the reason is gone,
  and a panel that hangs for good costs 76 s a day. A press or a command draws at once. If a row of crashes was in the same trouble the two waits can add up, to 30 hours. INFO says `stuck`. At a computer that stays connected nothing is tried by itself, neither this nor the normal start after a row: there the page says what to do.
- **Three limits, not one.** For each waking period: 720 s, whatever is in it. For each day on battery without anybody at the button: the time in which the processor runs, and for itself the time in light sleep, which costs about as much as deep sleep with the panel in its reset. The tests judge each of them.
- With the allowance used up a press only makes the light flash. But if the data lines show that a computer may be there, it gets its 4 s all the same, every two minutes at most: otherwise nobody could connect a frame that somebody has played with.
- What decides about an end is counted in differences and in 64 bits: at a computer the frame runs for months, and something that is over must not begin again when a counter does.
- When the computer goes, every pause that was meant for a computer ends. What can be done now is tried once; everything else goes to the timer (P-B).
- If neither timer nor button can be set for deep sleep: a few tries of light sleep the first time, then deep sleep with the RWDT as the alarm clock. A start that the RWDT has made is never "the first time", also if the memory that counts them is gone. It restarts the chip every minute, which looks at the button for some milliseconds and sleeps again. *How to get out: hold the button for a minute.* The same look is made with every other start after a sleep for which the button could not be switched on.
- How often it has crashed in a row is counted in memory that outlives sleep. The settings have a copy, a reserve for the case that this memory is lost: from the second crash up to the fourth, where safe mode begins; or, if the memory was lost with that crash, every one up to the twentieth, because the pauses depend on the number. That the row is over goes there only when there has been nothing to save for a day; but if the memory has been lost since, as soon as it has stayed for 50 minutes and a start has come to its proper end.
  So a button with a bad contact, or a reason that comes and goes, makes the frame save that count four times a day at most, and five times more for each time that the memory is lost. If that comes again and again, sooner than after 50 minutes, it is 20 times in all (`test_rules`; with the whole firmware the stories `chatters`: a contact every 20 s for six hours, and `reserve`). Failures of the supply that take the memory with them now and then do not add up to a row: as many pictures come as if the memory stayed (story `now_and_then`). If neither can tell how often it has crashed, that is not the same as "never": then the frame sleeps once before it draws by itself.
  What else the program writes there without being asked: that a list of photos has been begun and from which number on one counts, once for each list, with three tries at most in a waking period; and what puts a place of the settings right, with its own pauses (section 3). A place that takes nothing any more is tried with one page at a start.
- A failure of the supply that takes the memory along is counted by nothing, and the panel may be the reason for it, each time that it is let out of its reset. So a start after any failure of the supply lets the panel out only for a picture change, which is written down before. If there is none, the panel is not
  sent to sleep in that start, nor in a restart that follows it: the timer brings the frame back for that within an hour. Until then the panel stands by.
- The panel's high voltage counts as switched off only when the panel was ready to take that command. Before deep sleep it is asked again, reset if it does not answer, and held in its reset if that does not help either. That ends when the chip sleeps, because no pin is held then: a panel that was only reset stands by, with its high voltage off.
- A frame that somebody has put into its loader by hand, and that no page has touched there, stays there: nothing of ours runs in it that could end that.

## 9. Commands and INFO (additions in 1.4 and 1.5)
- `LOADER` (0x61), one byte: seconds, 1 to 60; 0 = let go. The frame ends what it is doing. If a drawing runs, or something is being stored, the answer is RSP_STATE and the page asks again. With RSP_OK the panel is off, everything is written down, and for that many seconds nothing begins: no drawing, no erasing, no
  change; button and timer wait. Only INFO, LIST, READ and LOADER are answered. It ends by itself after that time, or when the computer goes.
- The way into the loader: LOADER → RSP_OK → INFO (`held` > 0): this is the evidence of section 7 → reset into the loader at once. No answer, or not idle in time: stop, and nothing happens to the frame.
  Versions before 1.4 do not know LOADER (RSP_UNKNOWN): there the page wants two INFO in a row with `busy` false and `pending` 0, and resets at once after the second.
- A frame that says nothing at all (the original software, or a program that does not work): only after a person has said that the picture on it stands still. That counts only for a frame that was there when the question came up: one that has appeared since then has just been started, and may be drawing.
- **The one exception from F-D:** the installer page has a last way to such a frame, the screen "Now press the button on the frame once". There a picture is interrupted, each time.
  - *Why it exists.* The original software begins to change its picture at each press, which takes about 20 s, and switches its USB off a few seconds after its start. So while it runs it can only be reached while it draws. The other way, with the button held down while the cable goes in, interrupts nothing,
    but it needs a skilful hand, and only others have seen that it works on such a frame.
  - *What bounds it.* It is the last way: it comes only after the page has shown the one with the held button twice, with what goes wrong easily, and the frame has run its own program each time. The screen says before the press what happens. The frame is reset at most 4 s after its port has appeared, or not at all (as a rule it is about one second: a program of ours has given its first answer by then, and what it says until the very moment of the reset is heard); that is looked at
    right before the reset, and a port that the page has not seen appearing does not count. Then the held button comes once more; and after two of them the page stops, and says what else can help. The simulated frames of the browser tests count every picture that is interrupted, and allow no other one.
  - *What it does.* The picture can look half changed until the next one is drawn. Whether that harms a panel has not been measured, and the screen says so.
  - `tools/catch.sh` does the same on the command line, for the test frame.
- In the loader the panel is held in its reset, by the pin, as long as the frame stays there. That wakes it up, so the program sends it to sleep again after a start that may have come from there.
- INFO gets: `held` (seconds left, 0), `other` (what the other half holds: `shoebox`, `original`, `none`, `unknown`), `blocked` (photo id or 0), `settings_gen`, and `store` can be `new` (a first list is about to be begun; that takes about a second after the confirmation). While `settings_ok` is false the fields
  `name`, `interval`, `shuffle`, `battery_mark`, `daily_at` and `zone` are **left out**: nobody knows them. Then nothing is planned by them either; a change that was planned before stays planned.
- New in 1.5: `settings_places`, how many of the three places of the settings are in order (0 to 3; 3 is normal). With 2 everything works; the page says that an update may go back, and that the frame puts it right by itself if it can. `again_s`: after a row of crashes, the seconds until the frame tries a normal start by itself; -1 = there is no such row.
- A failed SETTINGS, TIME or SETTINGS_RESET (RSP_FLASH) does not say that nothing has changed. The page asks INFO, and shows what is in force.

## 10. Known limits of this design
- If two of the three places of the settings are out of order at the same time, nobody knows the settings as long as that lasts, and nothing can be saved. (If one of them still shows what is in force, and only takes nothing any more, they are known, and can be changed if the other one can be taken in again.) The frame says so; it does not guess. If they do not come back the owner chooses the settings again; if two of them take nothing any more, that does not work either: the button and the photos on the frame still work,
  but there is no change by the timer, no new photo and no setting. The owner can go on using it by the button, or go back to the original software.
- If the power fails in the tenth of a second in which a place is renewed (about three times in five savings), and one of the two others does not answer at the next start, nobody knows the settings until it does. The same after several power failures in a row, each of them in the few thousandths of a second of a commit: they use up pages, and a place without a free page cannot help
  out for one that fails just then.
- If all three places take only a part of what is written, for one waking period after the other, nobody may know the settings as long as that lasts. As soon as something is taken again the frame finds them, by what it remembers (in the tests in all of 768 such frames). If the supply has failed in between it remembers nothing, and then the owner may have to start over.
- A place that shows nothing but zeros, its page 15 as well, is left alone for good: it cannot be told from one that only reads as zeros. An erase that nobody could announce before, and that was cut off in just that way, can leave it like that. The two others go on.
- The same for a place whose reading fails now and then, if that never ends: it stays out of use, INFO counts it as not in order, and the two others go on. A new version that has to prove the storage there goes back.
- A frame with a place that is broken for good usually keeps the version that it has: if a new one has to prove the storage on that place it goes back, and the page says why. (It has to if the place does not answer, or shows that it is not in order. If it only takes nothing any more, and still shows its last copy, nobody can know that before; then the proof may fall on another place, and the version stays.) Everything else goes on with the two others.
- A single cell of a place that can never be one again does no harm until that place is erased. After that its page is never blank, and the place is out of use, with the consequence above.
- Older settings can be told in one case that is known: the supply fails in the tenth of a second in which one place is erased, and at the next start the second one cannot be read, or not to its end, and the third one shows an older state of itself, or an "only I count" that has outlived its time, because the place had taken nothing before. As long as the frame has power it remembers that it knew better, and says "unknown".
- A saving is cut off between its two seals while one place does not answer. At the next start that one answers again, and just then the last page of the place with the first seal reads as blank: two places show the old value in good order, and the frame tells it. When that page can be read again the new value counts, and from then on the frame tells that one, though nobody has asked for it again.
  This takes trouble in two places, one right after the other, around one power cut or crash. No setting is lost by it, and the value is the one that was asked for last.
- If the owner has started over while one place did not answer, and later both others fail at the same time while that one comes back, it can show the settings from before.
- If a settings sector or the one with the receipt takes nothing any more, but still shows something, it stays like that after going back to the original software. The page says so when it is done, and whoever connects the frame again finds it once more. The original does not use these sectors.
- Worn-out sectors in the original's memory for pictures do not hold up going back either. Up to 64 of them stay as they are, and the page says how many: one of its pictures may be damaged then, and what was there before, a part of a photo for example, may still be there (`RESTORE.md`, section *In which order it writes*).
- The mark that settings get when the owner starts over is a random number of the chip. If it gave the same number twice, and one sector showed nonsense from before the second time until after it, the older settings could come back.
- An update of 1.2 or 1.3 goes back if the spare sector takes nothing. In the tenth of a second after its confirmation only one place has the settings.
- The original software, 1.2 and 1.3: the cable must not come out in the first tenths of a second after the reset into the loader (section 7).
- On the last way of the installer page to a frame with the original software a picture is interrupted (section 9). What that does to a panel has not been measured. And nobody has seen whether that software begins a picture in the moment between the press and the cable, on the way with the button held down.
- If the computer falls asleep between the last look at the time and the reset itself, a few thousandths of a second, nothing can notice it. The same if somebody sets its clock back while it is asleep, by as much as it has slept: on macOS and Linux the other clock of the browser stands still during that time.
- If the watchdog of the loader has started the frame, its clock can be wrong by up to 12 minutes until a page connects and sets it. The same if a start hangs in the loader, or in the first steps of the program, right after a crash: 12 minutes are counted where 9 seconds have passed.
- If the memory that outlives restarts is lost within a day after a row of crashes, the next crash counts on from the number that the settings still have. So safe mode may come at the first crash, and the frame rests for an hour more before it tries again by itself. The same within 50 minutes after a row in which the memory was lost each time; then it can rest for up to a day. A press brings a normal start at once.
- A failure of the supply that begins the clock of the chip anew, but keeps the memory: nobody knows how long the frame has been awake before it. The time goes on from the last one that was written down, so it can be some 20 s behind after each of them, and these seconds are not taken from the allowance.
- While something holds the button down, a bag for example, no picture comes on battery, not by the timer either: the voltage of the battery is measured through the same pin, and nothing is drawn without it. The battery does not suffer from that (13 to 16 s awake a day), and the plan goes on when the button is free again.
- With a button contact that is broken, and a cable to a computer that is switched off, it can be that no planned picture comes until one of the two is gone: in one of five rhythms that were tried there was none in a whole day, in the four others more than enough (story `planned`).
- If the chip refuses its alarm clock two times in a row, but not its button, the frame sleeps with the button alone: it changes its photo no more until somebody presses it once. INFO counts that (`arm_fails`), and the page says it. ESP-IDF only refuses a time that is far longer than any we ask for.
- Starts that nobody can count are repeated at once, until the reason is gone or the battery is empty; no watchdog helps against that. These are the ones that end before the first statement of the program, in the loader of the chip or in the start-up code of ESP-IDF; the ones after which the memory is gone each time, until the photo memory has counted (right before the panel is let out of its reset, story `counted`);
  and hangs in the first steps after which the watchdog takes that memory with it, which it did not do on the test unit.
- In the rest that uses nothing but the timer and the button a panel that was at work is only reset. So it stands by for all of that rest, up to a day, with its high voltage off.
- If somebody holds the button down in the very moment in which the watchdog ends the stay in the loader, the chip goes into its loader once more, and no watchdog runs then. The same as a frame that was put there by hand: a page finds it and starts it.
- If both copies of the newest photo list are damaged for good, or both sectors of the pair after it, which have to show that nothing newer was there, the list is lost, and the photos have to be sent again.
- If six of the eight pairs of the list are out of use, and then a sector of the last two wears out, the frame keeps its picture, takes no change any more, and mostly cannot list its photos. "Delete all" makes it work again, though sometimes not at the first try.
- If the only pairs of the list that are left in use break for good at the same time and keep what they hold, "delete all" is never reported as done.
- A pair can be left out although nothing is broken: if the whole photo memory takes nothing for a while, and that ends in the middle of an attempt, it has been in vain two times in a row for some pairs, and for others not. In the simulation, with five kinds of such trouble that ended after 1 to 1,499 accesses, all eight pairs stayed in use
  in 34 of 100 cases, and only two in 4 of 100; the list was never lost. As long as the list works and takes changes, nobody asks these pairs again. "Delete all" asks all eight if the list is lost, or if one of the last two takes no record any more; a list that works is emptied in the pairs that it is in.
  What that means is wear. A change of the picture writes two records, so with eight pairs each of their sectors is erased once in four changes, with two pairs at every change. With a picture every hour that is 87,600 times in ten years instead of 21,900 (the usual figure in data sheets is 100,000), with one a day 3,650 times.
- Photos from before a "delete all" can still come back if all of this comes together: the pairs that hold their list could neither be read nor written just then; the settings do not know the number of the new list, because they have not taken it since then, or because nobody has known them since a failure of the supply; and at a later start the old pairs can be read again
  and the new ones cannot.
- If nobody knows the settings after a failure of the supply, and just then nothing can be read of a list that is given up, the new one can get a lower number than the one in the settings. When they are known again the frame says that the list is lost, and "delete all" once more ends that. No photo is lost by it: without the settings the frame has not taken any.
- A place for a photo with three or more sectors that are broken for good is never given up, because that looks like a memory that takes nothing just now. It is tried again at each start, and the page goes on saying that something is still to be erased.
- A panel that loses the command to draw and is ready again within the time that the driver waits (45 s) looks like a slow one, as it is in a cold room: that photo counts as shown, and comes again only in the next round.
- A photo that can never be read again stops the automatic change until somebody deletes it. That follows from R-B. The notice on the screen says so.
- Whether the original program works is known from the time before the installation only: it ran, and the copy was made from it.
- After a failure of the supply, for instance when the battery is put in, the panel can stand by for up to an hour before it is sent to sleep. (What it takes then has not been measured.)
- If the supply fails each time that the panel starts, the frame goes on trying as long as that lasts: about three starts an hour, half a second each at most.
- With neither timer, button nor watchdog working the chip cannot be made to sleep and wake up again. Nothing in the program can help there.
