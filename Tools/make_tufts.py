#!/usr/bin/env python3
"""Arrange single grass and bush models into ready-made clumps, so one instance covers some ground.
Writes raw_assets/polyhaven/<source>/<clump>.gltf beside each source, reusing its data."""
import copy, json, math, pathlib, random
ROOT = pathlib.Path(__file__).resolve().parent.parent / "raw_assets/polyhaven"
# clump: (source, node endings, how many, spread in m, scale)
CLUMPS = {"tuft_tall": ("grass_medium_01", ("tall_a_LOD0", "tall_b_LOD0", "tall_c_LOD0"), 9, 0.34, 1.9), "tuft_mid": ("grass_medium_02", ("_c", "_e"), 4, 0.36, 1.35),
          "tuft_low": ("grass_medium_01", ("small_b_LOD0", "mid_c_LOD0", "small_a_LOD0"), 6, 0.45, 1.5), "bush_dry": ("wild_rooibos_bush", ("_c", "_d"), 2, 0.3, 1.5), "bush_big": ("wild_rooibos_bush", ("_a",), 1, 0.0, 1.5)}
for name, (src, ends, count, spread, scale) in CLUMPS.items():
    j = json.loads((ROOT / src / f"{src}.gltf").read_text()); rng = random.Random(name); pick = [[n for n in j["nodes"] if n["name"].endswith(e)][0] for e in ends]; nodes = []
    for i in range(count):
        n = copy.deepcopy(pick[i % len(pick)]); a = i * 2.4; r = spread * math.sqrt(i / max(count - 1, 1)); y = rng.uniform(0, 2 * math.pi); s = scale * rng.uniform(0.8, 1.15)
        n.update(name=f"{name}_{i}", translation=[r * math.cos(a), 0, r * math.sin(a)], rotation=[0, math.sin(y / 2), 0, math.cos(y / 2)], scale=[s, s, s]); nodes.append(n)
    for m in j["materials"]:                    # cut-out leaves; the source says see-through, which draws badly
        if m.get("alphaMode") == "BLEND": m.update(alphaMode="MASK", alphaCutoff=0.35)
    used = sorted({n["mesh"] for n in nodes}); j["meshes"] = [j["meshes"][k] for k in used]
    for n in nodes: n["mesh"] = used.index(n["mesh"])
    j["nodes"] = nodes; j["scenes"] = [{"nodes": list(range(len(nodes)))}]; j["scene"] = 0
    (ROOT / src / f"{name}.gltf").write_text(json.dumps(j)); print(name, len(nodes), "parts")
