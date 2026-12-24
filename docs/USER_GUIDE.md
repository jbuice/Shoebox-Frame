# Your photo frame

The frame shows your photos on a paper-like screen with four colours. It needs no internet, no app and no account.

**You need:** the frame, its USB cable, a computer with Google Chrome or Microsoft Edge, and the file `picpak.html`.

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

**5. Click "Send to the frame".** Each photo takes a second or so. The frame then needs about 20 seconds to draw the first
one. It flickers while it draws; that is normal. A photo that is on the frame already is not stored a second time.

**6. Unplug the cable.** Done. The photo stays on the screen even without power.

### Change the crop or the colours
Click a photo in the list.

![Crop](images/crop.png)

- **Drag** the photo to move it, use the **mouse wheel** or the slider to zoom.
- **Wide / Upright**: how the frame will stand. **Turn** turns the photo.
- **Whole photo** shows everything, with a border in the colour you choose.
- The sliders make it brighter, stronger or more colourful. Photos with bright light and clear colours look best.

## The button

| | |
|---|---|
| **Press briefly** | next photo (press three times quickly: three photos further; the two you skipped come later) |
| **Hold 2 seconds**, the light blinks once | previous photo |
| **Hold 5 seconds**, the light stays on | info page: battery, number of photos |

After pressing, wait about 20 seconds: the screen is slow. If the photo does not change and the light blinks instead:

| The light blinks | |
|---|---|
| **three times** | the battery is nearly empty: charge the frame |
| **twice** | the frame cannot read the photo that comes next. It tries again by itself; you need not do anything |
| **once** | there is no other photo to show. Or the button was pressed very often, about half an hour of drawing: to save the battery the frame then rests for some minutes |

**Plugged into a computer**, the first press only wakes the frame and connects it; the photo stays. Every further press works as in the
table. If something presses on the button all the time (in a bag, for example), the frame ignores it after 10 seconds and sleeps on.

**No repeats:** the frame shows every photo once before it shows any photo again, whether you press the button or let it change by itself. With
"Mix the photos" each round has a new order. New photos are shown in the running round. If you change the order yourself, it starts again from the first
photo (or from the second, if the first one is on the screen already); while the photos are mixed, the running round goes on.

You see a photo again early only if you ask for it (long press, "Show now"), or if the frame lost its power in the very moment in which a photo was finished.
If a photo cannot be read, it is not simply skipped: when it is the only one left in the round, the frame leaves the screen as it is and tries it again several times. (Only
if the screen has to change, because its photo was deleted, does an earlier one come back.) After an hour or so the frame gives up on it for this round, goes on, and tries
it once more at the end of every round. The page tells you about it.

## Photos on the frame
"On the frame" shows what is on it. You can show a photo right away, change the order, or delete photos. There is room for
about 400.

A deleted photo is erased from the frame's memory, not only hidden, and it does not come back. If it was on the screen, the next photo takes its place. Normally
that takes about 20 seconds; if the battery is too low or the screen does not react, the old picture stays visible until the frame can draw again,
and the page says so. Keep the frame plugged in until the page no longer mentions deleted photos: after "Delete all" the erasing takes a few minutes.
If you unplug it earlier, the frame goes on by itself, some 20 seconds every quarter of an hour. For a full frame that takes about two hours. It waits with this
while the battery is nearly empty.

**Before you give the frame to somebody else:** plug it in, click "Delete all" (also if the list is empty: the memory may still hold photos from the original
software), and wait until the page says that no picture is left in its memory. Copies of the original software that you saved earlier still contain the photos from back then.

![On the frame](images/frame.png)

## Settings
The frame can show the next photo by itself: every hour, every 2, 4 or 6 hours, or once a day at a time you choose. The clock
comes from your computer whenever you connect the frame. It can go wrong by a minute or two per day; connecting sets it right.
Summer and winter time are known for the next four years or so; after that, connect the frame once.

![Settings](images/settings.png)

## Battery
Charge the frame with its USB cable, from a computer or a phone charger. A small battery sign on the photo means: charge soon.
When the battery is nearly empty, the frame keeps the last photo and stops changing it until it is charged. The light blinks three
times if you press the button then.

If something goes wrong with the frame, it does not try for ever, because that would empty the battery: it waits longer and longer between the tries, a day at
most. If its screen does not answer three times in a row, it draws only when you press the button.

## When something does not work

