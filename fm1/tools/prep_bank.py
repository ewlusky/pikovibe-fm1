#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""prep_bank.py: WAV loops -> fm1/bank/bank.bin, the kits PIKOVIBE FM-1 carries in its flash.

    python3 fm1/tools/prep_bank.py fm1/bank/kits.txt SAMPLE_DIR... [-o fm1/bank] [--analyse] [--strict]

kits.txt names the kits and, under each, its sections:
    KIT NAME [loss=DB]
    A     FILE  [bpm=N] [from=BEAT] [rate=HZ|auto] [loss=DB] [spk=DB]
                                                              a groove: two bars (8 beats, 16 eighth-note slices)
    B     FILE  ... [beats=4]                                 up to four grooves, A to D; beats=4 (or _beats4 in the
                                                              file's name): one bar, kept once and played twice
    FILL  FILE  [bpm=N] [from=BEAT] [lead=BEATS]              a fill: one bar (4 beats); lead: that many beats of the
                                                              bar come from A's second bar (a fill that starts late)
(FILE is looked up in the SAMPLE_DIRs, as a path under one of them or by its name alone; its tempo is in its path,
..._bpmN..., or bpm=N. A 44,100 Hz or a 22,050 Hz WAV.)

The rate a section is kept at: rate=HZ, one of RATES (22,050 when none is given), or rate=auto: the lowest of RATES at
which the section loses no more than loss= dB of what the ear hears of it (its A-weighted energy above 92 % of the
new Nyquist frequency, as a share of all of it; the line's loss=, else its KIT line's, else -8.75). The A-weighting
hears 1-6 kHz most and the bass little, so a bright break keeps its top and a dark one costs less room; the bass a
break is mostly made of no longer decides it. -8.75 is the tightest default at which the nine kits take no more room
than 4.0's rule (energy, -12). bank.json records each section's rate and what it lost (loss_db, A-weighted).

The kits are matched by loudness: each kit's sections (A to D) are measured (BS.1770, gated) as they are and through a
small speaker's 350 Hz high-pass, and the whole kit is moved (one gain for all its sections and fills, so its build-up
from A to D stays) to the kits' median of the mean of the two. bank.json records each kit's lufs, lufs_speaker and
match_db.

On the FM-1's own speaker (the jack empty: app/spk_voice.h) a part made of bass still comes out far quieter, because
the speaker plays nothing under about 280 Hz: a jazz groove that is an upright bass loses 14 LU there, a break with
its cymbals 2. So every groove and fill is measured once more as that speaker plays it (its response as measured on a
real FM-1, after the voice), and what it loses there against what the bank's parts usually lose is given back: a trim,
-6 to +6 dB, that the firmware applies on the speaker only (pv_brk_t.spk_db10, in tenths of a dB). The speaker then
keeps the balance the headphones have, kit against kit and groove against groove. A line's spk=DB adds to its trim
what a microphone at a real FM-1's speaker heard and the curve did not (kits.txt says when and how it was measured).
bank.json records each part's lufs_fm1 (on the speaker, before the trim) and speaker_db, and each kit's lufs_fm1 after
the trims.

