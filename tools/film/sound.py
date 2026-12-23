"""Soundtrack for the hall film. Everything is synthesised: light tubes, air, foam balls, hall reverb."""

import numpy as np, sys
from scipy.signal import butter, sosfilt, fftconvolve

SR = 48000
DUR = 326 / 24
N = int(DUR * SR)
rng = np.random.default_rng(7)
T = np.arange(N) / SR
dry = np.zeros((N, 2))
send = np.zeros((N, 2))


def filt(x, lo=None, hi=None, o=2):
    if lo and hi:
        s = butter(o, [lo, hi], 'band', fs=SR, output='sos')
    elif lo:
        s = butter(o, lo, 'high', fs=SR, output='sos')
    else:
        s = butter(o, hi, 'low', fs=SR, output='sos')
    return sosfilt(s, x)


def put(x, t, g=1, pan=0, wet=0.4):
    i = int(t * SR)
    x = x[: max(0, N - i)]
    l, r = np.cos((pan + 1) * np.pi / 4), np.sin((pan + 1) * np.pi / 4)
    for b, k in ((dry, g), (send, g * wet)):
        b[i : i + len(x), 0] += x * l * k * 1.414
        b[i : i + len(x), 1] += x * r * k * 1.414


def env(n, a, d):
    t = np.arange(n) / SR
    return np.minimum(1, t / a) * np.exp(-np.maximum(0, t - a) / d)


def noise(n):
    return rng.standard_normal(n)


def norm(x):
    return x / np.abs(x).max()


def tick(d=0.02, f=2600):
    n = int(0.12 * SR)
    return norm(filt(noise(n), f * 0.55, f * 1.7) * env(n, 0.0004, d))


def tube():  # starter clicks of a fluorescent tube, then the ballast settles
    n = int(0.9 * SR)
    x = np.zeros(n)
    for t, g, f in ((0, 0.5, 3100), (0.13, 0.75, 2500), (0.25, 1, 1900)):
        k = tick(0.012, f)
        i = int(t * SR)
        x[i : i + len(k)] += k * g
        b = filt(noise(int(0.05 * SR)), 90, 900) * env(int(0.05 * SR), 0.001, 0.012)
        x[i : i + len(b)] += norm(b) * g * 0.5
    t = np.arange(n) / SR
    ring = np.sin(2 * np.pi * 100 * t) + 0.6 * np.sin(2 * np.pi * 200 * t) + 0.3 * np.sin(2 * np.pi * 400 * t)
    return x + ring * 0.10 * np.exp(-np.maximum(0, t - 0.25) / 0.25) * (t > 0.25)


def foam(size=1.0, slap=1.0):  # soft ball on a sprung floor: low thud, short muffled slap
    n = int(0.5 * SR)
    t = np.arange(n) / SR
    f = (58 + 95 * np.exp(-t / 0.018)) / size
    ph = 2 * np.pi * np.cumsum(f) / SR
    body = np.sin(ph) * env(n, 0.002, 0.075 * size)
    skin = filt(noise(n), 180 / size, 1500 / size) * env(n, 0.0006, 0.016 * size)
    return body + norm(skin) * 0.55 * slap


def whoosh(d, lo, hi, peak=0.5):
    n = int(d * SR)
    t = np.arange(n) / n
    e = np.where(t < peak, (t / peak) ** 2.2, ((1 - t) / (1 - peak)) ** 1.6)
    out = np.zeros(n)
    w = noise(n)
    steps = 24
    for k in range(steps):  # moving band
        a = np.clip(1 - np.abs(t * (steps - 1) - k), 0, 1)
        if not a.any():
            continue
        c = lo + (hi - lo) * np.interp(k / (steps - 1), [0, peak, 1], [0, 1, 0.25])
        out += filt(w, c * 0.6, c * 1.6) * a
    return norm(out * e)


# lights: four rows of tubes, a hum that follows them
on = [0.12, 0.62, 0.98, 1.28]
off = [12.50, 12.68, 12.86, 13.04]
lit = np.zeros(N)
for a, b, p in zip(on, (off[0], off[3], off[1], off[2]), (-0.5, 0.35, -0.15, 0.55)):
    put(tube(), a, 0.42, p, 0.75)
    lit += np.clip((T - a - 0.25) / 0.35, 0, 1) * np.exp(-np.maximum(0, T - b) * 30)
hum = sum(
    g * np.sin(2 * np.pi * f * T + p)
    for f, g, p in ((100, 1, 0), (200, 0.55, 1), (300, 0.22, 2), (400, 0.16, 0.4), (1200, 0.02, 1.1))
)
air = filt(noise(N), 60, 420)
hush = np.interp(T, [0, 3, 3.01, 5.5, 5.51, 8, 8.01, DUR], [1, 1, 0.55, 0.55, 0.35, 0.35, 1, 1])
for c in range(2):
    dry[:, c] += (hum * 0.0085 + norm(air) * 0.020) * lit / 4 * hush
