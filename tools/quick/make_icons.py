#!/usr/bin/env python3
# Makes ps4/quick_icons.h: the icons of the bottom bar, white, 64 px, as PNG bytes.
#
#   make_icons.py TROPHY BELL SOCIAL OUT.h [--preview DIR]
#
# TROPHY and BELL have a transparent background: their alpha is the shape. SOCIAL is a white glyph on a dark
# background (about 48 of 255), so its brightness is the alpha. Each glyph is cropped to its own edges and centred
# in the 64 px square. Run it again whenever the pictures change.
import argparse
import io
import os

from PIL import Image

SIZE = 64
INNER = 56  # the glyph's longest side, with a margin round it


def mask_of(path, dark_background):
    img = Image.open(path).convert("RGBA")
    if dark_background:
        lum = img.convert("L")
        return lum.point(lambda v: max(0, min(255, (v - 60) * 255 // 195)))
    return img.getchannel("A")


def icon(path, dark_background):
    mask = mask_of(path, dark_background)
    box = mask.point(lambda v: 255 if v > 24 else 0).getbbox()
    if not box:
        raise SystemExit("no shape found in " + path)
    mask = mask.crop(box)
    w, h = mask.size
    scale = INNER / max(w, h)
    nw, nh = max(1, round(w * scale)), max(1, round(h * scale))
    glyph = mask.resize((nw, nh), Image.LANCZOS)
    alpha = Image.new("L", (SIZE, SIZE), 0)
    alpha.paste(glyph, ((SIZE - nw) // 2, (SIZE - nh) // 2))
    out = Image.new("RGBA", (SIZE, SIZE), (255, 255, 255, 0))
    out.putalpha(alpha)
    return out


def png_bytes(img):
    buf = io.BytesIO()
    img.save(buf, format="PNG", optimize=True)
    return buf.getvalue()


def c_array(name, data):
    rows = [", ".join("0x%02x" % b for b in data[i:i + 16]) for i in range(0, len(data), 16)]
    body = ",\n".join("    " + r for r in rows)
    return "static const unsigned char %s[] = {\n%s\n};\n" % (name, body)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("trophy")
    ap.add_argument("bell")
    ap.add_argument("social")
    ap.add_argument("out")
    ap.add_argument("--preview", help="directory for a copy of each icon, to look at")
    a = ap.parse_args()

    icons = {
        "QUICK_TROPHY_PNG": icon(a.trophy, dark_background=False),
        "QUICK_BELL_PNG": icon(a.bell, dark_background=False),
        "QUICK_SOCIAL_PNG": icon(a.social, dark_background=True),
    }
    text = [
        "// The icons of the bottom bar: made by tools/quick/make_icons.py from the pictures the user sent.",
        "// White, 64 px, PNG. Do not edit by hand.",
        "#pragma once",
        "",
    ]
    for name, img in icons.items():
        text.append(c_array(name, png_bytes(img)))
        if a.preview:
            os.makedirs(a.preview, exist_ok=True)
            img.save(os.path.join(a.preview, name.lower() + ".png"))
    with open(a.out, "w") as f:
        f.write("\n".join(text))


if __name__ == "__main__":
    main()
