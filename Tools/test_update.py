#!/usr/bin/env python3
"""Tries a real update on this computer: a copy of the old version updates itself from a local server, then a broken update must undo itself.
Usage: test_update.py <old version> <new version>   (both made by Tools/release.sh ... linux)"""
import hashlib, http.server, json, os, pathlib, re, shutil, signal, subprocess, sys, tempfile, threading, time
ROOT = pathlib.Path(__file__).resolve().parent.parent; old, new = sys.argv[1:3]; work = pathlib.Path(tempfile.mkdtemp(prefix="uptest-", dir=ROOT / "Saved")); game = work / "game"; sent = [0, 0]; bad = []
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        f = ROOT / "Releases" / new / pathlib.Path(self.path).name
        if not f.is_file(): return self.send_error(404)
        n = f.stat().st_size; r = re.fullmatch(r"bytes=(\d+)-(\d+)", self.headers.get("Range", "")); a, b = (int(r[1]), min(int(r[2]), n - 1)) if r else (0, n - 1)
        self.send_response(206 if r else 200); self.send_header("Content-Length", str(b - a + 1)); r and self.send_header("Content-Range", f"bytes {a}-{b}/{n}"); self.end_headers()
        with open(f, "rb") as h: h.seek(a); self.wfile.write(h.read(b - a + 1))
        sent[0] += b - a + 1; sent[1] += 1
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start()
def ok(b, t): print("ok  " if b else "FAIL", t, flush=True); b or bad.append(t)
def run(until, secs, *extra):
    p = subprocess.Popen([str(game / "DeadSeason.sh"), "-RenderOffscreen", "-nosound", "-unattended", "-nosplash", "-ResX=640", "-ResY=360", f"-DSSaves={work}/saves", f"-UpdateFrom=http://127.0.0.1:{s.server_port}/", *extra], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True); t = time.time()
    while time.time() - t < secs and not until() and p.poll() is None: time.sleep(0.25)
    r = until(); alive = p.poll() is None
    if alive: os.killpg(p.pid, signal.SIGTERM); 
    try: p.wait(20)
    except subprocess.TimeoutExpired: os.killpg(p.pid, signal.SIGKILL); p.wait()
    return r, alive, time.time() - t
def version(): return json.loads((game / "DeadSeason/installed.json").read_text())["version"]
def whole(v):
    for f in json.loads((ROOT / f"Releases/{v}/update-linux.json").read_text())["files"]:
        p = game / f["path"]
        if not p.is_file() or hashlib.file_digest(open(p, "rb"), "sha256").hexdigest() != f["sha256"]: return print("  differs:", f["path"]) or False
    return True
shutil.copytree(ROOT / f"Releases/{old}/stage/DeadSeason-Unreal-{old}-linux", game, copy_function=lambda a, b: subprocess.run(["cp", "--reflink=auto", "-p", a, b], check=True)); up = game / "update"
ok(version() == old, f"starts as {old}")
r, _, t = run(lambda: (up / "plan.txt").exists(), 90); ok(r, f"downloaded in {t:.0f} s: {sent[0] / 1e6:.0f} MB in {sent[1]} requests, full download is {(ROOT / f'Releases/{new}/DeadSeason-Unreal-{new}-linux.zip').stat().st_size / 1e6:.0f} MB"); ok(version() == old, "nothing changes until the next start")
r, a, t = run(lambda: version() == new and not (up / "applied.txt").exists() and not (up / "old").exists(), 60, "-NoUpdate"); ok(r and a, f"swapped, restarted itself and reached the title in {t:.0f} s"); ok(version() == new, f"is {new} now"); ok(whole(new), "every file matches the release")
# an update whose game data is broken: two failed starts, then the old one returns
name = "DeadSeason/Content/Paks/DeadSeason-Linux.pak"; (up / "new" / name).parent.mkdir(parents=True, exist_ok=True); (up / "new" / name).write_bytes(b"broken" * 1000); (up / "plan.txt").write_text(name + "\nend\n")
for i in range(3): run(lambda: not (up / "applied.txt").exists() and (up / "failed").exists(), 12 if i < 2 else 40, "-NoUpdate")
ok((up / "failed").exists(), "the broken update was undone"); ok(whole(new), "every file is back as it was"); r, a, _ = run(lambda: False, 8, "-NoUpdate"); ok(a, "and it runs")
# a list that points outside the game folder must be refused
(work / "victim").write_text("safe"); (up / "new").mkdir(parents=True, exist_ok=True); (up / "plan.txt").write_text("../victim\nend\n"); run(lambda: not (up / "plan.txt").exists(), 15, "-NoUpdate"); ok((work / "victim").read_text() == "safe" and not (up / "plan.txt").exists(), "a list pointing outside the game folder is refused")
s.shutdown(); print("ALL OK" if not bad else f"{len(bad)} FAILED"); print(work); sys.exit(bool(bad))
