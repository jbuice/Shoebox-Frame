#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Reference data for the unit tests, made with independent programs (pillow, libheif, numpy).
usage: make_fixtures.py [ASTRONAUT.png]   (NASA portrait of Eileen Collins, public domain; copy in scikit-image)"""
import io, json, os, sys, zlib, hashlib, struct
import numpy as np
from PIL import Image, ImageDraw
import pillow_heif
pillow_heif.register_heif_opener()
D = os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixtures")

def scene(w, h):
    y, x = np.mgrid[0:h, 0:w]
    a = np.stack([x * 255 / (w - 1), y * 255 / (h - 1), 128 + 100 * np.sin(x / 40) * np.cos(y / 30)], -1).clip(0, 255).astype("u1")
    im = Image.fromarray(a); d = ImageDraw.Draw(im)
    d.rectangle([0, 0, w // 4, h // 4], fill=(255, 0, 0)); d.ellipse([w // 2, h // 2, w * 3 // 4, h * 3 // 4], fill=(255, 255, 255))
    return im

im = scene(320, 200)
ex = Image.Exif(); ex[0x0132] = "2020:01:02 03:04:05"; ex.get_ifd(0x8769)[0x9003] = "2024:12:24 18:30:15"
im.save(D + "/plain.heic", quality=85, exif=ex.tobytes())
ex2 = Image.Exif(); ex2[0x0112] = 6
im.save(D + "/turned.heic", quality=85, exif=ex2.tobytes())      # libheif turns this into a rotation property
im.save(D + "/dated.jpg", quality=80, exif=ex.tobytes())
im.save(D + "/turned.jpg", quality=90, exif=ex2.tobytes())
im.save(D + "/plain.webp", quality=80)
im.save(D + "/plain.png")
ref = {}
for n in ("plain", "turned"):
    r = Image.open(D + "/%s.heic" % n).convert("RGB")
    s = np.asarray(r.resize((r.width // 20, r.height // 20), Image.BOX))
    ref[n] = {"w": r.width, "h": r.height, "small": s.reshape(-1).tolist()}
json.dump(ref, open(D + "/heic_ref.json", "w"))
if len(sys.argv) > 1:
    Image.open(sys.argv[1]).convert("RGB").resize((320, 320), Image.LANCZOS).save(D + "/face.png", optimize=True)
raw = Image.open(D + "/face.png").convert("RGBA").tobytes(); open(D + "/face.rgba.z", "wb").write(zlib.compress(raw, 9))
