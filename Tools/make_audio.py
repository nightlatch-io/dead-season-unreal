#!/usr/bin/env python3
"""Makes every sound and piece of music in the game from scratch. Writes raw_assets/audio/*.wav."""
import pathlib, sys, wave, zlib
import numpy as np
SR = 44100; OUT = pathlib.Path(__file__).resolve().parent.parent / "raw_assets/audio"; OUT.mkdir(parents=True, exist_ok=True)
rng = np.random.default_rng(1)
def t(s): return np.arange(int(s * SR)) / SR
def noise(s): return rng.standard_normal(int(s * SR))
def band(x, lo, hi, soft=0.25):           # smooth band filter in the frequency domain
    f = np.fft.rfftfreq(len(x), 1 / SR) + 1e-9; g = 1 / (1 + (lo / f) ** (2 / soft)) / (1 + (f / hi) ** (2 / soft)); return np.fft.irfft(np.fft.rfft(x) * g, len(x))
def env(s, a, d, p=1.0): x = t(s); return np.minimum(x / max(a, 1e-4), 1) * np.exp(-np.maximum(x - a, 0) / d) ** p
def ring(s, parts): x = t(s); return sum(a * np.sin(2 * np.pi * f * x + i) * np.exp(-x / d) for i, (f, a, d) in enumerate(parts))
def at(total, items):
    y = np.zeros(int(total * SR))
    for s, x in items: i = int(s * SR); n = min(len(x), len(y) - i); y[i:i + n] += x[:n] if n > 0 else 0
    return y
def room(x, s=0.5, wet=0.25, lo=200, hi=3500): k = band(noise(s), lo, hi) * np.exp(-t(s) / (s / 5)); k /= np.sqrt((k ** 2).sum()); n = len(x) + len(k); return np.pad(x, (0, len(k))) + wet * np.fft.irfft(np.fft.rfft(x, n) * np.fft.rfft(k, n), n)
def sweep(f): return np.sin(2 * np.pi * np.cumsum(f) / SR)
def save(name, x, peak=0.8, loop=0.0):
    if loop: n = int(loop * SR); r = np.sqrt(np.linspace(0, 1, n)); x = np.concatenate([x[-n:] * r[::-1] + x[:n] * r, x[n:-n]])       # tail melts into head
    x = np.tanh(x / np.abs(x).max() * 1.15); x = x / np.abs(x).max() * peak
    if not loop: k = min(600, len(x)); x[-k:] *= np.linspace(1, 0, k)
    with wave.open(str(OUT / f"{name}.wav"), "wb") as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype("<i2").tobytes())

def thud(s, f0, f1, d): x = t(s); return sweep(f1 + (f0 - f1) * np.exp(-x / 0.03)) * np.exp(-x / d)
def gun(s, crack, boom, tail): return room(band(noise(s), 900, 9000) * env(s, 0.0005, crack) * 1.3 + band(noise(s), 90, 900) * env(s, 0.001, boom) + 0.9 * thud(s, 170, 45, 0.09), 1.3, tail, 120, 2200)
def voice(s, f0, f1, rough, formants):     # a throat: a rough buzz through a few resonances
    x = t(s); f = np.linspace(f0, f1, len(x)) * (1 + 0.05 * band(noise(s), 1, 12) / 0.02 * 0.02 + 0.03 * np.sin(2 * np.pi * 5.3 * x)); ph = np.cumsum(f) / SR; buzz = 2 * (ph % 1) - 1; buzz = buzz * (1 + rough * band(noise(s), 15, 70) * 8) + 0.25 * noise(s)
    return sum(a * band(buzz, c * 0.86, c * 1.16, 0.12) for c, a in formants) * np.sin(np.pi * np.linspace(0, 1, len(x)) ** 0.6) ** 1.2
def knock(f, d=0.05, s=0.25): return ring(s, [(f, 1, d), (f * 2.3, 0.5, d * 0.6), (f * 3.9, 0.3, d * 0.4)]) + 0.5 * band(noise(s), f, f * 9) * env(s, 0.0005, d * 0.4)

