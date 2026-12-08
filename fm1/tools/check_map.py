#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PIKOVIBE for the FM-1: the one-job-per-control check, and the manual's tables.

Everything a control does is written once, in app/pv_map.h. This script reads that file and fails when
  - a setting is listed twice, two settings share a knob of a page, two knobs of a page share a name, or two of the
    settings on the five front pages, the two behind them (DICE, FILL) and the top row share a name anywhere;
  - a page has an empty knob, the firmware never shows one of the pages behind, a list has the wrong number of names,
    a default is out of range;
  - the engine and the firmware never read a setting;
  - a button or a knob of the FM-1 is missing from the tables or listed twice, a button has no job, or one action is
    on two buttons;
  - the firmware (app/app.c) handles an action in two places or in none, or reads the knobs or the buttons anywhere
    but through the tables;
  - two effects of the library share a name or a tag, an effect's name and description do not fit the screen's line,
    an effect has a fourth setting (the fourth knob is every key's lock), a setting's name does not fit its knob's
    cell, the engine never reads an effect or one of its settings, or reads a setting the library does not list;
  - a black key holds nothing or two things, no knob picks a held key's effect, or the firmware sets a key's lock or
    its effect anywhere but in the one place (K4 and FX; SELECT);
  - a factory scene puts an effect on a key that is not in the library, or sets a number that key's effect does not
    have, or one out of its range, or asks for a kit the bank (bank/bank.json) has not got or a groove its kit has
    not got;
  - the manual's tables (README.md, between the map:begin and map:end marks) are not the ones this file gives.
That each setting changes the sound, and no two in the same way, is measured by test/test_engine.py ("controls",
"library").

    check_map.py           check; exit 1 and say why when something is wrong
    check_map.py --write   write the manual's tables into README.md first
After a clean check it checks itself: it breaks each rule in a copy of the files and makes sure that it would say so."""
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FM1 = os.path.dirname(HERE)
APP = os.path.join(FM1, "app")
README = os.path.join(FM1, "README.md")

BUTTONS = ["B_FX", "B_SEL", "B_ENV", "B_LFO", "B_EDIT", "B_GLO", "B_HOME", "B_SAVE", "B_ARP", "B_SEQ", "B_PLAY",
           "B_REC", "B_OCTDN", "B_OCTUP"]                      # fm1-base include/plat.h
KNOBS = ["EN_SELECT", "EN_ALGO", "EN_PRESET", "EN_K1", "EN_K2", "EN_K3", "EN_K4"]
FRONT = ["PG_TOP", "PG_PLAY", "PG_GHOST", "PG_FEEL", "PG_SLICE", "PG_TAPE"]
BACK = ["PG_DICE", "PG_FILL"]                                  # pages behind a button: a second press, or while it is held
FAMS = {"FAM_ROLL": "ROLLS", "FAM_WARP": "WARPS", "FAM_COLOR": "COLORS", "FAM_NONE": ""}
LINE = 44                                                      # an effect's name and what it does, on the screen's line
CELL = 8                                                       # a setting's name over its knob
KITS = json.load(open(os.path.join(FM1, "bank", "bank.json")))["kits"]   # the bank as tools/prep_bank.py made it

errors = []


def bad(msg):
    errors.append(msg)


def macro(text, name):
    """the X(...) rows of #define name(X): each a list of its arguments, strings unquoted"""
    body = re.search(r"#define %s\(X\)((?:[^\n]*\\\n)*[^\n]*\n)" % name, text).group(1)
    rows, i = [], 0
    while True:
        i = body.find("X(", i)
        if i < 0:
            break
        i += 2
        args, cur, depth, q = [], "", 0, False
        while True:
            ch = body[i]
            if q:
                if ch == "\\":
                    cur += body[i + 1]
                    i += 2
                    continue
                if ch == '"':
                    q = False
                else:
                    cur += ch
            elif ch == '"':
                q = True
            elif ch == "(":
                depth += 1
                cur += ch
            elif ch == ")":
                if depth == 0:
                    args.append(cur.strip())
                    i += 1
                    break
                depth -= 1
                cur += ch
            elif ch == "," and depth == 0:
                args.append(cur.strip())
                cur = ""
            else:
                cur += ch
            i += 1
        rows.append(args)
    return rows


def value_text(p, v):
    kind = p["kind"]
    if kind in ("PK_BI", "PK_ST"):
        return "%+d" % v if v else "0"
    if kind == "PK_LIST":
        return p["list"].split("|")[v]
    if kind == "PK_NOTE":
        return ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"][v % 12] + str(v // 12 - 1)
    if p.get("id") == "P_PATTERN" and v == 0:                  # (as app.c's pk_val_text writes it)
        return "NEW"
    return str(v)


def range_text(p):
    if p["kind"] == "PK_LIST":
        return ", ".join(p["list"].split("|"))
    if p["kind"] == "PK_NAME":
        return "the kits"
    return "%s to %s" % (value_text(p, p["lo"]), value_text(p, p["hi"]))


def check(text, app, engine, doc):
    """every rule against these texts: the list of what is wrong, the manual's tables, a line for when nothing is"""
    del errors[:]
    pages = [dict(id=r[0], name=r[1], button=r[2]) for r in macro(text, "PV_PAGES")]
    params = [dict(id=r[0], page=r[1], slot=int(r[2]), name=r[3], kind=r[4], lo=int(r[5]), hi=int(r[6]), dflt=int(r[7]),
                   list=r[8], help=r[9]) for r in macro(text, "PV_PARAMS")]
    actions = [r[0] for r in macro(text, "PV_ACTIONS")]
    buttons = [dict(btn=r[0], name=r[1], tap=r[2], held=r[3], hold=r[4], text=r[5]) for r in macro(text, "PV_BUTTONS")]
    knobs = [dict(enc=r[0], name=r[1], job=r[2], arg=r[3], text=r[4]) for r in macro(text, "PV_KNOBS")]
    fxs = [dict(id=r[0], name=r[1], tag=r[2], group=r[3], fam=r[4], gw=int(r[5]), glo=int(r[6]), ghi=int(r[7]), gsh=r[8],
                x0=int(r[9]), floor=int(r[10]), what=r[11], press=r[12], more=r[13], sets=[]) for r in macro(text, "PV_FX")]
    fxps = [dict(fx=r[0], slot=int(r[1]), name=r[2], kind=r[3], lo=int(r[4]), hi=int(r[5]), dflt=int(r[6]),
                 list=re.sub(r"^PV_BARS6$", re.search(r'#define PV_BARS6 "([^"]*)"', text).group(1), r[7]), help=r[8])
            for r in macro(text, "PV_FXP")]
    keys = [(int(r[0]), r[1]) for r in macro(text, "PV_KEYS")]
    panel = macro(text, "PV_PANEL")
    nkeys = int(re.search(r"#define PV_NKEYS (\d+)", text).group(1))
    page_ids = [p["id"] for p in pages]
    by_fx = {f["id"]: f for f in fxs}

    # ---- the settings
    app_reads = re.sub(r"PK_FACTORY\[\] = \{.*?\n\};", "", app, flags=re.S)   # (a factory scene's value is not a reader)
    seen, at, names = set(), {}, {}
    for p in params:
        if p["id"] in seen:
            bad("%s is listed twice" % p["id"])
        seen.add(p["id"])
        if p["page"] not in page_ids:
            bad("%s is on %s, which is not a page" % (p["id"], p["page"]))
        top = 2 if p["page"] == "PG_TOP" else 3
        if not 0 <= p["slot"] <= top:
            bad("%s: knob %d of %s does not exist" % (p["id"], p["slot"] + 1, p["page"]))
        key = (p["page"], p["slot"])
        if key in at:
            bad("%s and %s are both on knob %d of %s" % (at[key], p["id"], p["slot"] + 1, p["page"]))
        at[key] = p["id"]
        key = (p["page"], p["name"])
        if key in names:
            bad("%s and %s are both called %s on %s" % (names[key], p["id"], p["name"], p["page"]))
        names[key] = p["id"]
        if not p["lo"] <= p["dflt"] <= p["hi"]:
            bad("%s: its default %d is outside %d..%d" % (p["id"], p["dflt"], p["lo"], p["hi"]))
        if p["kind"] == "PK_LIST" and len(p["list"].split("|")) != p["hi"] - p["lo"] + 1:
            bad("%s: %d names for %d values" % (p["id"], len(p["list"].split("|")), p["hi"] - p["lo"] + 1))
        if not p["help"]:
            bad("%s: the manual has nothing to say about it" % p["id"])
        if not re.search(r"\b%s\b" % p["id"], engine) and not re.search(r"\b%s\b" % p["id"], app_reads):
            bad("%s is read by nobody (pv_engine.c, app.c)" % p["id"])
    front = {}
    for p in params:
        if p["page"] in FRONT + BACK:
            if p["name"] in front:
                bad("%s and %s are both called %s on the front pages" % (front[p["name"]], p["id"], p["name"]))
            front[p["name"]] = p["id"]
    for pg in FRONT[1:] + BACK:
        for slot in range(4):
            if (pg, slot) not in at:
                bad("%s: knob %d does nothing" % (pg, slot + 1))
    for pg in BACK:                                            # a page behind a button has no action of its own to be held to
        if pg not in page_ids:
            bad("%s is not in PV_PAGES" % pg)
        if not re.search(r"\b%s\b" % pg, app):
            bad("%s: app.c never shows it" % pg)
    for name in front:
        if name in [f["name"] for f in fxs]:
            bad("the setting %s and the effect %s share a name" % (front[name], name))

    # ---- the buttons
    cells = {}
    listed = [b["btn"] for b in buttons]
    for b in BUTTONS:
        if listed.count(b) != 1:
            bad("%s is in PV_BUTTONS %d times" % (b, listed.count(b)))
    for b in buttons:
        if b["btn"] not in BUTTONS:
            bad("%s is not a button of the FM-1" % b["btn"])
        jobs = [b[k] for k in ("tap", "held", "hold") if b[k] != "A_NONE"]
        if not jobs:
            bad("%s has no job" % b["btn"])
        for a in jobs:
            if a not in actions:
                bad("%s: %s is not in PV_ACTIONS" % (b["btn"], a))
            if a in cells:
                bad("%s is on %s and on %s" % (a, cells[a], b["btn"]))
            cells[a] = b["btn"]
        if not b["text"]:
            bad("%s: the manual has nothing to say about it" % b["btn"])
    nact = len(cells)
    for a in actions:
        if a == "A_NONE":
            continue
        if a not in cells:
            bad("%s is on no button" % a)
        n = len(re.findall(r"\bcase %s:" % a, app))
        if n != 1:
            bad("app.c handles %s in %d places (pk_act is the one place)" % (a, n))
    for a in set(re.findall(r"\bcase (A_\w+):", app)):
        if a not in actions:
            bad("app.c handles %s, which is not in PV_ACTIONS" % a)
    # the buttons are read in pk_input, which dispatches every press by the table, and nowhere else
    def body(name):
        m = re.search(r"^[\w \*]*\b%s\([^)]*\)\n\{\n.*?^\}" % name, app, re.S | re.M)
        return m.group(0) if m else ""
    if len(re.findall(r"\bplat_buttons\(", app)) != 1 or len(re.findall(r"\bplat_buttons\(", body("pk_input"))) != 1:
        bad("app.c reads the buttons in more than one place (pk_input dispatches them by the table)")
    if len(re.findall(r"\bplat_enc\(", app)) != 1:
        bad("app.c reads the knobs in more than one place")
    for pg in pages:                                           # a front page's button is the one the table gives it
        if pg["id"] in FRONT[1:]:
            a = "A_" + pg["id"]
            b = [x for x in buttons if x["tap"] == a]
            if len(b) != 1 or b[0]["name"] != pg["button"]:
                bad("%s: PV_PAGES says its button is %s, PV_BUTTONS says otherwise" % (pg["id"], pg["button"]))

    # ---- the knobs
    listed = [k["enc"] for k in knobs]
    for k in KNOBS:
        if listed.count(k) != 1:
            bad("%s is in PV_KNOBS %d times" % (k, listed.count(k)))
    jobs = set()
    for k in knobs:
        if k["enc"] not in KNOBS:
            bad("%s is not a knob of the FM-1" % k["enc"])
        job = (k["job"], k["arg"] if k["job"] != "KJ_SCENE" else "")
        if job in jobs:
            bad("two knobs do the same thing: %s %s" % job)
        jobs.add(job)
        if k["job"] in ("KJ_PARAM", "KJ_PICK"):
            p = [x for x in params if x["id"] == k["arg"]]
            if not p or p[0]["page"] != "PG_TOP":
                bad("%s: %s is not a setting of the top row" % (k["enc"], k["arg"]))
    for slot in range(4):
        if ("KJ_SLOT", str(slot)) not in jobs:
            bad("no knob turns setting %d of the page shown" % (slot + 1))
    if ("KJ_SCENE", "") not in jobs:
        bad("no knob picks the scene")
    if len([k for k in knobs if k["job"] == "KJ_PICK"]) != 1:
        bad("no knob gives a held key its effect, or two do")
    for p in params:
        if p["page"] == "PG_TOP":
            by_knob = ("KJ_PARAM", p["id"]) in jobs or ("KJ_PICK", p["id"]) in jobs
            by_btn = p["id"] == "P_SECT" and "A_SECT_DN" in cells and "A_SECT_UP" in cells
            if by_knob == by_btn:
                bad("%s: on a knob and on buttons, or on neither" % p["id"])

    # ---- the library
    for what in ("id", "name", "tag"):
        vals = [f[what] for f in fxs]
        for v in sorted(set(vals)):
            if vals.count(v) != 1:
                bad("two effects share the %s %s" % (what, v))
    for f in fxs:
        if not 2 <= len(f["tag"]) <= 3:
            bad("%s: its tag is not two or three letters" % f["id"])
        if not f["what"]:
            bad("%s: the screen has nothing to say about it" % f["id"])
        if len(f["name"]) + len(f["what"]) > LINE:
            bad("%s: its name and what it does (%d letters) do not fit the screen's line (%d)" % (f["id"], len(f["name"]) + len(f["what"]), LINE))
        if f["fam"] not in FAMS:
            bad("%s: %s is no family of the ghost's" % (f["id"], f["fam"]))
        elif (f["fam"] == "FAM_NONE") != (f["gw"] == 0):
            bad("%s: the ghost may throw it and never does, or may not and does" % f["id"])
        elif f["gw"] and not 1 <= f["glo"] <= f["ghi"] <= 8:
            bad("%s: the ghost would hold it for %d to %d steps" % (f["id"], f["glo"], f["ghi"]))
        if not 0 <= f["x0"] <= 100 or f["floor"] not in (0, 1):
            bad("%s: its depth or its floor is out of range" % f["id"])
        if f["floor"] and not f["press"]:
            bad("%s: it answers pressure and the manual does not say how" % f["id"])
        if not re.search(r"\b(fx_on|fx_xs|fx_x)\[%s\]" % f["id"], engine) and not re.search(r"\bcase %s:" % f["id"], engine):   # (a rule: by its case)
            bad("%s is read by nobody (pv_engine.c)" % f["id"])
    seen = set()
    for p in fxps:
        f = by_fx.get(p["fx"])
        tag = "%s %s" % (p["fx"], p["name"])
        if not f:
            bad("%s: a setting of an effect the library does not have" % tag)
            continue
        if not 0 <= p["slot"] <= 2:
            bad("%s: knob %d is not an effect's (the fourth is every key's lock)" % (tag, p["slot"] + 1))
            continue
        if (p["fx"], p["slot"]) in seen:
            bad("%s: two settings on knob %d" % (tag, p["slot"] + 1))
        seen.add((p["fx"], p["slot"]))
        if p["name"] in [x["name"] for x in f["sets"]]:
            bad("%s: two of its knobs share the name" % tag)
        if not p["name"] or len(p["name"]) > CELL or p["name"] == "LOCK":
            bad("%s: the name does not fit its knob's cell (%d letters), or is the lock's" % (tag, CELL))
        if not p["lo"] <= p["dflt"] <= p["hi"]:
            bad("%s: its default %d is outside %d..%d" % (tag, p["dflt"], p["lo"], p["hi"]))
        if p["kind"] == "PK_LIST" and len(p["list"].split("|")) != p["hi"] - p["lo"] + 1:
            bad("%s: %d names for %d values" % (tag, len(p["list"].split("|")), p["hi"] - p["lo"] + 1))
        if p["kind"] == "PK_LIST" and max(len(x) for x in p["list"].split("|")) > CELL:
            bad("%s: a value's name does not fit its knob's cell" % tag)
        if not p["help"]:
            bad("%s: the manual has nothing to say about it" % tag)
        if not re.search(r"\bf(pct|bip|int)\(%s, %d\)" % (p["fx"], p["slot"]), engine):
            bad("%s is read by nobody (pv_engine.c)" % tag)
        f["sets"].append(p)
    for f in fxs:
        if sorted(x["slot"] for x in f["sets"]) != list(range(len(f["sets"]))):
            bad("%s: its settings skip a knob" % f["id"])
    for fx, slot in set(re.findall(r"\bf(?:pct|bip|int)\((FX_\w+), (\d)\)", engine)):
        if (fx, int(slot)) not in seen:
            bad("pv_engine.c reads setting %d of %s, which the library does not list" % (int(slot) + 1, fx))

    # ---- the keys
    if nkeys != 11:
        bad("%d black keys" % nkeys)
    for k in range(nkeys):
        n = [x[0] for x in keys].count(k)
        if n != 1:
            bad("key %d holds %s" % (k + 1, "nothing" if n == 0 else "two things"))
    for k, fx in keys:
        if fx not in by_fx:
            bad("key %d holds %s, which is not in the library" % (k + 1, fx))
    # the locks are three numbers (P_LOCKS, and P_ODDS's two for the part locks). The ones the engine reads are written
    # in one place, pk_locks_put, and that is called from two: pk_lock (K4 with a key held) and pk_act (FX: all off;
    # FX held for PLAIN: back what that press let go)
    lw = r"\[P_(?:LOCKS|ODDS)[^\]]*\] *=[^=]"
    if len(re.findall(r"pv_val" + lw, app)) != 3 or len(re.findall(r"pv_val" + lw, body("pk_locks_put"))) != 3 or \
            re.search(r"\bpk_set\(P_(?:LOCKS|ODDS)", app) or re.search(r"scn\[[^\]]*\]" + lw, app) or \
            len(re.findall(r"\bpk_locks_put\(", app)) != 4 or len(re.findall(r"\bpk_locks_put\(", body("pk_lock"))) != 1 or \
            len(re.findall(r"\bpk_locks_put\(", body("pk_act"))) != 2 or \
            len(re.findall(r"\bpv_lock_put\(", app)) != 1 or len(re.findall(r"\bpv_lock_put\(", body("pk_lock"))) != 1:
        bad("app.c sets the locks in more than the two places (pk_lock: K4 with a key held; A_UNLOCK: every one off, and A_PLAIN: back)")
    if len(re.findall(r"\bpv_key_set\(", app)) != 2 or len(re.findall(r"\bpv_key_set\(", body("pk_pick"))) != 1 or \
            len(re.findall(r"\bpv_key_set\(", body("pk_factory"))) != 1:
        bad("app.c gives a key its effect in more than one place (pk_pick: SELECT with the key held)")

    # ---- the factory scenes (app.c): what each puts on the keys, and the numbers it sets
    scenes = [(m[0].strip(), [x.strip() for x in m[1].split(",")])
              for m in re.findall(r"/\*\s*\d+\s+(\w+)\s*\*/\s*PK_K\(([^)]*)\)", app)]
    if len(scenes) != 16:
        bad("%d factory scenes' keys in app.c (PK_LAYOUT), not 16" % len(scenes))
    for i, (name, row) in enumerate(scenes):
        if len(row) != nkeys:
            bad("scene %d: %d effects for %d keys" % (i + 1, len(row), nkeys))
        for x in row:
            if "FX_" + x not in by_fx:
                bad("scene %d: %s is not in the library" % (i + 1, x))
    fact = re.search(r"PK_FACTORY\[\] = \{(.*?)\n\};", app, re.S)
    by_param = {p["id"]: p for p in params}
    picked = {}
    for sc, what, v in re.findall(r"\{(\d+), (P_\w+(?:\(\d+, \d\))?), (-?\d+)\}", fact.group(1) if fact else ""):
        sc, v = int(sc), int(v)
        m = re.match(r"P_KEYP\((\d+), (\d)\)", what)
        if m:
            k, slot = int(m[1]), int(m[2])
            f = by_fx.get("FX_" + scenes[sc][1][k]) if sc < len(scenes) and k < len(scenes[sc][1]) else None
            st = [x for x in (f["sets"] if f else []) if x["slot"] == slot]
            if not st:
                bad("scene %d: key %d (%s) has no setting %d" % (sc + 1, k + 1, f["name"] if f else "?", slot + 1))
            elif not st[0]["lo"] <= v <= st[0]["hi"]:
                bad("scene %d: key %d's %s %s at %d is outside %d..%d" % (sc + 1, k + 1, f["name"], st[0]["name"], v, st[0]["lo"], st[0]["hi"]))
        elif what not in by_param:
            bad("scene %d sets %s, which is no setting" % (sc + 1, what))
        elif not by_param[what]["lo"] <= v <= by_param[what]["hi"]:
            bad("scene %d: %s at %d is outside %d..%d" % (sc + 1, what, v, by_param[what]["lo"], by_param[what]["hi"]))
        elif what in ("P_KIT", "P_SECT"):
            picked.setdefault(sc, {})[what] = v
    for sc in range(len(scenes)):                            # each scene's kit is in the bank, and its groove in the kit
        kit, sect = picked.get(sc, {}).get("P_KIT", 0), picked.get(sc, {}).get("P_SECT", 0)
        if kit >= len(KITS):
            bad("scene %d: the bank has no kit %d" % (sc + 1, kit + 1))
        elif sect >= len(KITS[kit]["sections"]):
            bad("scene %d: %s has no groove %s" % (sc + 1, KITS[kit]["name"], "ABCD"[sect]))

    # ---- the manual's tables
    by_page = {}
    for p in params:
        by_page.setdefault(p["page"], []).append(p)
    out = ["<!-- map:begin (made by tools/check_map.py from app/pv_map.h: change that file, then run check_map.py --write) -->", ""]
    out += ["### Buttons", "", "| Button | What it does |", "|---|---|"]
    out += ["| %s | %s |" % (b["name"], b["text"]) for b in buttons]
    out += ["", "### Knobs and keys", "", "| Control | What it does |", "|---|---|"]
    out += ["| %s | %s |" % (k["name"], k["text"]) for k in knobs]
    out += ["| %s | %s |" % (r[0], r[1]) for r in panel]
    out += ["", "### Pages (K1 to K4)", ""]
    for pg in pages:
        if pg["id"] in FRONT[1:] + BACK:
            out += ["**%s** (%s)" % (pg["name"], pg["button"]), "", "| Knob | Setting | Range | Starts at | What it does |",
                    "|---|---|---|---|---|"]
            for p in sorted(by_page.get(pg["id"], []), key=lambda x: x["slot"]):
                out.append("| K%d | %s | %s | %s | %s |" % (p["slot"] + 1, p["name"], range_text(p),
                                                          value_text(p, p["dflt"]), p["help"]))
            out.append("")
    out += ["### The top row", "", "| Setting | Control | Range | Starts at | What it does |", "|---|---|---|---|---|"]
    for p in by_page.get("PG_TOP", []):
        ctl = [k["name"] for k in knobs if k["job"] in ("KJ_PARAM", "KJ_PICK") and k["arg"] == p["id"]] or ["OCT- and OCT+"]
        out.append("| %s | %s | %s | %s | %s |" % (p["name"], ctl[0], range_text(p), "the first" if p["kind"] == "PK_NAME"
                                                 else value_text(p, p["dflt"]), p["help"]))
    out += ["", "### The effects (SELECT's order)", "",
            "Any of them can sit on any black key. K1 to K3 are the effect's own settings while its key is held; K4 is the key's lock (a quick twist: on or off; click by click: 25%, 50%, 75%, where the effect comes and goes). "
            "The last column is the GHOST page's knob that decides how often the ghost reaches for a key with that effect.", "",
            "| Effect | Kind | What it does | Pressing harder | Its knobs while the key is held | Ghost |", "|---|---|---|---|---|---|"]
    for f in fxs:
        cells = ["K%d **%s** (%s, starts at %s): %s" % (x["slot"] + 1, x["name"], range_text(x), value_text(x, x["dflt"]), x["help"])
                 for x in sorted(f["sets"], key=lambda x: x["slot"])]
        out.append("| %s | %s | %s | %s | %s | %s |" % (
            f["name"], f["group"], (f["what"][:1].upper() + f["what"][1:] + ". " + f["more"]).strip(), f["press"] or "(no change)",
            "<br>".join(cells) or "none", FAMS.get(f["fam"], "") or "never"))
    out += ["", "### What the black keys hold in each factory scene", "",
            "Left to right. The first eight keys feel pressure; the last three are switches.", "",
            "| Scene | " + " | ".join(str(i + 1) for i in range(nkeys)) + " |", "|---|" + "---|" * nkeys]
    for i, (name, row) in enumerate(scenes):
        out.append("| %d %s | %s |" % (i + 1, name, " | ".join(row)))
    out += ["", "<!-- map:end -->"]
    tables = "\n".join(out)
    if doc is None:
        bad("README.md is missing")
    else:
        m = re.search(r"<!-- map:begin.*?<!-- map:end -->", doc, re.S)
        if not m:
            bad("README.md has no map:begin / map:end marks")
        elif m.group(0) != tables:
            bad("README.md's tables are not pv_map.h's: run tools/check_map.py --write")
    return list(errors), tables, ("%d settings on %d pages, %d buttons with %d actions, %d knobs, %d effects with %d settings on "
                                  "%d keys, %d factory scenes: one job each, nothing idle, the manual in step"
                                  % (len(params), len(pages), len(buttons), nact, len(knobs), len(fxs), len(fxps), nkeys, len(scenes)))


# The check checked: each of these breaks one rule in a copy of the texts, and the check must say so.
#   (what is broken, which text, the text as it is, the text as broken, what the check must say)
BREAKS = [
    ("a setting listed twice", "map", 'X(P_GATE,       PG_PLAY,    3, "GATE",',
     'X(P_GATE,       PG_PLAY,    3, "GATE",    PK_PCT,    5, 100, 100, "", "x") \\\n    X(P_GATE,       PG_PLAY,    3, "GATE",',
     "P_GATE is listed twice"),
    ("two settings on one knob", "map", 'X(P_GATE,       PG_PLAY,    3,', 'X(P_GATE,       PG_PLAY,    2,',
     "are both on knob 3 of PG_PLAY"),
    ("two knobs of a page with one name", "map", '3, "GATE",    PK_PCT,    5, 100, 100', '3, "DRIVE",   PK_PCT,    5, 100, 100',
     "are both called DRIVE on PG_PLAY"),
    ("one name on two front pages", "map", '"SWING",   PK_PCT', '"GHOST",   PK_PCT', "are both called GHOST on the front pages"),
    ("a front page's knob idle", "map", 'X(P_TFADE,      PG_TAPE,    3,', 'X(P_TFADE,      PG_ROLL,    3,',
     "PG_TAPE: knob 4 does nothing"),
    ("a knob idle on a page behind", "map", 'X(P_FTHEN,      PG_FILL,    3,', 'X(P_FTHEN,      PG_ROLL,    3,',
     "PG_FILL: knob 4 does nothing"),
    ("one name on a front page and on a page behind", "map", '"HUMAN",   PK_PCT', '"GHOST",   PK_PCT',
     "are both called GHOST on the front pages"),
    ("a page behind that the firmware never shows", "app", "PG_DICE", "PG_GHOST", "PG_DICE: app.c never shows it"),
    ("a setting nobody reads", "engine", "P_WIDTH", "P_NOTHING", "P_WIDTH is read by nobody"),
    ("a default out of range", "map", 'PK_PCT,    5, 100, 100, "", "how much of each slice sounds"',
     'PK_PCT,    5, 100, 101, "", "how much of each slice sounds"', "its default 101 is outside"),
    ("a list a name short", "map", '"OFF|LIGHT|NORMAL|FIRM"', '"OFF|LIGHT|NORMAL"', "3 names for 4 values"),
    ("a button left out", "map", '    X(B_ENV,   "ENV",   A_PG_FEEL,  A_NONE,  A_NONE,  "FEEL page") \\\n', '',
     "B_ENV is in PV_BUTTONS 0 times"),
    ("a button with no job", "map", 'X(B_ENV,   "ENV",   A_PG_FEEL, ', 'X(B_ENV,   "ENV",   A_NONE,', "B_ENV has no job"),
    ("one job on two buttons", "map", 'X(B_SEL,   "SEL",   A_TAP, ', 'X(B_SEL,   "SEL",   A_PLAY,', "A_PLAY is on B_PLAY and on B_SEL"),
    ("a job on no button", "map", 'X(B_SEL,   "SEL",   A_TAP, ', 'X(B_SEL,   "SEL",   A_PLAY,', "A_TAP is on no button"),
    ("a job done in two places", "app", "    case A_TAP:\n", "    case A_TAP:\n    case A_TAP:\n", "app.c handles A_TAP in 2 places"),
    ("a job the firmware never does", "app", "    case A_TAP:\n", "    case A_NONE:\n", "app.c handles A_TAP in 0 places"),
    ("the buttons read behind the table's back", "app", "void app_input_only(void) {",
     "static uint32_t pk_extra(void) { return plat_buttons(); }\nvoid app_input_only(void) {", "reads the buttons in more than one place"),
    ("a knob read behind the table's back", "app", "void app_input_only(void) {",
     "static int32_t pk_extra(void) { return plat_enc(EN_K1); }\nvoid app_input_only(void) {", "reads the knobs in more than one place"),
    ("a page's button that is another's", "map", 'X(PG_GHOST,   "GHOST",   "LFO")', 'X(PG_GHOST,   "GHOST",   "ENV")',
     "PG_GHOST: PV_PAGES says its button is ENV"),
    ("a knob left out", "map", '    X(EN_K3,     "K3",        KJ_SLOT,  2,       "the third") \\\n', '', "EN_K3 is in PV_KNOBS 0 times"),
    ("two knobs with one job", "map", 'X(EN_K2,     "K2",        KJ_SLOT,  1,', 'X(EN_K2,     "K2",        KJ_SLOT,  0,',
     "two knobs do the same thing"),
    ("a setting on a knob and on buttons", "map", 'X(EN_ALGO,   "ALGORITHM", KJ_PARAM, P_KIT, ', 'X(EN_ALGO,   "ALGORITHM", KJ_PARAM, P_SECT,',
     "P_SECT: on a knob and on buttons"),
    ("a top-row setting on nothing", "map", 'X(EN_ALGO,   "ALGORITHM", KJ_PARAM, P_KIT, ', 'X(EN_ALGO,   "ALGORITHM", KJ_PARAM, P_SECT,',
     "P_KIT: on a knob and on buttons, or on neither"),
    ("a factory scene with a kit the bank has not got", "app", "{5, P_KIT, 5}", "{5, P_KIT, 30}", "scene 6: the bank has no kit 31"),
    ("a factory scene with a groove its kit has not got", "app", "{9, P_KIT, 3}, {9, P_SECT, 2}", "{9, P_KIT, 1}, {9, P_SECT, 3}",
     "scene 10: THINK has no groove D"),
    ("a setting and an effect with one name", "map", '"GATE",    PK_PCT,    5, 100, 100', '"ROLL",    PK_PCT,    5, 100, 100',
     "and the effect ROLL share a name"),
    ("two effects with one name", "map", 'X(FX_BOUNCE,  "BOUNCE",', 'X(FX_BOUNCE,  "ROLL",', "two effects share the name ROLL"),
    ("two effects with one tag", "map", '"BOUNCE",  "BNC"', '"BOUNCE",  "ROL"', "two effects share the tag ROL"),
    ("a description too long for the screen", "map", '"the beat in triplets"', '"the beat in triplets, and a good deal more than fits"',
     "do not fit the screen's line"),
    ("an effect with a fourth setting", "map", 'X(FX_TRIPLET, 0, "PICK",', 'X(FX_TRIPLET, 3, "PICK",', "the fourth is every key's lock"),
    ("two settings of an effect on one knob", "map", 'X(FX_ROLL,    1, "BEND",', 'X(FX_ROLL,    0, "BEND",', "two settings on knob 1"),
    ("an effect's settings that skip a knob", "map", 'X(FX_BEND,    1, "GLIDE",', 'X(FX_BEND,    2, "GLIDE",', "FX_BEND: its settings skip a knob"),
    ("a setting's name too long for its cell", "map", '"FEEDBACK", PK_PCT', '"FEEDBACKS", PK_PCT', "does not fit its knob's cell"),
    ("an effect's setting nobody reads", "engine", "fbip(FX_ROLL, 2)", "fbip(FX_ROLL, 1)", "FX_ROLL RAMP is read by nobody"),
    ("a setting read that the library does not list", "engine", "fint(FX_TRIPLET, 0)", "fint(FX_TRIPLET, 3)",
     "reads setting 4 of FX_TRIPLET, which the library does not list"),
    ("an effect nobody reads", "engine", "fx_xs[FX_RADIO]", "fx_xs[FX_WAH]", "FX_RADIO is read by nobody"),
    ("an effect the ghost may throw and never does", "map", '"CUT",    FAM_ROLL,  1, 4, 8, GH_FULL, 100, 0, "repeats like', '"CUT",    FAM_ROLL,  0, 4, 8, GH_FULL, 100, 0, "repeats like',
     "the ghost may throw it and never does"),
    ("a key that holds nothing", "map", " X(10, FX_REVERSE)", "", "key 11 holds nothing"),
    ("a key with an effect that is not there", "map", "X(10, FX_REVERSE)", "X(10, FX_NOTHING)", "key 11 holds FX_NOTHING"),
    ("no knob for a key's effect", "map", 'KJ_PICK,  P_TEMPO,', 'KJ_PARAM, P_TEMPO,', "no knob gives a held key its effect"),
    ("a lock set behind K4's back", "app", "void app_input_only(void) {",
     "static void pk_extra(void) { pk_set(P_LOCKS, 1); }\nvoid app_input_only(void) {", "sets the locks in more than the two places"),
    ("a part lock set behind K4's back", "app", "void app_input_only(void) {",
     "static void pk_extra(void) { pv_val[P_ODDS + 1] = 1; }\nvoid app_input_only(void) {", "sets the locks in more than the two places"),
    ("a lock written into a scene behind K4's back", "app", "void app_input_only(void) {",
     "static void pk_extra(void) { pk_s.scn[0][P_LOCKS] = 1; }\nvoid app_input_only(void) {", "sets the locks in more than the two places"),
    ("the locks freed in a third place", "app", "void app_input_only(void) {",
     "static void pk_extra(void) { pk_locks_put(0, 0, 0); }\nvoid app_input_only(void) {", "sets the locks in more than the two places"),
    ("a key's effect changed behind SELECT's back", "app", "void app_input_only(void) {",
     "static void pk_extra(void) { pv_key_set(pk_s.scn[0], 0, 1); }\nvoid app_input_only(void) {", "gives a key its effect in more than one place"),
    ("a factory scene with an effect that is not there", "app", "PK_K(ROLL, BOUNCE, BEND, STOP, TRIPLET,", "PK_K(ROLL, BOUNCE, BEND, STOP, NOTHING,",
     "scene 2: NOTHING is not in the library"),
    ("a factory scene's number for a setting its key has not got", "app", "{6, P_KEYP(1, 0), 7}", "{6, P_KEYP(3, 3), 7}",
     "scene 7: key 4 (TRIPLET) has no setting 4"),
    ("a factory scene's number out of range", "app", "{10, P_KEYP(8, 1), 75}", "{10, P_KEYP(8, 1), 175}", "is outside 0..100"),
    ("the manual out of step", "doc", "| PLAY | Start and stop.", "| PLAY | Stop and start.", "README.md's tables are not pv_map.h's"),
]


def selftest(texts):
    wrong = 0
    for what, which, old, new, want in BREAKS:
        t = dict(texts)
        if old not in t[which]:
            print("check_map: selftest: cannot break the %s (%r is not there any more)" % (which, old))
            wrong += 1
            continue
        t[which] = t[which].replace(old, new)
        try:
            errs = check(t["map"], t["app"], t["engine"], t["doc"])[0]
        except Exception as e:                                 # (a table too broken to read is caught, too)
            errs = ["%s: %s" % (type(e).__name__, e)]
        if not any(want in e for e in errs):
            print("check_map: selftest: %s was not caught (wanted %r, got %r)" % (what, want, errs))
            wrong += 1
    if not wrong:
        print("check_map: selftest: %d ways to break the rules, each one caught" % len(BREAKS))
    return wrong


def card():
    """the hubs' card: fm1-base's build refuses a description over 600 characters, and firmware.json repeats it"""
    errs = []
    toml = open(os.path.join(APP, "fm1.toml")).read()
    js = os.path.join(os.path.dirname(APP), "firmware.json")
    m = re.search(r'^description = "(.*)"$', toml, re.M)
    if not m:
        errs.append("fm1.toml has no description")
    else:
        if len(m.group(1)) > 600:
            errs.append("fm1.toml's description is %d characters, at most 600" % len(m.group(1)))
        if os.path.exists(js) and '"description": "%s"' % m.group(1) not in open(js).read():
            errs.append("firmware.json's description is not fm1.toml's")
    return errs


def main():
    texts = dict(map=open(os.path.join(APP, "pv_map.h")).read(), app=open(os.path.join(APP, "app.c")).read(),
                 engine=open(os.path.join(APP, "pv_engine.c")).read(),
                 doc=open(README).read() if os.path.exists(README) else None)
    errs, tables, line = check(texts["map"], texts["app"], texts["engine"], texts["doc"])
    if "--write" in sys.argv and texts["doc"] is not None:
        m = re.search(r"<!-- map:begin.*?<!-- map:end -->", texts["doc"], re.S)
        if m:
            texts["doc"] = texts["doc"][:m.start()] + tables + texts["doc"][m.end():]
            open(README, "w").write(texts["doc"])
            errs = check(texts["map"], texts["app"], texts["engine"], texts["doc"])[0]
    errs = errs + card()
    if errs:
        for e in errs:
            print("check_map: " + e)
        return 1
    print("check_map: " + line)
    return 1 if selftest(texts) else 0


if __name__ == "__main__":
    sys.exit(main())
