# Making a release

For whoever maintains the project. `ACCOUNT` and `REPOSITORY` stand for the names on GitHub; they are written into no file of the project, so that a copy of it works under any name.
No script here sends anything anywhere: every command that does is written out below, for you to type.

## 1. Before the project becomes public: what about its history? (once)
The files of today contain nothing of a real frame, of its owner or of the computer they were made on; `tools/privacy_check.py` sees to that. But git keeps every version of every file. In the history of the
**working repository** (the one with some hundred commits) there are things that are nobody else's business: two photos taken at the owner's home, the address (serial number) of the test frame in about a hundred files, the owner's briefs
and notes, and reports about versions that nobody should use any more. `git log --all --oneline -- 'docs/jt_photo_*'` lists the commits that brought the photos and took them out again; every commit between them still has them.

| | A. A clean copy in a new repository (recommended) | B. The working repository as it is |
|---|---|---|
| Others see | the files of today, as one commit; later one commit for each release | every version of every file since the first day, with all of that |
| The working repository | stays private, with its whole history. The tests against older versions (`tests/on_old_code.sh`) need it | is the public one |
| Can it be undone? | what is private stays private | no. What was public once is in other people's copies |

**A repository on GitHub that the working repository was pushed to** has all of that already (see for yourself: `git ls-tree -r --name-only github/main | grep jt_photo`, if the remote is called `github`). As long as it is private, only you see
it. For A do not make *that* one public, not even after new commits: GitHub shows old commits to everybody who has their number, also after a forced push. Make a new one, and keep the old one private or delete it. If it was public at some
time, delete it (Settings → General → Danger Zone).

Cleaning the history instead (`git filter-repo`) gives every commit a new number. Documents, logs and the tests against older versions name commits by number, and GitHub would still have the old ones. A does the same with less that can go wrong.

**A, the commands:**
```
tools/public_copy.sh ~/shoebox            # a new folder with one commit. It stops if the privacy check finds anything, or if a document points to a file that is left out
cd ~/shoebox && git show --stat | less    # which files; and open every picture in docs/ once: no program can see what a picture shows
```
On github.com: New repository → a name → Public → without README, .gitignore and licence → Create. Then:
```
git remote add origin git@github.com:ACCOUNT/REPOSITORY.git
git push -u origin main
```
The commit is by "Shoebox <shoebox@localhost>", which is nobody. If it shall have your name: `GIT_AUTHOR_NAME="..." GIT_AUTHOR_EMAIL="..." tools/public_copy.sh ~/shoebox` (GitHub gives everybody an address for this that
says nothing: Settings → Emails).

**B, the commands:** `git push github master:main`, then on github.com: the repository → Settings → General → Danger Zone → Change visibility → Public.

## 2. Checklist for every release
In the working repository. Each step has passed only if it says so itself.

| | Step | Passed if |
|---|---|---|
| 1 | **Version:** the number in `fw/version.txt`, and a paragraph for it in README.md, "Versions" (it becomes the text of the release). A number that was released once is never used again | |
| 2 | **Program:** `fw/build.sh`, then `fw/build.sh compare`, then `python3 tools/make_notices.py check` | "two independent clean builds are identical to prebuilt/" |
| 3 | **Pages:** `node web/build.mjs`, twice | the same two checksums each time |
| 4 | **Commit.** After this nothing outside of `docs/` changes any more. If it does: back to 2 | `git status` is empty |
| 5 | **Tests without a frame:** `tests/all.sh docs/evidence/fix4` | "EVERYTHING WITHOUT A FRAME PASSED" |
| 6 | **Tests on the real frame:** `fw/build.sh bench`, then `tests/frame_back.sh`. Needs the file `test-frame.local` (`DEVELOPER.md`, "The test frame"). It saves the owner's photos first and puts them back at the end | "ALL STEPS PASSED" |
| 7 | **By hand,** what no program can see: both files from a download folder on a Windows computer, in Chrome and in Edge; one frame from the original software to Shoebox, photos, update, and back (`INSTALL.md`); the button with the cable unplugged; colours and which way is up | a person says so |
| 8 | **The list of the logs:** `tools/evidence.py list`, commit `docs/evidence`, `tools/evidence.py check` | "all there, unchanged and passed" |
| 9 | **Privacy:** `tools/privacy_check.py`. And look at every new picture yourself | "0 of them with something that does not belong there" |
| 10 | **Is it ready?** The note "Not ready to install yet" at the top of README.md goes only when 1 to 9 have passed **and** an independent review of this very version has said yes. Until then every release is a pre-release | |
| 11 | **The files:** `tools/release.sh` | "ready in dist/", or "as a version for testing" |

