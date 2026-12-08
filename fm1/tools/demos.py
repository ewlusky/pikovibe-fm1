#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PIKOVIBE for the FM-1: recordings of the engine by itself, for listening before anything is installed.

It reads the factory scenes from app/app.c (each scene's settings and the effects on its eleven keys), plays each
through the real engine on the bench (test/pvhost.c, as the tests do) and writes a WAV a scene, a tour of the kits
(each kit's grooves in turn, its fill leading from one to the next), a tour of every effect of the library over the
plain groove (each with a list of what is heard when), the ghost from nothing to all in, the part locks (effects
that come and go with the beats, as K4's 25%, 50% and 75% give them), the rules (JAM, WALK, MARKOV, EUCLID, LIFE and
CHAOS, each locked on a key), the pattern (the DICE page's PATTERN, PHRASE, DRIFT and HUMAN on the ghost, and the fill
that comes by itself), and one file with all the scenes.

    demos.py OUTDIR [BARS]      BARS of each scene (default 8)"""
import os
import re
import sys
import wave

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
FM1 = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(FM1, "test"))
from bench import RATE, Run, load_bank  # noqa: E402


def library():
    """[(name, kind, [setting names])] in SELECT's order, from pv_map.h"""
    src = open(os.path.join(FM1, "app", "pv_map.h")).read()
    fx = {}
    for m in re.finditer(r'X\((FX_\w+),\s*"([^"]*)",\s*"[^"]*",\s*"([^"]*)",\s*FAM_', src):
        fx[m[1]] = (m[2], m[3], {})
    for m in re.finditer(r'X\((FX_\w+),\s*(\d),\s*"([^"]*)",\s*PK_', src):
        fx[m[1]][2][int(m[2])] = m[3]
    return fx


def scenes():
    """[(name, script)]: app.c's PK_LAYOUT and PK_FACTORY as the bench's commands"""
    src = open(os.path.join(FM1, "app", "app.c")).read()
    lib = library()
    rows = re.findall(r"/\*\s*(\d+) (\w+)\s*\*/ PK_K\(([^)]*)\)", src)
    body = re.search(r"PK_FACTORY\[\] = \{(.*?)\n\};", src, re.S).group(1)
    out = []
    for n, name, keys in rows:
        keys = ["FX_" + k.strip() for k in keys.split(",")]
        script = "".join("fx %d %s\n" % (i + 1, lib[k][0]) for i, k in enumerate(keys))
        for sc, pid, v in re.findall(r"\{(\d+), (P_\w+(?:\(\d+, \d+\))?), (-?\d+)\}", body):
            if int(sc) != int(n) - 1:
                continue
            m = re.match(r"P_KEYP\((\d+), (\d+)\)", pid)
            if m:
                script += "kset %d %s %s\n" % (int(m[1]) + 1, lib[keys[int(m[1])]][2][int(m[2])], v)
            else:
                script += "set %s %s\n" % (pid[2:], v)
        out.append((name, script))
    return out


def save(path, x):
    with wave.open(path, "wb") as w:
        w.setnchannels(2)
        w.setsampwidth(2)
        w.setframerate(44100)
        w.writeframes((np.clip(x, -1.0, 1.0) * 32767.0).astype("<i2").tobytes())


def level(x):
    return "peak %.1f dB, level %.1f dB" % (20 * np.log10(max(np.abs(x).max(), 1e-9)),
                                           20 * np.log10(max(np.sqrt((x * x).mean()), 1e-9)))


def main():
    out = sys.argv[1]
    bars = int(sys.argv[2]) if len(sys.argv) > 2 else 8
    os.makedirs(out, exist_ok=True)
    gap = np.zeros((int(RATE * 0.6), 2))
    tour = []
    for i, (name, sets) in enumerate(scenes()):
        script = sets + "seed %d\nstore\nreset\nplay\n" % (11 + i)
        script += "wait %db\nstop\nwait 3s\n" % (bars * 4)
        x = Run(script, block=128).x
        save(os.path.join(out, "scene-%02d-%s.wav" % (i + 1, name.lower())), x)
        print("scene %2d %-9s %5.1f s, %s" % (i + 1, name, len(x) / RATE, level(x)))
        tour += [x[:int(len(x) - RATE * 1.5)], gap]
    # the kits, no ghost: each groove for three bars, the fill in the fourth leading into the next groove (ARP tapped
    # in the third bar's last eighth note, then OCT+), and A again at the end. A kit with no fill changes on the bar
    _, kits = load_bank()
    parts, cues, t = [], [], 0.0
    for k in kits:
        bpm = round(k.bpm10 / 10)
        script = "set GHOST 0\nset KIT %d\nset SECT 0\nset TEMPO %d\nstore\nreset\nplay\n" % (k.index, bpm)
        for j in range(k.nsec):
            cues.append("%6.1f s  %-7s %s%s" % (t + j * 16 * 60.0 / bpm, k.name, "ABCD"[j],
                                              ", then its fill" if k.nfill else ""))
            if k.nfill:
                script += "wait 11.6b\nfill on\nwait 0.2b\nfill off\nset SECT %d\nwait 4.2b\n" % ((j + 1) % k.nsec)
            else:
                script += "wait 15.8b\nset SECT %d\nwait 0.2b\n" % ((j + 1) % k.nsec)
        cues.append("%6.1f s  %-7s A again" % (t + k.nsec * 16 * 60.0 / bpm, k.name))
        script += "wait 8b\nstop\nwait 1s\n"
        x = Run(script, block=128).x
        parts += [x, gap]
        t += (len(x) + len(gap)) / RATE
    x = np.concatenate(parts)
    save(os.path.join(out, "kits-tour.wav"), x)
    with open(os.path.join(out, "kits-tour.txt"), "w") as f:
        f.write("kits-tour.wav: each kit's grooves for three bars each, the kit's fill in the fourth bar leading into "
                "the next\n\n" + "\n".join(cues) + "\n")
    print("kits tour       %5.1f s, %s" % (len(x) / RATE, level(x)))
    # every effect of the library on the first key over the plain Amen: held lightly for a bar, leant on for a bar,
    # a bar of the groove between (ECHO, VERB and COMB ring into it)
    script = "set GHOST 0\nstore\nreset\nplay\nwait 4b\n"
    cues, t, beat = [], 4, 60.0 / 165.0
    for name, kind, _ in library().values():
        script += "fx 1 %s\npress 1 20\npad 1 down\nwait 4b\npress 1 115\nwait 4b\npad 1 up\nwait 4b\n" % name
        cues.append("%5.1f s  %-8s %s" % (t * beat, name, kind))
        t += 12
    script += "stop\nwait 3s\n"
    x = Run(script, block=128).x
    save(os.path.join(out, "effects-tour.wav"), x)
    with open(os.path.join(out, "effects-tour.txt"), "w") as f:
        f.write("effects-tour.wav: each effect a bar held lightly, a bar leant on, a bar of the plain groove\n\n")
        f.write("\n".join(cues) + "\n")
    print("effects tour    %5.1f s, %s" % (len(x) / RATE, level(x)))
    # the ghost from nothing to all in over sixteen bars, then KEEP for four and RESET
    script = "set GHOST 0\nseed 21\nstore\nreset\nplay\n"
    for g in range(0, 101, 5)[1:]:
        script += "wait 3b\nset GHOST %d\n" % g
    script += "wait 8b\nkeep\nwait 16b\nkeep\nreset\nwait 8b\nstop\nwait 3s\n"
    x = Run(script, block=128).x
    save(os.path.join(out, "ghost-sweep-keep-reset.wav"), x)
    print("ghost sweep     %5.1f s, %s" % (len(x) / RATE, level(x)))
    # the part locks over the plain Amen, each step for four bars but the first: SWEEP at 50 %, ECHO joins at 25 %,
    # both at 75 %, KEEP (the pattern of its two bars holds), every lock off. HALF at 50 % on the funk kit after it.
    steps = [("the plain groove", "", 8), ("SWEEP locked at 50 %: on for four beats of every eight", "lock 6 2", 16),
             ("ECHO joins at 25 %: two beats of eight, its own dice", "lock 9 1", 16),
             ("both at 75 %: the beats they had, and more", "lock 6 3\nlock 9 3", 16),
             ("KEEP: the pattern of these two bars holds", "keep", 16),
             ("KEEP off and FX: every lock free", "keep\nunlock", 8)]
    script, cues, t, beat = "set GHOST 0\nfx 6 SWEEP\nfx 9 ECHO\nseed 5\nstore\nreset\nplay\n", [], 0, 60.0 / 165.0
    for what, cmd, beats in steps:
        script += (cmd + "\n" if cmd else "") + "wait %db\n" % beats
        cues.append("%5.1f s  %s" % (t * beat, what))
        t += beats
    script += "stop\nwait 2s\n"
    x = Run(script, block=128).x
    first = len(x) / RATE
    script = "set GHOST 0\nset KIT 3\nset TEMPO 124\nfx 2 HALF\nseed 8\nstore\nreset\nplay\nwait 8b\nlock 2 2\nwait 32b\nunlock\nwait 8b\nstop\nwait 2s\n"
    cues.append("%5.1f s  the funk kit, plain; after two bars HALF locked at 50 %% for eight bars, then free" % (first + 0.6))
    x = np.concatenate([x, gap, Run(script, block=128).x])
    save(os.path.join(out, "part-locks.wav"), x)
    with open(os.path.join(out, "part-locks.txt"), "w") as f:
        f.write("part-locks.wav: effects locked part of the way, coming and going with the beats\n\n" + "\n".join(cues) + "\n")
    print("part locks      %5.1f s, %s" % (len(x) / RATE, level(x)))
    # the rules over the plain Amen, each locked on the first key for four bars with a bar of the groove between;
    # then CHAOS turned up, kept and let go; then the funk kit with EUCLID at three over eight and JAM for half the beats
    steps = [("the plain groove", "", 8),
             ("JAM: the kit's other grooves cut in, a quarter note at a time (CHANCE 60)", "fx 1 JAM\nkset 1 CHANCE 60\nlock 1", 16),
             ("the groove", "unlock", 4),
             ("WALK: the groove wanders off and comes home", "fx 1 WALK\nlock 1", 16),
             ("the groove", "unlock", 4),
             ("MARKOV: the groove made up again from its own habits (WILD 80)", "fx 1 MARKOV\nkset 1 WILD 80\nlock 1", 16),
             ("the groove", "unlock", 4),
             ("EUCLID: five kicks and snares over eight steps", "fx 1 EUCLID\nlock 1", 8),
             ("EUCLID: three over eight", "kset 1 HITS 3", 8),
             ("EUCLID: seven over sixteen", "kset 1 HITS 7\nkset 1 STEPS 16", 8),
             ("the groove", "unlock", 4),
             ("LIFE: steps that play twice, by a colony that moves on every bar (START 40)", "fx 1 LIFE\nkset 1 START 40\nlock 1", 16),
             ("LIFE leant on: three and four times", "press 1 127\npad 1 down", 8),
             ("the groove", "pad 1 up\nunlock", 4),
             ("CHAOS at 0: one place, a stutter", "fx 1 CHAOS\nkset 1 CHAOS 0\nlock 1", 4),
             ("CHAOS at 30: two places", "kset 1 CHAOS 30", 8),
             ("CHAOS at 55: four", "kset 1 CHAOS 55", 8),
             ("CHAOS at 100: no pattern", "kset 1 CHAOS 100", 8),
             ("KEEP: its last two bars go round", "keep", 16),
             ("KEEP off and FX: the groove", "keep\nunlock", 8)]
    script, cues, t, beat = "set GHOST 0\nseed 5\nstore\nreset\nplay\n", [], 0, 60.0 / 165.0
    for what, cmd, beats in steps:
        script += (cmd + "\n" if cmd else "") + "wait %db\n" % beats
        cues.append("%5.1f s  %s" % (t * beat, what))
        t += beats
    script += "stop\nwait 2s\n"
    x = Run(script, block=128).x
    first = len(x) / RATE
    script = ("set GHOST 0\nset KIT 3\nset TEMPO 124\nfx 1 EUCLID\nkset 1 HITS 3\nfx 2 JAM\nkset 2 CHANCE 100\nseed 8\nstore\nreset\nplay\n"
              "wait 8b\nlock 1\nwait 16b\nunlock\nlock 2 2\nwait 32b\nunlock\nwait 8b\nstop\nwait 2s\n")
    cues.append("%5.1f s  the funk kit, plain; after two bars EUCLID at three over eight for four bars; then JAM locked "
                "at 50 %% for eight bars (another groove on four beats of every eight), then free" % (first + 0.6))
    x = np.concatenate([x, gap, Run(script, block=128).x])
    save(os.path.join(out, "rules.wav"), x)
    with open(os.path.join(out, "rules.txt"), "w") as f:
        f.write("rules.wav: the six effects that play by a rule, each locked on a key\n\n" + "\n".join(cues) + "\n")
    print("rules           %5.1f s, %s" % (len(x) / RATE, level(x)))
    # the pattern: the ghost over the Amen with the DICE page's knobs turned one at a time; then the fill by itself
    # (a DRIFT is turned a beat before its cue: the dice of two bars are thrown at their first step)
    steps = [("PATTERN 70, DRIFT 0, PHRASE 2 BARS: the ghost plays the same two bars, four times", "", 32, 0),
             ("PHRASE 4 BARS: a pattern twice as long, twice round", "set PHRASE 1", 32, 0),
             ("DRIFT 60: its second two bars are rolled again and heard twice, then its first two, twice", "set DRIFT 60", 64, 1),
             ("DRIFT 100: nothing comes back", "set DRIFT 100", 32, 1),
             ("RESET (hold HOME): the scene's two bars again, from the top", "reset", 16, 0),
             ("HUMAN 100: the same cuts, some of them soft, as a hand's ghost notes", "set HUMAN 100", 32, 0)]
    script, cues, t, beat = "set GHOST 70\nset PATTERN 70\nset DRIFT 0\nset PHRASE 0\nstore\nreset\nplay\n", [], 0, 60.0 / 165.0
    for i, (what, cmd, beats, early) in enumerate(steps):
        nxt = steps[i + 1] if i + 1 < len(steps) and steps[i + 1][3] else None
        script += (cmd + "\n" if cmd and not early else "")
        script += "wait %db\n%s\nwait 1b\n" % (beats - 1, nxt[1]) if nxt else "wait %db\n" % beats
        cues.append("%5.1f s  %s" % (t * beat, what))
        t += beats
    script += "stop\nwait 2s\n"
    x = Run(script, block=128).x
    first = len(x) / RATE
    script = ("set GHOST 25\nset HUMAN 40\nset PATTERN 12\nset FEVERY 2\nset FTHEN 1\nstore\nreset\nplay\nwait 64b\nstop\nwait 2s\n")
    cues.append("%5.1f s  the fill by itself, no hand on ARP: EVERY 4 BARS, THEN NEXT. Groove A, the fill, B, the fill, C, "
                "the fill, A, the fill" % (first + 0.6))
    x = np.concatenate([x, gap, Run(script, block=128).x])
    save(os.path.join(out, "pattern.wav"), x)
    with open(os.path.join(out, "pattern.txt"), "w") as f:
        f.write("pattern.wav: what plays by chance is a pattern (the DICE page), and the fill that comes by itself (the FILL page)\n\n"
                + "\n".join(cues) + "\n")
    print("pattern         %5.1f s, %s" % (len(x) / RATE, level(x)))
    save(os.path.join(out, "all-scenes.wav"), np.concatenate(tour))


if __name__ == "__main__":
    main()
