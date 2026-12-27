# Shoebox on your PICPAK frame, step by step

This guide is for everybody who has a PICPAK photo frame. You need no technical knowledge. A page in your browser, `install.html`, goes
with you from screen to screen, and every screen asks for one thing. The guide says the same in more words: what you need, what happens,
how to undo it, and what to do when something goes wrong. What stands in quotation marks is on the screen in exactly these words.

> **Is it ready for your frame?** The top of [README.md](../README.md) says so. As long as it says that Shoebox is not ready to be installed yet, please wait.

**The most important thing is the copy.** Before the page changes anything, it saves everything on your frame that Shoebox will ever change into one file,
on this computer, and checks it. That file is the only way back to the original software. Nobody else has it, and it cannot be made again later. Keep it.

[What you need](#what-you-need) · [The copy](#the-copy) · [Step by step](#step-by-step) · [Do not unplug the frame](#do-not-unplug-the-frame) ·
[Updating](#updating-shoebox) · [Going back](#going-back-to-the-original-software) · [For someone else](#if-you-are-giving-the-frame-to-someone-else) ·
[When something goes wrong](#when-something-goes-wrong) · [A frame that does nothing](#a-frame-that-does-nothing-any-more) · [Known limits](#known-limits)

## What you need

| | |
|---|---|
| **A computer** | with Windows 10 or later, and Google Chrome or Microsoft Edge (Edge is on every Windows computer). It does not work with Firefox or Safari, and not on a phone or a tablet. |
| **Your frame, charged** | If nobody has used it for a while, charge it for two hours first. |
| **A USB cable that carries data** | Many cables can only charge. In step 1 you see whether yours is right. |
| **Half an hour** | The page itself works for about seven minutes. The rest is reading, plugging and saving. |
| **Two files** | [install.html](../../../releases/latest/download/install.html) and [picpak.html](../../../releases/latest/download/picpak.html), from the [latest release](../../../releases/latest). Put both into the same folder, for example *Documents*. Nothing is installed on your computer. |

## The copy

**What it is.** One file of 16 MB. Its name begins with `picpak-original`. It holds everything on your frame that Shoebox or this page
ever changes, as it was on that day: the original software, its settings and its pictures.

**What it does not hold.** The frame probably has more memory than that, and neither Shoebox nor this page ever touches it. If the original software has stored very many pictures, more than about 400, some of them may be there. They are not in the
copy, but they are not lost: they stay where they are, while Shoebox is on the frame, and when the original software comes back. "Delete all" on the photo page does not reach them either.

**Why it matters.** The maker of the frame does not offer this software as a file, and we do not have it either. So the page cannot bring it back for you. Only your file can.

**It belongs to one frame.** Every frame has its own. If you have three frames, you get three files. **Make one folder for each frame,** and give it a name that you will understand later, for example *Frame in the kitchen*.
Then the copy of one frame cannot take the place of another one by accident. When you go back, the page notices it if somebody takes the file of another frame, and refuses it. (Seldom neither the frame nor the file says any more that they
belong together. Then the page asks you, and only you can know.)

**It is private.** The pictures that were on the frame are in it, and the password of your Wi-Fi if the frame knew it. Do not send it to anybody, and do not put it on the internet.

**Where to keep it.** On this computer, in a folder that you will find again, for example *Documents*. One saved and checked file is enough: the page
opens it again and compares all of it before anything is written to the frame. If you like, copy it to a USB stick as well one day — computers break —
but that is good advice, never a step the page asks of you. Leave its name as it is, because later the page asks for the file by its name.

**The page never deletes or changes a file of yours,** also not a copy that did not turn out well. It writes only into a new, empty file, and it proposes a name of its own for each one. One thing it cannot prevent: if the computer asks
whether to replace a file, and somebody clicks *Yes*, the browser empties the old file at once, before the page hears of it. Then nobody can bring back what was in it. So click *No* there, and choose another folder, or put a number at the
end of the name.

**Keep every copy.** Usually there is just one. But if you go back to the original software and put Shoebox on the frame again some day, the page makes a new copy. From then on it asks for the new one, and shows you its name.
For an update only that one counts. For going back an older copy of the same frame will do as well if the new one is gone: what is in it is then on your frame again, as it was on the day of the older one. So do not tidy up: keep every file whose name
begins with `picpak-original`.

## Step by step

**1. Connect.** Open `install.html` with a double click. You see "Shoebox for your PICPAK frame", the first and only screen before the copy. (Do you see
"Please open this page in Chrome or Edge"? Then click on the file with the right mouse button, choose *Open with*, and then Chrome or Edge.) Do what it says:
- Plug the frame into this computer, with a USB cable that carries data: straight into the computer, not into a hub or a screen.
- Press the round button on the frame once. The frame sleeps nearly all the time, and the button wakes it up. If its picture begins to change, the page
  stops that in the middle, so that the frame does not fall asleep again; the picture can look half changed until the next one is drawn.
- Click "Connect my frame". Your browser opens a small window with a list: click on the line **USB JTAG/serial debug unit** in it, then on *Connect*.
  That is the name of the chip in the frame. If there is no such line, press the button on the frame once while the list is open, and click the line
  right when it comes; more help is [below](#when-something-goes-wrong).

![Shoebox for your PICPAK frame](screenshots/install_01_welcome.png)

Was the frame not found that way? The same screen then shows the second way — the button held down while the cable goes in — and goes on by itself as
soon as it sees the frame. If nothing happens, click "Connect my frame" and choose the frame. Perhaps the page asks you instead: "Please look at the frame: is its picture still changing?" The original software cannot talk
to a computer, so the page needs your eyes there. Wait until nothing moves any more, and click "The picture stands still".

**2. Back up.** The page reads the frame right away; that takes about 4 minutes and changes nothing on it. Then you see "Save the copy on this computer".
Click "Save the copy…", choose a folder that you will find again, for example *Documents*, and click *Save*. The page then opens the file again by itself
and compares all of it with what it has read ("Checking the saved copy…"). Only then does the copy count; until then all of it is still in the page, so
leave the window open. (Does the computer ask whether to replace a file? Then click *No*, and choose another folder: it may be the copy of another frame.)

![Save the copy on this computer](screenshots/install_08_save.png)

**3. Install.** "Install Shoebox now?" is the last question. Up to here your frame is as it was. Click "Install Shoebox", and leave everything plugged in.
It takes two to three minutes. Then the frame starts, checks itself, and reports to the page.

![Install Shoebox now?](screenshots/install_10_sure.png)

**4. Done.** "Shoebox is on your frame". This is not a guess: the frame has said so itself. Its screen flickers for about 20 seconds, and then it shows a
greeting. The screen names your saved copy once more; if you like, copy that file to a USB stick one day — good to have, never a step you owe the page.
Click "Open the photo page": from now on `picpak.html` is the page that you need, and [USER_GUIDE.md](USER_GUIDE.md) explains it. Keep `install.html`, too:
with it you can go back one day. (Is the frame for someone else? The small link "Getting this frame ready as a gift?" on this screen leads to one more
step: [below](#if-you-are-giving-the-frame-to-someone-else).)

![Shoebox is on your frame](screenshots/install_11_done.png)

## Do not unplug the frame

While the page reads or writes, it shows a yellow field: "Do not unplug the frame." Then leave the cable where it is, the window open, and the
computer switched on, with its lid open. Normally that takes a few minutes, and the page says how long it will still take.

![Do not unplug the frame](screenshots/install_07_work.png)

**And if it happens all the same?** Somebody trips over the cable, the computer goes to sleep, the power fails. Your frame does not break by that, and you can go on afterwards:

| What the page was doing | How your frame is then | What to do |
|---|---|---|
| Reading the frame, or saving the copy | As before. Nothing has been written to it. | Plug it in again. If you have closed the window before the copy was saved, the page reads the frame once more. |
| Installing Shoebox | The original software is still there, and it is what starts. One exception: at the very end the page replaces the small program that starts the frame with Shoebox's own. While that lasts — the page says when; usually a second or two, but do not count on a number — the frame cannot start by itself, and if the cable comes out just then it stays dark until this is finished. It is not broken. | Plug it in again right away. The page goes on. If the frame stayed dark, or you have closed the window: hold its button down, plug it in, open `install.html` again, and go on with this frame's saved copy — finish installing Shoebox, or bring everything back. What answers then is built into the chip, and the page itself says on its screen whether the frame can start. After more than five minutes the page asks you first, because you may have put new pictures on the frame meanwhile. If you have closed the window, it asks for your copy once more. |
| Updating Shoebox | It starts with the Shoebox that it had, or with the new one. The photos are still there. | Plug it in again, and look at what the page says. |
| Putting Shoebox on the frame once more, without your copy | The original software is there as it was. It is also what starts — unless the cut fell into the few seconds in which the start program itself was replaced: then the frame stays dark until this is finished. Your photos are only in the file that you have saved right before. | Plug it in again — if the frame stays dark, with its button held down. As long as the window is open, the page goes on where it was. After more than five minutes it begins this anew, with its questions. |
| Bringing the original software back | It starts with Shoebox, but without your photos, or with the original software. If nothing worked on it before either, or the cut fell while the start program itself was being written, perhaps nothing starts until this is finished. All of the original software is still in your copy. | Plug it in again — if the frame stays dark, with its button held down — and let the page finish. After more than five minutes it asks you first. If you have closed the window, it asks for your copy once more. You can repeat that as often as necessary. |

The reason: the memory of the frame has two halves for software. The page writes into the half that is not in use (only on a frame that does nothing any more it may have to begin with the other one), and the frame changes over only when
all of it is there and checked. The small start program is replaced last of all, when everything else is already in place and checked, so the moment in which the frame cannot start by itself is as short as it can be. And what talks to
this page when nothing else starts is built into the chip, and cannot be changed or broken: that is why the repair works even then.

The page says "The frame was unplugged" and goes on by itself as soon as it sees the frame again. (Was the frame away for more than five minutes? Then the page asks you once more before it replaces anything.) Have you closed the window in the meantime? Open `install.html` again and
begin at the first screen: the page finds out from the frame itself how far it got.

**Stopping in the middle.** While the frame waits for the page it does not sleep, and that costs battery. So click "Stop here, and let the frame start again" if you want to stop. Is the window closed already, or the cable out? Then the frame
may go on waiting, and as long as it does that its button does nothing. This helps: plug it in, open `install.html`, and connect it as before. As soon as the page has found it, click "Stop here, and let the frame start again".
(While the page has the frame, a clock in the chip is running, too: it should start the frame about twelve minutes after the page has asked it something for the last time. But do not rely on it. It is not running yet if you hold the button down while you
plug the frame in, and the page never finds it; nor if the cable comes out, or the page is closed, before the page has set that clock and read it back.)

**While the page looks for the frame,** leave it in front, and do not let the computer go to sleep. If the cable comes out then, plug the frame in again right away, and let the page start it. Do not leave it like that overnight.

## Updating Shoebox

Your photos and settings stay on the frame. An update takes about a minute.

1. Delete the old `install.html` and `picpak.html` on your computer. Then get the new ones from the [latest release](../../../releases/latest). (If the old ones are still there, your browser calls the new ones
   `install (1).html` and `picpak (1).html`, and it is easy to open the wrong ones. An old page cannot know that there is something newer. And a photo page from before version 1.4 offers a newer frame its old software
   as an update: see [Known limits](#known-limits).) Your copy, `picpak-original…`, stays where it is.
2. Open `install.html`. Plug the frame in, press its button **once**, click "Connect my frame", and choose the frame in the small window, as in step 1 above. The page sees for itself that Shoebox is on the frame.
3. "There is a newer Shoebox for your frame": click "Update Shoebox".
4. The first time, the page asks: "Show this page your copy of the original software". Click "Choose my copy…". Until now the original software was still on the
   frame, as a reserve, and this update goes over it. After that it is only in your copy, so the page checks first that you have it. **Without the copy it does not go on.**
5. "The update is done": the frame has said itself which version is running now.

After the first update the frame holds two versions of Shoebox. From then on the photo page can do the updates as well, and nobody asks for the copy any more.

## Going back to the original software

You need the copy that you saved before Shoebox came on the frame. **All photos that are on the frame now go away.** Afterwards everything that is in the copy has been written to the frame again and compared, byte for byte. The one exception is a worn-out place in the memory: one in the memory for its pictures cannot take its bytes any more, and one can keep something small of Shoebox — its settings or its note — from being erased. The page names either at the end. The original software can still start. A picture may be damaged. It does not use leftover Shoebox settings or notes.

1. Open `install.html`.
2. Plug the frame in, press its button once, click "Connect my frame", and choose the frame in the small window.
3. "Your frame has the Shoebox that this page brings" (or the page tells you about a newer one): click "Bring the original software back…".
4. "Show this page your copy of the original software": click "Choose my copy…". The page checks that it is complete, and that it is the one from this frame.
5. "Bring the original software back now?" Click "Bring the original software back". It takes about 4 minutes.

   ![Bring the original software back now?](screenshots/install_18_sure_back.png)
6. "The original software is back": the page has compared everything that is in your copy with the frame. Unplug the frame, and press its button once. After some
   seconds the picture changes. Only you can see that, because the original software does not talk to the page. If small places in the memory are worn out, the page says so here, and what that means. The original software works without them. But Shoebox may not come on such a frame again.

Keep the copy all the same: should the original software ever stop working, the page can repair it with this file. And if you put Shoebox on the frame once more some day, the page makes a new copy first. Then keep both.

**You cannot find the copy?** Type `picpak-original` into the search box of Windows, and look on your USB sticks and in your cloud folder. Without it nobody can bring everything back as it was. As long as Shoebox works,
your frame simply goes on with it. If Shoebox does not start any more one day, the page can write it anew without your copy, as long as the original software is still on the frame as a reserve. That is so until the
first update. Then the page asks "Put Shoebox on the frame once more, without your copy?", and says first what you lose by it:

- the photos that are on the frame, and the settings of Shoebox;
- perhaps the way back to the original software, for good. It stays in its own half of the memory, and nothing is written there. But the page can only see that it is complete, not whether it still works. If it does not, only your copy could bring it back.

If you agree, the page starts the frame once more and asks it who it is. If it answers that it works, or if you see that it does something, nothing is written. If not, the page reads your photos, what is left of Shoebox and the original software, and you save all of that in a file whose name begins with
`picpak-before-repair`. Only after that it writes Shoebox. If it cannot read all of that, not with a second try either, it stops, and writes nothing. This file is no copy of the original software, and does not take the place of `picpak-original`. The page cannot bring that file back by itself, but keep it: your photos are in it, and somebody who helps you may need it one day.
If the frame still does nothing after that, the page says so. It does not write once more unless you agree once more.

## If you are giving the frame to someone else

- **Your photos** go with the frame. On the photo page, click "Delete all" first, and leave the frame plugged in until the page says that no picture is left in the part of the memory that Shoebox uses. (Pictures of the original software may be in another part, if there were very many: see [The copy](#the-copy).)
- **Easy updates.** Right after an installation the first update still needs this page and your copy (see above). You can take that step for the new owner: on the
  last screen, "Shoebox is on your frame", click the small link "Getting this frame ready as a gift?". The screen "Is this frame for someone else?" says what the
  step changes; click "It is for someone else: do this step now". Or do it
  on another day, with "Install Shoebox again…". After that, updates need only the photo page and one click. The price for it: the original software is then no
  longer on the frame itself, only in your copy. So the page asks for the copy first, and checks it. (This step is only offered when the frame has reported that it
  is healthy, like the last screen itself.)
- **The copy belongs to the frame.** Without it the new owner can never go back. So give it to them, or tell them that you keep it. But remember what is in it: the pictures from
  before Shoebox, and perhaps the password of your Wi-Fi.

## When something goes wrong

The page says what has happened, what is still there, and what to do next. The big button is the step that it recommends. Here is the same to look it up.

![The frame went back to the Shoebox that it had](screenshots/install_51_trouble_back.png)

**The page does not find the frame**

| What you see | What to do |
|---|---|
| "Please open this page in Chrome or Edge" | This browser cannot talk to a frame. Open the file with Chrome or Edge, on a computer. |
| The small window has no line, or "No frame was chosen" | Press the button on the frame while the list is open, and wait three seconds: the line comes, and it may go away again soon. If not: take another cable (many can only charge), then another USB socket, then charge the frame for two hours. Have you held the button down while the cable went in? Then the frame may be waiting for the page now, and as long as it does that its button does nothing. It is not broken, but waiting costs battery. So do not leave it like that: plug it in with a cable that carries data. As soon as the page has found it, you can go on, or let it start again. Did no window open at all? Then this browser may not be allowed to use USB devices, as on some computers of a school or a company: take another computer. |
| "Please look at the frame: is its picture still changing?" | Look at it, and wait until nothing moves any more. Then the page does not interrupt it in the middle of a picture. |
| "Plug the frame in again, with its button held down" | The frame was there, but it did not wait for the page. It is easy to miss the right moment: the button has to be down before the cable goes in, and stay down until you have counted to three. It is easier if somebody helps you, and plugs in the cable. If it does not work, the page asks you once more. |
| "Now press the button on the frame once" | This is the last way, for when the other one has not worked. With the press the frame begins to change its picture, and a moment later the page stops that, in the middle of the picture: soon after that the original software switches the connection off. So the picture can look half changed, until the next one is drawn. Nobody has measured whether that does the screen any harm. Would you rather not do that? Then try the other way once more: the page notices that, too. |
| "Press the button on the frame once" | The page wants to look at the frame again, and the frame has gone to sleep. Press its button with the cable plugged in. The page goes on by itself. |
| "Please plug the frame in again" | The cable came out just when the frame had begun to wait for the page. Plug it in again. Until then it may be waiting: its button does nothing, and that costs battery. Have you closed the window? Then open `install.html` again, and connect the frame as before. |
| "Not finished yet" | You have stopped in the middle, and the page says how the frame is now. If the original software was just coming back, the frame may not work until that is finished: open the page again soon, with your copy at hand. |
| "There are two frames" | Unplug the others, so that only the one that you mean is plugged in. |
| "This is another frame" | It is not the one that you began with, and every frame needs its own copy. Plug in the right one. Nothing was written to the other one. |
| "This is not a PICPAK frame" | Something else has the same name in the list. Unplug it, and plug in your frame. |
| "Another window or program is using the frame" | Close the photo page, other windows with the installer page, and every other program that uses the frame. |
| "The connection to the frame is not good" | Try again. If it happens once more, unplug the frame, and plug it in again with another cable, or into another USB socket of this computer. |
| "The connection to the frame breaks off again and again" | Each time the page has to begin the same work from the start. If nobody has pulled the cable, it is loose or damaged: take another one, or another USB socket of this computer, and let the frame lie still. Then click "Go on". |
| "The frame is busy" | Wait until its picture stands still, then try again. |

**What the page finds on the frame**

| What you see | What it means, and what to do |
|---|---|
| "Your frame has its original software" | Only on the repair way: you have said that the frame does nothing, but it answers, and the original software on it is complete. On the usual way this is a line of text, not a screen. Click "Put Shoebox on the frame", or bring the original software back from your copy. |
| "Something was not finished on this frame" | Something came in between when Shoebox was just coming on the frame, or was just being taken off. Or the Shoebox on it is damaged. If the frame's start program is complete, the original software is what starts, and the screen says so; if it is not, the screen says instead that the frame may not start by itself — then keep the frame connected until one of the two steps is done. Choose what you want now. For both you need your copy, and photos of yours that are still in the memory of the frame go away with both. |
| "Your frame was on its way back to the original software" | Going back was cut off. Click "Go on where it stopped", and choose your copy. |
| "Your frame has the Shoebox that this page brings" | With this page there is nothing to update. Did you want a later version? Then you have opened the old page. |
| "Your frame has a newer Shoebox than this page" | You have opened an old page. Get the newest one, and use that. |
| "Shoebox is on your frame, but it cannot be updated now" | The page says why. Usually the photo page can help: it says what is wrong with the photos. Come back afterwards. |
| "Shoebox does not start on your frame" | The page brings the original software back from your copy. After that Shoebox can be installed anew. |
| "Something small has to be tidied up first" | Half a note is left from an installation that was cut off in its very first moment, or from going back, cut off in its very last. Click "Remove the note". The page first reads everything on the frame into a file, which you save and it checks — nothing on a frame is changed before a full copy of it is saved, not even this — and then removes the note, nothing else. |
| "The note on this frame is damaged" | The note says which copy belongs to the frame. Click "Put everything back from my copy". After that you can begin anew. If the frame works and you want nothing else, you can also leave it as it is. And if the page has told you, at the end of going back, that something of Shoebox could not be erased, this is what was left over: leave it as it is. |
| "This page does not know the software on this frame" | If the frame works, click "Leave the frame as it is". If it does not, the page brings the original software back from your copy. Is there no button for that? Then begin again, and click "Repair it" on the first screen. If the page says then that it cannot help this frame, something else than Shoebox or the original software has changed its memory: ask for help where you got the page. |
| "Put Shoebox on the frame once more, without your copy?" | Shoebox does not start any more, and you have said that you cannot find your copy. The page says what you lose if it writes Shoebox anew. Better look for your copy once more: click "Leave the frame as it is, and look for my copy". More about it [above](#going-back-to-the-original-software). |
| "The frame does something after all" | You have said that the frame does nothing. The page has started it once more, and now it has answered, or you have seen something. So nothing is written over. Take another cable or another USB socket, and let the page look again. |
| "This page cannot read what is on the frame" | This comes before Shoebox is written anew without your copy. The memory of the frame did not read the same twice, so what is on it cannot go into a file, and the page writes nothing. Try it with another cable or on another computer. |
| "This page is not sure how your frame is" | What the page reads from the frame does not fit together. Perhaps that is only the connection. If the frame works, leave it as it is. If you want something from the page, use another USB cable or another computer. |

**Saving or choosing the copy**

| What you see | What to do |
|---|---|
| "Now show this page the saved file" | Your browser has put the copy into your folder *Downloads*. Click "Choose this file…", and choose it there. The page has to see once that all of it is there. |
| "Nothing was saved" | The window for saving was closed. Click the button again, and choose a place. |
| "The copy could not be saved there" | There is not enough room, or the USB stick came out or is protected against writing. Choose another place. If that does not work either, the page shows you another way. |
| "That is the file that you had already" | You have chosen the file that holds this very copy. The page has saved it there once more if it had to, and it is complete. Nothing is missing. |
| "That was the copy of another frame" | In the window for saving, the file of another frame was chosen, and the browser has emptied it. What was in it is gone, and the page has written nothing there. Look whether you have another copy of that frame, and put it in this place again. Or make a new copy, if that frame still has its original software. |
| "That was an earlier copy of this frame" | The same with an older file of this frame. Nothing is missing by that: the copy that you are saving now is the one that counts. Choose another place, and leave the name as the page proposes it. |
| "That was a copy of the original software" | The same while you save what is on the frame before Shoebox is written anew. It was the file that the page has asked you for. Look whether you have it in another place before you go on. |
| "This page cannot read the saved file" | It comes right after the saving, or later, before the page changes anything on the frame: then it opens your copy once more. Perhaps the USB stick is out, or the browser does not allow it, or another program is using the file. The file stays as it is. Plug the stick in again, and click "Read it once more". If the browser asks for permission, allow it. Or click "Save the copy once more…": the page still has all of it. |
| "The saved file is not the same as the copy" | Something went wrong while it was written, or somebody has changed it since then. The page leaves it as it is, and it does not count. Click "Save the copy once more…", and choose another place. |
| "There is something in …" | You have chosen a file that is there already, and your browser has not emptied it. The page has written nothing there. Click the button again, and leave the name as the page proposes it. |
| "Please leave the name of the file as it is" | You have chosen a file with another name than the page has proposed. The page has written nothing into it: under another name you would not find the copy again later. If there was something in that file before, the browser has emptied it. |
| "The copy is not saved yet" | You want to stop, and no file has been read back so far. What the page has read is gone when you leave it. Click "Go back, and save the copy". If you stop all the same, the page has to read the frame once more another day. |
| "This page cannot make a good copy of this frame" | Perhaps the original software is just updating itself. Let the frame start, leave it alone for some minutes, then try again. If it stays like this, Shoebox cannot be installed on this frame. |
| "The frame has changed since the copy was made" | The original software has written something in the meantime. The page reads the frame once more, and you save the new copy. |
| "This is not the right file" | The page says why, and how the right file is called. The copy of another frame never counts. |
| "This file is not as it was when it was saved" | Its name says what was in it, and that does not fit any more: something in the file has changed or is damaged, perhaps only in one picture. Do you have the same file in a second place? Then click "Choose the other file…", and take that one. If there is no other one, you can still use this one: the original software in it is complete. |
| "This is an older copy of your frame" | A newer copy was saved before Shoebox came on the frame the last time, and the page shows you its name. If you still have it, choose that one. If not, click "It is gone: use this older copy". Then everything that is in it is on your frame again, as it was on the day when it was made. |
| "Is this the copy from before Shoebox?" | The note on the frame that would say so is damaged, so only you can know. If you have several copies of this frame, take the newest one. If you are not sure that the file is from this frame, click "No, choose another file…". |
| "This page cannot open …" | Perhaps the file is only in your cloud. Then open the cloud folder first, and let it be downloaded. Or is it on a USB stick? Then plug that in. |
| "Without your copy this page changes nothing" | You have said that you cannot find the file. The frame stays as it is. Look for the file, and come back. |

**After installing or updating**

| What you see | What to do |
|---|---|
| "Your frame went back to its original software" | Shoebox did not report in time that all is well, so the frame took the reserve. Perhaps it was only unplugged too early. Try once more, and leave it plugged in. If the page has not had the frame for more than five minutes, it asks you first: what has come on the frame after your copy was saved, for example new pictures, is not in that copy. |
| "The frame went back to the Shoebox that it had" | The same after an update. The photos are still there. The page may also say that not all of the three places for the settings are in order. A new version only stays if it can use them all, so to try it again at once does not help. The frame goes on with the version that it has. Try the update again another day. |
| "Shoebox does not start properly on your frame" | It has happened twice. Leave the frame with its original software. Perhaps a later version of Shoebox suits it. |
| "Please look at the frame: does it do anything?" | The frame does not say anything to the page, but perhaps it works. Press its button three times, look at its small light (it flashes only very briefly) and at its picture, and tell the page what you have seen. Five flashes in a row have a button of their own: with them a frame says since version 1.5 that Shoebox has stopped several times. |
| "The frame does not answer" | Take another cable, or another USB socket of this computer, and close the photo page. Then let the page look again. Nothing is taken off the frame before that. |
| "The new Shoebox is still checking itself" | Leave the frame plugged in, wait a minute, then look again. |
| "Shoebox has stopped several times" | Unplug the frame, wait half a minute, and press its button once. If its light flashes five times then, that is how it should be: the frame tries to start as always. Wait until its picture stands still, plug it in again, and press the button once more. If that does not help, the page brings the original software back from your copy. |

**Seldom**

| What you see | What to do |
|---|---|
| "This frame is a little different from the ones we know" | Only before an update: the small program that starts the frame is one that nobody has tried with Shoebox yet, and an update does not change it. Stopping is the safe choice. (A first installation replaces that program with Shoebox's own, so there this question does not come. See [Known limits](#known-limits).) |
| "This frame is locked" | Secure boot or encrypted memory is switched on in this frame, and Shoebox cannot be installed on such a frame. Nothing was changed. No PICPAK seen so far is locked; if yours is, ask for help where you got the page. |
| "The memory of this frame is too small" | Shoebox needs 16 MB, and this frame has less. Nothing was changed. Every PICPAK seen so far has more. |
| "The frame cannot read its photos just now", or "The frame cannot read its settings just now" | The page changes nothing then. Connect the frame on the photo page: it says what helps. |
| "The frame could not be made ready", or "The screen of the frame could not be made ready" | Before the page writes anything it makes sure of two things: that the frame would start again by itself if the cable came out, and that its screen stays at rest meanwhile. One of them did not work, so nothing was changed. Unplug the frame, plug it in again, with another cable if you have one, and press its button once. Then try again. If it happens again, ask for help. Does the page say above that the frame is perhaps still waiting for it? Then the button does nothing: plug the frame in again without pressing it. |
| "Perhaps the frame is still waiting for this page, and then its button does nothing" | The page had your frame, and does not know whether it has started since. The frame is not broken, but waiting costs battery, so do not leave it like that: plug it in, and connect it as before. As soon as the page has found it, you can go on, or click "Stop here, and let the frame start again". If you close the window before that, the browser may ask whether you really want to. |
| "The start program of this frame does not fit" | Before an update: the frame starts with a small program that nobody has tried with Shoebox yet, and an update does not change it. Install anew with this page instead: a first installation replaces that program with Shoebox's own. For that you need your copy. |
| "Without your copy nothing can be done for this frame" | Shoebox can only be written anew next to the complete original software, and that is not on this frame any more. Look for your copy. |
| "Nothing was changed on this frame" | The page was about to write or remove something before a full copy of the frame was saved and checked, and its last gate stopped that. This should never come up by itself. Begin again from the start: the page then saves the copy first. |
| "That did not work" | Something that the page has no words of its own for. Try again. If it happens once more, ask for help, and send the text under "For somebody who helps you" with your question. |
| "Something was not written correctly" | Try again. If it happens several times, the memory of the frame may be worn out. Then stop, and ask for help. |
| "Something about this frame does not fit together" | Perhaps that is only the connection. Unplug the frame, plug it in again with another cable or into another USB socket, press its button once, and wait a minute. Then look again. If it stays like this and the frame works, leave it as it is. If it does nothing any more, the page can bring the original software back from your copy. |
| "The note on the frame is damaged", or "The original software on the frame has changed" | The page brings the original software back from your copy first. After that Shoebox can be installed anew. |
| "This Shoebox is too old for an update" | The same: first the original software, then the new Shoebox. |
| "The original software has updated itself", or "This page cannot go on with this frame" | The page is not sure of a way back, so it changes nothing. If the frame works, leave it as it is. |

Nothing helps? Ask where you got the page. On the screen with the problem, open "For somebody who helps you", and send the text that is there with your question. It says what the page has
done, and the number of your frame. No pictures and no passwords are in it.

## A frame that does nothing any more

Perhaps only its battery is empty. Charge the frame for two hours, press its button once, and look at it for a minute.

Has the cable come out while a page was at work, or was its window closed? Or was the button held down while the cable went in, also if that was only to charge it? Then perhaps the frame is waiting for a page. It looks broken then, because its button does nothing, but it is not. Plug it into a computer with a cable that
carries data, and connect it: the photo page lets it start again at once, and on the installer page you can click "Stop here, and let the frame start again".

Still nothing? Then open `install.html`, and click "Repair it". The page asks you first to charge the frame: "Your frame does nothing any more?" You have done that already, so click "I have done that, and it still does
nothing", and follow the page. It works also when no software on the frame starts any more. If it says "Nothing starts on this frame any more", click "Repair the frame". For that you need your copy, and the photos that you have put on the frame go away.

Is the frame not in the list even if you hold its button down while you plug it in? Try another cable, another USB socket and another computer. If none of them sees it, then, as far as we know, the software is
not the reason, and this page cannot help.

## Known limits

- **Without the copy there is no way back.** The page can check a copy, but it cannot make up for a lost one. As long as the original software is still on the frame as a reserve, Shoebox can at least be written anew if it does not
  start any more. (If that is cut off, the original software is what starts. If it works, Shoebox needs the copy once more.) After the first update there is no reserve any more: then a frame on which nothing starts can only be
  repaired with the copy.
- **A repair goes by what you say.** If the frame does not answer, the page has to ask you whether it does anything. Before it writes Shoebox anew without your copy it starts the frame once more, and asks you once more. But a frame that works may not
  be heard, for example because of the cable. If you say again that it does nothing, Shoebox is written over, and your photos are only in the file that you have saved before. With your copy the frame is not started once more: to bring the original software back
  takes the photos off the frame in any case, and the page says so before. So look closely, and take your time.
- **If the writing without your copy is cut off,** the original software starts — unless the cut fell into the few seconds in which the start program itself was being replaced: then the frame stays dark until the page has finished, as in the short moment of the first installation, below. Where the original had its own pictures it then finds what is left of your photos. Nobody has tried on a real frame what it makes of them.
- **A file that is replaced is empty.** The page cannot prevent that, see [The copy](#the-copy). Nor can it see what was in the file: it only knows its name.
- **Which frames the page accepts.** A PICPAK with the same chip (ESP32-C3), at least 16 MB of memory, and a memory divided like the two factory layouts we have seen or compatibly with them, if the frame is
  not locked (secure boot or encrypted memory; no PICPAK seen so far is) and the page could save and check the full copy first. Which factory version such a frame came with no longer matters: during the first
  installation the page replaces the frame's small start program with Shoebox's own, and your copy brings the original one back. A frame whose memory is divided in a way that this page cannot recognize is
  still refused. A frame whose USB download interface is switched off never answers the page at all: then the page cannot see it, and cannot say why. (Only an update still cares about a start program that
  nobody has tried: the update does not change it, so the page asks first.)
- **The short moment of the first installation.** The start program is replaced at the very end, when everything else is written and checked. The 36 KB that are written then are the only such place; how long
  they take is an estimate, usually a second or two, and the page shows when it happens. During that moment the frame cannot start by itself. If the cable comes out exactly then, the frame stays dark, but
  nothing is lost: hold its button down, plug it in, open `install.html` again, and go on with this frame's saved copy — finish installing Shoebox, or bring everything back. That works whatever is on the
  frame, because what answers then is built into the chip, and cannot be changed or broken.
- **The first moment with the original software.** When the page takes a frame into its loader, the frame waits for the page. With Shoebox 1.4 and later a clock in the chip runs already, and starts the frame again if the page does not come back. With the original software
  (and with Shoebox 1.2 and 1.3) it is not certain that the frame starts by itself until the page has set that clock and read it back. If the cable comes out, or the computer goes off, before that, the frame stays dark and waits until its battery
  is empty. How long that moment is depends on your computer. Nothing is lost by it: plug the frame in again right away, and open this page. It lets the frame start. The same if somebody has held the button down while the cable went in: only a page ends that.
- **Several things that go wrong at once.** One thing at a time does no harm: the battery dies, the cable comes out, the browser or the computer stops, one part of the memory is worn out. If two of them come together (a worn-out part of the memory, say, and
  a battery that dies in the same tenth of a second in which something is saved) it can happen that the frame does not know its settings any more. It says so on the photo page, and you choose them again there; the photos stay. In very rare cases like that an
  older setting can come back. A frame with two worn-out parts in its memory for settings cannot save any: its button and its photos still work, and so does going back.
- **What does not work while Shoebox is on the frame:** the phone app, and everything with Wi-Fi or Bluetooth. The pictures of the original software are not shown any more. But they stay in the memory of the frame until your photos take
  their places, or until you click "Delete all" on the photo page. They are in your copy as well. (If there were more than about 400, some of them may be in a part of the memory that Shoebox never touches: see [The copy](#the-copy).)
- **Old photo pages.** A `picpak.html` from before version 1.4 does not notice that a frame has a newer version, and offers its old one as an update. Do not click on that: photos that you have deleted can come back, your settings
  can be lost, and if the original software is still on the frame it is written over without asking for your copy. So delete old pages.
- **The page cannot see whether the original software works.** That one does not talk to a computer. So after going back you have to look at the frame yourself.
- **"Your frame is ready" goes by what the frame says about itself.** Since 1.6.3, a frame that answers but reports that it cannot read its photos or its settings is not called ready, and the step for a new
  owner is not offered: the page says what is wrong and leads to the photo page, which says what helps. What remains is the limit itself: the page cannot see past the frame's answer, so a frame that reports
  itself healthy is taken at its word.
- **An installation that was begun long ago.** If the original software has updated itself twice since then, no copy fits any more. The frame works, but this page cannot install Shoebox on it.
- **One moment that nobody can protect.** At the first start of a new version the frame itself notes that it tries it. If all power fails within these hundredths of a second (the cable pulled out *and* the battery
  empty), it can happen that the frame does not go back by itself; a note torn just then can even read as if the new version were already confirmed, so that it stays without having proven itself. Both have been seen
  only in the simulation. The note alone is never taken as proof that the installation succeeded: the page waits for the frame to say itself that it runs, and if the frame does not work, the repair above helps.
- **Mac, Linux, Chromebook:** Chrome can do the same there, but nobody has tried this page on them by hand.

## What was tested

- **The 1.7.0 flow, with simulated frames only:** the four screens above, from the first to the last, by the simulated person who only does what is on the
  screen: connect on the first screen (the simple way with one press, the hold-the-button second try on the same screen when the frame is not found, and the
  "is its picture still changing?" question where the page truly cannot know), one saved and checked copy on this computer, the one confirmation, and the Done
  screen that the frame itself has confirmed. Everything that could go wrong around the copy (cancelled, no room, damaged, the stick comes out, the browser
  asks for permission), the sleep of the computer, the wrong frame, a foreign chip, the gift step from the Done screen, and every cut and refusal story of
  1.6.x ran against this flow; both installer invariants of 1.6.3 are unchanged and green. No real frame was touched in this round.
- **The 1.6.0 installation, with simulated frames only:** the first installation that writes Shoebox's own start program and table. The power-cut sweep runs
  on a synthetic image of the first factory layout, once for each half that the original can run from: 124 sampled moments per half — every small write, and
  the beginning, middle and end of each long stretch, not literally every write step — of which 28 fall into the short moment in which the frame cannot start
  by itself, and from every one of those the repair, with the button held down while plugging in, brought Shoebox back. Both factory layouts (the big division
  of the memory and the small one of V0.3.5) go through install, update and byte-for-byte going back once each, as synthetic images. The saved copies of the
  two real frames run only on the machine that has them beside the repository (`PICPAK_STOCK_IMAGES`): install, one cut inside the chain window with the
  repair, and the way back, one selected cut per image. Without them that test prints `skipped` in its diagnostics, and such a run must not be credited with
  them, whatever the test counter says. Updates never touch the start programs, and the checks for a locked or too small frame ran as before.
  Since 1.6.3 two invariants are held in one place each and tested on both levels: nothing is written or erased on a frame — no note removal, no record fix-up —
  before a full copy of the frame is saved and verified, unless a complete receipt on the frame proves a real interrupted installation (the one gate in the
  installer's write path; a simulated frame whose unfamiliar layout keeps its own data in the receipt sector is refused with nothing changed); and "Your frame
  is ready" and the step for a new owner are offered only when the frame reports healthy storage and settings (otherwise a screen says what is wrong and leads
  to the photo page — one browser story each). Since 1.6.1 the
  browser story also cuts the power once in the table write and once in the start-program write, reads on the screen that the frame may not start, and takes
  both ways out — finishing the installation, and bringing everything back byte for byte. Versions 1.6.x have not run on a real frame yet: the first real
  installation, on the newer frame, comes after review.
- **With simulated frames:** all of the page, from the first screen to the last, by a simulated person who only does what is on the screen. That includes nearly every line of the tables above. The cable was pulled out, the battery taken
  away and the window closed at every screen, in the middle of the writing, and at random moments. Each time a newly opened page had to lead to a frame that works, and the original software had to be on the frame or in the file. The long series of these ran up to version 1.5.0; since then there is one test for each failure that really happens to people.
- **In which browser:** all of that ran in Chromium on Linux. Nobody has tried this page by hand on Windows yet. That a file keeps what it had until all of the new one is written was measured in the same browser. That a file is empty as soon as somebody
  agrees to replace it is what the rules of Chrome and Edge say.
- **On a real frame** (one, its original software was V1.1.21), with this page: the update from 1.4.0 to 1.5.0; photos, order and settings were the same afterwards. With the page of version 1.4.0: the update from 1.3.0, with seven photos on the frame (half a minute). With
  earlier builds of 1.4.0: the first update after an installation, which asks for the copy; going back to the original software (four and a half minutes); and a first installation with a new copy (about seven minutes; the frame was waiting
  for the page already when that began). With version 1.5.0 these ran with simulated frames only. A program clicked there, not a person, and a small program of ours stood in the place of the browser's own connection to the USB socket. Through that one this page has never talked to a real frame; only the photo page has, the one of version 1.2.0. With version 1.5.1 the photo page, through our small program again, made the update from 1.5.0 with seven photos on the frame (18 seconds); photos, order and settings were the same afterwards. This page, with its new look, has not been used on a real frame yet.
- **Not yet:** this page by hand on Windows; steps 3 and 4 on a real frame whose original software is running, with the button held down or without; Shoebox once more on a frame where it does not start any more; "Install Shoebox again…";
  any other frame, and any other version of the original software.

## Privacy

The page works on your computer only. A rule inside the file forbids your browser to load anything for it or to send anything. Nothing leaves your computer: not your pictures, not the copy, and nobody counts who uses the page.
One thing stays in your browser: which copy it was, and how many files for it the page has named, so that the next one gets a name of its own. That goes away when you delete the data of websites (cookies) in the settings of your browser, for the longest time that it offers there.

Shoebox is not made by PICPAK, and has nothing to do with that company. It is free, and comes without any warranty. The licences are at the bottom of the page.