`dist/` then holds `install.html`, `picpak.html`, `SHA256SUMS` and `RELEASE_NOTES.md`. The script checks 1, 3, 4, 8 and 9 again and stops if one of them is not so.

## 3. Publishing it
With a clean copy (A): first the files, as one commit on top of what is public already.
```
tools/public_copy.sh ~/shoebox-1.4.0 && cd ~/shoebox-1.4.0
git remote add origin git@github.com:ACCOUNT/REPOSITORY.git
git fetch origin main && git reset --soft origin/main                           # not if the repository on GitHub is still empty
git -c user.name="Shoebox" -c user.email="shoebox@localhost" commit -m "Shoebox 1.4.0"      # the same
git -c user.name="Shoebox" -c user.email="shoebox@localhost" tag -a v1.4.0 -m "Shoebox 1.4.0"
git push origin HEAD:main v1.4.0
```
Then the release, with the files from `dist/` in the working repository. On github.com: Releases → Draft a new release → the tag `v1.4.0` → title "Shoebox 1.4.0" → the text of `RELEASE_NOTES.md` → attach
**`install.html`, `picpak.html` and `SHA256SUMS`** → "Set as a pre-release" as long as the note in the README is there, else "Set as the latest release" → Publish. The same with GitHub's own program:
```
gh release create v1.4.0 dist/install.html dist/picpak.html dist/SHA256SUMS --repo ACCOUNT/REPOSITORY --title "Shoebox 1.4.0" --notes-file dist/RELEASE_NOTES.md --prerelease
```
(`--prerelease` as long as the note is there.) The links in README.md and `INSTALL.md` (`../../releases/latest`) lead to the latest release that is not a pre-release. So nobody gets a version for testing by accident.

## 4. GitHub Pages (if wanted)
Then nobody has to download a file: the pages open from an address. They are the same two files.

- **Which folder:** Settings → Pages → Source "Deploy from a branch" → branch `release`, folder `/ (root)` → Save; tick "Enforce HTTPS" (browsers let a page speak to a USB device only with https). The branch `release` moves with each
  release and never in between, so nobody gets half-finished work: `git push origin v1.4.0^{commit}:refs/heads/release`. The empty file `.nojekyll` tells GitHub to hand out the files as they are.
- **What the address looks like:** `https://ACCOUNT.github.io/REPOSITORY/web/install.html`, and `picpak.html` beside it. Write the first one under "About" → Website, at the top right of the project's page: README.md sends people there.
- **The pages still make no requests:** what forbids it (the Content Security Policy) is written in the files themselves. `tests/all.sh` opens both from a web server and counts: one request, for the page itself. To see it on the real
  address: F12 → Network → reload → exactly one line. GitHub sees that somebody has opened the page, as every web server does; photos and copies of a frame stay on the computer.

## 5. Afterwards
- In a private window: open README.md on GitHub and follow its links; download both files, and compare: `sha256sum -c SHA256SUMS`.
- With Pages, after some ten minutes: `curl -s https://ACCOUNT.github.io/REPOSITORY/web/install.html | sha256sum` is the first line of `SHA256SUMS`.
- If something is wrong with a release: mark it as a pre-release at once (then "latest" points to the one before), set the branch `release` back to the version before (`git push --force origin vNUMBER^{commit}:refs/heads/release`), and make a new one with
  a new number. A file that was released is never replaced.
