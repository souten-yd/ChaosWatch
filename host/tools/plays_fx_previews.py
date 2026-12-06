#!/usr/bin/env python3
"""Turn plays_fx's frames into PNG stills, contact sheets and GIFs.

usage: plays_fx_previews.py <path/to/plays_fx> <outdir> [theme ...]     (themes that also get GIFs; default: 5 of them)
Writes <still>_<theme>.png, sheet_<still>.png (10 themes), strip_<scene>_<theme>.png (every 2nd frame of a sequence side by side)
and anim_<scene>_<theme>.gif (30 fps).
"""
import glob, os, shutil, subprocess, sys, tempfile
from PIL import Image, ImageDraw

THEMES = ["segment", "calc", "gamewatch", "neon", "blueprint", "vapor", "terminal", "paper", "aurora", "candy"]
STILLS = ["step_place", "step_hit", "step_lap", "harp_pluck", "harp_gliss", "harp_chord", "kalimba_pluck", "kalimba_chord", "kalimba_bloom"]
GIFS = ["step-touch", "step-play", "harp-touch", "harp-swipe", "harp-chord", "kalimba-touch", "kalimba-chord"]

def main():
    exe, out = sys.argv[1], sys.argv[2]
    themes = sys.argv[3:] or ["neon", "paper", "gamewatch", "candy", "terminal"]
    os.makedirs(out, exist_ok=True)
    raw = tempfile.mkdtemp(prefix="cwfx_")
    try:
        subprocess.check_call([exe, "frames", raw] + themes)
        for st in STILLS:
            cell = 330
            sheet = Image.new("RGB", (cell * 5, cell * 2), (18, 18, 20))
            for i, th in enumerate(THEMES):
                p = os.path.join(raw, f"{st}_{th}.ppm")
                if not os.path.exists(p):
                    continue
                im = Image.open(p).convert("RGB")
                im.save(os.path.join(out, f"{st}_{th}.png"))
                sheet.paste(im.resize((cell, cell), Image.LANCZOS), ((i % 5) * cell, (i // 5) * cell))
                ImageDraw.Draw(sheet).text(((i % 5) * cell + 6, (i // 5) * cell + 4), th, fill=(200, 200, 200))
            sheet.save(os.path.join(out, f"sheet_{st}.png"))
        for th in THEMES:
            for sc in GIFS:
                frames = sorted(glob.glob(os.path.join(raw, f"seq_{sc}_{th}_*.ppm")))
                if not frames:
                    continue
                frames = frames[:150]
                ims = [Image.open(f).convert("RGB") for f in frames]
                pal = [im.quantize(colors=128, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE) for im in ims]
                pal[0].save(os.path.join(out, f"anim_{sc}_{th}.gif"), save_all=True, append_images=pal[1:], duration=33, loop=0, optimize=False)
                pick = ims[0:48:2][:12]
                cell = 233
                strip = Image.new("RGB", (cell * 6, cell * ((len(pick) + 5) // 6)), (18, 18, 20))
                for i, im in enumerate(pick):
                    strip.paste(im.resize((cell, cell), Image.LANCZOS), ((i % 6) * cell, (i // 6) * cell))
                strip.save(os.path.join(out, f"strip_{sc}_{th}.png"))
    finally:
        shutil.rmtree(raw, ignore_errors=True)

if __name__ == "__main__":
    main()
