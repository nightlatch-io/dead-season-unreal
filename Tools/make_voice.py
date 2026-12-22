#!/usr/bin/env python3
"""Records the lines the game reads aloud, with Kokoro (Apache 2.0 model, run by kokoro-onnx, MIT). A generated voice, not an actor.
Writes raw_assets/voice/V_<key>.wav; the key is the first 16 hex digits of the line's MD5, as in ADSWorld::Say. Lines already recorded are kept.
Usage: <python with kokoro_onnx> -B -I Tools/make_voice.py <folder with kokoro-v1.0.onnx and voices-v1.0.bin> [--list]"""
import hashlib, json, pathlib, re, sys, wave
ROOT = pathlib.Path(__file__).resolve().parent.parent; DATA = ROOT / "Content/Data"; OUT = ROOT / "raw_assets/voice"; VOICE, SPEED = "am_michael", 0.92
def load(n): return json.loads((DATA / n).read_text(encoding="utf-8"))
def rows(o): return o if isinstance(o, list) else next((rows(v) for v in o.values() if isinstance(v, list)), [v for v in o.values() if isinstance(v, dict)])
lines = ["Build a wall before the dead find us.", "Something's out there. On the road.", "A quiet night. The wall kept the dead away.", "The nest burns.", "There aren't enough beds. Morale will suffer.", "The dead are at the walls!", "The dead are at the wall. The gate stays shut.",
         "You can't sleep with the dead at the walls!", "With no standing wall, the survivors barricaded the farmhouse.", "They broke through the wall. Repair it before the next horde.", "Stores were trampled and spoiled.", "A nest. The dead inside are still for now."]
for s in rows(load("survivors.json")):
    t = s.get("trait", {}); lines += [s.get("bio", ""), f"{t.get('name', '')}: {t.get('desc', '')}" if t else "", f"{s['name']} has fallen."]
for q in rows(load("quests.json")): lines.append(q.get("desc", ""))
S = load("seasons.json")
for s in S.get("seasons", rows(S)) if isinstance(S, dict) else S:
    if isinstance(s, dict) and "name" in s and "desc" in s: lines.append(f"{s['name']} has come. {s['desc']}")
def notes(o):
    if isinstance(o, dict):
        if o.get("type") == "note": lines.append(o.get("text", ""))
        for v in o.values(): notes(v)
    elif isinstance(o, list):
        for v in o: notes(v)
for f in sorted((DATA / "areas").glob("*.json")): a = json.loads(f.read_text(encoding="utf-8")); lines += [a.get("desc", ""), f"{a.get('name', '')} has been reclaimed! It will now supply the homestead each dawn."]; notes(a)
todo = {}
for l in lines:
    for p in re.split(r"[\r\n]+", l):
        p = p.strip()
        if re.search("[A-Za-z]", p): todo["V_" + hashlib.md5(p.encode()).hexdigest()[:16]] = p
print(len(todo), "lines,", sum(map(len, todo.values())), "letters")
if "--list" in sys.argv: [print(k, v) for k, v in todo.items()]; sys.exit()
import numpy as np
from kokoro_onnx import Kokoro
OUT.mkdir(parents=True, exist_ok=True); m = pathlib.Path(sys.argv[1]); k = Kokoro(str(m / "kokoro-v1.0.onnx"), str(m / "voices-v1.0.bin")); made = 0
for key, text in todo.items():
    f = OUT / (key + ".wav")
    if f.exists(): continue
    t = re.sub(r"\bST\b", "Street", text); t = re.sub(r"\b[A-Z]{2,}\b", lambda x: x.group(0).capitalize(), t).replace(" - ", ", "); bits = []
    for part in [x.strip() for x in re.findall(r"[^.!?]+[.!?]*[\"']?", t) if re.search("[A-Za-z0-9]", x)]:
        x, sr = k.create(part, voice=VOICE, speed=SPEED, lang="en-us"); bits += [x, np.zeros(int(sr * 0.28), x.dtype)]
    x = np.concatenate(bits); x = np.tanh(x / np.sqrt((x ** 2).mean()) * 0.11 * 1.6); x *= min(1, 0.92 / np.abs(x).max()); tmp = f.with_suffix(".part")
    with wave.open(str(tmp), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); w.writeframes((x * 32767).astype("<i2").tobytes())
    tmp.rename(f); made += 1
print("recorded", made)
