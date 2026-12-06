#!/usr/bin/env python3
"""Turn plays_preview's <scene>_<theme>.ppm frames into PNGs and contact sheets.

usage: new_plays_previews.py <dir with the .ppm files> <outdir>
Writes <scene>_<theme>.png, sheet_<scene>.png (10 themes on one sheet) and sheet_all.png (themes x scenes).
"""
import glob, os, sys
from PIL import Image, ImageDraw

THEMES = ["segment", "calc", "gamewatch", "neon", "blueprint", "vapor", "terminal", "paper", "aurora", "candy"]
SCENES = ["step", "step8", "harp", "harpchord", "kalimba", "marimba", "menu", "help_step", "help_harp", "help_kalimba"]

def main():
    src, out = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    for p in glob.glob(os.path.join(src, "*.ppm")):
        Image.open(p).save(os.path.join(out, os.path.basename(p)[:-4] + ".png"))
    def load(sc, th):
        p = os.path.join(out, f"{sc}_{th}.png")
        return Image.open(p) if os.path.exists(p) else None
    for sc in SCENES:  # one sheet per scene: 5 x 2 themes
        cell = 330
        sheet = Image.new("RGB", (cell * 5, cell * 2 + 0), (18, 18, 20))
        for i, th in enumerate(THEMES):
            im = load(sc, th)
            if im:
                sheet.paste(im.resize((cell, cell), Image.LANCZOS), ((i % 5) * cell, (i // 5) * cell))
                ImageDraw.Draw(sheet).text(((i % 5) * cell + 6, (i // 5) * cell + 4), th, fill=(200, 200, 200))
        sheet.save(os.path.join(out, f"sheet_{sc}.png"))
    cell = 233
    sheet = Image.new("RGB", (cell * len(SCENES), cell * len(THEMES)), (18, 18, 20))
    for r, th in enumerate(THEMES):
        for c, sc in enumerate(SCENES):
            im = load(sc, th)
            if im:
                sheet.paste(im.resize((cell, cell), Image.LANCZOS), (c * cell, r * cell))
    sheet.save(os.path.join(out, "sheet_all.png"))

if __name__ == "__main__":
    main()
