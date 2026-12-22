#!/usr/bin/env python3
"""Puts test pictures side by side. sheet.py <folder> <prefix> [x0 y0 x1 y1] [columns] : writes <folder>/sheet_<prefix>.png"""
import pathlib, sys
from PIL import Image
d = pathlib.Path(sys.argv[1]); pre = sys.argv[2]; box = tuple(map(int, sys.argv[3:7])) if len(sys.argv) > 6 else None; cols = int(sys.argv[7]) if len(sys.argv) > 7 else 6
fs = sorted(d.glob(pre + "*.png"), key=lambda f: f.stat().st_mtime); ims = [Image.open(f).convert("RGB").crop(box) if box else Image.open(f).convert("RGB") for f in fs]; w = 1800 // cols; h = int(ims[0].height * w / ims[0].width)
s = Image.new("RGB", (cols * w, -(-len(ims) // cols) * h)); [s.paste(im.resize((w, h)), (i % cols * w, i // cols * h)) for i, im in enumerate(ims)]; s.save(d / f"sheet_{pre}.png"); print([f.stem for f in fs])
