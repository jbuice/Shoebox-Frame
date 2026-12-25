// SPDX-License-Identifier: MIT
// How is the frame? What it says about itself (INFO), in the words of the people who own it. This is the only place that judges it: whatever the page says
// about the frame, and above all that something has worked, asks here first. Nothing here concludes from an answer that photos are safe.
export const plural = (n, w) => `${n} ${w}${n === 1 ? '' : 's'}`;

/** Whatever this page does not do: installing, going back, a frame that does not start. The page makes a link of the file's name. */
export const INSTALLER = 'install.html. That file lies in the same place where you got this page.';
const HELP = 'If this message comes back, ask for help where you got this page.';
export const LOST = 'The list of photos on the frame is damaged or cannot be read now. Nothing is deleted because of that: the frame shows no other photo, writes nothing to its photo memory, and goes on trying. Unplug it, wait a minute, plug it in again, press its button once and connect it again. Only if this message is still there after that: "Delete all" on the page "On the frame" starts over with an empty frame. Everything in its photo memory is erased then, and you have to send your photos again.';
export const UNREADABLE = 'The photo memory of the frame cannot be read at the moment. Nothing is deleted because of that, and nothing will be written to it. Unplug the frame, wait a minute, plug it in again and press its button once.';
export const CHECKING = 'The frame has a new version of Shoebox and has not finished checking it. Please wait a minute.';
const STOPPED = 'The frame had a problem several times in a row and has started in safe mode. There it shows no other photo and does not touch its photos. Unplug it, wait a minute, plug it in again and press its button once: then it tries again.', RETURNS = `If safe mode comes back, open ${INSTALLER}`;
export const SAFE = `${STOPPED} ${RETURNS}`;
/** After a row of crashes. Since version 1.5 the frame then tries a normal start by itself now and then (again_s: in so many seconds; -1 = there is no such row). But not at a computer: there it stays in safe mode, and this page never sees it anywhere else.
 *  So whoever leaves it plugged in and waits, waits for nothing. A press of its button, after it has slept, brings that start at once, and is answered in a way of its own. */
const minutes = s => (s < 90 ? 'about a minute' : s < 5400 ? `about ${Math.round(s / 60)} minutes` : `about ${Math.round(s / 3600)} hours`);
export const safeMode = i => (i?.again_s >= 0 ? `${STOPPED} If its light flashes five times after that press, that is how it should be. As long as the frame is plugged into a computer, it does not try that by itself. Without a computer it does${i.again_s ? `, in ${minutes(i.again_s)}` : ''}. ${RETURNS}` : SAFE);
const NEW = 'The frame is getting ready for its first photos. Please wait a few seconds.';
const UNKNOWN = 'The settings of the frame cannot be read now, so nobody knows them. The Settings page says what to do.';
const WAITS = 'The frame cannot read the photo that comes next. It does not leave it out, but waits with the next photo because of it. Open "On the frame": the photo is marked there. Delete it, and send it again if you want to keep it.';

/** The photos on it can be read and listed. */
export const works = i => !i.safe_mode && (i.store ?? 'ok') === 'ok';
/** Nothing on it may be changed before its new software has proven itself. Version 1.0 does not say. */
export const settled = i => (i.update ?? 'confirmed') === 'confirmed';
/** Its settings are known. If not, whatever stands in their place is not what the owner has chosen. */
export const knows = i => i.settings_ok !== false;
/** It takes new photos now. Since version 1.4 it does not as long as nobody knows its settings. */
export const takes = i => works(i) && settled(i) && (knows(i) || i.settings_gen === undefined);

/** The frame cannot read its photo memory, and does not say that its list is lost. That may pass. But for a list of which too many places are worn out it does not (docs/DESIGN.md, section 10), and then "Delete all" is the only way out here, too: from version 1.3 on the
 *  program starts over with an empty list, whatever is there (cmd_clear in fw/main/commands.c). 1.2 refuses that, and so does a version on trial or in safe mode. And as long as nobody knows the settings the frame cannot tell a lost list from another fault: they come first. */
const startsOver = i => i.store === 'error' && i.lost === false && !i.safe_mode && settled(i) && knows(i);
/** May "Delete all" be clicked? For a memory that cannot be read not while the frame draws: such a fault may come from just that, and pass with it. */
export const clears = i => works(i) || !!i.lost || (startsOver(i) && !i.busy);
const unread = i => (startsOver(i) ? `${UNREADABLE} If this message is still there after that, try it once more on another day. Only if that does not help either: ${LOST.slice(LOST.indexOf('"Delete all"'))}` : UNREADABLE);

