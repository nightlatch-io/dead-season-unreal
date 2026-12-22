#!/usr/bin/env python3
"""Arrange single grass and bush models into ready-made clumps, so one instance covers some ground.
Grass is leaning cards cut from the clumps painted in Poly Haven's grass texture: from above, single modelled blades are too thin to see.
Writes raw_assets/polyhaven/<source>/<clump>.gltf beside each source, reusing its data."""
import base64, copy, hashlib, json, math, pathlib, random, struct, sys
import numpy as np
from PIL import Image
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from fetch_assets import get
ROOT = pathlib.Path(__file__).resolve().parent.parent / "raw_assets/polyhaven"
# clump: (source, node endings, how many, spread in m, scale, (cards, spread, width, taller by))
G = "grass_medium_01"
CLUMPS = {"tuft_tall": (G, (), 0, 0, 1, (30, 0.42, 0.46, 1.8)), "tuft_mid": (G, (), 0, 0, 1, (24, 0.42, 0.40, 1.25)), "tuft_low": (G, (), 0, 0, 1, (18, 0.45, 0.34, 0.9)),
          "bush_dry": ("wild_rooibos_bush", ("_c", "_d"), 5, 0.38, 1.6, None), "bush_big": ("wild_rooibos_bush", ("_a", "_b"), 4, 0.4, 1.6, None),
          "weeds": ("weed_plant_02", ("_a_LOD0", "_b_LOD0", "_c_LOD0"), 6, 0.3, 2.2, None), "leafy": ("shrub_03", ("_a", "_b", "_c"), 10, 0.36, 2.3, None)}
PAINTED = ((.208, .745, .483, .883), (.60, .75, .77, .853), (.037, .87, .197, .975), (.25, .888, .45, .975), (.592, .883, .733, .985))       # left, top, right, bottom of each painted clump

SHEET = 1024; CELL = SHEET // 3          # the painted clumps on a sheet of their own, so their soft edges survive being drawn small

def sheet():
    """Cut the five clumps out of the 4k texture; what lies between blades takes the blades' colour so edges never go black."""
    d = ROOT / G / "textures"; f = json.loads(get(f"https://api.polyhaven.com/files/{G}")); got = {}
    for key, kind in (("Diffuse", "jpg"), ("Alpha", "png")):
        e = f[key]["4k"][kind]; to = d / f"{G}_{key}_4k.{kind}"
        if not to.exists() or hashlib.md5(to.read_bytes()).hexdigest() != e["md5"]:
            data = get(e["url"])
            if hashlib.md5(data).hexdigest() != e["md5"]: raise RuntimeError("checksum mismatch: " + e["url"])
            to.write_bytes(data)
        got[key] = Image.open(to)
    a = got["Alpha"]; a = a.point(lambda v: v / 257).convert("L") if a.mode.startswith("I") else a.convert("L"); c = got["Diffuse"].convert("RGB"); out = Image.new("RGBA", (SHEET, SHEET)); places = []
    mean = None
    for i, (l, t, r, b) in enumerate(PAINTED):
        box = [int(v * c.width) for v in (l, t, r, b)]; k = CELL - 16; cc, aa = c.crop(box), a.crop(box); h = min(k, round(k * cc.height / cc.width)); cc, aa = cc.resize((k, h), Image.LANCZOS), aa.resize((k, h), Image.LANCZOS)
        rgb, al = np.asarray(cc, float), np.asarray(aa, float)[..., None] / 255; mean = (rgb * al).sum((0, 1)) / al.sum() if mean is None else mean
        im = Image.fromarray(np.uint8(np.clip(rgb * al + mean * (1 - al), 0, 255))); im.putalpha(aa); x, y = i % 3 * CELL + 8, i // 3 * CELL + 8; out.paste(im, (x, y)); places.append((x / SHEET, y / SHEET, (x + k) / SHEET, (y + h) / SHEET))
    px = np.array(out); gap = px[..., 3] == 0; px[gap, :3] = mean; Image.fromarray(px).save(d / "grass_cards_diff.png"); return places

