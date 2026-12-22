#!/usr/bin/env python3
"""Cut film-quality trees down to game size: keep a sample of the leaves, enlarged so the canopy stays full,
and only the biggest branches. Writes <name>_thin.gltf beside each source."""
import json, pathlib, sys
import numpy as np
ROOT = pathlib.Path(__file__).resolve().parent.parent / "raw_assets/polyhaven"
# name: (leaf triangles, branch triangles) per mesh
WANT = {"jacaranda_tree": (70000, 45000), "tree_small_02": (60000, 20000), "island_tree_02": (50000, 25000),
        "fir_sapling": (16000, 1000), "pine_sapling_small": (16000, 1000)}
CT = {5126: "<f4", 5125: "<u4", 5123: "<u2", 5121: "u1"}; NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}

def components(tri, nv):
    """Connected component label per vertex (numpy min-label propagation with pointer jumping)."""
    lab = np.arange(nv)
    while True:
        m = lab[tri].min(1); new = lab.copy()
        for k in range(3): np.minimum.at(new, tri[:, k], m)
        while True:
            j = new[new]
            if (j == new).all(): break
            new = j
        if (new == lab).all(): return lab
        lab = new

def run(name):
    d = ROOT / name; j = json.loads((d / f"{name}.gltf").read_text())
    bufs = [np.fromfile(d / b["uri"], np.uint8) for b in j["buffers"]]
    def acc(i):
        a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]; t = np.dtype(CT[a["componentType"]]); k = NC[a["type"]]
        o = v.get("byteOffset", 0) + a.get("byteOffset", 0); st = v.get("byteStride", t.itemsize * k)
        raw = bufs[v["buffer"]][o:o + st * (a["count"] - 1) + t.itemsize * k]
        r = np.lib.stride_tricks.as_strided(raw, (a["count"], t.itemsize * k), (st, 1)).copy().view(t); return r[:, 0] if k == 1 else r
    out, views, accs, blob = bytearray(), [], [], 0
    def put(arr, typ):
        arr = np.ascontiguousarray(arr); views.append({"buffer": 0, "byteOffset": len(out), "byteLength": arr.nbytes})
        a = {"bufferView": len(views) - 1, "componentType": 5125 if arr.dtype == np.uint32 else 5126, "count": len(arr), "type": typ}
        if typ == "VEC3": a["min"], a["max"] = arr.min(0).tolist(), arr.max(0).tolist()
        out.extend(arr.tobytes()); out.extend(b"\0" * (-len(out) % 4)); accs.append(a); return len(accs) - 1
    rng = np.random.default_rng(7); rep = []
    for m in j["meshes"]:
        for p in m["primitives"]:
            at = {k: acc(i) for k, i in p["attributes"].items() if k in ("POSITION", "NORMAL", "TEXCOORD_0")}
            tri = acc(p["indices"]).astype(np.int64).reshape(-1, 3); P = at["POSITION"].astype(np.float32); n0 = len(tri)
            mat = j["materials"][p["material"]]["name"]; leaf = any(w in mat for w in ("leaves", "twig")); branch = "branches" in mat and n0 > 2000
            want = WANT[name][0 if leaf else 1]
            if (leaf or branch) and n0 > want:
                lab = components(tri, len(P)); u, inv = np.unique(lab, return_inverse=True); cnt = np.bincount(inv[tri[:, 0]], minlength=len(u))
                nv = np.bincount(inv); c = np.stack([np.bincount(inv, P[:, k]) / nv for k in range(3)], 1)
                if leaf:
                    order = rng.permutation(len(u)); keep = np.zeros(len(u), bool); keep[order[np.cumsum(cnt[order]) <= want]] = True
                    s = min((n0 / max(cnt[keep].sum(), 1)) ** 0.5, 3.2); P = (c[inv] + (P - c[inv]) * s).astype(np.float32)
                else:
                    r = np.zeros(len(u)); np.maximum.at(r, inv, np.linalg.norm(P - c[inv], axis=1))
                    order = np.argsort(-r); keep = np.zeros(len(u), bool); keep[order[np.cumsum(cnt[order]) <= want]] = True; s = 1
                    if not keep.any(): keep[:] = True      # one connected piece: Unreal's own reducer handles it
                tri = tri[keep[inv[tri[:, 0]]]]; rep.append(f"{mat}: {len(u)} pieces, {n0} -> {len(tri)} (x{s:.1f})")
            else: rep.append(f"{mat}: {n0}")
            used, ti = np.unique(tri, return_inverse=True); at["POSITION"] = P
            p["attributes"] = {k: put(v[used].astype(np.float32), "VEC2" if k == "TEXCOORD_0" else "VEC3") for k, v in at.items()}
            p["indices"] = put(ti.reshape(-1).astype(np.uint32), "SCALAR")
    for mt in j["materials"]:
        if any(w in mt["name"] for w in ("leaves", "twig")): mt["alphaMode"] = "MASK"; mt["alphaCutoff"] = 0.4; mt["doubleSided"] = True
    j["accessors"], j["bufferViews"], j["buffers"] = accs, views, [{"uri": f"{name}_thin.bin", "byteLength": len(out)}]
    (d / f"{name}_thin.bin").write_bytes(out); (d / f"{name}_thin.gltf").write_text(json.dumps(j))
    print(name, "%.1f MB" % (len(out) / 1e6), "|", "; ".join(rep))
for n in sys.argv[1:] or WANT: run(n)
