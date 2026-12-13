"""PIKOVIBE for the FM-1 - what the tests share: the bank read independently of the engine, and the bench host run.
SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky)."""
import os
import struct
import subprocess
import tempfile
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
FM1 = os.path.dirname(HERE)
BANK = os.path.join(FM1, "bank", "bank.bin")
RATE = 44117.647
BUILD = os.environ.get("PV_BUILD", os.path.join(tempfile.gettempdir(), "pikovibe-bench"))
HOST = os.path.join(BUILD, "pvhost")

STEPT = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
         107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796,
         876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
         4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385,
         24623, 27086, 29794, 32767]
IDXT = [-1, -1, -1, -1, 2, 4, 6, 8]


class Break:
    def __init__(self, blob, off):
        (name, self.adpcm_off, self.len, self.ck_off, self.rate, self.bpm10, self.nck, self.beats,
         self.flags) = struct.unpack_from("<12sIIIHHHBB", blob, off)
        self.name = name.split(b"\0")[0].decode()
        self.hit = struct.unpack_from("<16I", blob, off + 32)
        self.kind = list(blob[off + 96:off + 112])
        self.weight = list(blob[off + 112:off + 128])
        self.env = list(blob[off + 128:off + 248])
        self.spk_db10 = struct.unpack_from("<h", blob, off + 248)[0]    # its trim on the FM-1's built-in speaker
        self.top_mode = (self.flags >> 1) & 3                             # the top rebuilt over its cut (PV_TOP_*),
        base, w = self.flags >> 3, int.from_bytes(blob[off + 250:off + 256], "little")
        self.top = [base + ((w >> 3 * s) & 7) - 1 if (w >> 3 * s) & 7 else 0 for s in range(16)]   # each slice's code
        self._blob = blob
        self._pcm = None

    def pcm(self):
        """The whole section, decoded from its start with no help from the marks (a check on them too)."""
        if self._pcm is None:
            d = self._blob[self.adpcm_off:self.adpcm_off + (self.len + 1) // 2]
            pred, idx = struct.unpack_from("<hB", self._blob, self.ck_off)
            out = np.zeros(self.len, dtype=np.float64)
            for i in range(self.len):
                code = (d[i >> 1] >> 4) if (i & 1) else (d[i >> 1] & 15)
                step = STEPT[idx]
                diff = step >> 3
                if code & 4:
                    diff += step
                if code & 2:
                    diff += step >> 1
                if code & 1:
                    diff += step >> 2
                pred += -diff if (code & 8) else diff
                pred = max(-32768, min(32767, pred))
                idx = max(0, min(88, idx + IDXT[code & 7]))
                out[i] = pred
            self._pcm = out / 32768.0
        return self._pcm


class Kit:
    def __init__(self, blob, off, index):
        name, self.nsec, self.nfill = struct.unpack_from("<12sBB", blob, off)
        self.name = name.split(b"\0")[0].decode()
        self.index = index
        self.sec = list(blob[off + 14:off + 14 + self.nsec])
        self.fill = list(blob[off + 18:off + 18 + self.nfill])
        self.bpm10 = struct.unpack_from("<H", blob, off + 20)[0]


def load_bank(path=BANK):
    """-> (the sections, the kits). A section knows its kit (.kit) and which of the kit's grooves it is (.sect), or
    which of its fills (.fill); the other of the two is -1."""
    blob = open(path, "rb").read()
    magic, nb, ck, size, nk, _ = struct.unpack_from("<4sHHIHH", blob, 0)
    assert magic == b"PVB2" and ck == 10 and size == len(blob), "not a PIKOVIBE bank"
    brs = [Break(blob, 16 + 256 * i) for i in range(nb)]
    kits = [Kit(blob, 16 + 256 * nb + 24 * i, i) for i in range(nk)]
    for k in kits:
        for j, bi in enumerate(k.sec):
            brs[bi].kit, brs[bi].sect, brs[bi].fill = k.index, j, -1
        for j, bi in enumerate(k.fill):
            brs[bi].kit, brs[bi].sect, brs[bi].fill = k.index, -1, j
    return brs, kits


def notop(path=BANK):
    """The bank without its rebuilt tops: each section's flags keep FILL alone and its slices' top codes are 0. For the
    tests that hold the sound against the bank's own samples at the playhead: the noise over the cut is not in them."""
    blob = bytearray(open(path, "rb").read())
    nb = struct.unpack_from("<H", blob, 4)[0]
    for i in range(nb):
        off = 16 + 256 * i
        blob[off + 31] &= 1
        blob[off + 250:off + 256] = bytes(6)
    return bytes(blob)


def build():
    os.makedirs(BUILD, exist_ok=True)
    src = [os.path.join(HERE, "pvhost.c"), os.path.join(FM1, "app", "pv_engine.c")]
    if os.path.exists(HOST) and all(os.path.getmtime(HOST) > os.path.getmtime(s) for s in
                                    src + [os.path.join(FM1, "app", h) for h in ("pv_engine.h", "pv_map.h", "pv_bank.h", "db_dice.h", "db_ear.h", "db_harm.h", "db_form.h")]):
        return
    cc = os.environ.get("CC", "cc")
    subprocess.run([cc, "-std=c99", "-D_POSIX_C_SOURCE=199309L", "-O2", "-Wall", "-Wextra", "-Werror", "-Wdouble-promotion",
                    "-Wfloat-conversion", "-o", HOST] + src, check=True)


def dicetest():
    """The dice core's own bench (dicetest.c, with the engine's flags): -> (every promise held, its lines)."""
    os.makedirs(BUILD, exist_ok=True)
    exe = os.path.join(BUILD, "dicetest")
    cc = os.environ.get("CC", "cc")
    subprocess.run([cc, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-Wdouble-promotion", "-Wfloat-conversion", "-o", exe,
                    os.path.join(HERE, "dicetest.c")], check=True)
    p = subprocess.run([exe], capture_output=True)
    return p.returncode == 0, p.stdout.decode().strip().split("\n")


def spktest():
    """The built-in speaker's voice (spk_test.c on app/spk_voice.h, with the engine's flags): -> (every promise held,
    its lines)."""
    os.makedirs(BUILD, exist_ok=True)
    exe = os.path.join(BUILD, "spk_test")
    cc = os.environ.get("CC", "cc")
    subprocess.run([cc, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-Wdouble-promotion", "-Wfloat-conversion", "-o", exe,
                    os.path.join(HERE, "spk_test.c"), "-lm"], check=True)
    p = subprocess.run([exe], capture_output=True)
    return p.returncode == 0, p.stdout.decode().strip().split("\n")


class Run:
    """One script played: .x the sound (frames x 2), .t the trace's columns, .marks {text: frame}."""

    def __init__(self, script, block=256, keep=None, bank=None):
        build()
        with tempfile.TemporaryDirectory() as d:
            wavp, trp = os.path.join(d, "o.wav"), os.path.join(d, "t.csv")
            if bank is not None:                             # a bank of the test's own making (bytes)
                with open(os.path.join(d, "bank.bin"), "wb") as f:
                    f.write(bank)
            p = subprocess.run([HOST, BANK if bank is None else os.path.join(d, "bank.bin"), "-", "-o", wavp, "-t", trp,
                                "-b", str(block), "-q"], input=script.encode(), capture_output=True)
            if p.returncode:
                raise RuntimeError(p.stderr.decode())
            w = wave.open(wavp)
            self.x = np.frombuffer(w.readframes(w.getnframes()), dtype="<i2").reshape(-1, 2) / 32768.0
            w.close()
            if keep:
                os.replace(wavp, keep)
            rows, self.marks = [], {}
            with open(trp) as f:
                cols = f.readline().strip().split(",")
                for line in f:
                    if line.startswith("#"):
                        _, fr, text = line.split(None, 2) if len(line.split()) > 2 else (line.split() + [""])[:3]
                        self.marks[text.strip()] = int(fr)
                    else:
                        rows.append([int(v) for v in line.split(",")])
            a = np.array(rows, dtype=np.int64).reshape(-1, len(cols))
            self.t = {c: a[:, i] for i, c in enumerate(cols)}
        self.block = block
        self.mono = self.x.mean(axis=1)


def resample(pcm, pos):
    """pcm read at the places pos (source samples, any real numbers), the loop wrapped: four-point, as the engine."""
    n = len(pcm)
    i = np.floor(pos).astype(np.int64)
    f = pos - i
    ym, y0, y1, y2 = pcm[(i - 1) % n], pcm[i % n], pcm[(i + 1) % n], pcm[(i + 2) % n]
    c1 = 0.5 * (y1 - ym)
    c2 = ym - 2.5 * y0 + 2.0 * y1 - 0.5 * y2
    c3 = 0.5 * (y2 - ym) + 1.5 * (y0 - y1)
    return ((c3 * f + c2) * f + c1) * f + y0


def corr(a, b):
    a = a - a.mean()
    b = b - b.mean()
    d = np.sqrt((a * a).sum() * (b * b).sum())
    return float((a * b).sum() / d) if d > 1e-12 else 0.0
