#!/usr/bin/env bash
# CC0 character sources: MakeHuman base mesh, rig and targets (MPFB2 data) and
# the CC0-only MakeHuman asset packs. Zips are checked before unpacking.
set -euo pipefail
cd "$(dirname "$0")/.."
D=raw_assets/makehuman; mkdir -p "$D/zips" "$D/packs" "$D/base"
B=https://files.makehumancommunity.org/asset_packs
get() { [ -s "$2" ] || { curl -fsSL --retry 3 -m 900 -o "$2.part" "$1" && mv "$2.part" "$2"; }; }
pids=()
for p in makehuman_system_assets skins01 skins02 bodyparts05 hats01 shirts01 pants01 shoes01 system_clothes_materials01; do
  get "$B/$p/${p}_cc0.zip" "$D/zips/$p.zip" & pids+=($!)
done
R=https://raw.githubusercontent.com/makehumancommunity/mpfb2/master
for f in src/mpfb/data/3dobjs/base.obj src/mpfb/data/rigs/standard/rig.game_engine.json src/mpfb/data/rigs/standard/weights.game_engine.json LICENSE.ASSETS.md; do
  get "$R/$f" "$D/base/$(basename "$f")" & pids+=($!)
done
for a in african asian caucasian; do for s in male female; do for g in young old; do
  get "$R/src/mpfb/data/targets/macrodetails/$a-$s-$g.target.gz" "$D/base/$a-$s-$g.target.gz" & pids+=($!)
done; done; done
for s in male female; do for g in young old; do for m in averagemuscle maxmuscle minmuscle; do for w in averageweight maxweight minweight; do
  get "$R/src/mpfb/data/targets/macrodetails/universal-$s-$g-$m-$w.target.gz" "$D/base/universal-$s-$g-$m-$w.target.gz" & pids+=($!)
done; done; done; done
for p in "${pids[@]}"; do wait "$p"; done
python3 -I - "$D" <<'P'
import pathlib, sys, zipfile
d = pathlib.Path(sys.argv[1]); out = (d / "packs").resolve()
for z in sorted((d / "zips").glob("*.zip")):
    with zipfile.ZipFile(z) as f:
        for n in f.infolist():
            t = (out / z.stem / n.filename).resolve()
            if (out / z.stem).resolve() not in t.parents and t != (out / z.stem).resolve(): raise SystemExit(f"unsafe path in {z}: {n.filename}")
        f.extractall(out / z.stem)
    print(z.stem, "ok")
P
du -sh "$D"
