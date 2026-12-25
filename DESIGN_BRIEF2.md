# Shoebox look, take 2: modern, "very Apple-like" (J.T., 2026-12-24)

J.T. on the warm-keepsake mockups: "Regardless of the colors, this looks very web 1.0. Can we get a more modern,
very apple like look?" Warm keepsake is dropped. Name stays Shoebox, tagline "Your photos. Your frame. No cloud."

## Target feel
Think apple.com product pages, iOS Settings and the Photos app: calm, spacious, confident, nothing decorative.
- **Type:** system stack first: `-apple-system, BlinkMacSystemFont, "SF Pro Text", "Segoe UI Variable Text",
  "Segoe UI", Inter, system-ui, sans-serif` (most users are on Windows; it must look good in Segoe UI Variable).
  You may embed Inter (OFL) as the fallback if it helps Windows look right; no network. Big bold headings
  (tight letter-spacing), quiet 15-17 px body, gray secondary text.
- **Colour:** white and #F5F5F7 backgrounds, near-black text #1D1D1F, gray #6E6E73. ONE accent. Build Apple blue
  #0071E3 as the default and show a second option (a warm accent, e.g. a soft coral or deep orange) in
  mockups/accent_options.png. Errors stay clearly red and must not look like the accent.
- **Surfaces:** cards with large radius (16-20 px), very soft shadows or hairline borders, generous padding.
  Settings as iOS-style inset grouped lists with toggle switches and segmented controls where the control is
  already a choice (rotation Off/1h/2h/4h/6h/Daily is a perfect segmented control). Tabs as a segmented control.
- **Header:** sticky, translucent frosted (backdrop-filter blur) with a simple, clean Shoebox glyph (single-weight
  line icon, not an illustration).
- **Buttons:** pill-shaped, filled accent for the one primary action per screen, tinted or plain text for others.
- **Photos:** clean grid, rounded corners, no tilt, no borders, no paper texture. The crop editor stays exact.
- **Motion:** subtle 150-250 ms transitions on hover, press, sheets; respect prefers-reduced-motion.
- **Dark mode** via prefers-color-scheme (Apple-style true dark: #000/#1C1C1E cards). Nice to have, do it if clean.
- Progress and "don't unplug" moments: big, calm, clear, a real progress ring or bar.

## Rules
- Behaviour, data, protocol and every test stay the same. Spacing, grouping and visual hierarchy may change (that is
  the point), but every control, label meaning and step order stays, and nothing gets hidden. All unit, offline and
  simulated-frame browser tests must still pass.
- Style the photo page AND the installer page (web/src/install.html) if present.
- Single-file offline pages; no request to any other host.
- Accessibility: contrast AA, visible focus rings, hit targets at least 44 px.

## J.T. DECISION 2026-12-24 ~19:30Z: "This looks fantastic. Book it."
Apple look approved with Avery's picks: accent Apple blue #0071E3; "Do not unplug" box amber (calm but unmissable);
destructive "Delete" buttons red; system font (Segoe UI on Windows), no embedded Inter. Apply branch apple-look onto
the real page AFTER the safety loop gets Astra's GO, then Astra checks looks-only, then retake docs/screenshots.
