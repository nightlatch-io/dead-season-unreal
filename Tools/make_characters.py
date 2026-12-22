#!/usr/bin/env python3
"""Build rigged, clothed people from the CC0 MakeHuman sources as .glb files in
raw_assets/characters/. No Blender needed. Bones use Unreal mannequin names."""
import gzip, io, json, pathlib, re, struct, sys
import numpy as np
from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent
MH = ROOT / "raw_assets/makehuman"; OUT = ROOT / "raw_assets/characters"
SCALE = 0.1   # MakeHuman units are decimetres

def find(kind_glob):
    hits = sorted(MH.glob("packs/*/" + kind_glob))
    if not hits: raise SystemExit(f"missing part: {kind_glob}")
    return hits[0]

def load_obj(path):
    v, vt, faces, group = [], [], [], ""
    for line in open(path, encoding="utf-8", errors="replace"):
        p = line.split()
        if not p: continue
        if p[0] == "v": v.append([float(x) for x in p[1:4]])
        elif p[0] == "vt": vt.append([float(x) for x in p[1:3]])
        elif p[0] == "g": group = p[1] if len(p) > 1 else ""
        elif p[0] == "f":
            c = [(int(q.split("/")[0]) - 1, int(q.split("/")[1]) - 1 if "/" in q and q.split("/")[1] else -1) for q in p[1:]]
            faces.append((group, c))
    return np.array(v), np.array(vt) if vt else np.zeros((1, 2)), faces

BASE_V, BASE_VT, BASE_F = load_obj(MH / "base/base.obj")
RIG = json.loads((MH / "base/rig.game_engine.json").read_text())
RIG = RIG.get("bones", RIG)
WEIGHTS = json.loads((MH / "base/weights.game_engine.json").read_text())["weights"]
JOINTS = {}
for g, c in BASE_F:
    if g.startswith("joint-"): JOINTS.setdefault(g, set()).update(i for i, _ in c)

def bone_order():
    out = []
    def add(n):
        if n in out: return
        if RIG[n]["parent"]: add(RIG[n]["parent"])
        out.append(n)
    for n in RIG: add(n)
    return out
BONES = bone_order()
W = np.zeros((len(BASE_V), len(BONES)))
for b, lst in WEIGHTS.items():
    if b in RIG:
        for i, w in lst: W[i, BONES.index(b)] = w

def target(name):
    d = np.zeros_like(BASE_V)
    with gzip.open(MH / f"base/{name}.target.gz", "rt") as f:
        for line in f:
            p = line.split()
            if len(p) == 4 and not line.startswith("#"): d[int(p[0])] = [float(x) for x in p[1:]]
    return d

def body_shape(c):
    v = BASE_V.copy()
    ages = [("young", 1 - c["age"]), ("old", c["age"])]
    def three(x, names):   # 0..1 -> min / average / max blend
        return [(names[0], max(0, 1 - 2 * x)), (names[1], 1 - abs(2 * x - 1)), (names[2], max(0, 2 * x - 1))]
    for age, wa in ages:
        if wa <= 0: continue
        v += wa * target(f"{c['race']}-{c['g']}-{age}")
        for m, wm in three(c["muscle"], ("minmuscle", "averagemuscle", "maxmuscle")):
            for w, ww in three(c["weight"], ("minweight", "averageweight", "maxweight")):
                if wm * ww > 0: v += wa * wm * ww * target(f"universal-{c['g']}-{age}-{m}-{w}")
    return v

def read_mhclo(path):
    info = {"scale": {}, "map": [], "delete": set(), "obj": None, "mat": None, "z": 50}
    mode = None
    for line in open(path, encoding="utf-8", errors="replace"):
        p = line.split()
        if not p or p[0].startswith("#"): continue
        if p[0].rstrip(":") == "verts": mode = "v"; continue
        if p[0].rstrip(":") == "delete_verts": mode = "d"; continue
        if re.match(r"^[A-Za-z]", p[0]):
            if mode == "d" or info["map"]: mode = None   # some files list the material after "verts"
            if p[0] in ("x_scale", "y_scale", "z_scale"): info["scale"]["xyz".index(p[0][0])] = (int(p[1]), int(p[2]), float(p[3]))
            elif p[0] == "obj_file": info["obj"] = " ".join(p[1:])
            elif p[0] == "material": info["mat"] = " ".join(p[1:])
            elif p[0] == "z_depth": info["z"] = int(float(p[1]))
            continue
        if mode == "v":
            if len(p) == 1: info["map"].append(((int(p[0]),) * 3, (1, 0, 0), (0, 0, 0)))
            else: info["map"].append((tuple(map(int, p[:3])), tuple(map(float, p[3:6])), tuple(map(float, p[6:9])) if len(p) >= 9 else (0, 0, 0)))
        elif mode == "d":
            i = 0
            while i < len(p):
                if i + 2 < len(p) and p[i + 1] == "-": info["delete"].update(range(int(p[i]), int(p[i + 2]) + 1)); i += 3
                elif p[i] == "-": i += 1
                else: info["delete"].add(int(p[i])); i += 1
    return info

