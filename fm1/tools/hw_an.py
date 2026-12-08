#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PIKOVIBE for the FM-1: a recording of the real FM-1's own USB audio in the figures the bench and the emulator are
measured in (figures.py), so the three can be laid side by side (DESIGN.md, "On the real FM-1").

It runs on the computer the FM-1 is plugged into: copy this file and figures.py there (they need numpy and nothing
else). The FM-1 shows up as a sound input named after the firmware ("Line (PIKOVIBE FM-1)"): 44.1 kHz, stereo, 16
bits, taken after MASTER (MASTER half way, position 2048 of 4096, is 12.0 dB down). At rest it is not digital
silence but one step either way, so the sound's start is taken where it first passes a twentieth of the peak.

    hw_an.py FILE.wav BPM [BARS] [SKIP]    the figures of BARS bars (16), SKIP bars (2) after the sound starts, with
                                           the clipped samples, the silences of 2 ms or more, and the two bars'
                                           true length (where the level's shape best meets itself)
    hw_an.py FILE.wav windows SECONDS      the level, the middle of the spectrum, the peak and the side against the
                                           middle in windows of SECONDS from the sound's start, and where it fell
                                           quiet (two steps or less) for 5 ms or more: a dropout would show here"""
import json
import sys
import wave

import numpy as np

from figures import db, figures

STEP = 1.5 / 32768.0                                 # the input at rest: one step either way


def load(path):
    with wave.open(path, "rb") as w:
        sr, ch, n = w.getframerate(), w.getnchannels(), w.getnframes()
        x = np.frombuffer(w.readframes(n), dtype="<i2").astype(np.float64).reshape(-1, ch) / 32768.0
    if ch == 1:
        x = np.repeat(x, 2, axis=1)
    return x, sr


def span(x):
    """the first and the last frame of the sound: where it passes a twentieth of the peak"""
    loud = np.where(np.abs(x).max(axis=1) > 0.05 * np.abs(x).max())[0]
    return (int(loud[0]), int(loud[-1])) if len(loud) else (0, 0)


def quiet(x, sr, least):
    """[(seconds in, milliseconds long)] of the stretches at the input's resting level that last `least` ms or more"""
    z = (np.abs(x).max(axis=1) <= STEP).astype(np.int8)
    d = np.diff(np.concatenate(([0], z, [0])))
    return [(round(a / sr, 2), round((b - a) * 1000.0 / sr, 1))
            for a, b in zip(np.where(d == 1)[0], np.where(d == -1)[0]) if (b - a) * 1000.0 / sr >= least]


def windows(path, secs):
    x, sr = load(path)
    first, last = span(x)
    mid = 0.5 * (x[:, 0] + x[:, 1])
    n = int(secs * sr)
    rows = []
    for a in range(first, last - n // 2, n):
        s, m = x[a:a + n], mid[a:a + n]
        power = np.abs(np.fft.rfft(m * np.hanning(len(m)))) ** 2
        freq = np.fft.rfftfreq(len(m), 1 / sr)
        side = db(np.sqrt((0.25 * (s[:, 0] - s[:, 1]) ** 2).mean())) - db(np.sqrt((m * m).mean()))
        rows.append({"at_s": round((a - first) / sr, 1), "level_db": db(np.sqrt((s * s).mean())),
                     "centroid_hz": int((freq * power).sum() / max(power.sum(), 1e-30)),
                     "peak_db": db(np.abs(s).max()), "side_vs_mid_db": round(side, 1)})
    print(json.dumps({"sound_from_s": round(first / sr, 2), "sound_to_s": round(last / sr, 2), "windows": rows,
                      "quiet_5ms": quiet(x[first:last], sr, 5.0),
                      "clipped": int((np.abs(x) >= 32767 / 32768.0).sum())}))


def measure(path, bpm, bars, skip):
    x, sr = load(path)
    first, last = span(x)
    out = {"file_s": round(len(x) / sr, 2), "sr": sr, "sound_from_s": round(first / sr, 3),
           "sound_to_s": round(last / sr, 3)}
    bar = 240.0 / bpm
    a = first + int(skip * bar * sr)
    b = min(a + int(bars * bar * sr), last)
    seg = x[a:b]
    out["bars_measured"] = round((b - a) / sr / bar, 2)
    if len(seg) > sr:
        out.update(figures(seg, sr, bpm))
        out.update(clipped=int((np.abs(seg) >= 32767 / 32768.0).sum()), quiet_2ms=quiet(seg, sr, 2.0))
        # the two bars' true length: where the level's shape, 64 samples a point, best meets itself near two bars
        step = 64
        mid = 0.5 * (seg[:, 0] + seg[:, 1])
        env = np.sqrt((mid[:len(mid) // step * step].reshape(-1, step) ** 2).mean(axis=1))
        env = env - env.mean()
        lag0 = 2 * bar * sr / step
        best, at = -1.0, 0
        for lag in range(int(lag0 * 0.98), min(int(lag0 * 1.02) + 1, len(env) - 1)):
            p, q = env[:-lag], env[lag:]
            c = float((p * q).sum() / np.sqrt((p * p).sum() * (q * q).sum()))
            if c > best:
                best, at = c, lag
        if at:
            out.update(two_bars_s=round(at * step / sr, 4), two_bars_alike=round(best, 3))
    print(json.dumps(out))


def main():
    if len(sys.argv) > 3 and sys.argv[2] == "windows":
        windows(sys.argv[1], float(sys.argv[3]))
    else:
        measure(sys.argv[1], float(sys.argv[2]), float(sys.argv[3]) if len(sys.argv) > 3 else 16,
                float(sys.argv[4]) if len(sys.argv) > 4 else 2)


if __name__ == "__main__":
    main()
