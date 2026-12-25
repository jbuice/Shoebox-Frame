# Your photo frame

The frame shows your photos on a paper-like screen with four colours. It needs no internet, no app and no account. The software on it is called Shoebox.

**You need:** the frame, its USB cable, a computer with Google Chrome or Microsoft Edge, and the photo page, the file `picpak.html`.

Putting Shoebox on a frame that still has its original software, going back to that, and repairs have a guide of their own: [INSTALL.md](INSTALL.md).

What stands in quotation marks here is on the page in exactly these words. *Slanted* words are on the screen of the frame, or in the browser.

## Put photos on the frame

**1. Plug the frame into the computer** with the USB cable, then **press its button once**. The small light blinks. (To save
its battery the frame sleeps almost all the time. The button wakes it.)

**2. Open `picpak.html`** with a double click. If another browser opens, right-click the file and choose *Open with → Chrome*.

**3. Click "Connect frame"**, then "Choose the frame". A small list opens: pick **USB JTAG/serial debug unit** and click
*Connect*.

![Connect](images/connect.png)

**4. Drop your photos on the page**, or click "Choose photos…". Photos from an iPhone work too. The page finds faces by itself
and crops the photo around them. You see each photo with the same dots and the same four colours the frame will show. Two things differ:
the case covers a narrow strip at each edge (light border in the crop window), and a small battery sign can appear in a corner.

![Photos](images/photos.png)

**5. Click "Send 3 photos to the frame"** (or however many there are). Each photo takes a second or so. The frame then needs about 20 seconds to draw the first
one. It flickers while it draws; that is normal. "✓ Sent to the frame" on a photo means: the frame has it, and has said so. A photo that is on the frame already is not
stored a second time.

**6. Unplug the cable.** Done. The photo stays on the screen even without power.

**What the page keeps in your browser:** no photos. It only notes which frames you have connected here: their number and name, which side of them is up, and whether an update of them was cut off. If a photo was
sent and the frame could not say any more that it has arrived, the page also notes a few numbers for it, so that it is not stored twice. That note goes away as soon as the frame has said what became of the photo; the page
asks for that when you send photos to this frame the next time. All of it goes away when you delete the data of websites (cookies) in the settings of your browser, for the longest time that it offers there.

### Change the crop or the colours
Click a photo in the list.

![Crop](images/crop.png)

- **Drag** the photo to move it, use the **mouse wheel** or the slider to zoom.
- **"Wide"** or **"Upright"**: how the frame will stand. **"↻ Turn"** turns the photo.
- **"Whole photo"** shows everything, with a border in the colour you choose. **"Fill the frame"** goes back to the crop.
- The sliders make it brighter, stronger or more colourful. Photos with bright light and clear colours look best.
- A photo that is on the frame already does not change there. If you send it again with another crop or other colours, the frame has both: delete the old
  one on the page "On the frame".

## The button

| | |
|---|---|
| **Press briefly** | next photo (press three times quickly: three photos further; the two you skipped come later) |
| **Hold 2 seconds**, the light blinks once | previous photo |
| **Hold 5 seconds**, the light stays on | info page: battery, number of photos, version of Shoebox. A brief press goes back to the photos |

At every press the light flashes once, very briefly. That only means that the frame has noticed it. Then wait about 20 seconds: the screen is slow. If the photo does not change, what the light does a moment after that first flash says why:

