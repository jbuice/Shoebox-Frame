# Going back to the original software

The steps for everybody are in [INSTALL.md](INSTALL.md#going-back-to-the-original-software): open the installer page `install.html`, connect the frame, click "Bring the original software back…",
choose the copy. This file is for whoever helps: which copy is accepted, what the installer decides and why, in which order it writes, what its refusals mean, and how the same is done from the command line.

**Never run `esptool erase-flash`** on these frames. A full chip erase fails half way and leaves the frame half wiped. Do not write a copy with plain `esptool` either: it knows nothing about
addresses, copies and interruptions.

## The copy
Every frame needs the copy (16 MiB, `picpak-original-<address>-<checksum>.bin`) that was saved from **that** frame right before Shoebox came onto it the last time. Usually there is just one. But whoever goes back and installs again some
day gets a new copy, because the original software has changed its own memory in the meantime, and from then on the new one counts. Keep the older one all the same: if the new one is lost it will do for going back (see below). The page saves each copy twice: the second file has the same content, and a number at the end of its name (`-2`, or a higher one if this browser has given out names for the same copy before).

**What it holds, and what it does not.** The copy is the lower 16 MiB of the memory: everything that anything of ours ever writes to or erases. The chip has 32 MB, and the table of the original gives its pictures the place from 0x350000 up to the end of these. So where it has stored more than about
400 of them, some may be above 16 MiB. Nobody has measured on a frame what is there. They are not in the copy, and nothing of ours reads, writes or erases there: they stay where they are, through an installation, through "Delete all", and on the way back. Wherever this file says "the same" or "byte for byte" it means these 16 MiB.

**What the page does with files.** It writes only into a file that is empty and whose name begins with the name of this very copy, checksum and all. It deletes none, empties none, and replaces none. A file that cannot be read back, or in which something else is, stays as it is, is named, and does not count;
the person can let it be read once more, or save the copy under another name or in another place. All of the copy stays in the page until one file has been read back whole, and whoever wants to leave before that is asked. Right before the first write to a frame every file that counts is opened again, and at least one has to be complete.
What it cannot prevent: if somebody agrees in the browser's own window to replace a file, Chrome and Edge empty that file at once, before the page hears of it. The page says so before, and it tells afterwards by the name what that file was.

Page and command line use the same code (`web/src/installer.js`). It takes a file for such a copy only if
- it has the right length, a complete start program and the original partition table,
- the original program in it is complete, both checksums are right, and it was not in the middle of an update of its own,
- the settings in it are not damaged, and the address that they name is the one of this frame (the original writes its address down only once its radio has been on, so the copy of a new frame may name none),
- nothing of our software is in it.

Then the question is whether it is *the* copy of this frame:
- **Before an installation** the 16 MiB on the frame must be the same as the copy, byte for byte. Then its checksum is written on the frame, as a note (the "receipt" of the source text, at 0x4F000).
  A complete note is never replaced and never removed, except as the very last step of going back.
- **Afterwards** only the copy with exactly the checksum in the note is accepted to finish an installation, and for the update that goes over the original program.
- **For going back and for the rescue** that is the one to take, too. If the file is lost, an older complete copy of this very frame will do, for example the one from before an earlier installation. It has to name this frame itself: one that
  names none is refused as long as the note names another one. The installer says which file the note names, and asks before it goes on (`vouch`). Then these 16 MiB are as on the day when that copy was made, and the note is gone.
  Nothing in such an older file checks every byte: its start program, partition table, original program and settings have checksums, its pictures have none. But the page has put the beginning of the file's SHA-256 into its name. The installer page
  compares the two, also if the note cannot be read any more. If they do not agree, something in the file has changed since it was saved: the page says so, and asks for a second copy of it first. The command line does not look at the name.
- **If the note cannot be read any more**, a copy still counts for going back if it names this frame, and the frame has the original program byte for byte where the copy has it. (If it names no frame: only if
  all of the 16 MiB are the same.) Otherwise the page asks "Is this the copy from before Shoebox?", and a person has to answer for it.
  It does not ask if the copy names no frame and the name of the file is the one of another frame: that file it refuses.
- Loader and partition table are never written. If those on the frame are not the ones in the copy, the installer refuses.

## What counts as proven
At every moment of every job a program that is *proven to work* can start, or the job can be begun again from the loader in the chip, which nothing can change (`DESIGN.md`, sections 1 and 7). Proven is
- a program of ours that has just said so itself, over USB and while it was held for the installer: this frame, this half of the memory, this build, confirmed, not in safe mode. The start records and
  what is in that half have to agree with it. Or
- the original program, byte for byte as in the checked copy. It ran before the installation, and the copy was made from it.

A start record proves nothing, whatever it says: its state has no checksum. That a program looks complete proves nothing either.

So the installer always asks the frame first. One that says nothing (the original software cannot, a program that does not work does not) is only taken into its loader after a person has said that the picture on it
stands still: its panel must not be interrupted while it draws. In the loader the panel is held in its reset. (The page has one exception, as its last way to a frame with the original software: the screen "Now press the button
on the frame once" says what happens there, and `DESIGN.md`, section 9, what bounds it.)

## What the installer finds, and what it offers
`node tools/ppflash.mjs info` prints it as `situation`. The installer page notes it as `found: …` under "For somebody who helps you".

| Situation | What is on the frame | What is possible, the recommended first |
|---|---|---|
| `original` | nobody has touched it | save a copy, install |
| `shoebox` | our program has just said that it works | update, go back. No update while it cannot read its settings or its list of photos |
| `begun` | an installation was cut off, or the attempt to write Shoebox once more, or what is left of Shoebox is damaged. The original is complete and is what starts | go on with the same copy, or go back. If somebody has seen that the frame does nothing: the rescue |
| `gave-up` | ours was there, did not prove itself, and the original runs again | install once more, or go back |
| `going-back` | going back was cut off: our settings have been in use, and our list of photos is gone. That list is what going back writes over first | go on with it, with the same copy |
| `silent` | ours would start, but it has not said that it works | let it start and ask it. If somebody has seen that it does nothing: the rescue |
| `unclear` | our program has just spoken, and the memory does not agree with it; or the frame looked different the second time | let it start, and look again. If it stays like this: go back, if the original is still there. If somebody has seen that the frame does nothing: the rescue |
| `dead` | there is no complete program any more | the rescue |
| `damaged-note` | the original starts, and there is a note that cannot be read, or something else of ours without a note | remove it, if nothing else of ours is there; otherwise go back with the copy. If going back has said at its end that something of ours could not be erased, this is that, and nothing has to be done |
| `unknown` | another program, or another division of the memory | go back, if the original is still in the other half. Otherwise nothing |

That something is *not* there proves nothing at first: a memory chip that does not answer for a moment reads as blank, without any error, and even its checksum is wrong in the same way. So whatever follows from a gap is looked at
twice, some seconds apart and with the memory attached anew. As long as the two do not agree, nothing is recommended that takes anything off the frame.

`repair` among the possibilities means that Shoebox could be written once more without the copy: see [Without the copy](#without-the-copy).

## In which order it writes
**A program** goes into the half that does not run: its note (the last sector of that half; `DESIGN.md`, section 4), then its first sector is erased, then everything behind that is written, then the start record that names this half,
and last its first sector. Without that one nothing can start there, whatever a power cut has left of the record. After every start record both are read back, and the installer works out by the loader's own rules which
program will start now. Only then does it go on.

**Installing:** all 16 MiB are compared with the copy; then the note with its checksum, our settings (three times, and with them that there is no list of photos yet) and our program are written. The loader gives it one try. If it does not confirm
itself within ten seconds, or crashes, the original starts again by itself, still in the other half.
When an installation is begun again, or Shoebox is written once more without the copy, what is left of a list of our photos is erased as well: after the settings are written, and before the program.

**The first update** goes over the original program. From then on the owner's file is the only one there is. So the installer page checks it once more before that, and the photo page does not do this update at all.

**Going back:** the start record of the program that stays; the photo area; settings and calibration of the original; the original program into the half that does not run, then into its own half if that is
another one; the start records and the other half as in the copy; a comparison of everything; our settings; and last the note. As long as the note is there, the same copy is accepted again.

**Worn-out places do not hold up going back, or the rescue, where the original can start without them.** Everything else has to be as in the copy, byte for byte, or it stops with `write`.
- **The memory for its pictures** (from 0x350000 on, almost 13 MB). A piece that is not right after it was written is written once more, and then sector by sector, 4 KB each. A sector that is still wrong is noted, and the work goes on. When the original can start again, each of them is tried once more. Only those that are still wrong then are left out of the comparison at the end.
  The page says how many there are, `ppflash.mjs` says where. One of the original's pictures may be damaged by that, and what was there before may still be there, for example a part of a photo. More than 64 of them are no wear, but a memory that takes nothing: then it stops.
- **Our settings and the note** are erased last, when the original is complete. The original does not use this part. If one of these four sectors cannot be erased, that is said at the end, and the original is back all the same. Whoever connects the frame again finds what was left over: `damaged-note` if it is a place of the settings, `begun` if it is the note, `going-back` if it is both. It can stay as it is.
- **Afterwards it may be that Shoebox cannot come on such a frame again** with this page: an installation is as strict as ever. With something of ours left in a place of the settings it is not offered, or it stops with `write` or `copy`. With something left in a place for our list of photos (0x350000 to 0x35FFFF) it stops with `write`, and the way back is open with the copy that was made for it.
  If only the note is left it goes on, but only with the copy that this note names, and what the original has received since then is not in that one: the page says so before the yes. The original goes on working in all these cases.

Nobody is asked before: nobody can know it before the writing, and nothing gets better by stopping. This was tried on a simulated memory (`web/test/worn.test.mjs`), never seen on a frame.

| When it is cut off | What the frame does | What to do |
|---|---|---|
| Installing | it starts its original software | go on with the same copy |
| Update | it starts the version it had, or the new one if all of it is there. The photos stay | update again, if it still has the old one |
| Going back, until the original program is complete | it still starts our software, but its photos are gone | go on with the same copy |
| Going back, after that | it starts the original software | go on with the same copy |
| The rescue | perhaps nothing | the same again, with the same copy |
| Shoebox once more | it starts its original software, or Shoebox if all of it is there | the same again. The page that is still open goes on where it was; a new one, or one that has not had the frame for more than five minutes, begins with its questions anew |

What somebody has said yes to is good for five minutes after the page had the frame for the last time. If it comes back later, the page that is still open asks once more before it writes: the frame may have been used in between, with new pictures on it.

"Written" is not the same as "works". The page says that an installation or an update has succeeded only after the frame has said so itself. The command line tool ends earlier: it says what is written and
selected, and `python3 tools/picpak.py info` or `ppflash.mjs bootlog` shows what has become of it. After going back only a person can see whether the original software works: it does not talk to a computer.

**One moment is not in our hands.** At the first start of a new version the frame's own loader rewrites its start record, to note the one try, and soon after that the new version rewrites it once more to
confirm itself. Each takes some hundredths of a second. If the frame loses all power exactly then (with a charged battery, pulling the cable does not do that), the version before starts again in most cases. But the record can also be left
complete with a senseless state. Then the loader starts the new version every time, as if it had been tried already. Our software notices that and behaves as on trial: if it works it confirms itself and
the record is in order again; if it does not, or crashes, it goes back. Only a version that crashes before it can do anything at all would start again and again, and then the rescue helps. This was tried in the
simulation, never seen on a frame.

**The note itself was cut off.** It is the first thing that an installation writes and the last thing that going back removes. If the power fails in just that moment, a part of a note is left, and it names no copy. The original
software starts, changes its own settings and photos, and then no copy fits any more. The page offers "Remove the note" (`ppflash.mjs clear-receipt`); then a new copy can be saved. Only a damaged note is
removed, and only if there is nothing else of ours on the frame: no program, no piece of one, no settings. Otherwise a new copy would not be a copy of the original state.

## When it refuses
INSTALL.md says what everybody can try; this is what is behind it. The code is in the notes of the page ("For somebody who helps you") and in the output of `ppflash.mjs`.

| Code | It means | What helps |
|---|---|---|
| `silent` | nothing on the frame is proven: our program has not said that it works, and the original is not there as in the copy | let the frame start, wait a minute, press its button. If it works, leave it as it is. If it does nothing: the rescue |
| `unclear` | another program is running than the records or the memory say, the frame has restarted in between, or its memory did not read the same twice | connect it again and repeat. If that changes nothing, go back with the copy |
| `trial` | the last update is still being checked | wait a minute. A version that fails is given up by itself |
| `back` | the new version did not confirm itself in time, and the frame runs the one from before again | the same update once more, with the cable left in. If that ends in the same way, stay with the version that works. From version 1.5 on a new one has to erase and write one of the three places of the settings before it stays. If INFO says `settings_places` below 3 after it has gone back, that is most likely the reason, and the page says so |
| `safe-mode`, `safe` | our program has crashed four times in a row. It has said so itself, or somebody has seen its light flash five times at a press, which means the same since version 1.5 | unplug, wait, press the button, plug in. If it comes back, go back with the copy |
| `store`, `settings` | the frame does not know its list of photos, or its settings, at the moment. An update has to hand them over and does not begin without them | the photo page says what helps. Going back is possible all the same |
| `copy` | the file is not a complete copy, belongs to another frame, is not the one that the note names, or the frame has changed since | the message says which, and names the file that it has to be: the copy from right before the last installation. One that is made later has Shoebox in it and is none. For going back an older one of this frame will do too, see `vouch`. If all of them are lost there is no way back, and the frame goes on with the software it has |
| `note` | there is no note that can be read, so nothing names the copy, and with this update the original would be gone from the frame | go back with the copy first, then install |
| `vouch` | nothing on the frame shows that this copy belongs to it. Or it is a copy of this frame, but the note names another one, which was saved later | only somebody who knows where the file comes from can go on. In the second case: better the one that the note names, and if that is lost, this one will do for going back |
| `loader` | the start program on the frame is not the one in the copy; or, before an installation, nobody has tried yet whether this one brings the original back by itself | the first is never replaced here. In the second case stopping is the safe choice |
| `not-now` | the original software runs, in another version than in the copy: it has updated itself | nothing has to be taken back |
| `other-half` | the photo page may only write over a Shoebox, and in the half that is not running there is something else, mostly the original program | the installer page (`ppflash.mjs update COPY.bin`): it checks the copy first |
| `busy` | the frame draws or erases, or wants to change its picture and cannot; or a job took so long that the frame has gone on with its own work | wait until its picture stands still, then the same again. If it stays like this, the photo page says why |
| `mute` | the frame has been started, and the page has heard nothing from it | press its button, take another cable or socket, close the photo page. Somebody has to look whether the frame works |
| `works` | somebody has agreed to write Shoebox once more without the copy, and then the frame has answered, or has shown that it does something | nothing was written. Another cable or socket, and look again |
| `no-repair` | Shoebox can only be written once more without the copy if the complete original is in one half and ours is in the other | look for the copy: here it is the only way |
| `guard`, `panel` | the watchdog of the chip, which lets the frame start again if the cable comes out, could not be set and read back; or the panel could not be held in its reset. Nothing is written without both | plug the frame in again, with another cable, and repeat: a line that loses answers looks the same. If it happens every time, it needs help: nothing on it was changed |
| `write`, `cable` | what was read back is not what was written, or something got lost on the way | another cable, another socket, then the same again. A few worn-out places among the pictures of the original, or one in our settings, are not the reason when going back ends like this: see [above](#in-which-order-it-writes). If it ends like this every time, something that the original needs does not take what is written, or more than 64 of the places among its pictures do not |
| `gone`, `in-use`, `not-a-frame`, `wrong-frame` | unplugged, or the computer was asleep; another window or program has it open; something else has the same name in the list; another frame than the one from before | what the message says |
| `loose` | the connection has broken off three times while the page was at work, and each time that work had to begin again from the start | another cable, another socket, and the frame lies still. Then it goes on where it can |
| `internal` | a mistake in the page itself | try again. If it comes back, it belongs into a report, with the notes of the page |
| `old` | our version 1.0 or 1.1 is on it | go back with the copy, then install. No frame is known that still has one of them |

## The rescue
For a frame on which nothing is proven: it does not start any more, or what starts does nothing, also if that is the original. The installer page offers it behind "Repair it", after somebody has charged the frame, pressed its button and seen
that it does nothing. From the command line it is `rescue COPY.bin --dead`.
- It writes the whole original back, as in going back. What may still work is kept as long as possible: a program of ours that has said anything at all. If none has, the original goes first where no complete program is, and if
  both halves have one, over the one that the loader starts: just that one has been seen not to work.
- It can be repeated until it is through. The photos that are on the frame go away by it in any case.
- What it does not relax: the copy has to be complete and startable, it must not name another frame, and loader and table on the frame have to be the ones in the copy. If there is a complete note and it names another copy,
  this one has to name this very frame, and somebody has to say yes to it, as for going back (`vouch`). And if the note is gone as well, somebody has to answer for the copy: it must be the one from right before the last installation.

**If the computer does not see the frame at all:** the loader in the chip is in ROM and cannot be damaged. Unplug USB, hold the button, plug USB in while holding, count to three and let go. The frame then waits for the
installer, awake, and nothing in it would end that by itself: so do not leave it like that on battery. (That the button does this is known from others. We have not tried it on our frame.) If that does not help, try another cable, another socket and another computer. After that it is not a matter of software.

**A frame that a page has left in its loader** (the page was closed, the cable came out, the computer went to sleep) looks broken: its button does nothing. Connect it again. The next page takes the frame as it finds it, waiting or started, and lets it start.
Besides, whatever takes a frame into its loader, a page or `ppflash.mjs`, sets the chip's own watchdog to 12 minutes right after that, and sets it back as long as it is there. So the frame should start by itself after that time. It does not if somebody has put it into its loader with the button and nothing has talked to it yet, or if the cable
came out, or the page was closed, right after the reset while the original software, 1.2 or 1.3 was running: in the first half second, or in the first one and a half if the page was in a tab in the background; or if somebody holds its button down in the very moment in which the watchdog ends that stay
(`web/test/leash.test.mjs`, with a simulated frame; nobody has cut a real one off in that moment). So do not wait for it: connect it again.

## Without the copy
Nothing can bring the original state back without it. But until the first update the original program is still complete in the other half, and then Shoebox can be written once more, into its own half. The page offers this when a frame does
nothing any more and somebody says that the copy cannot be found; `ppflash.mjs repair` does the same (`--dead`: Shoebox would still start, and you have seen that the frame does nothing), but it does not ask and does not save anything before.
- It needs no copy because it does not write to the original. That starts whenever Shoebox does not, also if the power fails in between.
- It refuses if not both are certain: a complete original program in one half, and Shoebox, or what is left of it, in the other one.
- **What is lost is said before anybody agrees:** the photos on the frame, our settings, and perhaps the way back for good. The page sees that the original is complete, not whether it works.
- **Then the frame is started once more, and asked who it is,** for a minute. If it answers, or if the person sees that it does something, that is the end of it (`works`). Only what says that it has crashed again and again, in its answer or with five flashes of its light, agrees with "it does nothing". It has to be the same frame afterwards,
  with the same original beside ours, the same start program and the same note; otherwise the yes does not count any more (`unclear`, `wrong-frame`).
- **Then what is on it goes into a file,** the same 16 MiB as in a copy, `picpak-before-repair-<address>-<checksum>.bin`, which is read back like every copy. Right before the first write the frame is compared with it. If something has changed in the meantime, nothing is written, and it is read once more. If the memory cannot be read, also not at a second try, the person decides.
  This file is no copy of the original state, and the installer does not take it for one: ours is in it. But the photos, the settings and the original program as it was are in there, for whoever helps.
- Then it goes on like a first installation: settings as on a new frame, no photos, one try. The note that names the copy stays, so the old copy still is the one that counts.
- Should the original have to start some day, it finds the remains of our photos where its own pictures were. Only going back with the copy puts that right. Nobody has tried on a frame what the original makes of them.

After an update there is no original on the frame any more. Then one on which nothing starts needs the copy.

## From the command line
`ppflash.mjs` opens only the one frame that the file `test-frame.local` names (`DEVELOPER.md`, section *The test frame*), and it has no command that writes or erases an arbitrary place.
```
node tools/ppflash.mjs info                       what is on it, and what is possible
node tools/ppflash.mjs restore-stock COPY.bin     going back
node tools/ppflash.mjs compare COPY.bin           is every byte the same? (1 minute)

node tools/ppflash.mjs backup before.bin --stay   before a rescue or a repair: everything as it is now, so that nothing gets lost whatever is decided; the frame stays in its loader
node tools/ppflash.mjs bootlog 5                  what really starts: "Loaded app from partition at offset 0x50000" is half 0, 0x1d0000 is half 1. The same again and again with "rst:" in between: it crashes
node tools/ppflash.mjs run                        let it run, and look at it
node tools/ppflash.mjs rescue COPY.bin --dead     nothing on it works, and somebody has seen that
node tools/ppflash.mjs repair --dead              the same, but the copy is lost: Shoebox once more, next to the original that is still there
```
The tool asks the program on the frame first. If that says nothing, it does nothing until you have looked: with `--still` you say that the picture on the frame stands still. `--vouched` and `--untried-loader` are the answers to `vouch` and `loader`.

## An older version of our software
The installer never installs an older version than its own, and none comes by itself: a new version that fails its trial has not changed anything of the photos and settings, so the one before it finds everything as it was. But the photo
pages of 1.2 and 1.3 do not notice that a frame has a newer version than they have, and offer theirs as an update. If somebody clicks on that in such an old `picpak.html`, this happens to the photos and settings (tried with both
programs on the same simulated flash). The pages of 1.4 do notice it, so 1.4 gets onto a frame with 1.5 only from the command line.

| From → to | What happens |
|---|---|
| 1.5 → 1.4, 1.5 → 1.3, 1.4 → 1.3 | The older version does not know the settings of the newer one. So it changes nothing and does not confirm itself, and after ten seconds the frame goes back by itself to the version that it had before. Photos and settings are as before |
| 1.5 → 1.2, 1.4 → 1.2 | 1.2 stays. All photos are there, in the order in which they were sent, and a new round begins. The settings are the usual ones. **Photos that were deleted and not erased yet are there again** (after "Delete all", unplugged at once) |
| 1.5 → 1.2 → 1.5, 1.4 → 1.2 → 1.4 | The newer version goes on with the list and the settings of 1.2 |

Whatever was in the other half before is gone then. If that was the original program, it is only in the owner's copy from then on.

## What our installation changes
| Area | First installation | Update |
|---|---|---|
| 0x0 loader, 0x8000 partition table | **never** | **never** |
| 0x9000–0x48FFF original settings, serial number; 0x4B000 calibration | **never** | **never** |
| 0x49000–0x4AFFF start records: which half starts | one of two, the other stays | one of two, the other stays |
| 0x4C000–0x4EFFF our settings (unused by the original software) | written: the usual values, and that there is no list of photos yet | untouched by the installer |
| 0x4F000 note: checksum and address of the copy | written | untouched |
| 0x50000 and 0x1D0000 programs, each with a note of its own at the end of its half | only the half that is not running; the original program stays in the other | only the half that is not running |
| 0x350000–0xFFFFFF photos | untouched by the installer, unless a list of our photos from before is there: then its 64 KiB (0x350000–0x35FFFF) are erased. The original software keeps its photos in the same area, so they are lost as soon as ours is used | untouched |
