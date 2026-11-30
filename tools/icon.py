#!/usr/bin/env python3
"""The card's icons: a click wheel on a glossy blue tile, iPhone OS 2 style.
card/icon.png (52 px, Library's Games row) and card/icon-40.png (40 px). Usage: tools/icon.py"""
import pathlib
from PIL import Image, ImageDraw, ImageFilter

def icon(size):
    S = size * 8
    bg = Image.new('RGB', (S, S))
    px = bg.load()
    top, bot = (92, 178, 255), (12, 74, 196)
    for y in range(S):
        t = y / S
        c = tuple(int(top[i] + (bot[i] - top[i]) * t) for i in range(3))
        for x in range(S):
            px[x, y] = c
    d = ImageDraw.Draw(bg)
    cx, cy, r = S / 2, S * 0.53, S * 0.33
    # the wheel, its centre button and the four labels' marks
    d.ellipse([cx - r, cy - r, cx + r, cy + r], fill=(246, 248, 252))
    rc = r * 0.38
    d.ellipse([cx - rc, cy - rc, cx + rc, cy + rc], fill=(178, 196, 222))
    g = (120, 140, 170)
    m = r * 0.68
    d.rectangle([cx - r * 0.2, cy - m - r * 0.04, cx + r * 0.2, cy - m + r * 0.04], fill=g)  # menu bar
    d.polygon([(cx + m - r * 0.12, cy - r * 0.1), (cx + m - r * 0.12, cy + r * 0.1), (cx + m + r * 0.02, cy)], fill=g)
    d.polygon([(cx + m + r * 0.02 - r * 0.1, cy - r * 0.1), (cx + m + r * 0.02 - r * 0.1, cy + r * 0.1), (cx + m + r * 0.12, cy)], fill=g)
    d.polygon([(cx - m + r * 0.12, cy - r * 0.1), (cx - m + r * 0.12, cy + r * 0.1), (cx - m - r * 0.02, cy)], fill=g)
    d.polygon([(cx - m - r * 0.02 + r * 0.1, cy - r * 0.1), (cx - m - r * 0.02 + r * 0.1, cy + r * 0.1), (cx - m - r * 0.12, cy)], fill=g)
    d.polygon([(cx - r * 0.12, cy + m - r * 0.1), (cx - r * 0.12, cy + m + r * 0.1), (cx + r * 0.02, cy + m)], fill=g)
    d.rectangle([cx + r * 0.06, cy + m - r * 0.1, cx + r * 0.14, cy + m + r * 0.1], fill=g)
    # iPhone OS's gloss: a bright arc over the top half
    gloss = Image.new('L', (S, S), 0)
    gd = ImageDraw.Draw(gloss)
    gd.ellipse([-S * 0.35, -S * 0.62, S * 1.35, S * 0.5], fill=96)
    gloss = gloss.filter(ImageFilter.GaussianBlur(S / 120))
    bg = Image.composite(Image.new('RGB', (S, S), (255, 255, 255)), bg, gloss)
    m = Image.new('L', (S, S), 0)
    ImageDraw.Draw(m).rounded_rectangle([0, 0, S - 1, S - 1], radius=S * 0.18, fill=255)
    out = Image.new('RGBA', (S, S), (0, 0, 0, 0))
    out.paste(bg, (0, 0), m)
    return out.resize((size, size), Image.LANCZOS)

card = pathlib.Path(__file__).resolve().parent.parent / 'card'
icon(52).save(card / 'icon.png')
icon(40).save(card / 'icon-40.png')
print('icons written')
