# Making a release

For whoever maintains the project. `ACCOUNT` and `REPOSITORY` stand for the names on GitHub; they are written into no file of the project, so that a copy of it works under any name.
No script here sends anything anywhere: every command that does is written out below, for you to type.

## 1. The public copy
What is published is a copy that `tools/public_copy.sh` makes of the **working repository**: files of its last commit, as one commit without any history, and later one more commit for each release. The working repository itself stays
private. The tests against older versions (`tests/on_old_code.sh`) need its history; in a copy they say "NOT RUN".

```
tools/public_copy.sh ~/shoebox            # a new folder with one commit
cd ~/shoebox && git show --stat | less    # which files; and open every picture in docs/ once: no program can see what a picture shows
```
Two lists say what becomes of each file: the one in the script names what may be published, `tools/not_public.txt` what stays (and stays itself). The script says what it has left out. And it stops, and leaves nothing behind, if
- a file is in neither list, or in both. So nothing new is ever published without a word: somebody has to put it into one of them;
- there are changes that nobody has committed;
- `tools/privacy_check.py` finds anything in the copy, for which there are no exceptions here: the address of a real device, a flash image or a part of one, the name of a frame, a picture with the notes of a camera or one that nobody has put on the list, e-mail
  addresses, home folders. The address of the test frame is looked for in every form, so `test-frame.local` has to be there (`DEVELOPER.md`, "The test frame"). On a computer that has no test frame: `tools/public_copy.sh --no-test-frame ~/shoebox`;
- a document points to a file that is not in the copy.

**The first time:** on github.com New repository → a name → Public → without README, .gitignore and licence → Create. Take a new one, never one that the working repository was pushed to: GitHub shows old commits to everybody who has their number,
also after a forced push. What goes into it comes with the first release (section 3).

**Every push to it comes from such a copy,** never from the working repository: with a branch or a tag of that goes its history. So each command below that sends something names the folder of the copy (`git -C`). Leave that in: if the copy was refused, there is
no such folder, and the command does nothing, wherever you are.

The commit is by "Shoebox <shoebox@localhost>", which is nobody. If it shall have your name: `GIT_AUTHOR_NAME="..." GIT_AUTHOR_EMAIL="..." tools/public_copy.sh ~/shoebox` (GitHub gives everybody an address for this that
says nothing: Settings → Emails).

## 2. Checklist for every release
In the working repository. Each step has passed only if it says so itself.

| | Step | Passed if |
|---|---|---|
| 1 | **Version:** the number in `fw/version.txt`, and a paragraph for it in README.md, "Versions" (it becomes the text of the release). A number that was released once is never used again | |
| 2 | **Program:** `fw/build.sh`, then `fw/build.sh compare`, then `python3 tools/make_notices.py check` | "two independent clean builds are identical to prebuilt/" |
| 3 | **Pages:** `node web/build.mjs`, twice | the same two checksums each time |
| 4 | **Commit.** After this nothing outside of `docs/` changes any more. If it does: back to 2 | `git status` is empty |
| 5 | **Tests without a frame:** `tests/all.sh docs/evidence/fix5` | "EVERYTHING WITHOUT A FRAME PASSED" |
| 6 | **The short check on the real frame,** once: `tests/frame_back.sh`. Needs the file `test-frame.local` (`DEVELOPER.md`, "The test frame"). The owner's photos are saved first and stay on it. For one step, one sleep and one waking up without the cable, somebody has to be at the frame. The script says what to do, waits five minutes for them (`WAIT=` seconds), and goes on without them if nobody comes. Then this step is done later, alone: `tests/frame_back.sh unplugged`. Nothing else runs on that frame: it is not there to be worn out | "ALL STEPS PASSED", without "BUT ONE WAS NOT RUN" |
| 7 | **By hand,** what no program can see: both files from a download folder on a Windows computer, in Chrome and in Edge; one frame from the original software to Shoebox, photos, update, and back (`INSTALL.md`); the button with the cable unplugged; colours and which way is up | a person says so |
| 8 | **The list of the logs:** `tools/evidence.py list`, commit `docs/evidence`, `tools/evidence.py check` | "all there, unchanged and passed". A line with "NOT RUN" before it says that nobody was at the frame in step 6 |
| 9 | **Privacy:** `tools/privacy_check.py --known-frame`. And look at every new picture yourself | "0 of them with something that does not belong there" |
| 10 | **Is it ready?** The note "Not ready to install yet" at the top of README.md goes only when 1 to 9 have passed **and** an independent review of this very version has said yes. Until then every release is a pre-release | |
| 11 | **The files:** `tools/release.sh` | "ready in dist/", or "as a version for testing" |