for t, p in zip(off, (-0.5, 0.55, -0.15, 0.35)):
    n = int(0.25 * SR)
    k = norm(filt(noise(n), 120, 1400) * env(n, 0.0005, 0.022))
    put(k + 0.6 * np.pad(tick(0.01, 2200), (0, n - int(0.12 * SR))), t, 0.30, p, 1.0)
# flight with the ball
n = int(2.75 * SR)
t = np.arange(n) / n
wind = filt(noise(n), 160, 900) * (0.35 + 0.65 * t) + 0.5 * filt(noise(n), 900, 2600) * t**2
put(norm(wind) * np.interp(t, [0, 0.03, 0.93, 1], [0, 1, 1, 0]), 2.95, 0.16, 0, 0.15)
for t, p, g in ((3.55, 0.7, 0.30), (4.05, -0.7, 0.24), (4.55, -0.5, 0.26), (5.0, 0.6, 0.24)):
    put(whoosh(0.7, 260, 1500, 0.45), t - 0.3, g, p, 0.35)
# the hit in slow motion: air is drawn in, a deep soft impact, then slow thuds
put(whoosh(0.62, 120, 900, 0.94) * 1, 5.50, 0.30, 0, 0.2)
n = int(1.6 * SR)
t = np.arange(n) / SR
f = 30 + 62 * np.exp(-t / 0.09)
boom = np.sin(2 * np.pi * np.cumsum(f) / SR) * env(n, 0.004, 0.42)
put(boom, 6.10, 0.72, 0, 0.35)
put(foam(1.9, 1.3), 6.10, 0.62, 0.05, 0.8)
put(norm(filt(noise(int(0.8 * SR)), 200, 2400) * env(int(0.8 * SR), 0.002, 0.10)), 6.10, 0.16, 0, 1.0)
put(foam(2.4, 0.5), 5.93, 0.20, -0.2, 0.5)
for t, p, g in ((7.43, -0.35, 0.26), (7.86, 0.3, 0.22)):
    put(foam(2.0, 0.6), t, g, p, 0.7)
# from above: five balls roll in, the red one drops
for a, d, p in ((8.0, 1.75, 0.55), (8.05, 2.05, -0.6), (8.0, 2.2, 0.6), (8.15, 2.4, -0.55), (8.0, 1.95, 0.45)):
    n = int(d * SR)
    t = np.arange(n) / n
    v = 1 - t
    r = filt(noise(n), 45, 260) * v**1.3
    turn = 1 + 0.45 * np.sin(2 * np.pi * np.cumsum(v * 6.5) / SR + rng.uniform(0, 6))
    put(norm(r * turn) * np.minimum(1, t / 0.02), a, 0.115, p, 0.35)
put(whoosh(1.0, 180, 800, 0.96), 9.42, 0.10, 0, 0.3)
for t, g, s in ((10.416, 0.62, 1.15), (11.007, 0.34, 1.05), (11.262, 0.17, 1.0)):
    put(foam(s), t, g, 0, 0.9)
# sports hall reverb
n = int(2.6 * SR)
t = np.arange(n) / SR
ir = np.zeros((n, 2))
for c in range(2):
    for lo, hi, rt in ((70, 400, 2.3), (400, 1600, 2.0), (1600, 5200, 1.2), (5200, 12000, 0.6)):
        ir[:, c] += filt(noise(n), lo, hi) * np.exp(-6.91 * t / rt)
    for k in range(9):
        i = int((0.011 + 0.013 * k + rng.uniform(0, 0.008)) * SR)
        ir[i, c] += rng.choice([-1, 1]) * 9 * 0.8**k
ir[: int(0.008 * SR)] = 0
ir /= np.sqrt((ir**2).sum(0))
wet = np.stack([fftconvolve(send[:, c], ir[:, c])[:N] for c in range(2)], 1)
mix = dry + wet * 0.55
mix[:, 0] = filt(mix[:, 0], lo=28)
mix[:, 1] = filt(mix[:, 1], lo=28)
fade = np.minimum(1, T / 0.02) * np.clip((DUR - T) / 0.18, 0, 1)
mix *= fade[:, None]
mix = np.tanh(mix * 1.25) / np.tanh(1.25)
mix *= 0.89 / np.abs(mix).max()
(mix * 32767).astype('<i2').tofile(sys.argv[1] if len(sys.argv) > 1 else 'sound.raw')