save("ui_move", knock(1100, 0.012, 0.07), 0.22); save("ui_accept", at(0.22, [(0, knock(620, 0.03, 0.12)), (0.05, knock(930, 0.035, 0.15))]), 0.35)
save("ui_back", at(0.2, [(0, knock(700, 0.03, 0.12)), (0.05, knock(460, 0.035, 0.14))]), 0.32); save("ui_deny", at(0.25, [(0, knock(210, 0.05, 0.12)), (0.09, knock(190, 0.05, 0.15))]), 0.4)
save("bell", room(ring(3.5, [(196, .9, 1.6), (392.8, .7, 1.2), (466, .45, 0.9), (587, .5, 0.7), (784, .35, 0.5), (1175, .2, 0.3), (1570, .12, 0.2)]) + 0.4 * band(noise(3.5), 1500, 6000) * env(3.5, 0.0005, 0.02), 1.5, 0.35), 0.75)
save("hammer", room(at(0.75, [(0, knock(330, 0.05)), (0.3, knock(355, 0.05) * 0.9), (0.55, knock(318, 0.05, 0.2) * 1.05)]), 0.4, 0.2), 0.6)
save("chop", room(knock(190, 0.06, 0.35) + 0.8 * band(noise(0.35), 400, 3500) * env(0.35, 0.0005, 0.03), 0.4, 0.2), 0.7)
crack = at(2.6, [(k, band(noise(0.12), 500, 5000) * env(0.12, 0.0005, 0.015) * a) for k, a in ((0, 1), (.13, .6), (.3, .9), (.42, .5), (.6, .8), (.75, .7))])
save("tree_fall", room(crack + at(2.6, [(0.4, band(noise(1.3), 300, 4500) * np.linspace(0, 0.7, int(1.3 * SR)) ** 2), (1.65, thud(0.9, 110, 38, 0.22) * 1.6 + band(noise(0.9), 200, 3000) * env(0.9, 0.002, 0.18))]), 0.8, 0.2), 0.8)
save("swing", band(noise(0.26), 350, 2200) * np.sin(np.pi * np.linspace(0, 1, int(0.26 * SR)) ** 0.7) ** 3, 0.3)
save("hit", thud(0.3, 200, 60, 0.05) + 0.9 * band(noise(0.3), 250, 1800) * env(0.3, 0.0008, 0.035) + 0.35 * band(noise(0.3), 1800, 6000) * env(0.3, 0.0005, 0.012), 0.7)
save("wall_hit", room(knock(120, 0.11, 0.5) + 0.7 * thud(0.5, 130, 48, 0.1) + 0.4 * band(noise(0.5), 700, 4000) * env(0.5, 0.002, 0.05), 0.5, 0.25), 0.7)
save("step", band(noise(0.13), 180, 1600) * env(0.13, 0.004, 0.028) + 0.5 * thud(0.13, 95, 55, 0.03), 0.3)
save("hurt", 0.8 * voice(0.38, 165, 105, 0.5, ((620, 1), (1150, .6), (2500, .25))) + 0.02 * thud(0.38, 170, 60, 0.05), 0.55)
save("groan", room(voice(1.7, 92, 66, 1.4, ((430, 1), (900, .55), (2300, .16))), 0.6, 0.2), 0.5); save("zombie_die", room(voice(0.95, 120, 52, 1.8, ((520, 1), (980, .6), (2600, .2))), 0.5, 0.2), 0.6)
save("pickup", at(0.3, [(0, band(noise(0.16), 900, 5500) * env(0.16, 0.02, 0.035)), (0.1, knock(520, 0.02, 0.12) * 0.6)]), 0.35); save("use", at(0.5, [(0, band(noise(0.22), 1200, 6000) * env(0.22, 0.05, 0.05)), (0.24, band(noise(0.22), 900, 5000) * env(0.22, 0.04, 0.05))]), 0.35)
save("click", knock(1900, 0.008, 0.06) + 0.4 * band(noise(0.06), 2500, 9000) * env(0.06, 0.0003, 0.006), 0.35); save("reload", at(0.85, [(0, knock(1300, 0.012, 0.1)), (0.22, knock(800, 0.02, 0.12)), (0.62, knock(1500, 0.015, 0.1) * 1.2)]), 0.45)
save("gunshot", gun(0.5, 0.028, 0.07, 0.4)); save("rifle", gun(0.7, 0.04, 0.12, 0.6), 0.9); save("shotgun", gun(0.7, 0.05, 0.16, 0.5), 0.9)
save("bow", ring(0.35, [(105, 1, 0.07), (212, .6, 0.05), (330, .4, 0.03)]) + 0.5 * band(noise(0.35), 900, 5000) * env(0.35, 0.001, 0.03), 0.5)
save("burst", room(thud(0.8, 120, 40, 0.16) + band(noise(0.8), 150, 1800) * env(0.8, 0.002, 0.14), 0.6, 0.3), 0.85); save("burn", room(band(noise(1.6), 120, 1500) * env(1.6, 0.12, 0.5) + 0.7 * band(noise(1.6), 2000, 8000) * (rng.random(int(1.6 * SR)) > 0.9985) * 25, 0.5, 0.2), 0.7)

