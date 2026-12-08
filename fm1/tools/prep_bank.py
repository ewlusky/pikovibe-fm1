#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""prep_bank.py: WAV loops -> fm1/bank/bank.bin, the kits PIKOVIBE FM-1 carries in its flash.

    python3 fm1/tools/prep_bank.py fm1/bank/kits.txt SAMPLE_DIR... [-o fm1/bank] [--analyse] [--strict]

kits.txt names the kits and, under each, its sections:
    KIT NAME [loss=DB]
    A     FILE  [bpm=N] [from=BEAT] [rate=HZ|auto] [loss=DB]  a groove: two bars (8 beats, 16 eighth-note slices)
    B     FILE  ... [beats=4]                                 up to four grooves, A to D; beats=4 (or _beats4 in the
                                                              file's name): one bar, kept once and played twice
    FILL  FILE  [bpm=N] [from=BEAT] [lead=BEATS]              a fill: one bar (4 beats); lead: that many beats of the
                                                              bar come from A's second bar (a fill that starts late)
(FILE is looked up in the SAMPLE_DIRs, as a path under one of them or by its name alone; its tempo is in its path,
..._bpmN..., or bpm=N. A 44,100 Hz or a 22,050 Hz WAV.)

The rate a section is kept at: rate=HZ, one of RATES (22,050 when none is given), or rate=auto: the lowest of RATES at
which the section loses no more than loss= dB of its energy (the share above 92 % of the new Nyquist frequency; the
line's loss=, else its KIT line's, else -12). A bright break keeps its top, a dark record or a low-passed band costs
less room. bank.json records each section's rate and the energy it lost (loss_db).

Two grooves of one kit that are near copies (the same drums, the same harmony, the same level) waste the room and make
a SECTION change that nobody hears. Each kit's pairs of grooves are measured (mel bands, time-aligned; the chord
content two beats at a time; the slices' kinds) and the near copies are named on the console and in bank.json
(near_copies); --strict refuses the bank.

Every section becomes mono IMA ADPCM, with:
  - the same loudness for all (RMS over its loud parts, peaks held by a look-ahead limiter),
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
LOSS_DB = -12.0                # rate=auto: the energy a section may lose above its new Nyquist frequency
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


def loudness(x, rate):
    """gain to RMS_DB over the loud parts, then a look-ahead limiter (2 ms ahead, 40 ms release) at PEAK_DB"""
    fr = int(rate * 0.05)
    nfr = max(1, len(x) // fr)
    r = np.sqrt(np.mean(x[: nfr * fr].reshape(nfr, fr) ** 2, axis=1) + 1e-12)
    loud = r[r > r.max() * 10 ** (-20 / 20.0)]
    gain = 10 ** (RMS_DB / 20.0) / np.sqrt(np.mean(loud ** 2))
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


def adpcm_encode(pcm):
    """pcm: int16 loop -> (bytes, marks [(pred, index) before sample k*CK], decoded int16).
    One nibble a sample, the low nibble first. The state is warmed over the loop's end, so the seam joins."""
    n = len(pcm)
    pcm = [int(v) for v in pcm]

    def run(pred, index, lo, hi, out, dec, marks):
        for i in range(lo, hi):
            if marks is not None and i % CK == 0:
                marks.append((pred, index))
            x = pcm[i]
            best = None
            # the nearest code and its neighbours, judged on this sample and the next
            step = STEP[index]
            diff = x - pred
            sign = 8 if diff < 0 else 0
            mag = min(7, abs(diff) * 4 // step)
            for m in {mag, min(7, mag + 1), max(0, mag - 1)}:
                code = sign | m
                d = step >> 3
                if m & 4:
                    d += step
                if m & 2:
                    d += step >> 1
                if m & 1:
                    d += step >> 2
                p2 = pred - d if sign else pred + d
                p2 = -32768 if p2 < -32768 else 32767 if p2 > 32767 else p2
                i2 = index + INDEX[m]
                i2 = 0 if i2 < 0 else 88 if i2 > 88 else i2
                err = (x - p2) ** 2
                if i + 1 < n:                              # the next sample, coded greedily from there
                    s2 = STEP[i2]
                    df = pcm[i + 1] - p2
                    m2 = min(7, abs(df) * 4 // s2)
                    d2 = s2 >> 3
                    if m2 & 4:
                        d2 += s2
                    if m2 & 2:
                        d2 += s2 >> 1
                    if m2 & 1:
                        d2 += s2 >> 2
                    p3 = p2 - d2 if df < 0 else p2 + d2
                    p3 = -32768 if p3 < -32768 else 32767 if p3 > 32767 else p3
                    err += (pcm[i + 1] - p3) ** 2 >> 1
                if best is None or err < best[0]:
                    best = (err, code, p2, i2)
            _, code, pred, index = best
            if out is not None:
                out.append(code)
                dec.append(pred)
        return pred, index

    warm = min(n, 2048)
    pred, index = run(pcm[n - warm], 20, n - warm, n, None, None, None)
    pred = pcm[n - 1]
    codes, dec, marks = [], [], []
    run(pred, index, 0, n, codes, dec, marks)
    if len(codes) & 1:
        codes.append(0)
    data = bytes(codes[i] | (codes[i + 1] << 4) for i in range(0, len(codes), 2))
    return data, marks, np.array(dec, dtype=np.int16)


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
             "bpm": None, "lead": 0.0, "loss": kit["loss"]}
        e["name"] = (kit["name"] + " " + (role if not fill else "FILL%d" % (len(kit["fills"]) + 1)))[:11]
        m = re.search(r"_bpm(\d+)", ln[1])
        if m:
            e["bpm"] = float(m.group(1))
        m = re.search(r"_beats(\d+)", ln[1])
        if m and int(m.group(1)) == 4:
            e["beats"] = 4                                 # a groove of one bar is kept once and played twice
        for kv in ln[2:]:
            k, v = kv.split("=")
            if k not in ("bpm", "from", "lead", "rate", "beats", "loss"):
                raise SystemExit(f"{path}: {kv}: bpm=, from=, lead=, rate=, beats= or loss=")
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


def lost_db(y, rate, rate_out):
    """the share of y's energy (dB) above 92 % of rate_out's Nyquist frequency: what keeping it at rate_out loses"""
    if rate_out >= rate:
        return -99.0
    sp = np.abs(np.fft.rfft(y * np.hanning(len(y)))) ** 2
    f = np.fft.rfftfreq(len(y), 1.0 / rate)
    return max(-99.0, 10 * math.log10(float(sp[f >= 0.46 * rate_out].sum()) / (float(sp.sum()) + 1e-20) + 1e-12))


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


def prepare(e, dirs, groove=None):
    """groove: the kit's A as cut (float, at this entry's rate), for a fill's lead"""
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
    y, gain_db, held_db = loudness(y, rate)
    pcm = np.clip(np.round(y * 32767.0), -32768, 32767).astype(np.int16)
    data, marks, dec = adpcm_encode(pcm)
    df = dec.astype(np.float64) / 32768.0
    nsl = 2 * e["beats"]
    hits = slice_hits(df, rate, nsl)
    cls, acc = classify(df, rate, hits)
    if nsl < NSL:                                          # one bar: the second bar's slices are the first's again
        hits = hits + [h + len(pcm) for h in hits]
        cls, acc = cls + cls, acc + acc
    cols = np.array_split(np.abs(df), ENV_N)
    env = [int(min(255, round(255 * math.sqrt(float(c.max()))))) for c in cols]
    err = df - pcm.astype(np.float64) / 32768.0
    snr = 10 * math.log10(float(np.mean(df ** 2)) / max(1e-12, float(np.mean(err ** 2))))
    return {"e": e, "rate": rate, "len": len(pcm), "data": data, "marks": marks, "hits": hits, "cls": cls,
            "acc": acc, "env": env, "gain_db": gain_db, "held_db": held_db, "snr_db": snr, "pcm": dec, "raw": raw}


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
    brs, ktab, ksum = [], bytearray(), []
    nears = []
    for kit in kits:
        secs, fills = [], []
        groove = None
        marks, kinds = [], []
        for e in kit["sections"]:
            b = prepare(e, dirs)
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
            brs.append(prepare(e, dirs, groove))
        ktab += struct.pack("<12sBB4B2BHH", kit["name"].encode(), len(secs), len(fills), *(secs + [0] * 4)[:4],
                            *(fills + [0] * 2)[:2], int(round(kit["sections"][0]["bpm"] * 10)), 0)
        ksum.append({"name": kit["name"], "sections": [brs[i]["e"]["role"] for i in secs], "fills": len(fills),
                     "bpm": kit["sections"][0]["bpm"], "pairs": kit["pairs"],
                     "near_copies": [p["pair"] for p in kit["near"]]})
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
                          int(round(e["bpm"] * 10)), len(b["marks"]), e["beats"], 1 if e["role"] == "FILL" else 0)
        rec += struct.pack("<16I", *b["hits"]) + bytes(b["cls"]) + bytes(b["acc"]) + bytes(b["env"]) + bytes(8)
        assert len(rec) == brk_n, len(rec)
        table += rec
        nbytes = len(b["data"]) + 4 * len(b["marks"])
        kit_bytes[e["kit"]] = kit_bytes.get(e["kit"], 0) + nbytes + brk_n
        summary.append({"name": e["name"], "kit": e["kit"], "role": e["role"], "file": e["file"], "bpm": e["bpm"],
                        "from": e["from"], "beats": e["beats"], "rate": b["rate"], "samples": b["len"],
                        "seconds": round(b["len"] / b["rate"], 3), "bytes": nbytes, "loss_db": e["loss_db"],
                        "gain_db": round(b["gain_db"], 1), "peaks_held_db": round(b["held_db"], 1),
                        "adpcm_snr_db": round(b["snr_db"], 1), "hits": b["hits"], "kinds": b["cls"],
                        "weights": b["acc"]})
        kinds = "".join(".KSH"[c] for c in b["cls"][: 2 * e["beats"]])
        print(f"{e['name']:11s} {e['bpm']:5.1f} bpm {b['rate']:5d} Hz (lost {e['loss_db']:5.1f} dB) {b['len']:6d} samples "
              f"{nbytes / 1024:6.1f} KB  gain {b['gain_db']:+5.1f} dB "
              f"peaks -{b['held_db']:4.1f} dB  ADPCM SNR {b['snr_db']:4.1f} dB  {kinds}")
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
        print(f"{k['name']:9s} {' '.join(k['sections'])}{' + FILL' * k['fills']:14s} {k['bytes'] / 1024:6.1f} KB")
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
