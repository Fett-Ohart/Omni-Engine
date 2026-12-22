"""The party demo's sounds, made from code (no recordings).

python3 make_sounds.py [folder for .wav copies to listen to]

Writes sounds/*.pcm: 48 kHz mono, 16-bit big-endian (the PS3's byte order).
Levels: the loudest 300 ms sits near -26 dBFS for effects, a little more for
the big moments; everything is in C major pentatonic, so any mix is in tune.
"""
import sys
import wave
from pathlib import Path

import numpy as np
from scipy.signal import butter, sosfilt

RATE = 48000
HERE = Path(__file__).parent


def note(semitones_from_a4):
    return 440.0 * 2 ** (semitones_from_a4 / 12)


C5, D5, E5, G5, A5, C6, D6, E6, G6, A6, C7 = (
    note(n) for n in (3, 5, 7, 10, 12, 15, 17, 19, 22, 24, 27))


def times(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def band(x, low, high):
    if low and high:
        sos = butter(2, [low, high], "bandpass", fs=RATE, output="sos")
    elif low:
        sos = butter(2, low, "highpass", fs=RATE, output="sos")
    else:
        sos = butter(2, high, "lowpass", fs=RATE, output="sos")
    return sosfilt(sos, x)


def bell(freq, seconds, strength=1.0):
    t = times(seconds)
    out = np.zeros_like(t)
    for ratio, level, life in ((1, 1, 1.0), (2.0, .42, .6), (3.01, .2, .38),
                               (4.17, .1, .22), (5.43, .05, .14)):
        out += level * np.sin(2 * np.pi * freq * ratio * t) * np.exp(
            -t / (seconds * .28 * life))
    return strength * out * np.minimum(1, t / .004)


def put(out, x, at):
    i = int(at * RATE)
    n = min(len(x), len(out) - i)
    if n > 0:
        out[i:i + n] += x[:n]


def room(x, seed, wet=.25, seconds=1.4):
    """A soft hall: decaying noise, darker as it fades."""
    r = np.random.default_rng(seed)
    t = times(seconds)
    tail = band(r.standard_normal(len(t)), 180, 4200) * np.exp(-t / (seconds * .22))
    tail /= np.sqrt(np.sum(tail ** 2))
    n = len(x) + len(tail)
    size = 1 << int(np.ceil(np.log2(n)))
    y = np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(tail, size), size)[:n]
    out = y * wet
    out[:len(x)] += x
    return out


def chime(seed):
    """The cube is wound up: a rising run of small bells."""
    out = np.zeros(int(2.4 * RATE))
    for i, f in enumerate((C5, D5, E5, G5, A5, C6, D6, E6)):
        put(out, bell(f, 1.0, .35 + .06 * i), i * .16)
    return room(out, seed)


def burst(seed):
    """The cube lets go: a soft pop, a rush of paper, a bright chord."""
    r = np.random.default_rng(seed)
    out = np.zeros(int(2.6 * RATE))
    t = times(.5)
    f = 60 + 150 * np.exp(-t / .035)
    put(out, 1.3 * np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-t / .11)
        * np.minimum(1, t / .003), 0)
    t = times(1.1)
    paper = band(r.standard_normal(len(t)), 700, 5200)
    put(out, .5 * paper * np.exp(-t / .2) * np.minimum(1, t / .012), 0)
    for i, f in enumerate((C5, E5, G5, C6, E6, G6)):
        put(out, bell(f, 1.9, .42), .02 + i * .028)
    return room(out, seed, .3)


def launch(seed):
    """A rocket goes up: airy, with a gentle whistle."""
    r = np.random.default_rng(seed)
    t = times(.95)
    shape = np.minimum(1, t / .08) * np.minimum(1, (t[-1] - t) / .25)
    air = band(r.standard_normal(len(t)), 500, 2600)
    f = 620 + 900 * (t / t[-1]) ** 1.4 + 9 * np.sin(2 * np.pi * 17 * t)
    return shape * (.5 * air + .22 * np.sin(2 * np.pi * np.cumsum(f) / RATE))


def boom(seed, root, crackle):
    """A firework opens: a round thump, a bell for its colour, falling sparks."""
    r = np.random.default_rng(seed)
    out = np.zeros(int(2.8 * RATE))
    t = times(.9)
    f = 42 + 85 * np.exp(-t / .05)
    put(out, 1.5 * np.sin(2 * np.pi * np.cumsum(f) / RATE) * np.exp(-t / .2)
        * np.minimum(1, t / .005), 0)
    put(out, .55 * band(r.standard_normal(len(t)), 90, 900) * np.exp(-t / .16)
        * np.minimum(1, t / .005), 0)
    for ratio, level in ((1, .3), (1.5, .2), (2, .16)):
        put(out, bell(root * ratio, 2.0, level), .015)
    for _ in range(crackle):
        at = .25 + 1.6 * r.random() ** 1.3
        k = times(.012)
        tick = band(r.standard_normal(len(k)), 1800, 6000) * np.exp(-k / .0025)
        put(out, tick * r.uniform(.15, .5) * (1.9 - at), at)
    return room(out, seed, .3, 1.8)


def twinkle(seed):
    """Sparks and confetti in the light: tiny high bells."""
    r = np.random.default_rng(seed)
    out = np.zeros(int(1.8 * RATE))
    for i in range(7):
        put(out, bell(r.choice((C6, D6, E6, G6, A6, C7)), .8, r.uniform(.1, .28)),
            i * .13 + r.uniform(0, .05))
    return room(out, seed)


def loudest(x):
    w = int(.3 * RATE)
    if len(x) < w:
        return np.sqrt(np.mean(x ** 2))
    c = np.cumsum(np.insert(x ** 2, 0, 0))
    return np.sqrt(np.max(c[w:] - c[:-w]) / w)


def finish(x, level_db):
    x = band(x, 28, None)
    end = int(.08 * RATE)
    x[-end:] *= np.linspace(1, 0, end)
    for _ in range(4):  # gain, then a soft limit under -1 dBFS, and again
        x = x * 10 ** (level_db / 20) / loudest(x)
        x = .85 * np.tanh(x / .85)
    return x


SOUNDS = {
    "chime": (lambda: chime(11), -26),
    "burst": (lambda: burst(12), -21),
    "launch": (lambda: launch(13), -31),
    "boom_a": (lambda: boom(14, C5, 60), -22),
    "boom_b": (lambda: boom(15, G5, 90), -22),
    "boom_c": (lambda: boom(16, E5, 40), -22),
    "twinkle": (lambda: twinkle(17), -30),
}

if __name__ == "__main__":
    listen = Path(sys.argv[1]) if len(sys.argv) > 1 else None
    for name, (make, level) in SOUNDS.items():
        x = finish(make(), level)
        pcm = np.round(x * 32767).astype(np.int16)
        (HERE / "sounds").mkdir(exist_ok=True)
        pcm.astype(">i2").tofile(HERE / "sounds" / f"{name}.pcm")
        if listen:
            listen.mkdir(parents=True, exist_ok=True)
            with wave.open(str(listen / f"{name}.wav"), "wb") as w:
                w.setparams((1, 2, RATE, 0, "NONE", ""))
                w.writeframes(pcm.tobytes())
        print(f"{name:8} {len(x) / RATE:4.1f} s  loudest {20 * np.log10(loudest(x)):6.1f} dB"
              f"  peak {20 * np.log10(np.abs(x).max()):5.1f} dB")