| After the first flash | |
|---|---|
| **three more** | the battery is nearly empty: charge the frame |
| **two more** | the frame cannot read the photo that comes next, and says so on its screen. See [below](#when-the-frame-cannot-read-a-photo) |
| **one more** | there is no other photo to show |
| **nothing more** | the button was pressed very often, about half an hour of drawing: to save the battery the frame then rests for some minutes. If it is the same an hour later, connect the frame: the photo page says what is wrong |

If it flashes **five times** at once instead, something went wrong several times in a row, and the frame was resting because of that. With this press it tries to start as always. Give it a minute, then see [below](#when-something-does-not-work).

**Plugged into a computer**, the first press only wakes the frame and connects it; the photo stays. Every further press works as in the
table. If something presses on the button all the time (in a bag, for example), the frame ignores it after 10 seconds and sleeps on. As long as that lasts its picture does not change, not by itself either.

**No repeats:** the frame shows every photo once before it shows any photo again, whether you press the button or let it change by itself. With
"Mix the photos (random order)" each round has a new order. New photos are shown in the running round. If you change the order yourself, a new round begins with the first photo of
your order (or with the second, if the first one is on the screen already). That is so with mixed photos, too; the round after it is mixed again.

You see a photo again early only if you ask for it (long press, "Show now"), or if the frame lost its power, or its software stopped, just when a photo was finished.

### What else can be on the screen
- *Hello! No photos here yet.* There is no photo on the frame. Below that it says how to put some on it.
- *The next photo cannot be read right now.* That has a section of its own, the next one.
- A small battery sign in a corner of the photo: charge the frame soon.

### When the frame cannot read a photo
That is rare. The frame does not leave the photo out without a word, and it does not show an old one in its place. It shows all others of the round first. Then it waits. After some
tries, or as soon as you press the button, its screen says *The next photo cannot be read right now*, and which one it is. The other photos are safe.

Plug the frame in, press its button once and open "On the frame" on the page: the photo is marked there. Delete it. If you want to keep it, send it again after that. If you do
nothing, the frame goes on trying, and as soon as it can read the photo again the pictures go on by themselves.

## Photos on the frame
"On the frame" shows what is on it. "Show now" puts a photo on the screen right away. To change the order, drag a photo to another place, or use its arrows. There is room for
about 400 photos.

A deleted photo is erased from the frame's memory, not only hidden, and it does not come back. If it was on the screen, the next photo takes its place. Normally
that takes about 20 seconds; if the battery is too low or the screen does not react, the old picture stays visible until the frame can draw again,
and the page says so. Keep the frame plugged in until the page no longer mentions deleted photos: after "Delete all…" that can take some minutes.
If you unplug it earlier, the frame goes on by itself, a little at a time, and that takes much longer. It waits with this while the battery is nearly empty. Only the page can tell you
when nothing is left: connect the frame and look at "On the frame".

**Before you give the frame to somebody else:** plug it in, click "Delete all…" (also if the list is empty: the memory may still hold photos from the original
software), and wait until the page says that no picture is left in the part of its memory that Shoebox uses. All photos that you have sent were in that part. The copy of the original software that was saved before Shoebox was installed still contains the photos
from back then. And one thing "Delete all…" does not reach: the frame probably has more memory, which Shoebox never touches. If the original software had stored very many pictures, more than about 400, some of them may be there, and they stay there.

![On the frame](images/frame.png)

## Settings
The frame can show the next photo by itself: every hour, every 2, 4 or 6 hours, or once a day at a time you choose. Or only when you press the button. The clock
comes from your computer whenever you connect the frame. After that it can go wrong by a few minutes per day; connecting sets it right.
Summer and winter time are known for the next four years or so; after that, connect the frame once.

Click "Save settings" when you have changed something. As long as it only stands in the form, the page says "Not saved yet". "Saved on the frame" means: the frame has written it down, and
has said so. If it cannot confirm that, the page says which settings are in force now, or that nobody knows them, and what to do.

The frame keeps its settings in three places of its memory, and from version 1.5 on it says how many of them are in order. If one is not, the page tells you so on this page, but you do not have to do anything: with two of them everything works, and the
frame puts the third one right by itself if it can.

![Settings](images/settings.png)

## Battery
Charge the frame with its USB cable, from a computer or a phone charger. A small battery sign on the photo means: charge soon.
When the battery is nearly empty, the frame keeps the last photo and stops changing it until it is charged. If you press the button then, the light
flashes three times more than usual.

If something goes wrong with the frame, it does not try for ever, because that would empty the battery: it waits longer and longer between the tries, a day at
most. After a problem that comes again and again it tries a normal start by itself after a quarter of an hour, then after an hour, after six hours, and then once a day (from version 1.5 on), but not while it is plugged into a computer. A press of its button does the same at once. If it is plugged into a computer, unplug it before that, and wait a minute. If its screen does not answer three times in a row, the frame draws when you press its button. By itself it then tries only after six hours, and after that once a day (before version 1.5 not at all), and only while it is not plugged into a computer.

## When something does not work
Try this first: unplug the frame, wait a minute, plug it in again, press its button once, and click "Connect frame". The photos on the frame do
not get lost by that.

**"The frame has not confirmed …"** means: nobody knows whether what you wanted has happened. The page has asked the frame again and shows how it is now; with settings it says whether yours are in force. Look there, and do it once more
if it is not as you want it. If the frame could not even be asked, the page does that as soon as it answers again.
**"The frame has confirmed …"** means: it is done, also if the frame did not answer to the next question. Do not do it a second time.

| What you see | What to do |
|---|---|
| The list is empty when connecting | Press the button on the frame once, with the cable plugged in, and try again. Some USB cables only charge: try another one. |
| No list opens at all when connecting | This browser may not be allowed to use USB devices, as on some computers of a school or a company. Take another computer. |
| "The frame does not answer" | Unplug it, plug it in again, press its button once. |
| "The frame did not answer for a moment" | It answers again. Do once more what you had just clicked. |
| "The frame is in use by another window or program" | Close other windows with this page or with the installer page. |
| The computer was asleep | Press the button on the frame once. |
| The frame does nothing when you press its button | Charge it for two hours. Then hold the button down until its light stays on. That can take a whole minute. Was an update cut off before that, or a job of the installer page, or was the button held down while the cable went in? Then perhaps the frame is waiting for a computer, and its button does nothing: plug it in with a cable that carries data, and click "Connect frame", or open the installer page again. If it still does nothing: [INSTALL.md](INSTALL.md#a-frame-that-does-nothing-any-more). |
| "The frame cannot read the photo that comes next" | See [above](#when-the-frame-cannot-read-a-photo). |
| "The frame cannot read 1 photo in its memory" | Open "On the frame". Delete the photo that is marked as damaged there and send it again. If none is marked, there is nothing to do. |
| "The frame cannot say now whether it is there already", or "No clear answer yet" | Your photo may be on the frame or not. It was not sent a second time, so that it is not there twice. Wait a minute, then click "Send 1 photo to the frame" again. If the message comes back: "On the frame" → delete the photo that is marked as damaged, then send yours again. |
| "The photo memory of the frame cannot be read at the moment" | Nothing is deleted because of that, and nothing can be changed meanwhile. That may pass: unplug the frame, wait a minute, plug it in again, press its button once. If the message stays, try it once more on another day. Only if that does not help either: "On the frame" → "Delete all…", then send your photos again. |
| "The list of photos on the frame is damaged or cannot be read now" | The same first. Only if the message stays: "On the frame" → "Delete all…", then send your photos again. The frame does not go back to an older list by itself, because photos that you have deleted would come back with it. |
| "The settings of the frame cannot be read now, so nobody knows them" | The same first. If the message stays: Settings → "Reset the settings…", then enter your own again. The photos are not touched. (A frame with a version before 1.5 may know its settings again after some hours. So if you can wait, unplug it before that, and leave it alone until tomorrow.) Does the frame not confirm the reset, also after you have unplugged it and tried again? Then its memory takes no settings any more. Its button and the photos on it still work, but no photo comes by itself, and it takes no new ones. You can go on using it like that, or bring its [original software](INSTALL.md#going-back-to-the-original-software) back. |
| "It had a problem with its memory" | Something was to be changed, and the frame could not write it down. The page shows how it is now. If that is not what you wanted, try again. If this happens again, unplug the frame, wait a minute, plug it in again, press its button once, and try once more. (A frame with a version before 1.5 may refuse new settings for some hours after such a problem, and keeps the old ones: leave it alone until tomorrow, unplugged.) |
| "The frame keeps its settings in three places, and … out of order just now" | Is it one of them? Then you do not have to do anything, see [Settings](#settings). If it is more than one, the frame still knows its settings, but perhaps it cannot take new ones now. Until the places are in order again an update may fail. Then the frame goes back to the version that it has now. |
| "The screen of the frame has not answered several times" | Press the button on the frame once. If the message comes back, ask for help where you got the page. |
| "The frame had a problem several times in a row and has started in safe mode" | Unplug the frame, wait a minute, plug it in again, press its button once: then it tries again. If its light flashes five times after that press (from version 1.5 on), that is how it should be. Do not wait with the frame plugged in: at a computer it does not try that by itself. If safe mode comes back, the installer page helps: [INSTALL.md](INSTALL.md). |
| "Now it has started normally and tries whether that works" | That comes after such a problem. Leave the frame plugged in for a few minutes. When the message is gone, it works again. If it comes back, ask for help where you got the page. |
| "The frame may still be waiting for the computer, and then its button does nothing" | An update of this frame was cut off. Plug it in again, and click "Connect frame": the page looks for it, and lets it start again. |
| Upright photos stand on their heads | Settings → "Upright photos" → choose the other side, then send the same photos again. The page finds the old ones on the frame and asks: click "Replace". It only knows a photo again if its crop and its look are the same as before. The new ones take the places of the old ones, and a new round begins: photos that you have seen lately can come again soon. An old one that is left is marked under "On the frame", "Stands on its head, if the setting for upright photos is right": delete it there. |
| "Which side of the frame is up?" | The upright photos on the frame were made for another side than the one that is chosen on this computer, or some for one side and some for the other. Or a side was chosen while no frame was connected, and it is not the one that was chosen for this frame before. Look at the frame as it stands now: if you laid it down so that wide photos are the right way up, would the side that is up now be on the right or on the left? |
| Colours look pale or dark | Click the photo in the list and use the sliders. The screen has only four colours. |

## New software for the frame
Open the new `picpak.html`, connect the frame, go to "Software" and click "Update now". It takes about a minute. An update writes only the software, not your photos and
settings. Do it with a **charged battery** and leave the frame plugged in.
Then delete the old `picpak.html`: pages before version 1.4 do not notice that a frame has a newer version than they have, and offer their old one as an update. If somebody clicks on that, photos that were deleted can come back, and the
settings can be lost.

If there is no "Update now", the page says why. Most often the original software is still on the frame, next to Shoebox, as a reserve. The first update takes its place, so the installer page has to check
your copy of it first: [Updating Shoebox](INSTALL.md#updating-shoebox).

**How do you know that it worked?** Only when the page says "Updated", or "The new version runs on the frame …" if there is something else that you should look at. The frame has then started with the new version and found it in order. If the new version does not
work on your frame, the frame goes back to the previous one by itself, and the page says that too.

| What you see | What to do |
|---|---|
| "Nothing was changed" | The page was in doubt, says why, and has not touched the software of the frame. Let the frame start, wait a minute and try once more. |
| "The update was not finished" | The frame still works: with the version it had, or with the new one if only the very last step was missing. Plug it in, press its button once and click "Connect frame". The page says which one it has. If it is the old one, update again. |
| "The update could not begin in time" | Nothing was changed. For an update the frame has to hold still, and it does that only for a short time. So wait until its picture stands still, click "Update now" again, and leave the page in front of all other tabs and windows until the update is done. Does the page also complain about the screen of the frame, or about a photo? Then do first what it says there. |
| "The new version did not work on the frame …, so it went back to the one it had before" | Was the frame unplugged too early? Then try the update once more. If it goes back again, leave it with the version that it has. From version 1.5 on a new version usually only stays if all three places where the frame keeps its settings are in order. If the page says that not all of them are in order, try the update again another day. |
| "… has not been seen again yet …", or "The frame has a new version of Shoebox and has not finished checking it" | It is not certain yet that the new version works. Leave the frame plugged in, press its button once and click "Connect frame". The page says how it ended as soon as the frame knows. If you have closed the page meanwhile, "Software" shows which version runs. |