def cards(rng, count, spread, width, tall):
    """Leaning rectangles as one mesh: positions, normals, texture places and triangles."""
    P, N, T, I = [], [], [], []
    for i in range(count):
        l, t, r, b = PAINTED[i % len(PAINTED)]; w = width * rng.uniform(0.8, 1.2) * (0.8 + 0.4 * (i % 3) / 2); h = w * (b - t) / (r - l) * tall
        a = i * 2.4 + rng.uniform(-.4, .4); d = spread * math.sqrt((i + .3) / count); face = rng.uniform(0, 2 * math.pi); lean = rng.uniform(0.35, 0.85)
        cx, cz = d * math.cos(a), d * math.sin(a); rx, rz = math.cos(face) * w / 2, math.sin(face) * w / 2; ux, uy, uz = -math.sin(face) * math.sin(lean) * h, math.cos(lean) * h, math.cos(face) * math.sin(lean) * h
        k = len(P); P += [(cx - rx, -.02, cz - rz), (cx + rx, -.02, cz + rz), (cx + rx + ux, uy, cz + rz + uz), (cx - rx + ux, uy, cz - rz + uz)]
        n = (math.cos(a) * .35, .93, math.sin(a) * .35); q = math.sqrt(sum(x * x for x in n)); N += [tuple(x / q for x in n)] * 4; T += [(l, b), (r, b), (r, t), (l, t)]; I += [k, k + 1, k + 2, k, k + 2, k + 3]
    return P, N, T, I

def add_mesh(j, P, N, T, I, material):
    blob = b"".join(struct.pack(f"<{len(v)}f", *v) for part in (P, N, T) for v in part) + struct.pack(f"<{len(I)}I", *I)
    j["buffers"].append({"byteLength": len(blob), "uri": "data:application/octet-stream;base64," + base64.b64encode(blob).decode()}); at = 0; ids = []
    for data, typ, size in ((P, "VEC3", 12), (N, "VEC3", 12), (T, "VEC2", 8), (I, "SCALAR", 4)):
        j["bufferViews"].append({"buffer": len(j["buffers"]) - 1, "byteOffset": at, "byteLength": len(data) * size}); at += len(data) * size
        a = {"bufferView": len(j["bufferViews"]) - 1, "componentType": 5125 if typ == "SCALAR" else 5126, "count": len(data), "type": typ}
        if data is P: a.update(min=[min(c) for c in zip(*P)], max=[max(c) for c in zip(*P)])
        j["accessors"].append(a); ids.append(len(j["accessors"]) - 1)
    j["meshes"].append({"name": "cards", "primitives": [{"attributes": {"POSITION": ids[0], "NORMAL": ids[1], "TEXCOORD_0": ids[2]}, "indices": ids[3], "material": material}]}); return len(j["meshes"]) - 1

PAINTED = sheet()
for name, (src, ends, count, spread, scale, card) in CLUMPS.items():
    j = json.loads((ROOT / src / f"{src}.gltf").read_text()); rng = random.Random(name); pick = [[n for n in j["nodes"] if n["name"].endswith(e)][0] for e in ends]; nodes = []
    for i in range(count):
        n = copy.deepcopy(pick[i % len(pick)]); a = i * 2.4; r = spread * math.sqrt(i / max(count - 1, 1)); y = rng.uniform(0, 2 * math.pi); s = scale * rng.uniform(0.8, 1.15)
        n.update(name=f"{name}_{i}", translation=[r * math.cos(a), 0, r * math.sin(a)], rotation=[0, math.sin(y / 2), 0, math.cos(y / 2)], scale=[s, s, s]); nodes.append(n)
    if card:
        j["images"] = [{"name": "grass_cards_diff", "mimeType": "image/png", "uri": "textures/grass_cards_diff.png"}]; j["textures"] = [{"source": 0}]
        j["materials"] = [{"name": "grass_cards", "alphaMode": "MASK", "alphaCutoff": 0.35, "doubleSided": True, "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 0, "roughnessFactor": 0.9}}]
        nodes.append({"name": f"{name}_cards", "mesh": add_mesh(j, *cards(rng, *card), 0)})
    for m in j["materials"]:                    # cut-out leaves; the source says see-through, which draws badly
        if m.get("alphaMode") == "BLEND": m.update(alphaMode="MASK", alphaCutoff=0.35)
    used = sorted({n["mesh"] for n in nodes}); j["meshes"] = [j["meshes"][k] for k in used]
    for n in nodes: n["mesh"] = used.index(n["mesh"])
    j["nodes"] = nodes; j["scenes"] = [{"nodes": list(range(len(nodes)))}]; j["scene"] = 0
    (ROOT / src / f"{name}.gltf").write_text(json.dumps(j)); print(name, len(nodes), "parts")
