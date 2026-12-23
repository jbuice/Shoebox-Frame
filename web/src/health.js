// SPDX-License-Identifier: MIT
// How is the frame? What it says about itself (INFO), in the words of the people who own it. This is the only place that judges it: whatever the page says
// about the frame, and above all that something has worked, asks here first. Nothing here concludes from an answer that photos are safe.
export const plural = (n, w) => `${n} ${w}${n === 1 ? '' : 's'}`;

export const LOST = 'The list of photos on the frame is damaged. To be safe, the frame shows no other photo and changes nothing. Unplug it, plug it in again and press its button once. If this message stays, "Delete all" on the page "On the frame" starts over with an empty frame. The originals are on your computer: send them again after that.';
export const UNREADABLE = 'The photo memory of the frame cannot be read at the moment. Nothing is deleted because of that, and nothing will be written to it. Unplug the frame, plug it in again and press its button once.';
export const CHECKING = 'The frame has new software and has not finished checking it. Please wait a minute.';
export const SAFE = 'The frame had a problem several times in a row and started in safe mode. There it shows no other photo and does not touch its photos. Open the Software page, click "Check the frame", then "Update now".';
const HELP = 'If this message comes back, ask the person who gave you the frame.';

/** The photos on it can be read and listed. */
export const works = i => !i.safe_mode && i.store !== 'error';
/** Nothing on it may be changed before its new software has proven itself. Version 1.0 does not say. */
export const settled = i => (i.update ?? 'confirmed') === 'confirmed';

/** Everything that is wrong with the frame, the worst first, each with what to do about it. Only if this is empty may anything be called a success. */
export function troubles(i) {
  if (i.safe_mode) return [SAFE];
  const n = Math.max(i.unreadable ?? 0, i.damaged ?? 0), them = n === 1 ? 'it' : 'them'; return [
    i.lost ? LOST : i.store === 'error' && UNREADABLE,
    !settled(i) && CHECKING,
    i.settings_ok === false && 'The settings of the frame cannot be read or saved, so it may use the usual ones. You can reset them on the Settings page.',
    n > 0 && `The frame cannot read ${plural(n, 'photo')} in its memory and leaves ${them} out. Open "On the frame": what is marked as damaged there has to be deleted and sent again. If nothing is marked, there is nothing to do.`,
    i.stuck >= 3 ? 'The screen of the frame has not answered several times. The frame now draws only when you ask for it: press its button once, or click "Show next photo". ' + HELP
      : (i.stuck > 0 || (i.panel?.ever && !i.panel.ok)) && 'The screen of the frame did not finish its last picture. The frame tries it again by itself.',
    i.crashes > 0 && 'The frame had a problem a short while ago and started again by itself. Leave it plugged in for a few minutes. ' + HELP,
    i.sleep?.arm_fails > 0 && 'The last time the frame went to sleep, it could not switch on its button or its alarm clock. It may react late, or need more battery. ' + HELP,
    i.battery_locked && 'The battery of the frame was nearly empty, so the frame had stopped changing its photo. Leave it plugged in for a few hours.' ].filter(Boolean);
}

/** What its memory still holds beside the photos in the list, or ''. An empty list alone does not mean that everything is erased. */
export function leftover(i) {
  return i.erasing ? `The frame is still erasing deleted photos from its memory (${i.erasing} to go). Leave it plugged in: the page "On the frame" shows when that is done.`
    : i.foreign ? 'The memory of the frame still holds old data that belongs to no photo in the list, for example photos from its original software. It does no harm. "Delete all" erases it, together with the photos in the list.'
    : i.foreign === undefined ? 'This version of the frame software cannot say whether old data is left in its memory. The newest version can: see the Software page.' : '';
}
/** Only then no picture is left in its memory, and only the frame itself can say so. */
export const clean = i => works(i) && i.photos === 0 && i.erasing === 0 && i.foreign === 0 && i.damaged === 0;
/** The question before "Delete all". It is also the way to get rid of what is left when the list is empty, and of a damaged list. */
export function everything(i, name) {
  const all = i.lost ? `The list of photos on ${name} is damaged and cannot be repaired here. Everything in its photo memory will be erased. Then you can send your photos again.`
    : i.photos ? `${i.photos === 1 ? 'The photo' : `All ${i.photos} photos`} on ${name} will be deleted${i.foreign ? ', together with the old data that is still in its memory, for example photos from its original software' : ''}.`
    : `The list of ${name} is empty${i.foreign ? ', but its memory still holds old data, for example photos from its original software. All of it will be erased.' : clean(i) ? ', and the frame says that no picture is left in its memory. It will go through all of it once more.' : '. Whatever is left in its photo memory will be erased.'}`;
  return { title: i.lost ? 'Start over with an empty frame?' : i.photos ? 'Delete all photos?' : 'Erase the photo memory?', yes: i.photos || i.lost ? 'Delete all' : 'Erase', text: all + ' This cannot be undone. The picture on the screen stays until the frame has drawn the next one.' };
}
/** What is on its screen although it was deleted, or ''. Only a completed drawing changes the screen. */
export const ghost = i => !i.replacing ? '' : i.busy ? 'A deleted photo is being replaced on the screen now. That takes about 20 seconds.'
  : i.stuck >= 3 ? 'A deleted photo may still be on the screen. Click "Show next photo" to replace it.' : 'A deleted photo may still be on the screen, until the frame has drawn the next picture. Leave it plugged in until then.';
/** Not wrong, but good to know. */
export const low = i => (i.battery_low && !i.battery_locked ? 'The battery of the frame is low: leave it plugged in for a few hours.' : '');
