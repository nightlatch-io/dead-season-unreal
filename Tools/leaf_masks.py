#!/usr/bin/env python3
"""Give the plants their cut-outs. Poly Haven's glTF downloads carry leaf colours as JPEG, which has no
see-through part; the mask is a separate file. This fetches each mask, joins it to the colour as a PNG and
points the glTF files at that. Run after fetch_assets.py, make_tufts.py and thin_foliage.py; safe to repeat."""
import hashlib, io, json, pathlib, sys
from concurrent.futures import ThreadPoolExecutor
from PIL import Image
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from fetch_assets import RAW, get
# plant: (mask on the site, colour texture)
PLANTS = {n: ("Alpha", f"{n}_diff_1k") for n in ("fern_02", "grass_medium_01", "grass_medium_02", "nettle_plant", "shrub_03", "shrub_sorrel_01", "weed_plant_02", "wild_rooibos_bush", "dandelion_01")}
PLANTS |= {n: ("leaves_alpha", f"{n}_leaves_diff_1k") for n in ("island_tree_02", "jacaranda_tree", "tree_small_02")} | {"pine_sapling_small": ("twig_alpha", "pine_sapling_small_twig_diff_1k")}

def one(name):
    key, colour = PLANTS[name]; tex = RAW / name / "textures"; mask = tex / f"{colour}_mask.png"
    f = json.loads(get(f"https://api.polyhaven.com/files/{name}"))[key]["1k"]["png"]
    if not mask.exists() or hashlib.md5(mask.read_bytes()).hexdigest() != f["md5"]:
        data = get(f["url"])
        if hashlib.md5(data).hexdigest() != f["md5"]: raise RuntimeError(f"checksum mismatch: {f['url']}")
        mask.write_bytes(data)
    a = Image.open(mask); a = a.point(lambda v: v / 257).convert("L") if a.mode.startswith("I") else a.convert("L")
    c = Image.open(tex / f"{colour}.jpg").convert("RGB"); c.putalpha(a.resize(c.size)); c.save(tex / f"{colour}.png")
    n = 0
    for g in (RAW / name).glob("*.gltf"):
        j = json.loads(g.read_text()); hit = False
        for i in j["images"]:
            if i.get("uri") == f"textures/{colour}.jpg": i.update(uri=f"textures/{colour}.png", mimeType="image/png"); hit = True
        for m in j["materials"]:
            if m.get("alphaMode") == "BLEND": m.update(alphaMode="MASK", alphaCutoff=0.35); hit = True
        if hit: g.write_text(json.dumps(j)); n += 1
    lo, hi = a.getextrema(); return f"{name}: mask {lo}-{hi}, covers {sum(a.histogram()[90:]) / a.width / a.height:.0%}, {n} models changed"

if __name__ == "__main__":
    with ThreadPoolExecutor(6) as ex:
        for line in ex.map(one, PLANTS): print(line)
