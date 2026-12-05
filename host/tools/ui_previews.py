#!/usr/bin/env python3
"""Run ui_preview and turn its PPM frames into PNG stills, GIFs and a contact sheet.

usage: ui_previews.py <path/to/ui_preview> <outdir> [stills|anim|sheet|all]
"""
import glob, os, subprocess, sys, tempfile, shutil
from PIL import Image

THEMES = ["segment", "calc", "gamewatch", "neon", "blueprint", "vapor", "terminal", "paper", "aurora", "candy"]
SHEET_COLS = ["kaos", "pads", "sample", "menu", "rec", "fx", "toast", "kaos_stepped"]

def main():
    exe, out = sys.argv[1], sys.argv[2]
    what = sys.argv[3] if len(sys.argv) > 3 else "all"
    os.makedirs(out, exist_ok=True)
    raw = tempfile.mkdtemp(prefix="cwui_")
    try:
        subprocess.check_call([exe, raw, what])
        for p in sorted(glob.glob(os.path.join(raw, "still_*.ppm")) + glob.glob(os.path.join(raw, "sheet_*.ppm")) + glob.glob(os.path.join(raw, "hit_*.ppm"))):
            name = os.path.basename(p)[:-4]
            Image.open(p).save(os.path.join(out, name.replace("still_", "") + ".png"))
        if what in ("anim", "all"):
            for th in THEMES:
                for mo in ("smooth", "stepped"):
                    frames = sorted(glob.glob(os.path.join(raw, f"anim_{th}_{mo}_*.ppm")))
                    if not frames:
                        continue
                    ims = [Image.open(f).convert("RGB") for f in frames]
                    pal = [im.quantize(colors=128, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE) for im in ims]
                    pal[0].save(os.path.join(out, f"anim_{th}_{mo}.gif"), save_all=True, append_images=pal[1:],
                                duration=40, loop=0, optimize=False)
        if what in ("stills", "all"):
            cell = 233
            sheet = Image.new("RGB", (cell * len(SHEET_COLS), cell * len(THEMES)), (18, 18, 20))
            for r, th in enumerate(THEMES):
                for c, sc in enumerate(SHEET_COLS):
                    p = os.path.join(out, f"{th}_{sc}.png")
                    if os.path.exists(p):
                        sheet.paste(Image.open(p).resize((cell, cell), Image.LANCZOS), (c * cell, r * cell))
            sheet.save(os.path.join(out, "contact_sheet.png"))
    finally:
        shutil.rmtree(raw, ignore_errors=True)

if __name__ == "__main__":
    main()