def fit(info, bv):
    idx = np.array([m[0] for m in info["map"]]); w = np.array([m[1] for m in info["map"]]); d = np.array([m[2] for m in info["map"]], float)
    for ax, (a, b, den) in info["scale"].items(): d[:, ax] *= abs(bv[a, ax] - bv[b, ax]) / den
    pos = (bv[idx] * w[:, :, None]).sum(1) + d
    sk = np.clip((W[idx] * w[:, :, None]).sum(1), 0, None)
    return pos, sk

def material(path):
    m = {}
    for line in open(path, encoding="utf-8", errors="replace"):
        p = line.split(None, 1)
        if len(p) == 2 and p[0] in ("diffuseTexture", "normalmapTexture", "transparent"): m[p[0]] = p[1].strip()
    d = path.parent
    return {"diff": d / m["diffuseTexture"] if "diffuseTexture" in m else None, "nor": d / m["normalmapTexture"] if "normalmapTexture" in m else None}

def split(pos, sk, vt, faces):
    """One vertex per (position, uv) pair, triangles, smooth normals."""
    n = np.zeros_like(pos); tris = []
    for c in faces:
        for k in range(1, len(c) - 1): tris.append((c[0], c[k], c[k + 1]))
    pi = np.array([[q[0] for q in t] for t in tris])
    fn = np.cross(pos[pi[:, 1]] - pos[pi[:, 0]], pos[pi[:, 2]] - pos[pi[:, 0]])
    for k in range(3): np.add.at(n, pi[:, k], fn)
    n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
    ids, order, out = {}, [], []
    for t in tris:
        for q in t:
            if q not in ids: ids[q] = len(order); order.append(q)
            out.append(ids[q])
    vi = np.array([o[0] for o in order]); ti = np.array([max(o[1], 0) for o in order])
    uv = vt[ti].copy(); uv[:, 1] = 1 - uv[:, 1]
    return pos[vi], n[vi], uv, sk[vi], np.array(out, np.uint32)

def noise(shape, cells, rng):
    im = Image.fromarray((rng.random((cells, cells)) * 255).astype(np.uint8)).resize((shape[1], shape[0]), Image.BICUBIC)
    return np.asarray(im, float) / 255

def weather(im, kind, c, seed):
    """Recolour bright fabric, drop the sample logo, add grime; rot and blood for the dead."""
    if kind == "eyes" or not c: return im
    rng = np.random.default_rng(seed); a = np.asarray(im, float); rgb = a[..., :3] / 255
    mx, mn = rgb.max(-1), rgb.min(-1); sat = (mx - mn) / np.maximum(mx, 1e-3); lum = rgb @ [0.3, 0.59, 0.11]
    n = 0.5 * noise(mx.shape, 9, rng) + 0.3 * noise(mx.shape, 34, rng) + 0.2 * noise(mx.shape, 140, rng)
    if kind.startswith("cloth") and not re.search("shoe|boot", kind) and "cloth" in c:
        tint = np.array([int(c["cloth"][i:i + 2], 16) for i in (1, 3, 5)]) / 255
        blue = (sat > 0.62) & (rgb[..., 2] >= mx - 1e-6) & (mx > 0.2); orange = (sat > 0.55) & (rgb[..., 0] >= mx - 1e-6) & (rgb[..., 1] > rgb[..., 2] * 1.4) & (mx > 0.45)
        whole = re.search("sweater|cap", kind); m = np.ones_like(blue) if whole else (blue | orange)
        if re.search("casualsuit0[24]|female_casualsuit", kind) or whole:
            v = np.where(orange & ~blue, 1.0, mx / max(np.median(mx[m]) if m.any() else 1, 1e-3)); v = np.clip(v, 0.35, 1.5)
            rgb = np.where(m[..., None], tint * v[..., None], rgb)
        elif re.search("pants", kind): rgb = 0.5 * rgb + 0.5 * lum[..., None] * np.array([0.8, 0.76, 0.7])
        else: rgb = 0.45 * rgb + 0.55 * (lum[..., None] * 1.5 * tint / max(tint.max(), 0.2))
        g = rgb @ [0.3, 0.59, 0.11]; rgb = 0.7 * rgb + 0.3 * g[..., None]      # sun-faded
    d = c.get("dirt", 0) * (0.35 if kind in ("skin",) and not c.get("rot") else 1)
    k = np.clip((n - 0.42) * 3.2, 0, 1)[..., None] * d
    rgb = rgb * (1 - 0.72 * k) + np.array([0.13, 0.10, 0.07]) * 0.45 * k
    rot = c.get("rot", 0)
    if rot:
        if kind == "skin":
            l = rgb @ [0.3, 0.59, 0.11]; rgb = rgb * (1 - 0.7 * rot) + 0.7 * rot * l[..., None] * np.array([0.86, 0.95, 0.74])
            q = np.clip((noise(mx.shape, 22, rng) - 0.62) * 5, 0, 1)[..., None] * rot; rgb = rgb * (1 - 0.7 * q) + np.array([0.2, 0.09, 0.09]) * 0.7 * q
        b = np.clip((0.6 * noise(mx.shape, 7, rng) + 0.4 * noise(mx.shape, 48, rng) - 0.60) * 9, 0, 1)[..., None] * rot
        rgb = rgb * (1 - 0.85 * b) + np.array([0.17, 0.02, 0.015]) * 0.85 * b
    out = np.dstack([np.clip(rgb * 255, 0, 255), a[..., 3:]]) if a.shape[-1] == 4 else np.clip(rgb * 255, 0, 255)
    return Image.fromarray(out.astype(np.uint8))

