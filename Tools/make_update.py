#!/usr/bin/env python3
"""Packs a finished game folder into one zip that players can download whole, and that installed copies can update from in pieces.
Usage: make_update.py <game folder> <linux|windows> <version> <out folder>
Writes <folder name>.zip and update-<platform>.json: where each file sits in the zip, and for the big ones a checksum per piece.
Pieces are cut where the content says so, not at fixed places, so unchanged parts are recognised after something before them grew."""
import hashlib, json, os, pathlib, sys, zipfile
from concurrent.futures import ThreadPoolExecutor
import numpy as np
src, plat, ver, out = pathlib.Path(sys.argv[1]).resolve(), sys.argv[2], sys.argv[3], pathlib.Path(sys.argv[4]).resolve()
BIG, LOW, HIGH, MASK = (".ucas", ".pak"), 128 << 10, 1 << 20, np.uint32((1 << 18) - 1 << 14)
G = np.random.Generator(np.random.PCG64(2024)).integers(0, 2 ** 32, 256, dtype=np.uint32)
def cuts(p):
    """A rolling hash over the last 32 bytes picks the places to cut."""
    d = np.memmap(p, np.uint8, "r"); marks = []; step = 32 << 20
    def scan(a):
        s = max(0, a - 31); h = G[d[s:a + step]]
        for k in (1, 2, 4, 8, 16): x = h.copy(); x[k:] += h[:-k] << np.uint32(k); h = x
        return np.nonzero((h[a - s:] & MASK) == 0)[0] + a + 1
    with ThreadPoolExecutor(4) as ex: marks = np.concatenate(list(ex.map(scan, range(0, len(d), step))) or [np.array([], int)])
    at, i, r = 0, 0, []
    while at < len(d):
        i = int(np.searchsorted(marks, at + LOW)); e = int(marks[i]) if i < len(marks) else len(d); e = min(e, at + HIGH, len(d)); r.append((at, e)); at = e
    with ThreadPoolExecutor(6) as ex: return list(ex.map(lambda c: f"{c[1] - c[0]}:{hashlib.sha256(d[c[0]:c[1]]).hexdigest()[:32]}", r))
def sha(p):
    with open(p, "rb") as f: return hashlib.file_digest(f, "sha256").hexdigest()
own = src / "DeadSeason/installed.json"; own.unlink(missing_ok=True); files = sorted(p for p in src.rglob("*") if p.is_file()); rows = []
for p in files:
    rel = p.relative_to(src).as_posix()
    if rel.startswith("Mods/"): continue                    # the player's to change
    r = {"path": rel, "size": p.stat().st_size, "sha256": sha(p)}
    if os.access(p, os.X_OK) and plat == "linux": r["run"] = True
    if p.suffix in BIG and r["size"]: r["parts"] = cuts(p)
    rows.append(r)
own.write_text(json.dumps({"format": 1, "version": ver, "archive": "", "files": rows}, separators=(",", ":"))); files.append(own); rows.append({"path": "DeadSeason/installed.json", "size": own.stat().st_size, "sha256": sha(own)})
name = src.name + ".zip"; part = out / (name + ".part")
with zipfile.ZipFile(part, "w", zipfile.ZIP_DEFLATED, compresslevel=6) as z:
    for p in files: z.write(p, f"{src.name}/{p.relative_to(src).as_posix()}", zipfile.ZIP_STORED if p.suffix in BIG else zipfile.ZIP_DEFLATED)
with zipfile.ZipFile(part) as z, open(part, "rb") as f:
    if bad := z.testzip(): sys.exit(f"damaged: {bad}")
    where = {i.filename: i for i in z.infolist()}
    for r in rows:
        i = where[f"{src.name}/{r['path']}"]; f.seek(i.header_offset + 26); n = int.from_bytes(f.read(2), "little") + int.from_bytes(f.read(2), "little"); r.update(offset=i.header_offset + 30 + n, packed=i.compress_size)
        if i.compress_type: r["deflated"] = True
part.rename(out / name); (out / f"update-{plat}.json").write_text(json.dumps({"format": 1, "version": ver, "archive": name, "files": rows}, separators=(",", ":")))
print(name, f"{(out / name).stat().st_size / 1e6:.0f} MB,", len(rows), "files,", sum(len(r.get("parts", [])) for r in rows), "pieces")
