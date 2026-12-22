#!/usr/bin/env python3
"""Quick front and side software render of character .glb files, to check them without Unreal."""
import io, json, pathlib, struct, sys
import numpy as np
from PIL import Image
def load(p):
    b = p.read_bytes(); n = struct.unpack("<I", b[12:16])[0]; j = json.loads(b[20:20 + n]); return j, b[28 + n:]
def acc(j, d, i):
    a = j["accessors"][i]; v = j["bufferViews"][a["bufferView"]]; t = {5126: "<f4", 5125: "<u4", 5123: "<u2"}[a["componentType"]]
    k = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[a["type"]]; r = np.frombuffer(d, t, a["count"] * k, v["byteOffset"]); return r.reshape(-1, k) if k > 1 else r
def draw(p, H=520, Wd=260):
    j, d = load(p); views = []
    for yaw in (0, 1.2):
        img = np.full((H, Wd, 3), 60, np.uint8); zb = np.full((H, Wd), -1e9); c, s = np.cos(yaw), np.sin(yaw)
        for pr in j["meshes"][0]["primitives"]:
            P = acc(j, d, pr["attributes"]["POSITION"]); N = acc(j, d, pr["attributes"]["NORMAL"]); U = acc(j, d, pr["attributes"]["TEXCOORD_0"]); I = acc(j, d, pr["indices"]).reshape(-1, 3)
            m = j["materials"][pr["material"]]; t = m["pbrMetallicRoughness"].get("baseColorTexture"); T = None
            if t: v = j["bufferViews"][j["images"][j["textures"][t["index"]]["source"]]["bufferView"]]; T = np.array(Image.open(io.BytesIO(d[v["byteOffset"]:v["byteOffset"] + v["byteLength"]])).convert("RGBA"))
            R = np.array([[c, 0, s], [0, 1, 0], [-s, 0, c]]); Q = P @ R.T; M = N @ R.T
            # splat dense samples over each triangle
            g = np.array([(a, b) for a in np.linspace(0, 1, 7) for b in np.linspace(0, 1, 7) if a + b <= 1]); w = np.c_[1 - g.sum(1), g]
            q = np.einsum("kv,tvc->tkc", w, Q[I]).reshape(-1, 3); u = np.einsum("kv,tvc->tkc", w, U[I]).reshape(-1, 2); l = np.einsum("kv,tvc->tkc", w, M[I]).reshape(-1, 3)
            x = (Wd / 2 + q[:, 0] * H / 1.95).astype(int); y = (H - 8 - q[:, 1] * H / 1.95).astype(int); ok = (x >= 0) & (x < Wd) & (y >= 0) & (y < H)
            col = np.full((len(q), 4), 200.) if T is None else T[(np.clip(u[:, 1] % 1, 0, .999) * T.shape[0]).astype(int), (np.clip(u[:, 0] % 1, 0, .999) * T.shape[1]).astype(int)].astype(float)
            ok &= col[:, 3] > 90; shade = np.clip(np.abs(l @ np.array([.3, .5, .8])), .25, 1)[:, None]; col = col[:, :3] * shade
            o = np.argsort(q[:, 2]); o = o[ok[o]]; o = o[q[o, 2] > zb[y[o], x[o]]]; img[y[o], x[o]] = col[o]; np.maximum.at(zb, (y[o], x[o]), q[o, 2])
        views.append(img)
    return np.concatenate(views, 1)
fs = [pathlib.Path(a) for a in sys.argv[2:]]; ims = [draw(f) for f in fs]
rows = [np.concatenate(ims[i:i + 4] + [np.zeros_like(ims[0])] * (4 - len(ims[i:i + 4])), 1) for i in range(0, len(ims), 4)]
Image.fromarray(np.concatenate(rows)).save(sys.argv[1])
