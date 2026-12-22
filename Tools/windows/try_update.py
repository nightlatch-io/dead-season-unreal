"""Runs on the Windows PC (Tools/windows/test_update.sh): an older copy updates itself from a local server, then a broken update must undo itself.
try_update.py <folder holding old.zip, new.zip, update-windows.json> <old version> <new version>"""
import hashlib, http.server, json, pathlib, re, subprocess, sys, threading, time, zipfile
work = pathlib.Path(sys.argv[1]); old, new = sys.argv[2:4]; game = work / "g"; bad = []; sent = [0]; EXE = "DeadSeason-Win64-Shipping.exe"
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        n = pathlib.PurePosixPath(self.path).name; f = work / ("new.zip" if n.endswith(".zip") else n)
        if not f.is_file(): return self.send_error(404)
        n = f.stat().st_size; r = re.fullmatch(r"bytes=(\d+)-(\d+)", self.headers.get("Range", "")); a, b = (int(r[1]), min(int(r[2]), n - 1)) if r else (0, n - 1)
        self.send_response(206 if r else 200); self.send_header("Content-Length", str(b - a + 1)); r and self.send_header("Content-Range", f"bytes {a}-{b}/{n}"); self.end_headers()
        with open(f, "rb") as h: h.seek(a); self.wfile.write(h.read(b - a + 1))
        sent[0] += b - a + 1
s = http.server.ThreadingHTTPServer(("127.0.0.1", 0), H); threading.Thread(target=s.serve_forever, daemon=True).start()
def ok(b, t): print("ok  " if b else "FAIL", t, flush=True); b or bad.append(t)
with zipfile.ZipFile(work / "old.zip") as z: top = z.namelist()[0].split("/")[0]; z.extractall(work)
(work / top).rename(game); up = game / "update"
def mine():          # only copies started from this test folder
    q = subprocess.run(["powershell", "-NoProfile", "-Command", f"Get-Process -Name 'DeadSeason*' -ErrorAction SilentlyContinue | ? {{ $_.Path -like '{game}*' }} | % Id"], capture_output=True, text=True).stdout.split(); return [int(x) for x in q]
def run(until, secs, *extra):
    subprocess.Popen([str(game / "DeadSeason.exe"), "-RenderOffscreen", "-nosound", "-unattended", "-nosplash", "-ResX=640", "-ResY=360", f"-DSSaves={work}\\saves", f"-UpdateFrom=http://127.0.0.1:{s.server_port}/", *extra], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); t = time.time(); time.sleep(3)
    while time.time() - t < secs and not until() and mine(): time.sleep(0.5)
    r = until(); time.sleep(1); alive = mine()
    for p in alive: subprocess.run(["taskkill", "/F", "/PID", str(p)], capture_output=True)
    time.sleep(2); return r, bool(alive), time.time() - t
def version(): return json.loads((game / "DeadSeason/installed.json").read_text())["version"]
def whole():
    for f in json.loads((work / "update-windows.json").read_text())["files"]:
        p = game / f["path"]
        if not p.is_file() or hashlib.sha256(p.read_bytes()).hexdigest() != f["sha256"]: return print("  differs:", f["path"]) or False
    return True
ok(version() == old, f"starts as {old}")
r, _, t = run(lambda: (up / "plan.txt").exists(), 120); ok(r, f"downloaded in {t:.0f} s: {sent[0] / 1e6:.0f} MB, full download is {(work / 'new.zip').stat().st_size / 1e6:.0f} MB"); ok(version() == old, "nothing changes until the next start")
r, a, t = run(lambda: version() == new and not (up / "applied.txt").exists() and not (up / "old").exists(), 90, "-NoUpdate"); ok(r and a, f"swapped, restarted itself and reached the title in {t:.0f} s"); ok(version() == new, f"is {new} now"); ok(whole(), "every file matches the release")
name = next(p for p in (game / "DeadSeason/Content/Paks").glob("DeadSeason*.pak")).relative_to(game).as_posix(); (up / "new" / name).parent.mkdir(parents=True, exist_ok=True); (up / "new" / name).write_bytes(b"broken" * 1000); (up / "plan.txt").write_bytes((name + "\nend\n").encode())
for i in range(3): run(lambda: not (up / "applied.txt").exists() and (up / "failed").exists(), 15 if i < 2 else 60, "-NoUpdate")
ok((up / "failed").exists(), "the broken update was undone"); ok(whole(), "every file is back as it was"); r, a, _ = run(lambda: False, 12, "-NoUpdate"); ok(a, "and it runs")
(work / "victim").write_text("safe"); (up / "new").mkdir(parents=True, exist_ok=True); (up / "plan.txt").write_bytes(b"../victim\nend\n"); run(lambda: not (up / "plan.txt").exists(), 20, "-NoUpdate"); ok((work / "victim").read_text() == "safe" and not (up / "plan.txt").exists(), "a list pointing outside the game folder is refused")
s.shutdown(); print("ALL OK" if not bad else f"{len(bad)} FAILED"); sys.exit(bool(bad))