A section kept under 22,050 Hz has lost its top, the air of its cymbals over the cut. The engine rebuilds it as it
plays (pv_engine.c heads()): noise over the cut (0.46 of the section's rate, moved by the speed it is read at), under a
ceiling as high as the file went (10 kHz for a 22,050 Hz file, falling to 16 kHz for a 44,100 Hz one), on the envelope
of the octave under the cut, at a level for each slice. Each slice's level makes that noise as loud as the file's own
top over the cut was in that slice, measured as the engine plays it (Hermite read at 1x, the same filters), in steps of
2.5 dB: 3 bits a slice in pv_brk_t.top (0 none, 1..7 from the section's base, kept in flags), so a section's tops
span 15 dB and a slice beyond that is moved to the nearest end. bank.json records each section's top (none, to 10
kHz, full), its slices' codes (top_codes: n is -2 + 2.5 (n - 1) dB), how many were moved (top_moved) and how loud
the file's own top over the cut was (top_db, of the whole) and how loud the noise the engine adds should be
(top_model_db, of the section as it plays: the engine's bench holds the engine to it).

Two grooves of one kit that are near copies (the same drums, the same harmony, the same level) waste the room and make
a SECTION change that nobody hears. Each kit's pairs of grooves are measured (mel bands, time-aligned; the chord
content two beats at a time; the slices' kinds) and the near copies are named on the console and in bank.json
(near_copies); --strict refuses the bank.

Every section becomes mono IMA ADPCM, with:
  - the same loudness for all of a kit's (RMS over its loud parts, peaks held by a look-ahead limiter),
  - its noise shaped: the codes are a beam search (8 paths) on the error seen through W(z) = A(z/0.94)/A(z/0.6), the
    section's own spectral envelope (10th-order LPC, every 256 samples), so the noise sits under the drums' loud
    bands, where they hide it, and less of it is left above 2 kHz (the ear's best band) than a plain encoder leaves,
  - a decoder mark every 1024 samples, so any slice is decoded straight from the flash,
  - each slice's start moved onto its drum hit (hit[]), its kind (rest, kick, snare, hat) and its weight,
  - a 120-column outline for the screen.
Needs numpy only. The layout is pv_bank.h's (pv_bank_hdr_t, pv_brk_t, pv_kit_t)."""
import json
import math
import os
import re
import struct
import sys
import wave

import numpy as np

SRC_RATE = 44100
CK = 1024                      # samples between decoder marks
NSL = 16                       # slices a break
ENV_N = 120
RMS_DB = -15.0                 # loudness of every break (over its loud parts)
PEAK_DB = -0.3
# the rates a section may be kept at: each a small fraction of 22,050 and of 44,100, so the resampler stays short
RATES = (11025, 12600, 13230, 14700, 15750, 17640, 18375, 18900, 22050)
LOSS_DB = -8.75               # rate=auto: the A-weighted energy a section may lose above its new Nyquist frequency
SPK_HZ = 350.0                 # loudness match: a small speaker's high-pass (12 dB an octave)
MATCH_DB = (-6.0, 3.0)         # ... and the most a kit is moved down, up
SPK_TRIM = (-6.0, 6.0)         # the FM-1's built-in speaker: the most a part is trimmed down, up (spk_voice.h)
BEAM = 8                       # ADPCM: paths the encoder keeps
R_ENG = 44117.647              # the engine's rate on the FM-1 (the top's levels are measured as it plays them)
TOP_G0, TOP_STEP = -2.0, 2.5   # the top: code 1's level (dB) and each code's step (pv_bank.h)
TOP_N = 7                      # ... a slice's codes above none (3 bits), from the section's base up
LPC_N, LPC_BLK, W_G1, W_G2 = 10, 256, 0.94, 0.6    # ... its noise weighting
NEAR_MEL_DB = 5.0              # near copies: mel bands closer than this (dB, time-aligned, loud bins) ...
NEAR_CHROMA = 0.04             # ... the chords two beats at a time closer than this (1 - cosine) ...
NEAR_KINDS = 4                 # ... and no more than this many of the 16 slices of another kind

STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
        107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
        876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
        4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350,
        22385, 24623, 27086, 29794, 32767]
INDEX = [-1, -1, -1, -1, 2, 4, 6, 8]


def read_wav(path):
    with wave.open(path, "rb") as w:
        ch, width, rate, n = w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes()
        raw = w.readframes(n)
    if width == 2:
        x = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0
    elif width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        v = np.where(v >= 1 << 23, v - (1 << 24), v)
        x = v.astype(np.float64) / float(1 << 23)
    elif width == 1:
        x = (np.frombuffer(raw, dtype=np.uint8).astype(np.float64) - 128.0) / 128.0
    else:
        raise SystemExit(f"{path}: {8 * width}-bit WAV is not read here")
    if ch > 1:
        x = x.reshape(-1, ch).mean(axis=1)
    if rate not in (SRC_RATE, SRC_RATE // 2):
        raise SystemExit(f"{path}: {rate} Hz (wants {SRC_RATE} or {SRC_RATE // 2})")
    return x, rate


def lowpass_fir(cut, taps=255):
    """windowed sinc (Kaiser, ~80 dB), cut as a fraction of the sample rate"""
    n = np.arange(taps) - (taps - 1) / 2.0
    h = 2.0 * cut * np.sinc(2.0 * cut * n) * np.kaiser(taps, 8.0)
    return h / h.sum()


def decimate_loop(x, d):
    """x is a loop: filtered round its seam, then every d-th sample"""
    h = lowpass_fir(0.46 / d)
    k = len(h) // 2
    y = np.convolve(np.concatenate([x[-k:], x, x[:k]]), h, mode="valid")
    return y[::d]


def loud_gain(x, rate):
    """the gain (linear) that brings x to RMS_DB over its loud parts"""
    fr = int(rate * 0.05)
    nfr = max(1, len(x) // fr)
    r = np.sqrt(np.mean(x[: nfr * fr].reshape(nfr, fr) ** 2, axis=1) + 1e-12)
    loud = r[r > r.max() * 10 ** (-20 / 20.0)]
    return 10 ** (RMS_DB / 20.0) / np.sqrt(np.mean(loud ** 2))


def loudness(x, rate, match_db=0.0):
    """gain to RMS_DB (+ the kit's match_db) over the loud parts, then a look-ahead limiter (2 ms ahead, 40 ms
    release) at PEAK_DB"""
    gain = loud_gain(x, rate) * 10 ** (match_db / 20.0)
    y = x * gain
    thr = 10 ** (PEAK_DB / 20.0)
    la = max(1, int(rate * 0.002))
    a = np.abs(np.concatenate([y[-la:], y, y[:la]]))
    win = np.lib.stride_tricks.sliding_window_view(a, 2 * la + 1)
    pk = win.max(axis=1)                                   # the peak within la either side
    want = np.minimum(1.0, thr / np.maximum(pk, 1e-9))
    rel = math.exp(-1.0 / (rate * 0.040))
    g = np.empty_like(want)
    cur = 1.0
    for _ in range(2):                                     # twice round the loop: the seam's release is right
        for i in range(len(want)):
            cur = want[i] if want[i] < cur else 1.0 - (1.0 - cur) * rel
            g[i] = cur
    sm = np.convolve(np.concatenate([g[-la:], g, g[:la]]), np.ones(2 * la + 1) / (2 * la + 1), mode="valid")
    out = y * np.minimum(sm, want)
    held = 20 * math.log10(1.0 / max(1e-9, float(np.min(np.minimum(sm, want)))))
    return out, 20 * math.log10(gain), held


def onsets(x, rate):
    """spectral flux -> (positions in samples, strengths 0..1)"""
    n, hop = 512, 64
    w = np.hanning(n)
    xp = np.concatenate([x[-n:], x, x[:n]])
    nf = len(x) // hop
    idx = np.arange(n)[None, :] + (np.arange(nf) * hop)[:, None] + n // 2
    mag = np.abs(np.fft.rfft(xp[idx] * w, axis=1))
    lg = np.log1p(40.0 * mag)
    flux = np.maximum(0.0, lg[1:] - lg[:-1]).sum(axis=1)
    flux = np.concatenate([[0.0], flux])
    flux /= flux.max() + 1e-12
    pos, strength = [], []
    mind = int(0.03 * rate / hop)
    for i in range(1, nf - 1):
        lo, hi = max(0, i - mind), min(nf, i + mind + 1)
        if flux[i] >= 0.08 and flux[i] == flux[lo:hi].max():
            # frame i's window is centred on sample i * hop; the rise began a little before
            pos.append(i * hop)
            strength.append(float(flux[i]))
    return np.array(pos, dtype=np.int64), np.array(strength)


def attack_start(x, p, rate):
    """a flux peak says roughly where a hit is (its window sees the hit about half a window early): the start is
    where the level leaves the floor before it, a fifth of the way up to the hit's peak, less 1 ms"""
    n = len(x)
    lo, hi = p - int(0.012 * rate), p + int(0.026 * rate)
    idx = np.arange(lo, hi)
    seg = np.abs(np.take(x, idx, mode="wrap"))
    k = max(2, int(0.0015 * rate))
    env = np.convolve(seg, np.ones(k) / k, mode="same")
    split = int(0.018 * rate)                              # the floor: before the hit
    i_min = int(np.argmin(env[:split]))
    floor, peak = float(env[i_min]), float(env[i_min:].max())
    if peak <= 1e-5 or peak < 1.5 * floor:
        return max(0, min(n - 1, p))
    over = np.nonzero(env[i_min:] >= floor + 0.2 * (peak - floor))[0]
    at = lo + i_min + int(over[0]) - int(0.001 * rate)
    return max(0, min(n - 1, at))


def slice_hits(x, rate, nsl=NSL):
    n = len(x)
    sl = n / nsl
    pos, st = onsets(x, rate)
    hits = []
    for i in range(nsl):
        g = i * sl
        w = 0.22 * sl
        best, bs = None, 0.0
        for p, s in zip(pos, st):
            d = abs(p - g)
            if d <= w and s >= 0.12:
                score = s * (1.0 - 0.8 * d / w)
                if score > bs:
                    best, bs = int(p), score
        if best is None:
            hits.append(int(round(g)))
        else:
            hits.append(max(0, min(n - 1, attack_start(x, best, rate))))
    for i in range(1, nsl):                                # in order, and not on top of each other
        hits[i] = max(hits[i], hits[i - 1] + int(0.02 * rate))
    if hits[0] < int(0.04 * rate):
        hits[0] = 0
    return hits


def classify(x, rate, hits):
    """each slice: kind 0 rest, 1 kick, 2 snare, 3 hat, and its weight 0..255.
    A kick is the loop's own low end at its strongest, a snare its own middle: a roomy kit's snare has plenty of low
    end and a tight kit's kick plenty of click, so each band is first read against the loudest it gets in this loop,
    and only then as a share of the slice."""
    wlen = int(0.06 * rate)
    f = np.fft.rfftfreq(wlen, 1.0 / rate)
    feats = []
    for h in hits:
        seg = np.take(x, np.arange(h, h + wlen), mode="wrap") * np.hanning(wlen)
        sp = np.abs(np.fft.rfft(seg)) ** 2
        feats.append((sp.sum() + 1e-12, sp[f < 150].sum(), sp[(f >= 180) & (f < 2500)].sum(), sp[f >= 4000].sum()))
    mx = max(t for t, _, _, _ in feats)
    lo_mx = max(lo for _, lo, _, _ in feats) + 1e-12
    mid_mx = max(mid for _, _, mid, _ in feats) + 1e-12
    cls, acc = [], []
    for tot, lo, mid, hi in feats:
        rel = math.sqrt(tot / mx)
        acc.append(int(round(255 * min(1.0, rel))))
        if rel < 0.16:
            cls.append(0)
        elif math.sqrt(lo / lo_mx) >= 0.6:
            cls.append(1)
        elif math.sqrt(mid / mid_mx) >= 0.5:
            cls.append(2)
        elif lo / tot > 0.25 and lo > hi:
            cls.append(1)
        elif mid / tot >= 0.45:
            cls.append(2)
        elif hi / tot > 0.30:
            cls.append(3)
        else:
            cls.append(2)
    return cls, acc


_DIFF = np.zeros((89, 16), np.int64)          # the decoder's step, signed, for each index and code
for _i in range(89):
    for _c in range(16):
        _s = STEP[_i]
        _d = (_s >> 3) + (_s if _c & 4 else 0) + (_s >> 1 if _c & 2 else 0) + (_s >> 2 if _c & 1 else 0)
        _DIFF[_i, _c] = -_d if _c & 8 else _d
_NEXT = np.clip(np.arange(89)[:, None] + np.array([INDEX[c & 7] for c in range(16)])[None, :], 0, 88)


def _lpc(x, p):
    """10th-order LPC by Levinson-Durbin (60 Hz lag window, -40 dB floor): a[1..p] of A(z) = 1 + sum a_k z^-k"""
    r = np.array([np.dot(x[: len(x) - k], x[k:]) for k in range(p + 1)])
    if r[0] <= 1e-12:
        return np.zeros(p)
    r[0] *= 1.0001
    r[1:] *= np.exp(-0.5 * (2 * np.pi * 60.0 / 11025 * np.arange(1, p + 1)) ** 2)
    a = np.zeros(p + 1)
    a[0] = 1.0
    err = r[0]
    for i in range(1, p + 1):
        k = -(r[i] + np.dot(a[1:i], r[i - 1:0:-1])) / err
        a[1:i] = a[1:i] + k * a[i - 1:0:-1]
        a[i] = k
        err *= 1 - k * k
        if err <= 0:
            break
    return a[1:]


def _weights(pcm):
    """W(z) = A(z/G1) / A(z/G2) for each LPC_BLK samples, from the loop round that block"""
    x = pcm / 32768.0
    n = len(x)
    w = np.hanning(2 * LPC_BLK)
    k = np.arange(1, LPC_N + 1)
    out = []
    for b in range((n + LPC_BLK - 1) // LPC_BLK):
        c = b * LPC_BLK + LPC_BLK // 2
        a = _lpc(x[np.arange(c - LPC_BLK, c + LPC_BLK) % n] * w, LPC_N)
        out.append((a * W_G1 ** k, a * W_G2 ** k))
    return out


def _beam(pcm, pred0, index0, lo, hi, wts):
    """the codes for pcm[lo:hi] from the state (pred0, index0): the BEAM paths with the least weighted error (the
    error through W(z)) are kept at each sample, one per decoder state; the best at the end wins"""
    n = hi - lo
    pred = np.array([pred0], np.int64)
    index = np.array([index0], np.int64)
    cost = np.zeros(1)
    eh = np.zeros((1, LPC_N))                       # each path's last errors, newest first
    wh = np.zeros((1, LPC_N))                       # ... and its last weighted errors
    par = np.zeros((n, BEAM), np.int32)
    cod = np.zeros((n, BEAM), np.int8)
    for j in range(n):
        i = lo + j
        a1, a2 = wts[i // LPC_BLK]
        p2 = np.clip(pred[:, None] + _DIFF[index], -32768, 32767)
        i2 = _NEXT[index]
        e = (p2 - int(pcm[i])).astype(np.float64)
        we = e + (eh @ a1 - wh @ a2)[:, None]
        c2 = (cost[:, None] + we * we).ravel()
        key = ((p2 + 32768) * 128 + i2).ravel()
        order = np.argsort(c2, kind="stable")
        _, first = np.unique(key[order], return_index=True)
        sel = order[first]
        sel = sel[np.argsort(c2[sel], kind="stable")[:BEAM]]
        up = sel // 16
        par[j, :len(sel)] = up
        cod[j, :len(sel)] = sel % 16
        pred, index = p2.ravel()[sel], i2.ravel()[sel]
        cost = c2[sel] - c2[sel].min()
        eh = np.concatenate([e.ravel()[sel][:, None], eh[up, :-1]], axis=1)
        wh = np.concatenate([we.ravel()[sel][:, None], wh[up, :-1]], axis=1)
    k = int(np.argmin(cost))
    codes = np.zeros(n, np.int64)
    for j in range(n - 1, -1, -1):
        codes[j] = cod[j, k]
        k = par[j, k]
    return codes


def adpcm_encode(pcm):
    """pcm: int16 loop -> (bytes, marks [(pred, index) before sample k*CK], decoded int16).
    One nibble a sample, the low nibble first. The state is warmed over the loop's end, so the seam joins."""
    n = len(pcm)
    pcm = np.asarray(pcm, dtype=np.int64)
    wts = _weights(pcm)
    warm = min(n, 2048)
    pred, index = int(pcm[n - warm]), 20
    for c in _beam(pcm, pred, index, n - warm, n, wts):
        pred, index = max(-32768, min(32767, pred + int(_DIFF[index, c]))), int(_NEXT[index, c])
    pred = int(pcm[n - 1])
    codes = _beam(pcm, pred, index, 0, n, wts)
    dec, marks = [], []
    for i, c in enumerate(codes):
        if i % CK == 0:
            marks.append((pred, index))
        pred, index = max(-32768, min(32767, pred + int(_DIFF[index, c]))), int(_NEXT[index, c])
        dec.append(pred)
    codes = [int(c) for c in codes]
    if len(codes) & 1:
        codes.append(0)
    data = bytes(codes[i] | (codes[i + 1] << 4) for i in range(0, len(codes), 2))
    return data, marks, np.array(dec, dtype=np.int16)


def _resp_onepole_lp(z, a):
    return a / (1.0 - (1.0 - a) * z)


def _resp_butter_lp(f, rate, fc, qs):
    """the engine's ceiling: RBJ low-pass biquads at fc, one a Q"""
    z = np.exp(-1j * 2 * np.pi * f / rate)
    h = np.ones_like(z)
    w = 2 * math.pi * fc / rate
    for q in qs:
        al = math.sin(w) / (2 * q)
        cs = math.cos(w)
        b = np.array([(1 - cs) / 2, 1 - cs, (1 - cs) / 2]) / (1 + al)
        a = np.array([1.0, -2 * cs / (1 + al), (1 - al) / (1 + al)])
        h = h * (b[0] + b[1] * z + b[2] * z * z) / (a[0] + a[1] * z + a[2] * z * z)
    return h


def top_codes(dec, rate, hits, nsl, src, sr, gain_db):
    """the top the engine rebuilds over a section's cut (pv_engine.c heads(): noise over the cut through two poles and
    a ceiling, on the envelope of the octave under the cut, at the slice's level): (mode, 16 codes, the file's top over
    the cut in dB of the whole file, a function of the codes that gives the noise the engine adds in dB of the
    section as it plays). Each slice's code makes that noise as loud as the file's own top over the cut was in that
    slice, as the engine plays it at 1x. (The noise's power is counted whole, under the cut too: where the cut sits
    near the ceiling, as on AMEN B, less of it lands over the cut than the file had there.)"""
    if rate >= 20000:
        return 0, [0] * NSL, None, lambda c: None
    mode = 1 if sr < 44100 else 2                         # PV_TOP_10K, PV_TOP_FULL
    rs = rate / R_ENG
    n = int(round(len(dec) / rs))
    x = dec.astype(np.float64) / 32768.0                  # the engine's read: Hermite, at rs a sample
    p = np.arange(n) * rs
    i = np.floor(p).astype(np.int64)
    f = p - i
    L = len(x)
    ym, y0, y1, y2 = x[(i - 1) % L], x[i % L], x[(i + 1) % L], x[(i + 2) % L]
    a = ((((0.5 * (y2 - ym) + 1.5 * (y0 - y1)) * f + (ym - 2.5 * y0 + 2.0 * y1 - 0.5 * y2)) * f
          + 0.5 * (y1 - ym)) * f + y0)
    ae = 1 - math.exp(-2 * math.pi * 0.23 * rs)
    z = np.exp(-1j * 2 * np.pi * np.fft.rfftfreq(n))
    v = np.abs(np.fft.irfft(np.fft.rfft(a) * (1 - _resp_onepole_lp(z, ae)), n))   # the octave under the cut, up
    att, rel = 1 - math.exp(-1 / (0.0003 * R_ENG)), 1 - math.exp(-1 / (0.012 * R_ENG))
    env = np.empty(n)
    e = 0.0
    for _ in range(2):                                     # twice round the loop: the seam's release is right
        for k, vk in enumerate(v.tolist()):
            e += (att if vk > e else rel) * (vk - e)
            env[k] = e
    fg = np.linspace(0, R_ENG / 2, 8193)                   # the noise's power through its filters (white, one of power)
    zg = np.exp(-1j * 2 * np.pi * fg / R_ENG)
    ac = 1 - math.exp(-2 * math.pi * 0.46 * rs)
    hp = (1 - _resp_onepole_lp(zg, ac)) ** 2
    ceil = (_resp_butter_lp(fg, R_ENG, 9000.0, (1.9319, 0.7071, 0.5176)) if mode == 1
            else _resp_butter_lp(fg, R_ENG, 6500.0, (1.3066, 0.5412)))
    pw = float(np.mean(np.abs(hp * ceil) ** 2))
    whole = float(np.sum((src * 10 ** (gain_db / 20.0)) ** 2)) + 1e-30
    S = np.fft.rfft(src * 10 ** (gain_db / 20.0))         # the file's own top over the cut
    S[np.fft.rfftfreq(len(src), 1.0 / sr) < 0.46 * rate] = 0
    top = np.fft.irfft(S, len(src))
    codes, have_e = [], []
    for s in range(nsl):
        h0, h1 = hits[s], hits[s + 1] if s + 1 < nsl else len(dec)
        o0, o1 = int(h0 / rs), int(h1 / rs)
        t0, t1 = int(h0 * sr / rate), int(h1 * sr / rate)
        have_e.append(pw * float(np.sum(env[o0:o1] ** 2)) if o1 > o0 else 0.0)
        if o1 <= o0 or t1 <= t0:
            codes.append(0)
            continue
        want = float(np.mean(top[t0:t1] ** 2))
        have = pw * float(np.mean(env[o0:o1] ** 2)) + 1e-30
        c = int(round((10 * math.log10(want / have + 1e-30) - TOP_G0) / TOP_STEP)) + 1
        codes.append(max(0, c))
    top_db = 10 * math.log10(float(np.sum(top ** 2)) / whole + 1e-30)
    played = float(np.sum(a ** 2)) + 1e-30

    def model_db(cs):
        e = sum(10 ** ((TOP_G0 + TOP_STEP * (c - 1)) / 10) * h for c, h in zip(cs, have_e) if c > 0)
        return 10 * math.log10(e / played + 1e-30)
    return mode, (codes + codes)[:NSL] if nsl < NSL else codes, top_db, model_db


def top_pack(codes):
    """16 codes (0 none, n: TOP_G0 + TOP_STEP (n - 1) dB) -> (base, the 16 codes the bank keeps): a slice keeps 3 bits,
    0 none or base..base + 6, so a section whose slices' tops are more than 15 dB apart has its farthest ones moved to
    the nearest the window holds; the window is the one that moves them least (dB squared), the louder on a tie."""
    on = [c for c in codes if c > 0]
    if not on:
        return 0, [0] * len(codes)
    best = None
    for lo in range(max(1, min(on)), max(1, max(on)) + 1):
        err = sum((min(max(c, lo), lo + TOP_N - 1) - c) ** 2 for c in on)
        if best is None or err <= best[0]:
            best = (err, lo)
    lo = min(31, best[1])
    return lo, [0 if c <= 0 else min(max(c, lo), lo + TOP_N - 1) for c in codes]


def find(name, dirs):
    for d in dirs:
        if os.path.isfile(os.path.join(d, name)):
            return os.path.join(d, name)
    base = os.path.basename(name)
    for d in dirs:
        for root, _, files in os.walk(d):
            if base in files and os.path.join(root, base).replace(os.sep, "/").endswith(name):
                return os.path.join(root, base)
    raise SystemExit(f"{name}: not in {dirs}")


ROLES = ("A", "B", "C", "D", "FILL")


def parse_list(path):
    """-> the kits: [{"name", "sections": [entry...], "fills": [entry...]}]"""
    kits = []
    for ln in open(path):
        ln = ln.split("#")[0].split()
        if not ln:
            continue
        if ln[0].upper() == "KIT":
            loss = LOSS_DB
            for kv in ln[2:]:
                if not kv.startswith("loss="):
                    raise SystemExit(f"{path}: {' '.join(ln)}: KIT NAME [loss=DB]")
                loss = float(kv[5:])
            if len(ln) < 2:
                raise SystemExit(f"{path}: KIT NAME [loss=DB]")
            kits.append({"name": ln[1].upper()[:8], "sections": [], "fills": [], "loss": loss})
            continue
        role = ln[0].upper()
        if not kits or role not in ROLES or len(ln) < 2:
            raise SystemExit(f"{path}: {' '.join(ln)}: a kit's lines are KIT NAME, then {', '.join(ROLES)} FILE")
        kit = kits[-1]
        fill = role == "FILL"
        e = {"role": role, "kit": kit["name"], "file": ln[1], "rate": 22050, "from": 0.0, "beats": 4 if fill else 8,
             "bpm": None, "lead": 0.0, "loss": kit["loss"], "spk": 0.0}
        e["name"] = (kit["name"] + " " + (role if not fill else "FILL%d" % (len(kit["fills"]) + 1)))[:11]
        m = re.search(r"_bpm(\d+)", ln[1])
        if m:
            e["bpm"] = float(m.group(1))
        m = re.search(r"_beats(\d+)", ln[1])
        if m and int(m.group(1)) == 4:
            e["beats"] = 4                                 # a groove of one bar is kept once and played twice
        for kv in ln[2:]:
            k, v = kv.split("=")
            if k not in ("bpm", "from", "lead", "rate", "beats", "loss", "spk"):
                raise SystemExit(f"{path}: {kv}: bpm=, from=, lead=, rate=, beats=, loss= or spk=")
            if k == "rate" and v == "auto":
                e[k] = "auto"
            else:
                e[k] = int(v) if k in ("rate", "beats") else float(v)
        if e["rate"] != "auto" and e["rate"] not in RATES:
            raise SystemExit(f"{path}: {e['name']}: rate={e['rate']}: one of {', '.join(map(str, RATES))}, or auto")
        if e["beats"] not in (4, 8) or (fill and e["beats"] != 4):
            raise SystemExit(f"{path}: {e['name']}: a groove is 8 beats (or 4, played twice), a fill 4")
        if not e["bpm"]:
            raise SystemExit(f"{ln[1]}: no tempo (bpm=N)")
        if fill:
            if len(kit["fills"]) == 2:
                raise SystemExit(f"{kit['name']}: two fills at most")
            kit["fills"].append(e)
        else:
            if role != ROLES[len(kit["sections"])]:
                raise SystemExit(f"{kit['name']}: the grooves come in order, A to D ({role} is out of turn)")
            kit["sections"].append(e)
    for kit in kits:
        if not kit["sections"]:
            raise SystemExit(f"{kit['name']}: a kit has an A at least")
    return kits


def resample_loop(x, up, down):
    """x is a loop: up zeros-and-all for one sample, filtered round its seam, then every down-th sample"""
    z = np.zeros(len(x) * up)
    z[::up] = x
    h = lowpass_fir(0.46 / max(up, down), taps=255 * up + 1 - up % 2) * up
    k = len(h) // 2
    y = np.convolve(np.concatenate([z[-k:], z, z[:k]]), h, mode="valid")
    return y[::down]


def a_weight(f):
    """IEC 61672 A-weighting as a power gain, 1 at 1 kHz"""
    f2 = np.maximum(f, 1.0) ** 2
    ra = (12194.0 ** 2 * f2 * f2) / ((f2 + 20.6 ** 2) * np.sqrt((f2 + 107.7 ** 2) * (f2 + 737.9 ** 2)) * (f2 + 12194.0 ** 2))
    return (ra / 0.79434) ** 2


def lost_db(y, rate, rate_out):
    """the share (dB) of y's A-weighted energy above 92 % of rate_out's Nyquist frequency: what keeping it at rate_out
    loses, as the ear weighs it"""
    if rate_out >= rate:
        return -99.0
    f = np.fft.rfftfreq(len(y), 1.0 / rate)
    sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2 * a_weight(f)
    return max(-99.0, 10 * math.log10(float(sp[f >= 0.46 * rate_out].sum()) / (float(sp.sum()) + 1e-20) + 1e-12))


def _biquad_resp(f, rate, kind, f0, q, gain_db=0.0):
    """the response at f of an RBJ biquad (high shelf or high-pass) designed at rate"""
    w0 = 2 * math.pi * f0 / rate
    al = math.sin(w0) / (2 * q)
    cw = math.cos(w0)
    if kind == "shelf":
        a = 10 ** (gain_db / 40.0)
        sa = 2 * math.sqrt(a) * al
        b = [a * ((a + 1) + (a - 1) * cw + sa), -2 * a * ((a - 1) + (a + 1) * cw), a * ((a + 1) + (a - 1) * cw - sa)]
        d = [(a + 1) - (a - 1) * cw + sa, 2 * ((a - 1) - (a + 1) * cw), (a + 1) - (a - 1) * cw - sa]
    else:
        b = [(1 + cw) / 2, -(1 + cw), (1 + cw) / 2]
        d = [1 + al, -2 * cw, 1 - al]
    z = np.exp(-1j * 2 * np.pi * f / rate)
    return (b[0] + b[1] * z + b[2] * z * z) / (d[0] + d[1] * z + d[2] * z * z)


def loud_blocks(y, rate, speaker=False):
    """BS.1770 block powers (400 ms, 75 % overlap) of a loop y played on two channels, K-weighted (and through a small
    speaker's high-pass): the loop is filtered round its seam, in the frequency domain"""
    f = np.fft.rfftfreq(len(y), 1.0 / rate)
    h = _biquad_resp(f, rate, "shelf", 1681.974, 0.7072, 3.9998) * _biquad_resp(f, rate, "hp", 38.135, 0.5003)
    if speaker == "fm1":
        h = h * fm1_speaker(f)
    elif speaker:
        h = h * (f ** 2 / np.sqrt(f ** 4 + SPK_HZ ** 4))
    k = np.fft.irfft(np.fft.rfft(y) * h, len(y))
    n, hop = int(0.4 * rate), int(0.1 * rate)
    kk = np.concatenate([k, k[:n]])
    return [2.0 * float(np.mean(kk[i:i + n] ** 2)) for i in range(0, len(y), hop)]


def fm1_speaker(f):
    """|H| of the FM-1's built-in speaker as measured on a real one (12-10: a 5th-order Butterworth high-pass at 536 Hz,
    +9.1 dB at 576 Hz Q 2.2, a 4th-power low-pass at 7.4 kHz), after spk_voice.h's voice (a 4th-order Butterworth
    high-pass at 270 Hz, -5 dB at 590 Hz Q 2)"""
    f = np.maximum(f, 1e-3)

    def hp(fc, n):
        return 1.0 / np.sqrt(1.0 + (fc / f) ** (2 * n))

    def peak(f0, g, q):
        a, w = 10 ** (g / 40.0), f / f0
        return np.sqrt(((1 - w * w) ** 2 + (w * a / q) ** 2) / ((1 - w * w) ** 2 + (w / (a * q)) ** 2))
    return hp(536.0, 5) * peak(576.0, 9.1, 2.2) / np.sqrt(1.0 + (f / 7400.0) ** 4) * hp(270.0, 4) * peak(590.0, -5.0, 2.0)


def lufs(blocks):
    """gated loudness (BS.1770-4) of pooled block powers"""
    z = np.array([b for b in blocks if b > 10 ** ((-70 + 0.691) / 10)])
    if not len(z):
        return -70.0
    rel = -0.691 + 10 * math.log10(float(z.mean())) - 10.0
    z = z[-0.691 + 10 * np.log10(z) > rel]
    return -0.691 + 10 * math.log10(float(z.mean()))


def auto_rate(e, dirs):
    """rate=auto: the lowest of RATES at which the entry loses no more than its loss= (dB)"""
    y, rate = cut(e, dirs, None)
    for r in RATES:
        if r <= rate and (r == rate or lost_db(y, rate, r) <= e["loss"]):
            return r
    return min(rate, RATES[-1])


def cut(e, dirs, rate_out):
    """the entry's bars from its file, at rate_out (None: at the file's own rate, and that rate too): float samples,
    exactly beats long"""
    x, rate = read_wav(find(e["file"], dirs))
    beat = rate * 60.0 / e["bpm"]
    a = int(round(e["from"] * beat))
    n = int(round(e["beats"] * beat))
    whole = int(round(round(len(x) / beat) * beat))        # the file is a loop of whole beats
    loop = x[:whole] if 0 < whole <= len(x) else x
    if a + n > len(loop):                                  # a short loop: round again
        loop = np.tile(loop, int(math.ceil((a + n) / len(loop))))
    y = loop[a: a + n].copy()
    fade = int(0.003 * rate)                               # the cut's end leans into its start
    if a + n != len(loop) or e["from"]:
        y[-fade:] *= np.linspace(1.0, 0.0, fade)
    if rate_out is None:
        return y, rate
    if rate % rate_out:                                    # 22,050 Hz to 14,700: two thirds
        g = math.gcd(rate, rate_out)
        return resample_loop(y, rate_out // g, rate // g)
    d = rate // rate_out
    return decimate_loop(y, d) if d > 1 else y


def prepare(e, dirs, groove=None, match_db=0.0):
    """groove: the kit's A as cut (float, at this entry's rate), for a fill's lead; match_db: the kit's loudness match"""
    if e["rate"] == "auto":
        e["rate"] = auto_rate(e, dirs)
    rate = e["rate"]
    src, src_rate = cut(e, dirs, None)
    e["loss_db"] = round(lost_db(src, src_rate, rate), 1)
    y = cut(e, dirs, rate)
    if e["lead"] > 0.0:                                    # a fill that starts late: the groove plays until it does
        if groove is None:
            raise SystemExit(f"{e['name']}: lead= needs the kit's A at the same rate")
        beat = len(y) / e["beats"]
        k = int(round(e["lead"] * beat))
        bar2 = groove[len(groove) // 2:]
        xf = int(0.004 * rate)
        g = np.interp(np.arange(len(y)) * (len(bar2) / len(y)), np.arange(len(bar2)), bar2)
        w = np.clip((np.arange(len(y)) - (k - xf)) / xf, 0.0, 1.0)
        y = g * (1.0 - w) + y * w
    raw = y
    y, gain_db, held_db = loudness(y, rate, match_db)
    pcm = np.clip(np.round(y * 32767.0), -32768, 32767).astype(np.int16)
    data, marks, dec = adpcm_encode(pcm)
    df = dec.astype(np.float64) / 32768.0
    cf = pcm.astype(np.float64) / 32768.0                  # the hits and their kinds from the sound before coding:
    nsl = 2 * e["beats"]                                   # the coding's noise must not move a slice off its drum
    hits = slice_hits(cf, rate, nsl)
    cls, acc = classify(cf, rate, hits)
    if nsl < NSL:                                          # one bar: the second bar's slices are the first's again
        hits = hits + [h + len(pcm) for h in hits]
        cls, acc = cls + cls, acc + acc
    top_mode, top_want, top_db, top_model = top_codes(dec, rate, hits, nsl, src, src_rate, gain_db)
    top_base, top = top_pack(top_want)
    top_model_db = top_model(top) if top_base else None
    cols = np.array_split(np.abs(df), ENV_N)
    env = [int(min(255, round(255 * math.sqrt(float(c.max()))))) for c in cols]
    err = df - pcm.astype(np.float64) / 32768.0
    snr = 10 * math.log10(float(np.mean(df ** 2)) / max(1e-12, float(np.mean(err ** 2))))
    return {"e": e, "rate": rate, "len": len(pcm), "data": data, "marks": marks, "hits": hits, "cls": cls,
            "acc": acc, "env": env, "gain_db": gain_db, "held_db": held_db, "snr_db": snr, "pcm": dec, "raw": raw,
            "out": y, "top_mode": top_mode if top_base else 0, "top_base": top_base, "top": top, "top_want": top_want,
            "top_db": top_db, "top_model_db": top_model_db}


def groove_marks(y, rate, beats):
    """what a groove is, for telling near copies apart: its mel bands on a grid of 8 frames a beat (dB), and the chords
    two beats at a time (12 pitch classes of the median spectrum, which keeps what is held and drops the hits)"""
    n = 2048 * rate // 22050
    nfr = 8 * beats
    hop = len(y) / nfr
    w = np.hanning(n)
    yp = np.concatenate([y[-n // 2:], y, y[:n // 2]])
    fr = np.array([yp[int(k * hop): int(k * hop) + n] * w for k in range(nfr)])
    sp = np.abs(np.fft.rfft(fr, axis=1)) ** 2
    f = np.fft.rfftfreq(n, 1.0 / rate)
    edges = 700 * (10 ** (np.linspace(2595 * math.log10(1 + 40 / 700), 2595 * math.log10(1 + 8000 / 700), 42) / 2595) - 1)
    mel = np.stack([sp[:, (f >= a) & (f < b)].sum(axis=1) for a, b in zip(edges[:-1], edges[1:])], axis=1)
    mel = 10 * np.log10(mel / (mel.max() + 1e-20) + 1e-10)
    sel = (f > 80) & (f < 2000)
    pc = np.round(12 * np.log2(f[sel] / 440.0)).astype(int) % 12
    chords = []
    for k in range(0, nfr, 16):                            # two beats: 16 frames
        held = np.median(sp[k: k + 16, sel], axis=0)
        c = np.bincount(pc, weights=held, minlength=12)
        chords.append(c / (np.linalg.norm(c) + 1e-20))
    return mel, np.array(chords)


def near_copies(kit, marks, kinds):
    """the pairs of grooves of a kit that are near copies: [(a, b, mel dB, chord distance, kinds that differ)]"""
    out, pairs = [], []
    secs = kit["sections"]
    for i in range(len(secs)):
        for j in range(i + 1, len(secs)):
            (ma, ca), (mb, cb) = marks[i], marks[j]
            if ma.shape != mb.shape:
                continue
            loud = (ma > -50) | (mb > -50)
            md = float(np.mean(np.abs(ma - mb)[loud]))
            cd = float(np.mean(1.0 - np.sum(ca * cb, axis=1)))
            kd = sum(1 for p, q in zip(kinds[i], kinds[j]) if p != q)
            near = md < NEAR_MEL_DB and cd < NEAR_CHROMA and kd <= NEAR_KINDS
            pairs.append({"pair": secs[i]["role"] + secs[j]["role"], "mel_db": round(md, 1), "chords": round(cd, 3),
                          "kinds": kd, "near": near})
            if near:
                out.append(pairs[-1])
    return out, pairs


def analyse(e, dirs):
    x, rate = read_wav(find(e["file"], dirs))
    sp = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    f = np.fft.rfftfreq(len(x), 1.0 / rate)
    c = np.cumsum(sp) / sp.sum()
    r95 = f[np.searchsorted(c, 0.95)]
    r99 = f[np.searchsorted(c, 0.99)]
    above7 = 10 * math.log10(sp[f > 7000].sum() / sp.sum() + 1e-12)
    y = decimate_loop(x, 2) if rate == SRC_RATE else x
    pos, st = onsets(y, 22050)
    beats = len(x) / (rate * 60.0 / e["bpm"])
    print(f"{e['name']:11s} {e['file']:44s} {e['bpm']:5.0f} bpm {beats:5.1f} beats  95% < {r95:6.0f} Hz  99% < {r99:6.0f} Hz  "
          f">7k {above7:6.1f} dB  hits/beat {len(pos) / beats:4.1f}  crest {20 * math.log10(np.abs(x).max() / np.sqrt(np.mean(x ** 2))):4.1f} dB")


def main():
    args = sys.argv[1:]
    out = "fm1/bank"
    if "-o" in args:
        i = args.index("-o")
        out = args[i + 1]
        del args[i: i + 2]
    do_analyse = "--analyse" in args
    args = [a for a in args if a != "--analyse"]
    strict_flag = "--strict" in args
    args = [a for a in args if a != "--strict"]
    kits = parse_list(args[0])
    dirs = args[1:]
    if do_analyse:
        for kit in kits:
            for e in kit["sections"] + kit["fills"]:
                analyse(e, dirs)
        return
    strict = strict_flag
    for kit in kits:                                       # the kits' loudness, to match them
        bl, bs = [], []
        for e in kit["sections"]:
            if e["rate"] == "auto":
                e["rate"] = auto_rate(e, dirs)
            y = cut(e, dirs, e["rate"])
            y = y * loud_gain(y, e["rate"])
            bl += loud_blocks(y, e["rate"])
            bs += loud_blocks(y, e["rate"], speaker=True)
        kit["lufs0"] = (lufs(bl), lufs(bs))
    target = float(np.median([(a + b) / 2 for a, b in (k["lufs0"] for k in kits)]))
    for kit in kits:
        a, b = kit["lufs0"]
        kit["match_db"] = round(min(MATCH_DB[1], max(MATCH_DB[0], target - (a + b) / 2)), 2)
    brs, ktab, ksum = [], bytearray(), []
    nears = []
    for kit in kits:
        secs, fills = [], []
        groove = None
        marks, kinds = [], []
        for e in kit["sections"]:
            b = prepare(e, dirs, None, kit["match_db"])
            if groove is None:
                groove = b["raw"]
            secs.append(len(brs))
            brs.append(b)
            y, r = cut(e, dirs, None)
            marks.append(groove_marks(y, r, e["beats"]))
            kinds.append(b["cls"])
        near, pairs = near_copies(kit, marks, kinds)
        kit["pairs"], kit["near"] = pairs, near
        nears += [(kit["name"], p) for p in near]
        for e in kit["fills"]:
            if e["rate"] != kit["sections"][0]["rate"]:
                groove = None
            fills.append(len(brs))
            brs.append(prepare(e, dirs, groove, kit["match_db"]))
        ktab += struct.pack("<12sBB4B2BHH", kit["name"].encode(), len(secs), len(fills), *(secs + [0] * 4)[:4],
                            *(fills + [0] * 2)[:2], int(round(kit["sections"][0]["bpm"] * 10)), 0)
        bl = sum((loud_blocks(brs[i]["out"], brs[i]["rate"]) for i in secs), [])
        bs = sum((loud_blocks(brs[i]["out"], brs[i]["rate"], speaker=True) for i in secs), [])
        ksum.append({"name": kit["name"], "sections": [brs[i]["e"]["role"] for i in secs], "fills": len(fills),
                     "bpm": kit["sections"][0]["bpm"], "lufs": round(lufs(bl), 1), "lufs_speaker": round(lufs(bs), 1),
                     "match_db": kit["match_db"], "pairs": kit["pairs"],
                     "near_copies": [p["pair"] for p in kit["near"]], "secs": secs})
    for b in brs:                                          # each part on the FM-1's speaker: what it loses there
        b["lufs"] = lufs(loud_blocks(b["out"], b["rate"]))
        b["lufs_fm1"] = lufs(loud_blocks(b["out"], b["rate"], speaker="fm1"))
    usual = float(np.median([b["lufs_fm1"] - b["lufs"] for b in brs]))
    for b in brs:                                          # and its trim there (pv_brk_t.spk_db10)
        b["speaker_db"] = round(min(SPK_TRIM[1], max(SPK_TRIM[0], usual - (b["lufs_fm1"] - b["lufs"]) + b["e"]["spk"])), 1)
    for k in ksum:
        secs = k.pop("secs")
        k["lufs_fm1"] = round(lufs(sum(([p * 10 ** (brs[i]["speaker_db"] / 10.0) for p in
                                         loud_blocks(brs[i]["out"], brs[i]["rate"], speaker="fm1")] for i in secs), [])), 1)
    nb, nk = len(brs), len(kits)
    if nb > 255:
        raise SystemExit("255 sections at most")
    hdr_n, brk_n, kit_n = 16, 256, 24
    assert len(ktab) == nk * kit_n
    off = hdr_n + nb * brk_n + nk * kit_n
    blob = bytearray()
    table = bytearray()
    summary = []
    kit_bytes = {}
    for b in brs:
        ck_off = off + len(blob)
        for pred, index in b["marks"]:
            blob += struct.pack("<hBB", pred, index, 0)
        ad_off = off + len(blob)
        blob += b["data"]
        while len(blob) & 3:
            blob.append(0)
        e = b["e"]
        rec = struct.pack("<12sIIIHHHBB", e["name"].encode()[:11], ad_off, b["len"], ck_off, b["rate"],
                          int(round(e["bpm"] * 10)), len(b["marks"]), e["beats"],
                          (1 if e["role"] == "FILL" else 0) | b["top_mode"] << 1 | b["top_base"] << 3)
        rec += struct.pack("<16I", *b["hits"]) + bytes(b["cls"]) + bytes(b["acc"]) + bytes(b["env"])
        bits = sum((c - b["top_base"] + 1 if c else 0) << 3 * k for k, c in enumerate(b["top"]))
        rec += struct.pack("<h", int(round(b["speaker_db"] * 10))) + bits.to_bytes(6, "little")
        assert len(rec) == brk_n, len(rec)
        table += rec
        nbytes = len(b["data"]) + 4 * len(b["marks"])
        kit_bytes[e["kit"]] = kit_bytes.get(e["kit"], 0) + nbytes + brk_n
        summary.append({"name": e["name"], "kit": e["kit"], "role": e["role"], "file": e["file"], "bpm": e["bpm"],
                        "from": e["from"], "beats": e["beats"], "rate": b["rate"], "samples": b["len"],
                        "seconds": round(b["len"] / b["rate"], 3), "bytes": nbytes, "loss_db": e["loss_db"],
                        "gain_db": round(b["gain_db"], 1), "peaks_held_db": round(b["held_db"], 1),
                        "adpcm_snr_db": round(b["snr_db"], 1), "lufs_fm1": round(b["lufs_fm1"], 1),
                        "speaker_db": b["speaker_db"], "hits": b["hits"], "kinds": b["cls"],
                        "weights": b["acc"], "top": ["none", "to 10 kHz", "full"][b["top_mode"]],
                        "top_codes": b["top"], "top_moved": sum(1 for c, w in zip(b["top"], b["top_want"]) if c != w),
                        "top_db": None if b["top_db"] is None else round(b["top_db"], 1),
                        "top_model_db": None if b["top_model_db"] is None else round(b["top_model_db"], 2)})
        kinds = "".join(".KSH"[c] for c in b["cls"][: 2 * e["beats"]])
        print(f"{e['name']:11s} {e['bpm']:5.1f} bpm {b['rate']:5d} Hz (lost {e['loss_db']:5.1f} dB) {b['len']:6d} samples "
              f"{nbytes / 1024:6.1f} KB  gain {b['gain_db']:+5.1f} dB "
              f"peaks -{b['held_db']:4.1f} dB  ADPCM SNR {b['snr_db']:4.1f} dB  speaker {b['speaker_db']:+4.1f} dB  {kinds}  top "
              f"{''.join('%x' % min(15, c) for c in b['top'][: 2 * e['beats']])}")
    size = off + len(blob)
    hdr = struct.pack("<4sHHIHH", b"PVB2", nb, 10, size, nk, 0)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "bank.bin"), "wb") as f:
        f.write(hdr + table + ktab + blob)
    for k in ksum:
        k["bytes"] = kit_bytes[k["name"]]
    with open(os.path.join(out, "bank.json"), "w") as f:
        json.dump({"kits": ksum, "breaks": summary, "bytes": size}, f, indent=1)
        f.write("\n")
    for k in ksum:
        print(f"{k['name']:9s} {' '.join(k['sections'])}{' + FILL' * k['fills']:14s} {k['bytes'] / 1024:6.1f} KB  "
              f"{k['lufs']:5.1f} LUFS ({k['lufs_speaker']:5.1f} on a small speaker), moved {k['match_db']:+5.2f} dB, "
              f"on the FM-1's speaker {k['lufs_fm1']:5.1f} with its parts' trims")
    print(f"bank: {nk} kits, {nb} sections, {size} bytes ({size / 1024:.1f} KB), "
          f"{sum(s['seconds'] for s in summary):.1f} s")
    for name, p in nears:
        print(f"near copies: {name} {p['pair'][0]} and {p['pair'][1]} (mel bands {p['mel_db']} dB apart, chords "
              f"{p['chords']}, {p['kinds']} of 16 slices of another kind): re-cut one, or leave it out")
    if nears and strict:
        raise SystemExit("--strict: a kit has grooves that are near copies")
    if "PV_BANK_WAVS" in os.environ:                       # the sections as the firmware decodes them, to listen to
        d = os.environ["PV_BANK_WAVS"]
        os.makedirs(d, exist_ok=True)
        for b in brs:
            with wave.open(os.path.join(d, b["e"]["name"].lower().replace(" ", "_") + ".wav"), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(b["rate"])
                w.writeframes(b["pcm"].astype("<i2").tobytes())


if __name__ == "__main__":
    main()