`dist/` then holds `install.html`, `picpak.html`, `SHA256SUMS` and `RELEASE_NOTES.md`. The script checks 1, 3, 4, 8 and 9 again and stops if one of them is not so.

## 3. Publishing it
First the files, as one commit on top of what is public already. (The very first time, when the repository on GitHub is still empty: without the lines with `fetch`, `reset` and `commit`.)
```
tools/public_copy.sh ~/shoebox-1.5.0
git -C ~/shoebox-1.5.0 remote add origin git@github.com:ACCOUNT/REPOSITORY.git
git -C ~/shoebox-1.5.0 fetch origin main
git -C ~/shoebox-1.5.0 reset --soft origin/main
git -C ~/shoebox-1.5.0 -c user.name="Shoebox" -c user.email="shoebox@localhost" commit -m "Shoebox 1.5.0"
git -C ~/shoebox-1.5.0 -c user.name="Shoebox" -c user.email="shoebox@localhost" tag -a v1.5.0 -m "Shoebox 1.5.0"
git -C ~/shoebox-1.5.0 push --atomic origin HEAD:main v1.5.0
```
Then the release, with the files from `dist/` in the working repository. On github.com: Releases → Draft a new release → the tag `v1.5.0` → title "Shoebox 1.5.0" → the text of `RELEASE_NOTES.md` → attach
**`install.html`, `picpak.html` and `SHA256SUMS`** → "Set as a pre-release" as long as the note in the README is there, else "Set as the latest release" → Publish. The same with GitHub's own program:
```
gh release create v1.5.0 dist/install.html dist/picpak.html dist/SHA256SUMS --repo ACCOUNT/REPOSITORY --title "Shoebox 1.5.0" --notes-file dist/RELEASE_NOTES.md --prerelease
```
(`--prerelease` as long as the note is there.) The links in README.md and `INSTALL.md` (`../../releases/latest`) lead to the latest release that is not a pre-release. So nobody gets a version for testing by accident.

## 4. GitHub Pages (if wanted)
Then nobody has to download a file: the pages open from an address. They are the same two files.

- **Which folder:** Settings → Pages → Source "Deploy from a branch" → branch `release`, folder `/ (root)` → Save; tick "Enforce HTTPS" (browsers let a page speak to a USB device only with https). The branch `release` moves with each
  release and never in between, so nobody gets half-finished work: `git -C ~/shoebox-1.5.0 push origin v1.5.0^{commit}:refs/heads/release`. The empty file `.nojekyll` tells GitHub to hand out the files as they are.
- **What the address looks like:** `https://ACCOUNT.github.io/REPOSITORY/web/install.html`, and `picpak.html` beside it. Write the first one under "About" → Website, at the top right of the project's page: README.md sends people there.
- **The pages still make no requests:** what forbids it (the Content Security Policy) is written in the files themselves. `tests/all.sh` opens both from a web server and counts: one request, for the page itself. To see it on the real
  address: F12 → Network → reload → exactly one line. GitHub sees that somebody has opened the page, as every web server does; photos and copies of a frame stay on the computer.

## 5. Afterwards
- In a private window: open README.md on GitHub and follow its links; download both files, and compare: `sha256sum -c SHA256SUMS`.
- With Pages, after some ten minutes: `curl -s https://ACCOUNT.github.io/REPOSITORY/web/install.html | sha256sum` is the first line of `SHA256SUMS`.
- If something is wrong with a release: mark it as a pre-release at once (then "latest" points to the one before), set the branch `release` back to the version before (`git -C ~/shoebox-1.5.0 push --force origin vNUMBER^{commit}:refs/heads/release`), and make a new one with
  a new number. A file that was released is never replaced.
