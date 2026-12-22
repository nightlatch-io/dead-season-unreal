#!/usr/bin/env python3
"""Fails if a package holds an Unreal plugin that Epic marks NoRedist, or a remote-control tool. check_plugins.py Packaged/<platform>/Manifest_UFSFiles_*.txt"""
import os, pathlib, re, sys
ue = pathlib.Path(os.environ.get("UE_ROOT", pathlib.Path.home() / "unreal engine")) / "Engine/Plugins"
on = set(re.findall(r"([^/\\\s]+)\.uplugin", open(sys.argv[1], errors="ignore").read()))
info = {f.stem: f.read_text(encoding="utf-8-sig", errors="ignore") for f in ue.rglob("*.uplugin") if f.stem in on}      # some of these files aren't strict JSON
bad = sorted(n for n in on if re.search(r'"NoRedist"\s*:\s*true', info.get(n, ""), re.I) or "Toolset" in n or n == "ModelContextProtocol")
print(len(on), "plugins on:", " ".join(sorted(on))); print("NOT ALLOWED:", bad) if bad else print("none that can't ship" if on else "NO PLUGINS LISTED: this list can't be checked")
sys.exit(1 if bad or not on else 0)