/** Everything that is wrong with the frame, the worst first, each with what to do about it. Only if this is empty may anything be called a success. */
export function troubles(i) {
  if (i.safe_mode) return [safeMode(i)];
  const n = Math.max(i.unreadable ?? 0, i.damaged ?? 0); return [
    i.lost ? LOST : i.store === 'error' && unread(i),
    !settled(i) ? CHECKING : i.store === 'new' && NEW,
    !knows(i) && UNKNOWN + (i.settings_gen === undefined ? '' : ' Until they can be read, the frame takes no new photos.'),
    i.blocked > 0 && WAITS,
    n > (i.blocked > 0 ? 1 : 0) && `The frame cannot read ${plural(n, 'photo')} in its memory. Open "On the frame": what is marked as damaged there has to be deleted and sent again. If nothing is marked, there is nothing to do.`,
    i.stuck >= 3 ? `The screen of the frame has not answered several times. ${i.again_s === undefined ? 'The frame now' : 'As long as the frame is plugged into a computer, it'} draws only when you ask for it: press its button once, or click "Show next photo". ${i.again_s === undefined ? '' : 'Without a computer it also tries that by itself, but only once a day. '}` + HELP      // (since version 1.5; the older ones never draw by themselves then)
      : (i.stuck > 0 || (i.panel?.ever && !i.panel.ok)) && 'The screen of the frame did not finish its last picture. The frame tries it again by itself.',
    i.crashes >= 3 ? `The frame had a problem several times in a row. Now it has started normally and tries whether that works. Leave it plugged in for a few minutes. ${HELP}`      // (a press after a row of crashes leaves 3 of them on the count, guard_core.h; it is over when the frame has run for two minutes at a computer)
      : i.crashes > 0 && 'The frame had a problem a short while ago and started again by itself. Leave it plugged in for a few minutes. ' + HELP,
    i.sleep?.arm_fails > 0 && 'The last time the frame went to sleep, it could not switch on its button or its alarm clock. It may react late, or need more battery. ' + HELP,
    i.battery_locked && 'The battery of the frame was nearly empty, so the frame had stopped changing its photo. Leave it plugged in for a few hours.' ].filter(Boolean);
}

/** What its memory still holds beside the photos in the list, or ''. An empty list alone does not mean that everything is erased. */
export function leftover(i) {
  return i.erasing ? `The frame is still erasing deleted photos from its memory (${i.erasing} to go). Leave it plugged in: the page "On the frame" shows when that is done.`
    : i.foreign ? 'The part of the memory that Shoebox uses still holds old data that belongs to no photo in the list, for example photos from its original software. It does no harm. "Delete all" erases it, together with the photos in the list.'
    : i.foreign === undefined ? 'This version of Shoebox cannot say whether old data is left in the part of the memory that it uses. The newest version can: see the Software page.' : '';
}
/** Only then no picture is left in the part of its memory that Shoebox uses, and only the frame itself can say so. There may be more memory in it, where the original software can have put pictures if there were very many. Nothing of ours reaches
 *  that, so the pages never say that no picture is left in the frame. */
export const clean = i => works(i) && i.photos === 0 && i.erasing === 0 && i.foreign === 0 && i.damaged === 0;
/** The question before "Delete all". It is also the way to get rid of what is left when the list is empty, and the last way out if the list is lost or cannot be read. Then it says first that this may pass: whoever goes on loses photos that perhaps would have been there again tomorrow. */
export function everything(i, name) {
  const anew = !works(i), on = 'If you go on here, everything in its photo memory is erased, and you have to send your photos again.', all = i.lost ? `The list of photos on ${name} is damaged or cannot be read now. Have you unplugged the frame, waited a minute, plugged it in again and pressed its button? If it can read the list then, all photos are there again. ${on}`
    : anew ? `The photo memory of ${name} cannot be read at the moment. That may pass, and then all photos are there again. So first unplug the frame, wait a minute, plug it in again and press its button. If that does not help, try it once more on another day. ${on}`
    : i.photos ? `${i.photos === 1 ? 'The photo' : `All ${i.photos} photos`} on ${name} will be deleted${i.foreign ? ', together with the old data that is still in the part of its memory that Shoebox uses, for example photos from its original software' : ''}.`
    : `The list of ${name} is empty${i.foreign ? ', but the part of its memory that Shoebox uses still holds old data, for example photos from its original software. All of it will be erased.' : clean(i) ? ', and the frame says that no picture is left in the part of its memory that Shoebox uses. It will go through all of it once more.' : '. Whatever is left in its photo memory will be erased.'}`;
  return { title: anew ? 'Start over with an empty frame?' : i.photos ? 'Delete all photos?' : 'Erase the photo memory?', yes: i.photos || anew ? 'Delete all' : 'Erase', text: all + ' This cannot be undone. The picture on the screen stays until the frame has drawn the next one.' };
}
/** What is on its screen although it was deleted, or ''. Only a completed drawing changes the screen. */
export const ghost = i => !i.replacing ? '' : i.busy ? 'A deleted photo is being replaced on the screen now. That takes about 20 seconds.'
  : i.stuck >= 3 ? 'A deleted photo may still be on the screen. Click "Show next photo" to replace it.' : 'A deleted photo may still be on the screen, until the frame has drawn the next picture. Leave it plugged in until then.';
/** The settings lie in three places, and since version 1.5 the frame says how many of them are in order. With two everything works, so this is no complaint. But a new version only stays if it can use them all: it erases and writes one, and the others have to be in order. */
export function places(i) {
  const n = 3 - (i.settings_places ?? 3); return !knows(i) || n < 1 ? '' : `The frame keeps its settings in three places, and ${n === 1 ? 'one of them is' : n === 2 ? 'two of them are' : 'all of them are'} out of order just now. `
    + `${n === 1 ? 'Everything works all the same, and you do not have to do anything' : 'It still knows its settings, but perhaps it cannot take new ones now'}: the frame puts that right by itself if it can. Until then an update may fail. Then the frame goes back by itself to the version that it has now.`;
}
/** Not wrong, but good to know. */
export const low = i => (i.battery_low && !i.battery_locked ? 'The battery of the frame is low: leave it plugged in for a few hours.' : '');