# places: long loops
def slow(s, lo, hi): x = band(noise(s), lo, hi, 0.5); return x / np.abs(x).max()
save("wind", band(noise(34), 90, 700) * (0.55 + 0.45 * slow(34, 0.02, 0.25)) + 0.35 * band(noise(34), 500, 1400, 0.1) * np.maximum(0, slow(34, 0.03, 0.3)), 0.5, 4)
x = t(34); chirp = lambda f, r, ph, g: np.sin(2 * np.pi * f * x) * np.maximum(0, np.sin(2 * np.pi * 27 * x)) * (np.sin(2 * np.pi * r * x + ph) > 0.35) * g
save("night", band(chirp(3900, 0.9, 0, .35) + chirp(4350, 0.63, 2, .22) + chirp(3550, 1.2, 4, .16), 2500, 6500) + 0.5 * band(noise(34), 80, 500) * (0.5 + 0.5 * slow(34, 0.03, 0.2)) * 1.3, 0.35, 4)
save("rain", band(noise(24), 500, 9000) * (0.8 + 0.2 * slow(24, 0.05, 0.5)) + 0.8 * band(noise(24), 100, 500), 0.4, 3)

# music: bowed strings and a distant piano, slow and sparse, all in D minor
N = {n: 440 * 2 ** ((i - 9) / 12) for i, n in enumerate("C C# D D# E F F# G G# A Bb B".split())}
def hz(n): return N[n[:-1]] * 2.0 ** (int(n[-1]) - 4)
def bow(f, s, g=1.0, bright=6): x = t(s); vib = 1 + 0.0035 * np.sin(2 * np.pi * 4.7 * x + f) * np.minimum(x / 2, 1); y = sum(np.sin(2 * np.pi * np.cumsum(f * d * vib) / SR * k + k) / k ** 1.35 for k in range(1, bright + 1) for d in (0.9985, 1.0017)); return g * y * np.sin(np.pi * np.clip(x / s, 0, 1)) ** 0.8
def key(f, s=5.0, g=1.0): x = t(s); return g * sum(np.sin(2 * np.pi * f * k * (1 + 0.0004 * k * k) * x) * np.exp(-x * (0.7 + 0.5 * k)) / k ** 1.5 for k in range(1, 8)) * np.minimum(x / 0.004, 1)
def piece(name, chords, tune, step, peak, bright=5, extra=None):
    T = len(chords) * step + 8; y = np.zeros(int(T * SR))
    y += at(T, [(i * step, bow(hz(n), step + 3.2, 0.5 / (1 + 0.25 * j), bright)) for i, c in enumerate(chords) for j, n in enumerate(c.split())]); y += at(T, [(b * step / 4, key(hz(n), 5, 0.75)) for b, n in tune])
    if extra is not None: y += extra(T)
    save(name, room(y, 3.0, 0.5, 150, 3000)[: int((len(chords) * step + 5) * SR)], peak, 5)
piece("music_title", ["D2 A2 F3", "Bb1 F2 D3", "G1 D2 Bb3", "A1 E2 C#3", "D2 A2 F3", "F2 C3 A3", "G1 D2 Bb3", "A1 E2 A3"], [(0, "A4"), (1.5, "F4"), (3, "D4"), (5, "F4"), (6.5, "E4"), (9, "D4"), (10.5, "Bb3"), (13, "C#4"), (16, "A4"), (17.5, "C5"), (19, "A4"), (21, "G4"), (22.5, "F4"), (25, "D4"), (26.5, "E4"), (29, "C#4")], 7.5, 0.55)
piece("music_day", ["D2 F3 C4", "Bb1 D3 A3", "F2 A2 E4", "C2 G2 E3", "D2 F3 C4", "G1 Bb2 F3"], [(1, "D5"), (4.5, "A4"), (9, "C5"), (13.5, "G4"), (18, "F4"), (21, "D4")], 9, 0.4, 3)
piece("music_night", ["D1 A1 Eb3".replace("Eb", "D#"), "D1 G#1 D3", "C1 G1 D#3", "D1 A1 C3"], [(3, "D#5"), (7, "D5"), (12.5, "G#4")], 12, 0.4, 4, lambda T: 0.8 * band(rng.standard_normal(int(T * SR)), 60, 260))
def drums(T): hit = thud(0.7, 95, 42, 0.2) * 2.6 + 0.0; return at(T, [(b * 0.5 + o, hit * g) for b in range(int((T - 2) * 2)) for o, g in ((0, 1.0 if b % 4 == 0 else 0.45 if b % 4 == 2 else 0.0), (0.25, 0.35 if b % 8 == 5 else 0.0)) if g])
piece("music_raid", ["D2 A2 D3", "D2 G#2 D3", "D#2 A#2 D#3".replace("A#", "Bb"), "D2 A2 C3", "D2 A2 F3", "D#2 Bb2 F#3", "D2 G#2 D3", "D2 A2 D3"], [], 4, 0.6, 9, drums)
print(len(list(OUT.glob("*.wav"))), "sounds,", sum(f.stat().st_size for f in OUT.glob("*.wav")) // 1000000, "MB")
