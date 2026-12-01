#!/usr/bin/env python3
"""Draw the Little Piano tile and hub card: an upright piano, no external assets."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parents[1]


def art(w, h):
    img = Image.new("RGB", (w, h), (17, 19, 25))
    d = ImageDraw.Draw(img)
    for y in range(h):
        t = y / max(1, h - 1)
        d.line((0, y, w, y), fill=(int(17 + 12 * t), int(19 + 14 * t), int(25 + 20 * t)))

    # Warm glow behind the cabinet.
    glow = Image.new("RGB", (w, h), (0, 0, 0))
    g = ImageDraw.Draw(glow)
    g.rounded_rectangle((int(w * 0.16), int(h * 0.08), int(w * 0.84), int(h * 0.92)),
                        radius=int(w * 0.05), fill=(224, 178, 90))
    glow = glow.filter(ImageFilter.GaussianBlur(max(12, w // 45)))
    img = Image.blend(img, glow, 0.22)
    d = ImageDraw.Draw(img)

    # Upright cabinet.
    x0, x1 = int(w * 0.20), int(w * 0.80)
    y0, y1 = int(h * 0.12), int(h * 0.88)
    d.rounded_rectangle((x0, y0, x1, y1), radius=int(w * 0.024),
                        fill=(58, 42, 36), outline=(224, 178, 90), width=max(2, w // 260))
    d.rounded_rectangle((x0 + 8, y0 + 8, x1 - 8, y1 - 8), radius=int(w * 0.018),
                        fill=(42, 30, 27), outline=(126, 96, 62), width=max(2, w // 320))

    # Music desk / upper panel with a thin gold line.
    desk_y = int(h * 0.34)
    d.rounded_rectangle((x0 + int(w * 0.07), y0 + int(h * 0.07),
                         x1 - int(w * 0.07), desk_y),
                        radius=int(w * 0.012), fill=(72, 52, 44), outline=(224, 178, 90), width=max(1, w // 420))
    d.line((x0 + int(w * 0.10), desk_y - 6, x1 - int(w * 0.10), desk_y - 6),
           fill=(240, 200, 120), width=max(2, w // 320))

    # Vertical grille slats: the soundboard seen through the front.
    top = desk_y + int(h * 0.05)
    bottom = int(h * 0.66)
    inner_x0, inner_x1 = x0 + int(w * 0.09), x1 - int(w * 0.09)
    count = 13
    for i in range(count):
        x = inner_x0 + (inner_x1 - inner_x0) * i // (count - 1)
        shade = (224, 178, 90) if i in (5, 6, 7) else (128, 98, 62)
        d.line((x, top, x, bottom), fill=shade, width=max(2, w // 220))

    # Key slip and keyboard.
    kb_y = int(h * 0.69)
    kb_h = int(h * 0.16)
    d.rectangle((x0 + int(w * 0.05), kb_y - 8, x1 - int(w * 0.05), kb_y),
                fill=(224, 178, 90))
    kw = (inner_x1 - inner_x0) // 14
    for i in range(14):
        x = inner_x0 + i * kw
        d.rectangle((x + 2, kb_y, x + kw - 3, kb_y + kb_h), fill=(232, 228, 218))
        d.rectangle((x + 2, kb_y, x + kw - 3, kb_y + 3), fill=(158, 153, 143))
    for i in range(13):
        if i % 7 in (2, 6):
            continue
        x = inner_x0 + (i + 1) * kw - kw // 4
        d.rectangle((x, kb_y, x + kw // 2, kb_y + int(kb_h * 0.62)), fill=(18, 20, 26))

    # Small legs / feet grounding the upright.
    d.rectangle((x0 + int(w * 0.07), y1 - 4, x0 + int(w * 0.12), y1 + int(h * 0.04)), fill=(42, 30, 27))
    d.rectangle((x1 - int(w * 0.12), y1 - 4, x1 - int(w * 0.07), y1 + int(h * 0.04)), fill=(42, 30, 27))
    return img


def main():
    icon = art(960, 540)
    icon.save(ROOT / "firmware" / "little-piano" / "icon.png", optimize=True)
    card = art(1200, 630)
    card.save(ROOT / "docs" / "card.png", optimize=True)
    print("wrote icon.png and docs/card.png")


if __name__ == "__main__":
    main()