class Glb:
    def __init__(s): s.bin = bytearray(); s.views = []; s.acc = []; s.images = []; s.tex = []; s.mats = []; s.cache = {}
    def view(s, data, tgt=None):
        while len(s.bin) % 4: s.bin.append(0)
        v = {"buffer": 0, "byteOffset": len(s.bin), "byteLength": len(data)}
        if tgt: v["target"] = tgt
        s.bin += data; s.views.append(v); return len(s.views) - 1
    def accessor(s, a, ctype, typ, tgt=None, mm=False):
        e = {"bufferView": s.view(a.tobytes(), tgt), "componentType": ctype, "count": len(a) if typ != "SCALAR" else a.size, "type": typ}
        if mm: e["min"] = a.min(0).tolist(); e["max"] = a.max(0).tolist()
        s.acc.append(e); return len(s.acc) - 1
    def texture(s, path, size, alpha, kind="", look=None):
        if path is None or not path.exists(): return None
        if path not in s.cache:
            im = Image.open(path).convert("RGBA" if alpha else "RGB"); im.thumbnail((size, size), Image.LANCZOS)
            if look: im = weather(im, kind, look, len(s.images) + sum(map(ord, kind + look["skin"])))
            b = io.BytesIO(); im.save(b, "PNG") if alpha else im.save(b, "JPEG", quality=92)
            s.images.append({"bufferView": s.view(b.getvalue()), "mimeType": "image/png" if alpha else "image/jpeg", "name": path.stem})
            s.tex.append({"source": len(s.images) - 1}); s.cache[path] = len(s.tex) - 1
        return s.cache[path]

