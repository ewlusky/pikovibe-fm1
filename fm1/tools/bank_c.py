#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PIKOVIBE for the FM-1: the kits' bank (bank/bank.bin, made by prep_bank.py) as a C array for the firmware.
    bank_c.py BANK.bin OUT.c"""
import sys

src, dst = sys.argv[1], sys.argv[2]
blob = open(src, "rb").read()
assert blob[:4] == b"PVB2", "not a PIKOVIBE bank of kits (PVB2): make it again with tools/prep_bank.py"
out = ["/* PIKOVIBE for the FM-1 - the kits' bank, made from bank/bank.bin by tools/bank_c.py. Not kept in the repository. */",
       '#include "pv_bank.h"',
       "const uint8_t pv_bank_data[] __attribute__((aligned(4))) = {"]
for i in range(0, len(blob), 32):
    out.append(",".join(str(b) for b in blob[i:i + 32]) + ",")
out += ["};", "const uint32_t pv_bank_size = %du;" % len(blob), ""]
open(dst, "w").write("\n".join(out))
print("bank_c.py: %s, %d bytes" % (dst, len(blob)))
