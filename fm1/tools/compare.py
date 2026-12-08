#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PIKOVIBE for the FM-1: the engine's sound in the figures tools/emu_tap.js takes in the FM-1 emulator, so the bench,
the firmware in the emulator and another firmware can be laid side by side (DESIGN.md, "Beside CHOPPAH").

It plays the first scene's break through the engine on the bench (test/pvhost.c) with the ghost at 0, 25, 50 and 100,
sixteen bars each after two bars' run-in, and prints a line of figures each: the peak, the level and their difference
(dBFS), the side against the middle, the energy below 60 Hz, to 250, to 2 kHz, to 6 kHz and above, the middle of the
spectrum, the frequency 95 % of the energy lies under, drum hits a bar, and how alike the level's shape is to itself
one, two and four bars later (1: it repeats, 0: nothing comes back).

    compare.py [BPM] [SETTING VALUE ...]      170 by default; e.g. compare.py 170 DRIVE 0"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "test"))
from bench import RATE, Run  # noqa: E402
from figures import figures  # noqa: E402


def main():
    bpm = int(sys.argv[1]) if len(sys.argv) > 1 else 170
    more = "".join("set %s %s\n" % (sys.argv[i], sys.argv[i + 1]) for i in range(2, len(sys.argv) - 1, 2))
    bar = 240 / bpm
    for ghost in (0, 25, 50, 100):
        script = "set TEMPO %d\n%sset GHOST %d\nseed 11\nstore\nreset\nplay\nwait 80b\nstop\n" % (bpm, more, ghost)
        x = Run(script, block=128).x
        a = int(2 * bar * RATE)
        print("ghost %3d  %s" % (ghost, json.dumps(figures(x[a:a + int(16 * bar * RATE)], RATE, bpm))))


if __name__ == "__main__":
    main()