def build(name, c):
    bv = body_shape(c); g = Glb(); prims = []
    infos = []
    for part in c["parts"]:
        kind = "hair" if (sorted(MH.glob(f"packs/*/hair/{part}"))) else "clothes"
        f = sorted(find(f"{kind}/{part}/*.mhclo").parent.glob("*.mhclo"))[0]
        infos.append((kind, part, f, read_mhclo(f)))
    if not any(re.search("shoe|boot", p) for p in c["parts"]):
        f = find(f"clothes/{'shoes01' if c['g'] == 'male' else 'shoes05'}/*.mhclo"); infos.append(("clothes", "shoes", f, read_mhclo(f)))
    f = find("eyes/low-poly/low-poly.mhclo"); infos.append(("eyes", "eyes", f, read_mhclo(f)))
    for k in ("eyebrows/eyebrow001", "eyelashes/eyelashes01"):
        f = sorted(find(k + "/*.mhclo").parent.glob("*.mhclo"))[0]; infos.append(("hair", k.split("/")[1], f, read_mhclo(f)))
    hidden = set().union(*(i[3]["delete"] for i in infos))
    ground = np.mean([bv[i] for i in JOINTS["joint-ground"]], axis=0)
    def add(pos, sk, vt, faces, mat, kind):
        p, n, uv, s, idx = split((pos - ground) * SCALE, sk, vt, faces)
        top = np.argsort(-s, axis=1)[:, :4]; w = np.take_along_axis(s, top, 1)
        z = w.sum(1) < 1e-6; w[z] = [1, 0, 0, 0]; top[z] = [BONES.index("head"), 0, 0, 0]
        w = w / w.sum(1, keepdims=True); top[w <= 0] = 0
        m = {"name": kind, "doubleSided": kind.startswith("hair"), "pbrMetallicRoughness": {"metallicFactor": 0, "roughnessFactor": 0.75}}
        alpha = kind.startswith("hair")
        t = g.texture(mat["diff"], 1024 if alpha else 2048, alpha, kind, c)
        if t is not None: m["pbrMetallicRoughness"]["baseColorTexture"] = {"index": t}
        if alpha: m["alphaMode"] = "MASK"; m["alphaCutoff"] = 0.35
        t = g.texture(mat["nor"], 1024, False)
        if t is not None: m["normalTexture"] = {"index": t}
        g.mats.append(m)
        prims.append({"material": len(g.mats) - 1, "indices": g.accessor(idx, 5125, "SCALAR", 34963), "attributes": {
            "POSITION": g.accessor(p.astype("<f4"), 5126, "VEC3", 34962, True), "NORMAL": g.accessor(n.astype("<f4"), 5126, "VEC3", 34962),
            "TEXCOORD_0": g.accessor(uv.astype("<f4"), 5126, "VEC2", 34962), "JOINTS_0": g.accessor(top.astype("<u2"), 5123, "VEC4", 34962),
            "WEIGHTS_0": g.accessor(w.astype("<f4"), 5126, "VEC4", 34962)}})
    skin = material(sorted(find(f"skins/{c['skin']}/*.mhmat").parent.glob("*.mhmat"))[0])
    add(bv, W, BASE_VT, [q for grp, q in BASE_F if grp == "body" and not all(i in hidden for i, _ in q)], skin, "skin")
    for n_, (kind, part, f, info) in enumerate(infos):
        _, vt, faces = load_obj(f.parent / info["obj"]); pos, sk = fit(info, bv)
        if kind == "eyes": mat = material(find(f"eyes/materials/{c['eyes']}.mhmat")); slot = "eyes"
        else:
            mp = f.parent / info["mat"] if info["mat"] else sorted(f.parent.glob("*.mhmat"))[0]
            if not mp.exists(): mp = sorted(f.parent.glob("*.mhmat"))[0]
            hairlike = kind == "hair" or "beard" in part
            mat = material(mp); slot = ("hair_" if hairlike else "cloth_") + re.sub(r"\W", "_", part)
        add(pos, sk, vt, [q for _, q in faces], mat, slot)
    heads = {b: (np.mean([bv[i] for i in JOINTS[RIG[b]["head"]["cube_name"]]], axis=0) - ground) * SCALE for b in BONES}
    nodes, ibm = [], []
    for b in BONES:
        par = RIG[b]["parent"]; t = heads[b] - (heads[par] if par else 0)
        nodes.append({"name": "root" if b == "Root" else b, "translation": [float(x) for x in t],
                      **({"children": [BONES.index(x) for x in BONES if RIG[x]["parent"] == b]} if any(RIG[x]["parent"] == b for x in BONES) else {})})
        m = np.eye(4); m[:3, 3] = -heads[b]; ibm.append(m.T)
    nodes.append({"name": name, "mesh": 0, "skin": 0})
    ib = g.accessor(np.array(ibm, "<f4").reshape(-1, 16), 5126, "MAT4")
    js = {"asset": {"version": "2.0", "generator": "make_characters.py"}, "scene": 0, "scenes": [{"nodes": [0, len(nodes) - 1]}], "nodes": nodes,
          "meshes": [{"name": name, "primitives": prims}], "skins": [{"joints": list(range(len(BONES))), "inverseBindMatrices": ib, "skeleton": 0}],
          "materials": g.mats, "textures": g.tex, "images": g.images, "accessors": g.acc, "bufferViews": g.views, "buffers": [{"byteLength": len(g.bin)}]}
    j = json.dumps(js, separators=(",", ":")).encode(); j += b" " * (-len(j) % 4); b = bytes(g.bin) + b"\0" * (-len(g.bin) % 4)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / f"{name}.glb").write_bytes(struct.pack("<4sII", b"glTF", 2, 28 + len(j) + len(b)) + struct.pack("<I4s", len(j), b"JSON") + j + struct.pack("<I4s", len(b), b"BIN\0") + b)
    top_y = max(a["max"][1] for a in g.acc if "max" in a)
    print(f"{name}: {top_y:.2f} m, {sum(g.acc[p['indices']]['count'] for p in prims)//3} tris, {(len(j)+len(b))/1e6:.1f} MB")

if __name__ == "__main__":
    people = json.loads((ROOT / "Tools/characters.json").read_text())
    for n in (sys.argv[1:] or [k for k in people if not k.startswith("_")]): build(n, people[n])