| What you see | What to do |
|---|---|
| The list is empty when connecting | Press the button on the frame once, with the cable plugged in, and try again. Some USB cables only charge: try another one. |
| "The frame does not answer" | Unplug it, plug it in again, press its button once. |
| "The frame did not answer for a moment" | It answers again. Do once more what you had just clicked. |
| "The photo memory of the frame cannot be read at the moment" | Nothing is deleted because of that, and nothing can be changed meanwhile. Unplug the frame, plug it in again, press its button once. If it stays like this, do **not** install anything; ask the person who gave you the frame. |
| "The list of photos on the frame is damaged" | Unplug the frame, plug it in again, press its button once. If the message stays: "On the frame" → "Delete all", then send your photos again. The frame does not go back to an older list by itself, because photos that you have deleted would come back with it. |
| "The frame cannot read 1 photo in its memory" | Open "On the frame". Delete the photo that is marked as damaged there and send it again. If none is marked, there is nothing to do. |
| "The frame cannot read one of its photos, so it cannot say whether the photos marked here are on it already" | They were not sent, so that nothing is stored twice. Wait a minute, then click "Send" again. If the message comes back: "On the frame" → delete the photo that is marked as damaged, then click "Send" again. |
| "The screen of the frame has not answered several times" | Press the button on the frame once. If the message comes back, ask the person who gave you the frame. |
| "The frame could not save the settings" | The old ones stay as they are. Click "Save settings" once more. |
| "The settings of the frame cannot be read or saved" | Settings → "Reset the settings". The photos are not affected. |
| "The frame is in use by another window" | Close other windows with this page. |
| The computer was asleep | Press the button on the frame once. |
| Upright photos stand on their heads | Settings → "Upright photos" → choose the other side, then send them again. |
| Colours look pale or dark | Click the photo in the list and use the sliders. The screen has only four colours. |
| The page says that a frame is waiting for the computer, or was last seen waiting | It waits in its loader and empties its battery. Plug it in, "Check the frame", then finish or click "Stop here, change nothing". The line stays until the page has seen that the frame has started again. |
| "… has not been seen again yet" or "has not finished checking it" | It is not certain yet that the new software works. Leave the frame plugged in, press its button once and click "Connect frame". The page says how it ended as soon as the frame knows. If you have closed the page meanwhile, the Software page shows which version runs. |
| "Nothing was changed" on the Software page | The page is in doubt, says why, and has not touched the frame. Let the frame start, wait a minute and try once more. If it stays like this, ask the person who gave you the frame. |
| The page says that the frame started in "safe mode" | Page "Software" → "Check the frame" → "Update now". An update does not touch the photos. |

## New software for the frame
Open the new `picpak.html`, connect the frame, go to "Software", click "Check the frame", then "Update now". It takes about
half a minute. An update writes only the software, not your photos and settings. Do it with a **charged battery** and leave the frame plugged in.

**How do you know that it worked?** Only when the page says "Updated". The frame has then started with the new version and found it in order. If the new version does not
work on your frame, the frame goes back to the previous one by itself, and the page says that too.

If the cable comes out meanwhile, the frame starts with its old or its new software. Plug it in, press its button once, and look on the
Software page. Then update again if it still has the old one.

### A frame that still has its original software
1. Charge it. Unplug it, hold the button, plug it in, let go after two seconds.
2. "Software" → **Check the frame**.
3. **Save a copy…** The page reads the whole memory (about 2 minutes), saves it, opens the saved file again and compares it. If your
   browser only offers a normal download, choose the downloaded file once more with "I already have the copy", so that it can be
   checked. Until then the page does not install anything.
4. Save a **second copy** in another place, for example on a USB stick, and tick the box that says so. After the first update of our software, this file is the only
   way back. Every frame has its own, and it contains the photos and settings that were on that frame, so keep it private.
5. **Install.** The question shows the address of the frame. The photos that were on the frame are lost.

If something interrupts step 5, the original software is still there and starts again. Click "Check the frame" and install once more, **with the same copy**. If the very first
moment was interrupted, the page may speak of a **damaged note**: click "Remove the damaged note", save a new copy (step 3), then install.

### Back to the original software
"Software" → "Go back to the original software" → choose the copy of this frame. It takes 2 to 6 minutes; all photos on the frame are
lost.

If it is interrupted, do it again with the same copy: until the original software is complete, the frame keeps the program that worked before. If the frame does not
react to the computer afterwards: unplug it, hold the button, plug it in, let go after two seconds, and choose the copy again.

**If the page refuses**, it has changed nothing, and says why. It does that when it cannot tell for sure which program on the frame works, or whether this is the right copy. Do
not try other tools then; ask the person who gave you the frame. (For that person: `RESTORE.md` explains every refusal and what helps.)
