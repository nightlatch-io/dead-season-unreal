#!/usr/bin/env python3
"""Download the CC0 source assets named in assets.json from Poly Haven into
raw_assets/ (not committed). Every file is checked against the site's md5."""
import concurrent.futures as cf, hashlib, json, pathlib, sys, urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent
RAW = ROOT / "raw_assets" / "polyhaven"
UA = {"User-Agent": "game-asset-fetch/1.0"}

def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60) as r:
        return r.read()

def save(job):
    url, path, md5 = job
    if path.exists() and hashlib.md5(path.read_bytes()).hexdigest() == md5:
        return 0
    data = get(url)
    if hashlib.md5(data).hexdigest() != md5:
        raise RuntimeError(f"checksum mismatch: {url}")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return len(data)

def model_jobs(name, res="1k"):
    f = json.loads(get(f"https://api.polyhaven.com/files/{name}"))["gltf"][res]["gltf"]
    base = (RAW / name).resolve()
    out = [(f["url"], base / f"{name}.gltf", f["md5"])]
    for rel, inc in f["include"].items():
        p = (base / rel).resolve()
        if base not in p.parents:
            raise RuntimeError(f"unsafe path {rel}")
        out.append((inc["url"], p, inc["md5"]))
    return out

def texture_jobs(name, res="2k"):
    files = json.loads(get(f"https://api.polyhaven.com/files/{name}"))
    out = []
    for key, short in (("Diffuse", "diff"), ("nor_dx", "nor"), ("arm", "arm")):
        f = files[key][res]["jpg"]
        out.append((f["url"], RAW / "textures" / name / f"{name}_{short}.jpg", f["md5"]))
    return out

def main():
    a = json.loads((ROOT / "Tools/assets.json").read_text())
    work = [(model_jobs, n) for n in a["models_1k"] + a["trees_1k"]] + [(texture_jobs, n) for n in a["textures_2k"]]
    bad, jobs = [], []
    with cf.ThreadPoolExecutor(8) as ex:
        futs = {ex.submit(fn, n): n for fn, n in work}
        for f in cf.as_completed(futs):
            try: jobs += f.result()
            except Exception as e: bad.append(f"{futs[f]}: {e!r}")
        total = 0
        for f in [ex.submit(save, j) for j in jobs]:
            try: total += f.result()
            except Exception as e: bad.append(repr(e))
    print(f"{len(work)} assets, {len(jobs)} files, {total/1e6:.0f} MB downloaded, {len(bad)} failed")
    for b in bad: print("FAILED", b)
    return 1 if bad else 0

if __name__ == "__main__":
    sys.exit(main())
