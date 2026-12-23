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
one. It flickers while it draws; that is normal.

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

After pressing, wait about 20 seconds: the screen is slow.

**Plugged into a computer**, the first press only wakes the frame and connects it; the photo stays. Every further press works as in the
table. If something presses on the button all the time (in a bag, for example), the frame ignores it after 10 seconds and sleeps on.

**No repeats:** the frame shows every photo once before it shows any photo again, whether you press the button or let it change by itself. With
"Mix the photos" each round has a new order. New photos are shown in the running round. If you change the order yourself, it starts again from the first photo.

## Photos on the frame
"On the frame" shows what is on it. You can show a photo right away, change the order, or delete photos. There is room for
about 400.

A deleted photo is erased from the frame's memory, not only hidden. If it was on the screen, the next photo takes its place. Normally that
takes about 20 seconds; if the battery is too low or the screen does not react, the old picture stays visible until the frame can draw again,
and the page says so. Keep the frame plugged in until the page no longer mentions deleted photos: after "Delete all" the erasing takes a few minutes.
If you unplug it earlier, the frame goes on a little whenever it wakes up. Copies of the original software that you saved earlier still contain the photos from back then.

![On the frame](images/frame.png)

## Settings
The frame can show the next photo by itself: every hour, every 2, 4 or 6 hours, or once a day at a time you choose. The clock
comes from your computer whenever you connect the frame. It can go wrong by a minute or so per day; connecting sets it right.
Summer and winter time are known for the next four years or so; after that, connect the frame once.

![Settings](images/settings.png)

## Battery
Charge the frame with its USB cable, from a computer or a phone charger. A small battery sign on the photo means: charge soon.
When the battery is nearly empty, the frame keeps the last photo and stops changing it until it is charged. The light blinks three
times if you press the button then.

## When something does not work

| What you see | What to do |
|---|---|
| The list is empty when connecting | Press the button on the frame once, with the cable plugged in, and try again. Some USB cables only charge: try another one. |
| "The frame does not answer" | Unplug it, plug it in again, press its button once. |
| "The photo memory cannot be read" | Nothing is deleted, and nothing can be changed meanwhile. Unplug the frame, plug it in again, press its button once. If it stays like this, do **not** install anything; ask the person who gave you the frame. |
| "The settings cannot be read" | Settings → "Reset the settings". The photos are not affected. |
| "In use by another window" | Close other windows with this page. |
| The computer was asleep | Press the button on the frame once. |
| Upright photos stand on their heads | Settings → "Upright photos" → choose the other side, then send them again. |
| Colours look pale or dark | Click the photo in the list and use the sliders. The screen has only four colours. |
| The page says that a frame is waiting for the computer | It waits in its loader and empties its battery. Plug it in, "Check the frame", then finish or click "Stop here, change nothing". |
| "The new version … has not been seen again yet" or "has not finished checking" | It is not certain that the update worked. Leave the frame plugged in, press its button once, click "Connect frame", and look on the Software page. |
| "Nobody can say …", "do not agree", "has not finished yet" on the Software page | The page is in doubt and has changed nothing. Let the frame start, wait a minute and try once more. If it stays like this, ask the person who gave you the frame. |
| "Safe mode" | Page "Software" → "Check the frame" → "Update now". Your photos stay. |

## New software for the frame
Open the new `picpak.html`, connect the frame, go to "Software", click "Check the frame", then "Update now". It takes about ten
seconds and your photos stay. Leave the frame plugged in meanwhile. If the cable comes out anyway, the frame starts with its old or
its new software and keeps the photos: plug it in, press its button once, and look on the Software page. If the new version does not work on
your frame, it goes back to the previous one by itself.

### A frame that still has its original software
1. Unplug it, hold the button, plug it in, let go after two seconds.
2. "Software" → **Check the frame**.
3. **Save a copy…** The page reads the whole memory (about 2 minutes), saves it, opens the saved file again and compares it. If your
   browser only offers a normal download, choose the downloaded file once more with "I already have the copy", so that it can be
   checked. Until then the page does not install anything.
4. Save a **second copy** in another place, for example on a USB stick, and tick the box that says so. After the first update of our software, this file is the only
   way back. Every frame has its own, and it contains the photos and settings that were on that frame, so keep it private.
5. **Install.** The question shows the address of the frame. The photos that were on the frame are lost.

If something interrupts step 5, the frame still starts with its original software: check it and install again, with the same copy.

### Back to the original software
"Software" → "Go back to the original software" → choose the copy of this frame. It takes 2 to 6 minutes; all photos on the frame are
lost. If it is interrupted, do it again with the same copy. If the frame does not react to the computer afterwards: unplug it, hold
the button, plug it in, let go after two seconds, and choose the copy again.
