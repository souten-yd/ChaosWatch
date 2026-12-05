#!/usr/bin/env python3
"""Turn play_demo's shot_<theme>_<name>.ppm frames into PNGs and a contact sheet.

usage: play_previews.py <dir with shot_*.ppm> <outdir> [prefix]
"""
import glob, os, sys
from PIL import Image

THEMES = ["segment", "calc", "gamewatch", "neon", "blueprint"]
NAMES = ["piano", "guitar", "grid", "gridrec", "menu"]

def main():
    src, out = sys.argv[1], sys.argv[2]
    prefix = sys.argv[3] if len(sys.argv) > 3 else "chaoswatch-play"
    os.makedirs(out, exist_ok=True)
    for p in glob.glob(os.path.join(src, "shot_*.ppm")):
        name = os.path.basename(p)[5:-4]
        Image.open(p).save(os.path.join(out, f"{prefix}-{name}.png"))
    cell = 233
    sheet = Image.new("RGB", (cell * len(NAMES), cell * len(THEMES)), (18, 18, 20))
    for r, th in enumerate(THEMES):
        for c, nm in enumerate(NAMES):
            p = os.path.join(out, f"{prefix}-{th}_{nm}.png")
            if os.path.exists(p):
                sheet.paste(Image.open(p).resize((cell, cell), Image.LANCZOS), (c * cell, r * cell))
    sheet.save(os.path.join(out, f"{prefix}-sheet.png"))

if __name__ == "__main__":
    main()
