# Shoebox, take 2: the modern look

Mockups on branch `apple-look`. They are the real pages, built from `web/src`, with a simulated frame. No device was used.

**On a phone:** open the `phone_NN_name.jpg` files, one per screen, before on top and after below.

| File | What it shows |
|---|---|
| `phone_01` ... `phone_17` | before and after, one screen each |
| `side_by_side.png` | the same 17 screens, before left, after right |
| `accent_options.png` | the two accents next to each other |
| `dark_mode.png` | the look when the computer is set to dark |
| `font_options.png` | the letters of these pictures, and a stand-in for the letters on Windows |
| `before/`, `after/` | every screen of the photo page; in `installer/` 62 screens of the installer. Two more ("waits") are on the list of the picture script, but it does not reach them with the original page either |

## Please choose

1. **Accent.** A is Apple blue `#0071E3`, which is built in. B is a deep orange `#BF4800`. I recommend A: it cannot be mistaken for the red of an error, and it stays out of the way of the photos. B is warmer, but it is a neighbour of red. Changing it is two lines at the top of `web/src/style.css`.
2. **Letters on Windows.** The page uses the letters of the computer: San Francisco on a Mac, Segoe UI on Windows. The pictures here are drawn with Inter, before and after alike, because neither of the two is on this computer. So on Windows the letters will look a little different from these pictures. If you want exactly these letters everywhere, Inter can be built into the pages (it is free; I expect well under 100 KB for each page). I would stay with the letters of the computer.
3. **"Do not unplug the frame" in the installer.** It was a yellow box with a black border. Now it is large, but calm and gray, below the ring (`phone_16`). If that is too quiet for the one moment when it matters, a soft yellow behind it is a small change.
4. **"Delete" in a question** has the blue of every main button (`phone_11`). Apple would make it red. That needs a small change in the script, so I left it.

## What changed

- **On top:** a frosted bar that stays there, with a line drawing of a shoebox, the tabs as one segmented control, and the state of the frame.
- **Add photos:** the tagline as the headline. The drop area is large while the list is empty, and one slim row as soon as there are photos.
- **Photos:** larger, three in a row instead of four, round corners, no borders. The one on the screen of the frame has a ring in the accent. More photos means more scrolling than before.
- **Crop and adjust:** the picture and the edge of the case are exactly as before. The controls are in groups next to it.
- **Settings:** groups as on an iPhone, with switches. "Show the next photo by itself" is one row: Off, 1h, 2h, 4h, 6h, Daily.
- **Progress:** a ring with the percentage for updates and in the installer, a wide bar while photos are sent.
- **Buttons:** pills. One filled button for the next step, all others tinted or plain. "Connect frame" is tinted for that reason.
- **Installer:** the same look, numbered steps on top, numbered instructions, line drawings.
- **Dark mode**, and no movement for people who have switched that off.

## Words

The pages were already called Shoebox. New is the tagline "Your photos. Your frame. No cloud." on the start screen of both pages. The choices for the next photo are shorter ("Every 2 hours" is now "2h"); screen readers still get the long form. The explanation of "Off" and the time for "Daily" are right below. All other words, controls and their order are the same. The file is still called `picpak.html`, because the guides and the installer name it.

## Colours and fonts

| | Light | Dark |
|---|---|---|
| Background, cards | `#F5F5F7`, `#FFFFFF` | `#000000`, `#1C1C1E` |
| Text, second text | `#1D1D1F`, `#6E6E73` | `#F5F5F7`, `#A1A1A6` |
| Accent A: buttons, text | `#0071E3`, `#005FBF` | `#0071E3`, `#6BB5FF` |
| Accent B: buttons, text | `#BF4800`, `#A84000` | `#BF4800`, `#FF9F5A` |
| Error | `#C9000F` on `#FFEFEE` | `#FF6961` on `#3A1A1A` |
| Done | `#1D7A35` | `#30D158` |

The accent has a second, darker tone for text, because `#0071E3` is too light for small text on gray (AA). The pairs of text and background used here were calculated and have at least 4.5 : 1; what is switched off is paler, as usual. Everything that can be clicked on the photo page is at least 44 px high and wide, measured at widths of 1280, 820 and 390 px.

Fonts: `-apple-system, BlinkMacSystemFont, "SF Pro Text", "Segoe UI Variable Text", "Segoe UI", Inter, system-ui, sans-serif`. Nothing is embedded, and nothing is loaded from anywhere.

## Beyond the style sheet

- `web/picpak.html` is built and in the branch. `web/install.html` is not in git, as before: `node web/build.mjs` makes it.
- `ui.js` and `install.js`: each hands its progress to the ring as well. Nothing else in the scripts was changed.
- `web/test/browser/common.mjs` and `shots.mjs`: options for pictures (size, dark, no movement), and a window as high as the page.
- The pictures in `docs/` still show the old look.

## Tests

- **Unit tests:** all pass.
- **Browser tests, with a simulated frame and without one:** 204 of 216 passed in the full run.
  - **11 fail on the original page too**, with the same message ("the heading does not have the focus", in `install_cuts.mjs`: update, again, back, repair). They need a look, but not because of this design.
  - **1 ("life 8.") crashed in the test itself**, when its browser window was closed too early on a busy computer. Run again alone, it passes with the new page and with the original one.

## Making the pictures again

`node web/build.mjs`, then `web/test/browser/shots.mjs`, `mockups/shots_more.mjs` and `web/test/browser/install/shots.mjs`, and `mockups/make.mjs` to put them together. `STILL=1` keeps everything still, `SCALE=2` doubles the size, `SCHEME=dark` is dark, `PAGE=` takes another file. The landscapes are drawn by a program; the portrait is `web/test/fixtures/face.png`.
