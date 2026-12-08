/* PIKOVIBE for the FM-1 - the control map.
 * SPDX-License-Identifier: MIT - Copyright (c) 2026 Evan (ewlusky).
 *
 * One line a setting: the page it is on, the knob, its name, its range, what it does. The firmware's labels, the
 * engine's settings, the manual (fm1/README.md's tables) and tools/check_map.py all come from this file, so a setting
 * can only ever be on one control: the check fails the build when a setting is listed twice, when two settings share
 * a knob on a page, when two knobs of a page share a name, or when the engine never reads one.
 *
 *   PV_PARAMS(X)    X(id, page, slot, "NAME", kind, lo, hi, default, "list|of|names", "what it does")
 *   PV_PAGES(X)     X(page, "NAME", "the button or key that shows it")
 *   PV_BUTTONS(X)   X(button, "NAME", press, while held, long hold, "what it does")     each an action of PV_ACTIONS
 *   PV_KNOBS(X)     X(knob, "NAME", kind of job, which, "what it does")
 *   PV_FX(X)        X(effect, "NAME", "TAG", "GROUP", family, ghost..., depth, floor, "what it does", "what pressure adds", "more")
 *   PV_FXP(X)       X(effect, knob 0..2, "NAME", kind, lo, hi, default, "list|of|names", "what it does")
 *   PV_KEYS(X)      X(black key 0..10, the effect it holds when nothing else is saved)
 *
 * The effects are a library, and the eleven black keys are places for them: a key holds one effect, that effect's
 * three settings (its own: the same effect on two keys can be set two ways) and a lock. An effect has at most three
 * settings, because the fourth knob is the lock on every key. A lock has five places (PV_LOCK_*, at the end): free,
 * locked on, and three part locks between them, where the effect comes and goes with the beat.
 *
 * The same check holds the buttons to it: every button and every knob is listed once, no action is on two buttons,
 * no button is idle, and app.c handles each action in exactly one place.
 */
#pragma once

/* how a value reads on the screen */
#define PK_NUM  0   /* a whole number, lo..hi */
#define PK_PCT  1   /* 0..100 */
#define PK_BI   2   /* -50..+50, 0 in the middle */
#define PK_LIST 3   /* one of the names */
#define PK_BPM  4
#define PK_ST   5   /* semitones, signed */
#define PK_NAME 6   /* a kit's name, from the bank */
#define PK_NOTE 7   /* a note, as a MIDI number */
#define PK_FX   8   /* an effect of the library, by its name */

#define PV_PAGES(X) \
    X(PG_TOP,     "ALWAYS",  "every page") \
    X(PG_PLAY,    "PLAY",    "HOME") \
    X(PG_GHOST,   "GHOST",   "LFO") \
    X(PG_FEEL,    "FEEL",    "ENV") \
    X(PG_SLICE,   "SLICE",   "EDIT") \
    X(PG_TAPE,    "TAPE",    "GLO") \
    X(PG_KEY,     "KEY",     "a black key held") \
    X(PG_DICE,    "DICE",    "LFO again") \
    X(PG_FILL,    "FILL",    "ARP held")

/* PG_TOP's slots are the two named knobs and the octave buttons: 0 SELECT, 1 ALGORITHM, 2 OCT- / OCT+ */
#define PV_PARAMS(X) \
    X(P_TEMPO,      PG_TOP,     0, "TEMPO",   PK_BPM,   60, 300, 165, "", "beats a minute") \
    X(P_KIT,        PG_TOP,     1, "KIT",     PK_NAME,   0,  31,   0, "", "which kit plays: one set of drums, its grooves and its fill; a change lands on the next eighth note, with no gap") \
    X(P_SECT,       PG_TOP,     2, "SECTION", PK_LIST,   0,   3,   0, "A|B|C|D", "which of the kit's grooves plays (a kit has two to four); a change lands on the next eighth note, in place") \
    \
    X(P_GHOST,      PG_PLAY,    0, "GHOST",   PK_PCT,    0, 100,  25, "", "how much the ghost plays the slices and the black keys for you") \
    X(P_FILTER,     PG_PLAY,    1, "DJ FILTER", PK_BI, -50,  50,   0, "", "left: low-pass, middle: off, right: high-pass") \
    X(P_DRIVE,      PG_PLAY,    2, "DRIVE",   PK_PCT,    0, 100,  20, "", "clean, then saturated, then folded") \
    X(P_GATE,       PG_PLAY,    3, "GATE",    PK_PCT,    5, 100, 100, "", "how much of each slice sounds") \
    \
    X(P_CUTS,       PG_GHOST,   0, "CUTS",    PK_PCT,    0, 100,  60, "", "how often the ghost jumps to another slice") \
    X(P_ROLLS,      PG_GHOST,   1, "ROLLS",   PK_PCT,    0, 100,  50, "", "how often it reaches for the keys that repeat and rearrange: roll, bounce, triplet, shuffle, half, and the rules (jam, walk, markov, euclid, life, chaos)") \
    X(P_WARPS,      PG_GHOST,   2, "WARPS",   PK_PCT,    0, 100,  35, "", "how often it reaches for the keys that move the tape: bend, stop, scratch, stretch, reverse") \
    X(P_COLORS,     PG_GHOST,   3, "COLORS",  PK_PCT,    0, 100,  35, "", "how often it reaches for the keys that colour the sound: filters, dirt, motion, level, space") \
    \
    X(P_SWING,      PG_FEEL,    0, "SWING",   PK_PCT,    0, 100,   0, "", "pushes every second eighth note late") \
    X(P_AGE,        PG_FEEL,    1, "AGE",     PK_PCT,    0, 100,  10, "", "tape wow, hiss and dullness") \
    X(P_WIDTH,      PG_FEEL,    2, "WIDTH",   PK_PCT,    0, 100,  50, "", "how far the slices spread across the stereo field") \
    X(P_TOUCH,      PG_FEEL,    3, "TOUCH",   PK_LIST,   0,   3,   2, "OFF|LIGHT|NORMAL|FIRM", "how the keys answer velocity and pressure") \
    \
    X(P_START,      PG_SLICE,   0, "START",   PK_NUM,    1,  16,   1, "", "which slice is step 1") \
    X(P_LENGTH,     PG_SLICE,   1, "LENGTH",  PK_NUM,    1,  16,  16, "", "how many steps the groove loops over") \
    X(P_SNAP,       PG_SLICE,   2, "SNAP",    PK_PCT,    0, 100, 100, "", "slices start on the even grid (0) or on the drum hits (100)") \
    X(P_TIME,       PG_SLICE,   3, "TIME",    PK_LIST,   0,   1,   0, "TAPE|GRAIN", "TAPE: pitch follows tempo. GRAIN: pitch stays") \
    \
    X(P_BARS,       PG_TAPE,    0, "BARS",    PK_LIST,   0,   2,   1, "1|2|4", "how many bars REC grabs") \
    X(P_TLEVEL,     PG_TAPE,    1, "LEVEL",   PK_PCT,    0, 100,  80, "", "the tape loop's volume") \
    X(P_TSPEED,     PG_TAPE,    2, "SPEED",   PK_LIST,   0,   3,   1, "HALF|NORMAL|DOUBLE|REVERSE", "the tape loop's speed") \
    X(P_TFADE,      PG_TAPE,    3, "FADE",    PK_PCT,    0, 100,   0, "", "how much the old layers fade when a new one is added") \
    \
    X(P_PATTERN,    PG_DICE,    0, "PATTERN", PK_NUM,    0,  99,   0, "", "which dice everything that plays by chance uses. NEW (0): every PLAY rolls one of the ninety-nine. 1 to 99: that one, the same every time. From NEW, one click to the right takes the one that plays now") \
    X(P_DRIFT,      PG_DICE,    1, "DRIFT",   PK_PCT,    0, 100,  25, "", "how fast what the dice made moves on. 0: it stays as it is. Higher: now and then two bars of the phrase are rolled again, and heard twice before the next. 100: nothing comes back") \
    X(P_PHRASE,     PG_DICE,    2, "PHRASE",  PK_LIST,   0,   3,   1, "2 BARS|4 BARS|8 BARS|16 BARS", "how long the ghost's and the rules' pattern is before it comes round") \
    X(P_HUMAN,      PG_DICE,    3, "HUMAN",   PK_PCT,    0, 100,   0, "", "the ghost's and the rules' hits softer and duller on some steps, as a drummer's ghost notes, by a pattern that comes round with the phrase") \
    \
    X(P_FEVERY,     PG_FILL,    0, "EVERY",   PK_LIST,   0,   4,   0, "OFF|2 BARS|4 BARS|8 BARS|16 BARS", "the fill comes by itself, at the end of every so many bars") \
    X(P_FCHANCE,    PG_FILL,    1, "CHANCE",  PK_PCT,    0, 100, 100, "", "how often it does come when its bar is there") \
    X(P_FSIZE,      PG_FILL,    2, "SIZE",    PK_LIST,   0,   2,   1, "1/4|1/2|1 BAR", "how much of that bar the fill takes: its last quarter, its second half, all of it") \
    X(P_FTHEN,      PG_FILL,    3, "THEN",    PK_LIST,   0,   2,   0, "STAY|NEXT|ANY", "after a fill that came by itself: the same groove, the kit's next one, or any other of its grooves")

/* What a button can do. A button is in PV_BUTTONS once; an action is on one button only. */
#define PV_ACTIONS(X) \
    X(A_NONE) X(A_PLAY) X(A_TAPE) X(A_WIPE) X(A_TAP) X(A_KEEP) X(A_FILL) X(A_UNLOCK) X(A_RESET) X(A_SAVE) \
    X(A_PG_PLAY) X(A_PG_GHOST) X(A_PG_FEEL) X(A_PG_SLICE) X(A_PG_TAPE) X(A_SECT_DN) X(A_SECT_UP) \
    X(A_PLAIN) X(A_KEEPLEN) X(A_SYNC)

/* The fourteen buttons (plat.h's B_*): what a press does, what holds for as long as the button is down, what a long
 * hold does (PV_HOLD_MS). A button with a "while held" job does its press job on release, and only when nothing was
 * done with it meanwhile. */
#define PV_HOLD_MS 600
#define PV_BUTTONS(X) \
    X(B_PLAY,  "PLAY",  A_PLAY,     A_NONE,  A_NONE,  "Start and stop. Every start rolls new dice, unless the DICE page's PATTERN names one") \
    X(B_REC,   "REC",   A_TAPE,     A_NONE,  A_WIPE,  "Tape: grab the last bars as a loop. Again: add a layer, again: the layer is done. Hold: wipe the loop") \
    X(B_SEL,   "SEL",   A_TAP,      A_NONE,  A_SYNC,  "Tap tempo. Hold: SYNC on or off. On (as it starts), a MIDI clock that comes in sets the tempo and keeps the bars in line, and its START and STOP start and stop") \
    X(B_SEQ,   "SEQ",   A_KEEP,     A_NONE,  A_KEEPLEN, "KEEP: the last two bars of cuts and keys, the ghost's and yours, go round and round. Again: free. Hold: KEEP four bars, hold again eight, then two: the bars up to the press") \
    X(B_ARP,   "ARP",   A_NONE,     A_FILL,  A_NONE,  "FILL: the kit's fill, from the next eighth note to the bar line; held on, it plays on. A kit with no fill: the ghost goes all in instead. While it is held the knobs are the FILL page: the fill that comes by itself") \
    X(B_FX,    "FX",    A_UNLOCK,   A_NONE,  A_PLAIN, "Every lock lets go, the part locks too. Hold: PLAIN, the bare break: the ghost goes quiet and KEEP lets go, and every knob stays where it is. Hold again, or turn GHOST: the ghost is back") \
    X(B_HOME,  "HOME",  A_PG_PLAY,  A_NONE,  A_RESET, "PLAY page. Hold: RESET, back to the scene as saved: the keys' effects and locks, KEEP let go, the ghost and every tail cleared, the bar starts again") \
    X(B_LFO,   "LFO",   A_PG_GHOST, A_NONE,  A_NONE,  "GHOST page. Again: the DICE page") \
    X(B_ENV,   "ENV",   A_PG_FEEL,  A_NONE,  A_NONE,  "FEEL page") \
    X(B_EDIT,  "EDIT",  A_PG_SLICE, A_NONE,  A_NONE,  "SLICE page") \
    X(B_GLO,   "GLO",   A_PG_TAPE,  A_NONE,  A_NONE,  "TAPE page") \
    X(B_SAVE,  "SAVE",  A_NONE,     A_NONE,  A_SAVE,  "Hold: save the scene, with what is on the keys (the sound stops for a moment while the flash is written). Hold it with FX held too: the sixteen factory scenes are back as this version has them, and what was saved is gone") \
    X(B_OCTDN, "OCT-",  A_SECT_DN,  A_NONE,  A_NONE,  "SECTION: the kit's groove before this one, round to the last. With OCT+: back to A") \
    X(B_OCTUP, "OCT+",  A_SECT_UP,  A_NONE,  A_NONE,  "SECTION: the kit's next groove, round to A. With OCT-: back to A")

/* The seven knobs (plat.h's EN_*). While a black key is held the panel is that key's: K1 to K3 are its effect's
 * settings, K4 is its lock and SELECT is which effect it holds. Otherwise a knob is a PG_TOP setting, the scene, or
 * one of the four settings of the page shown. The lock: a twist of K4 to the right locks the effect on and a twist to
 * the left lets it go, as ever; a click at a time it goes OFF, 25%, 50%, 75%, ON, and at the three between the effect
 * is on for that share of the beats (pv_engine.c "the part locks"). */
#define KJ_PARAM 0     /* the setting named */
#define KJ_SCENE 1
#define KJ_SLOT  2     /* slot N of the page shown; of the key held: its setting N, and slot 3 its lock */
#define KJ_PICK  3     /* the setting named; with a key held: that key's effect, from the library */
#define PV_KNOBS(X) \
    X(EN_SELECT, "SELECT",    KJ_PICK,  P_TEMPO, "TEMPO. With a black key held: the effect on that key, through the whole library") \
    X(EN_ALGO,   "ALGORITHM", KJ_PARAM, P_KIT,   "KIT: a change lands on the next eighth note") \
    X(EN_PRESET, "PRESETS",   KJ_SCENE, 0,       "SCENE 1 to 16: loads on the next bar, at once when stopped") \
    X(EN_K1,     "K1",        KJ_SLOT,  0,       "the first setting of the page shown, or of the key held") \
    X(EN_K2,     "K2",        KJ_SLOT,  1,       "the second") \
    X(EN_K3,     "K3",        KJ_SLOT,  2,       "the third") \
    X(EN_K4,     "K4",        KJ_SLOT,  3,       "the fourth setting of the page shown. With a black key held: its lock. A twist to the right locks the effect on, a twist to the left lets it go. A click at a time it goes OFF, 25%, 50%, 75%, ON: between the ends the effect is on for that share of the beats, two, four or six of every eight, on beats the dice pick. More lock adds beats to the ones already there. The pattern is two bars, and DRIFT (DICE page) says how often the dice pick again. KEEP holds the pattern; PLAY rolls new dice")

/* the rest of the panel, for the manual */
#define PV_PANEL(X) \
    X("White keys (16)",  "Play slice 1 to 16 at once. Hold to repeat it, hold several to cycle them. Let go: the groove carries on where it would have been") \
    X("Black keys (11)",  "The effects, for as long as they are held; the first eight answer pressure. Hold one: K1 to K3 shape it, K4 locks it (all the way, or part of the way), SELECT gives the key another effect") \
    X("MASTER",           "Volume")

/* ---------------------------------------------------------------- the effects ----------------------------------- */
#define PV_NKEYS 11        /* the black keys, left to right */
#define PV_PRESS_KEYS 8    /* the first eight read pressure */

/* which of the GHOST page's knobs throws it */
#define FAM_ROLL  0
#define FAM_WARP  1
#define FAM_COLOR 2
#define FAM_NONE  3        /* the ghost leaves it alone */
/* how the ghost holds it */
#define GH_FLAT 0          /* at some depth */
#define GH_RISE 1          /* from nothing to everything, or back */
#define GH_FULL 2          /* all of it */
#define GH_END  3          /* only into the end of a bar, so that letting go lands on the one */
#define GH_HIT  4          /* one step, on a snare when there is one */
#define GH_ROLL 5          /* lightly, sometimes pressing harder as it goes */

/* The library, in SELECT's order.
 *   X(effect, "NAME", "TAG", "GROUP", family, the ghost's weight, shortest, longest (steps), how it holds,
 *     depth when no pressure is read (0..100), floor (1: the lightest touch is already a quarter of the way),
 *     "what it does" (short: the screen shows it beside the name), "what pressure adds", "more, for the manual") */
#define PV_FX(X) \
    X(FX_ROLL,    "ROLL",    "ROL", "CUT",    FAM_ROLL,  4, 1, 4, GH_ROLL,   0, 0, "the slice that sounds repeats", "faster", "The repeats keep to the bar's grid, so 3/16 or a triplet rate lands back on the one.") \
    X(FX_BOUNCE,  "BOUNCE",  "BNC", "CUT",    FAM_ROLL,  1, 4, 8, GH_FULL, 100, 0, "repeats like a bouncing ball", "", "They speed up over the first half of OVER and slow down over the second, quieter in the middle, as the Pocket Operator's bouncing ball.") \
    X(FX_BUILD,   "BUILD",   "BLD", "CUT",    FAM_NONE,  0, 0, 0, GH_FULL, 100, 0, "a riser: repeats double, the lows drain", "", "Quarters, eighths, sixteenths, thirty-seconds over OVER while a high-pass climbs. Let go on the one. The ghost leaves this one to you.") \
    X(FX_TRIPLET, "TRIPLET", "TRP", "CUT",    FAM_ROLL,  1, 2, 4, GH_FULL, 100, 0, "the beat in triplets", "", "Three of every four sixteenths, evenly spaced across the beat (the Pocket Operator's 6/8).") \
    X(FX_SHUFFLE, "SHUFFLE", "SHF", "CUT",    FAM_ROLL,  2, 2, 6, GH_FLAT,  60, 1, "the steps trade places", "more of them", "A pattern, not noise: DICE and the step decide, so the same number is always the same shuffle.") \
    X(FX_HALF,    "HALF",    "HLF", "CUT",    FAM_ROLL,  1, 4, 8, GH_FULL, 100, 0, "the groove slowed down: half time", "", "The groove at half speed (or SPEED's); at the start of every window it catches up with the bar. GRAIN keeps the pitch where it was.") \
    X(FX_BEND,    "BEND",    "BND", "TAPE",   FAM_WARP,  3, 2, 4, GH_FLAT, 100, 1, "the pitch falls or climbs, in time", "further", "The tape's speed, so the groove still lands on the beat. At GLIDE 0 with its lock on it is a transpose.") \
    X(FX_STOP,    "STOP",    "STP", "TAPE",   FAM_WARP,  2, 2, 4, GH_END,    0, 0, "tape brake; lets go with a spin-up", "a harder brake", "") \
    X(FX_SCRATCH, "SCRATCH", "SCR", "TAPE",   FAM_WARP,  2, 1, 2, GH_FLAT,   0, 0, "the record is pushed and pulled", "faster", "") \
    X(FX_STRETCH, "STRETCH", "STR", "TAPE",   FAM_WARP,  2, 2, 4, GH_FLAT,  50, 0, "grainy slow motion, down to a freeze", "slower", "") \
    X(FX_REVERSE, "REVERSE", "REV", "TAPE",   FAM_WARP,  3, 1, 2, GH_FULL, 100, 0, "plays backwards, in time", "", "Each eighth backwards, or a whole beat, half bar or bar mirrored (LENGTH), still landing on the beat. ODDS leaves some pieces the right way round: the dice pick which, the same each time round.") \
    X(FX_SWEEP,   "SWEEP",   "SWP", "FILTER", FAM_COLOR, 3, 4, 8, GH_RISE, 100, 1, "a filter sweep: low, high, band, notch", "further", "With TIME it sweeps by itself over that long each time the key goes down.") \
    X(FX_WAH,     "WAH",     "WAH", "FILTER", FAM_COLOR, 1, 2, 4, GH_FLAT, 100, 1, "a filter that swings in time", "deeper", "Or climbs, jumps from place to place, or opens with every drum hit (an envelope filter).") \
    X(FX_VOWEL,   "VOWEL",   "VOW", "FILTER", FAM_COLOR, 1, 2, 4, GH_FLAT, 100, 1, "a mouth: the beat says A, E, I, O, U", "more of it", "") \
    X(FX_KILL,    "KILL",    "KIL", "FILTER", FAM_COLOR, 1, 1, 1, GH_FULL, 100, 0, "lows, mids, highs or all of it drops out", "", "A kill switch: echoes and the room ring on through the gap. FLICK throws it in and out in time, as a DJ does on the EQ.") \
    X(FX_RADIO,   "RADIO",   "RAD", "FILTER", FAM_COLOR, 1, 2, 4, GH_FLAT, 100, 1, "a small speaker, with grit", "narrower", "") \
    X(FX_FUZZ,    "FUZZ",    "FUZ", "DIRT",   FAM_COLOR, 1, 1, 2, GH_FLAT, 100, 1, "hard distortion", "more", "") \
    X(FX_CRUSH,   "CRUSH",   "CRU", "DIRT",   FAM_COLOR, 2, 1, 4, GH_FLAT, 100, 1, "sample rate and bit depth fall", "lower", "") \
    X(FX_RING,    "RING",    "RNG", "DIRT",   FAM_COLOR, 1, 1, 2, GH_FLAT, 100, 1, "a ring modulator: bells, metal, robots", "more", "MELODY makes it sing: the note hops around a minor pentatonic in time.") \
    X(FX_COMB,    "COMB",    "CMB", "DIRT",   FAM_COLOR, 2, 1, 2, GH_FLAT, 100, 1, "a tuned metallic ring", "more ring", "What goes in while the key is down rings on after it.") \
    X(FX_FLANGE,  "FLANGE",  "FLG", "MOTION", FAM_COLOR, 1, 4, 8, GH_FULL, 100, 1, "a jet passing over", "deeper", "") \
    X(FX_PHASE,   "PHASE",   "PHS", "MOTION", FAM_COLOR, 1, 4, 8, GH_FULL, 100, 1, "a slow swirl", "deeper", "") \
    X(FX_WOW,     "WOW",     "WOW", "MOTION", FAM_COLOR, 1, 1, 2, GH_FLAT, 100, 1, "the pitch wobbles in time", "deeper", "") \
    X(FX_FM,      "FM",      "FM",  "MOTION", FAM_COLOR, 1, 1, 1, GH_FLAT, 100, 1, "the pitch wobbles at a note's speed", "deeper", "Growls at low notes, bells at high ones.") \
    X(FX_UNISON,  "UNISON",  "UNI", "MOTION", FAM_COLOR, 1, 2, 4, GH_FULL, 100, 1, "copies of it, detuned and wide", "more", "") \
    X(FX_OCTAVE,  "OCTAVE",  "OCT", "MOTION", FAM_COLOR, 1, 1, 2, GH_FULL, 100, 1, "a second voice, above or below", "more of it", "A fourth, a fifth or an octave away, still in time. SECOND adds a third voice (a chord); CLIMB feeds the voice back so it spirals on up or down.") \
    X(FX_CHOP,    "CHOP",    "CHP", "LEVEL",  FAM_COLOR, 2, 2, 4, GH_FULL, 100, 1, "a trance gate: cut up in time", "deeper", "") \
    X(FX_PUMP,    "PUMP",    "PMP", "LEVEL",  FAM_COLOR, 1, 4, 8, GH_FULL, 100, 1, "ducks on every beat, as under a kick", "deeper", "Or under the kicks that really play (SOURCE KICKS): a sidechain.") \
    X(FX_PAN,     "PAN",     "PAN", "LEVEL",  FAM_COLOR, 1, 2, 4, GH_FULL, 100, 1, "left and right, in time", "wider", "") \
    X(FX_NOISE,   "NOISE",   "NOI", "LEVEL",  FAM_COLOR, 1, 1, 2, GH_FLAT, 100, 1, "noise: hiss, vinyl, bursts or a riser", "louder", "BURSTS land on the backbeat like an extra snare; RISER climbs for as long as the key is held, for a build.") \
    X(FX_ECHO,    "ECHO",    "ECH", "SPACE",  FAM_COLOR, 3, 1, 1, GH_HIT,  100, 0, "a throw into a tape echo that rings on", "", "Only what plays while the key is down goes in; the repeats carry on after it.") \
    X(FX_VERB,    "VERB",    "VRB", "SPACE",  FAM_COLOR, 2, 1, 1, GH_HIT,  100, 0, "a throw into a room", "", "Only what plays while the key is down goes in; the tail carries on after it. GATED cuts the room off a fixed time after each hit, as on the 80s gated snare.") \
    X(FX_JAM,     "JAM",     "JAM", "RULE",   FAM_ROLL,  2, 2, 8, GH_FLAT, 100, 1, "the kit's other grooves cut in", "more often", "The same place in another of the kit's grooves for as long as SIZE says, then back, with no gap. Which beats jam is a pattern as long as the PHRASE (DICE page), not noise.") \
    X(FX_WALK,    "WALK",    "WLK", "RULE",   FAM_ROLL,  1, 4, 8, GH_FLAT,  60, 1, "the groove wanders off and back", "more restless", "The groove is played from a little earlier or later, a STEP at a time, as recorded. At every PHRASE (DICE page) it starts from its own place again, so the walk is a pattern.") \
    X(FX_MARKOV,  "MARKOV",  "MKV", "RULE",   FAM_ROLL,  1, 4, 8, GH_FLAT, 100, 1, "the groove re-played by its own habits", "wilder", "It has learnt what follows a kick, a snare and a hat in this groove, and makes up a line of its own from that, each drum taken from the nearest place it is played.") \
    X(FX_EUCLID,  "EUCLID",  "EUC", "RULE",   FAM_ROLL,  1, 4, 8, GH_FULL, 100, 1, "kicks and snares, evenly spaced", "louder", "HITS spread as evenly as they go over STEPS: 3 over 8, 5 over 8, 7 over 16. Each one starts the groove's next kick or snare; STEPS that do not divide the bar turn against it.") \
    X(FX_LIFE,    "LIFE",    "LIF", "RULE",   FAM_ROLL,  1, 4, 8, GH_FLAT,   0, 0, "ratchets that live and die by a rule", "more hits each", "Sixteen cells, one a step of the two bars. A live cell plays its step twice (harder: three, four times). Every RATE the colony moves on a generation by RULE; one that dies out or stands still starts again.") \
    X(FX_CHAOS,   "CHAOS",   "CHS", "RULE",   FAM_ROLL,  1, 2, 6, GH_FLAT, 100, 1, "one knob from a tight loop to chaos", "more chaos", "The logistic map picks the slice. Low, it settles on one: a stutter. Further, it flips between two, then four, then never repeats.")

/* The effects' settings: at most three each, on K1 to K3 while the key is held. */
#define PV_BARS6 "8 BARS|4 BARS|2 BARS|1 BAR|1/2|1/4"
#define PV_FXP(X) \
    X(FX_ROLL,    0, "RATE",     PK_LIST,   0,  12,   6, "1/2|3/8|1/4|3/16|1/8|1/8T|1/16|1/16T|1/32|1/32T|1/64|1/64T|1/128", "how often it repeats; pressure makes it faster") \
    X(FX_ROLL,    1, "BEND",     PK_BI,   -50,  50,   0, "", "each repeat lower (left) or higher (right)") \
    X(FX_ROLL,    2, "RAMP",     PK_BI,   -50,  50,   0, "", "the repeats fade away (left) or swell up from quiet (right), slower further out: up to two bars") \
    X(FX_BOUNCE,  0, "OVER",     PK_LIST,   0,   2,   1, "1/2|1 BAR|2 BARS", "it speeds up over the first half of this and slows down over the second") \
    X(FX_BOUNCE,  1, "TOP",      PK_LIST,   0,   3,   2, "1/16|1/32|1/64|1/128", "the fastest it gets") \
    X(FX_BOUNCE,  2, "BEND",     PK_BI,   -50,  50,   0, "", "the pitch falls (left) or climbs (right) with the speed") \
    X(FX_BUILD,   0, "OVER",     PK_LIST,   0,   3,   1, "1 BAR|2 BARS|4 BARS|8 BARS", "how long the build takes to reach the top") \
    X(FX_BUILD,   1, "LIFT",     PK_PCT,    0, 100,  70, "", "how far the lows drain away on the way up") \
    X(FX_BUILD,   2, "RISE",     PK_PCT,    0, 100,  30, "", "how far the pitch climbs") \
    X(FX_TRIPLET, 0, "PICK",     PK_LIST,   0,   3,   0, "1 2 3|1 2 4|1 3 4|2 3 4", "which three of a beat's four sixteenths play") \
    X(FX_TRIPLET, 1, "GRID",     PK_LIST,   0,   2,   0, "1/8T|1/16T|1/4T", "three a beat, six a beat, or three across two beats") \
    X(FX_TRIPLET, 2, "ACCENT",   PK_PCT,    0, 100,  30, "", "the first of every three loud, the other two softer, down to ghost notes") \
    X(FX_SHUFFLE, 0, "SIZE",     PK_LIST,   0,   2,   0, "1/8|1/4|1/2", "the pieces that trade places: an eighth, a beat or half a bar") \
    X(FX_SHUFFLE, 1, "REACH",    PK_LIST,   0,   2,   1, "BEAT|BAR|ANY", "how far away a step's stand-in comes from") \
    X(FX_SHUFFLE, 2, "DICE",     PK_NUM,    1,  16,   1, "", "which shuffle: a number is always the same one") \
    X(FX_HALF,    0, "WINDOW",   PK_LIST,   0,   2,   1, "1/4|1/2|1 BAR", "the first half of every window is what plays") \
    X(FX_HALF,    1, "SPEED",    PK_LIST,   0,   3,   0, "1/2|2/3|3/4|1/4", "how slow: half (an octave down), two thirds (a fifth), three quarters (a fourth) or a quarter") \
    X(FX_HALF,    2, "PITCH",    PK_LIST,   0,   1,   0, "TAPE|GRAIN", "the pitch falls with the tape, or grains keep it where it was") \
    X(FX_BEND,    0, "DEPTH",    PK_ST,   -24,  24, -12, "", "how many semitones the tape falls (left) or climbs (right) at full pressure") \
    X(FX_BEND,    1, "GLIDE",    PK_PCT,    0, 100,  30, "", "how slowly it gets there") \
    X(FX_BEND,    2, "CYCLE",    PK_LIST,   0,   4,   0, "HOLD|1 BAR|1/2|1/4|1/8", "stays bent, or dives from the pitch to DEPTH again every bar, half bar, beat or eighth") \
    X(FX_STOP,    0, "BRAKE",    PK_PCT,    0, 100,  40, "", "how long the tape takes to stop; pressure brakes harder") \
    X(FX_STOP,    1, "SPIN-UP",  PK_PCT,    0, 100,  20, "", "how long it takes to come back") \
    X(FX_STOP,    2, "THEN",     PK_LIST,   0,   2,   0, "STAY|REWIND|AGAIN", "once stopped: silence, the record spun back, or up to speed and braked again") \
    X(FX_SCRATCH, 0, "RATE",     PK_LIST,   0,   5,   1, "1/4|1/8|1/8T|1/16|1/16T|1/32", "one push and pull lasts this long; pressure makes it faster") \
    X(FX_SCRATCH, 1, "REACH",    PK_PCT,    0, 100,  50, "", "how far the record moves") \
    X(FX_SCRATCH, 2, "EDGE",     PK_PCT,    0, 100,   0, "", "smooth, or chopped as with a crossfader") \
    X(FX_STRETCH, 0, "AMOUNT",   PK_PCT,    0, 100,  50, "", "how slow; full pressure freezes") \
    X(FX_STRETCH, 1, "GRAIN",    PK_PCT,    0, 100,  40, "", "the grains' size") \
    X(FX_STRETCH, 2, "SPRAY",    PK_PCT,    0, 100,  10, "", "how far the grains scatter") \
    X(FX_REVERSE, 0, "LENGTH",   PK_LIST,   0,   3,   0, "1/8|1/4|1/2|1 BAR", "what plays backwards: each eighth, or a whole beat, half bar or bar mirrored") \
    X(FX_REVERSE, 1, "SWELL",    PK_PCT,    0, 100,   0, "", "each backwards piece fades in from nothing, as a reversed cymbal") \
    X(FX_REVERSE, 2, "ODDS",     PK_PCT,   10, 100, 100, "", "how many of the pieces play backwards; the dice pick which, the same each time round") \
    X(FX_SWEEP,   0, "TYPE",     PK_LIST,   0,   3,   0, "LOW|HIGH|BAND|NOTCH", "a low-pass that closes, a high-pass that opens, a band or a notch that climbs") \
    X(FX_SWEEP,   1, "PEAK",     PK_PCT,    0, 100,  60, "", "the resonance") \
    X(FX_SWEEP,   2, "TIME",     PK_LIST,   0,   5,   0, "NOW|1/4|1/2|1 BAR|2 BARS|4 BARS", "how long the sweep takes by itself. NOW: as fast as the key") \
    X(FX_WAH,     0, "RATE",     PK_LIST,   0,   6,   3, "2 BARS|1 BAR|1/2|1/4|1/8|1/8T|1/16", "one swing there and back lasts this long") \
    X(FX_WAH,     1, "SHAPE",    PK_LIST,   0,   3,   0, "SWING|CLIMB|JUMP|DRUMS", "there and back, a climb, a new place every time, or opened by each drum hit") \
    X(FX_WAH,     2, "PEAK",     PK_PCT,    0, 100,  55, "", "the resonance") \
    X(FX_VOWEL,   0, "VOWEL",    PK_PCT,    0, 100,  20, "", "A, E, I, O, U and everything between") \
    X(FX_VOWEL,   1, "TALK",     PK_LIST,   0,   5,   0, "STILL|2 BARS|1 BAR|1/2|1/4|1/8", "the mouth moves in time, from VOWEL on") \
    X(FX_VOWEL,   2, "PEAK",     PK_PCT,    0, 100,  60, "", "how sharp the vowel is") \
    X(FX_KILL,    0, "BAND",     PK_LIST,   0,   3,   2, "LOWS|MIDS|ALL|HIGHS", "what drops out") \
    X(FX_KILL,    1, "FADE",     PK_PCT,    0, 100,  10, "", "how slowly it goes and comes back") \
    X(FX_KILL,    2, "FLICK",    PK_LIST,   0,   3,   0, "HOLD|1/4|1/8|1/16", "held out, or flicked out and back in time") \
    X(FX_RADIO,   0, "TUNE",     PK_PCT,    0, 100,  50, "", "where the band sits, low to high") \
    X(FX_RADIO,   1, "NARROW",   PK_PCT,    0, 100,  60, "", "how narrow the band is") \
    X(FX_RADIO,   2, "GRIT",     PK_PCT,    0, 100,  40, "", "how hard the little speaker is driven; past the middle the station drops in and out") \
    X(FX_FUZZ,    0, "GAIN",     PK_PCT,    0, 100,  60, "", "how hard") \
    X(FX_FUZZ,    1, "BAND",     PK_BI,   -50,  50,   0, "", "only the lows are distorted (left), everything (middle), only the highs (right)") \
    X(FX_FUZZ,    2, "OCTAVE",   PK_PCT,    0, 100,   0, "", "an octave above, as from an octave fuzz") \
    X(FX_CRUSH,   0, "RATE",     PK_PCT,    0, 100,  60, "", "how far the sample rate falls") \
    X(FX_CRUSH,   1, "BITS",     PK_PCT,    0, 100,  40, "", "how far the bit depth falls: down to one, a square buzz, at any loudness") \
    X(FX_CRUSH,   2, "DROPS",    PK_PCT,    0, 100,   0, "", "the digital line breaks up: samples stick and drop out, as a scratched CD") \
    X(FX_RING,    0, "NOTE",     PK_NOTE,  28,  88,  57, "", "the note it is multiplied by") \
    X(FX_RING,    1, "WAVE",     PK_LIST,   0,   3,   0, "SINE|SQUARE|SAW|NOISE", "what it is multiplied by: bells, robots, a buzz, or static") \
    X(FX_RING,    2, "MELODY",   PK_LIST,   0,   4,   0, "OFF|1 BAR|1/2|1/4|1/8", "the note hops around a minor pentatonic from NOTE, in time, as the dice say") \
    X(FX_COMB,    0, "NOTE",     PK_NOTE,  28,  76,  45, "", "the note it rings at") \
    X(FX_COMB,    1, "RING",     PK_PCT,    0, 100,  70, "", "how long it rings") \
    X(FX_COMB,    2, "SPREAD",   PK_PCT,    0, 100,  30, "", "left and right tuned apart") \
    X(FX_FLANGE,  0, "RATE",     PK_LIST,   0,   5,   2, PV_BARS6, "one sweep there and back lasts this long") \
    X(FX_FLANGE,  1, "MANUAL",   PK_PCT,    0, 100,   0, "", "how long the delay it sweeps around: a jet (short) or a slow metal chorus (long)") \
    X(FX_FLANGE,  2, "FEEDBACK", PK_BI,   -50,  50,  30, "", "the jet's whistle: hollow (left) or sharp (right)") \
    X(FX_PHASE,   0, "RATE",     PK_LIST,   0,   5,   3, PV_BARS6, "one swirl there and back lasts this long") \
    X(FX_PHASE,   1, "STAGES",   PK_LIST,   0,   3,   1, "2|4|6|8", "how many all-passes: a hint, a swirl, or deep notches") \
    X(FX_PHASE,   2, "FEEDBACK", PK_PCT,    0, 100,  50, "", "how strongly it sings") \
    X(FX_WOW,     0, "RATE",     PK_LIST,   0,   6,   3, "1 BAR|1/2|1/4|1/8|1/8T|1/16|1/32", "one wobble lasts this long") \
    X(FX_WOW,     1, "SPREAD",   PK_PCT,    0, 100,   0, "", "left and right wobble against each other: seasick and wide") \
    X(FX_WOW,     2, "SHAPE",    PK_LIST,   0,   2,   0, "SINE|TRILL|DRUNK", "smooth, between two pitches, or wherever it likes") \
    X(FX_FM,      0, "NOTE",     PK_NOTE,  28,  88,  45, "", "how fast the wobble is, as a note") \
    X(FX_FM,      1, "WAVE",     PK_LIST,   0,   2,   0, "SINE|SQUARE|SAW", "the wobble round, hard or buzzing") \
    X(FX_FM,      2, "ZAP",      PK_LIST,   0,   3,   0, "OFF|1/4|1/8|1/16", "the wobble falls from high to NOTE every beat, eighth or sixteenth: a laser") \
    X(FX_UNISON,  0, "DETUNE",   PK_PCT,    0, 100,  40, "", "how far apart the copies are tuned") \
    X(FX_UNISON,  1, "VOICES",   PK_LIST,   0,   2,   0, "2|4|6", "how many copies") \
    X(FX_UNISON,  2, "SPREAD",   PK_PCT,    0, 100,  80, "", "the copies in the middle, or out to the sides") \
    X(FX_OCTAVE,  0, "SHIFT",    PK_LIST,   0,   5,   5, "-12|-7|-5|+5|+7|+12", "the second voice's interval in semitones") \
    X(FX_OCTAVE,  1, "SECOND",   PK_LIST,   0,   6,   0, "OFF|+7|+5|-5|-7|+12|-12", "a third voice at another interval: a chord") \
    X(FX_OCTAVE,  2, "CLIMB",    PK_PCT,    0, 100,   0, "", "the voice fed back into itself: it climbs (or falls) on and on") \
    X(FX_CHOP,    0, "RATE",     PK_LIST,   0,   5,   3, "1/4|1/8|1/8T|1/16|1/16T|1/32", "how often it chops") \
    X(FX_CHOP,    1, "RHYTHM",   PK_LIST,   0,   3,   0, "EVEN|3-3-2|OFFBEAT|DICE", "every piece, x..x..x., the offbeats, or a rhythm the dice wrote") \
    X(FX_CHOP,    2, "SOFT",     PK_PCT,    0, 100,   0, "", "hard edges, or a tremolo") \
    X(FX_PUMP,    0, "RATE",     PK_LIST,   0,   3,   1, "1/2|1/4|1/8|1/16", "how often it ducks") \
    X(FX_PUMP,    1, "SOURCE",   PK_LIST,   0,   1,   0, "BEAT|KICKS", "it ducks on the beat (RATE), or under the kicks that really play") \
    X(FX_PUMP,    2, "CURVE",    PK_LIST,   0,   3,   0, "DIP|BREATH|HOLD|BACK", "a quick dip, a long breath, held down until just before the next, or backwards: it sinks into the next beat") \
    X(FX_PAN,     0, "RATE",     PK_LIST,   0,   4,   3, "1 BAR|1/2|1/4|1/8|1/16", "one trip there and back lasts this long") \
    X(FX_PAN,     1, "SHADE",    PK_PCT,    0, 100,   0, "", "the side it leaves goes dark instead of quiet, as a speaker turning away") \
    X(FX_PAN,     2, "SHAPE",    PK_LIST,   0,   3,   0, "SMOOTH|HARD|HITS|DICE", "gliding, jumping, a side for each hit, or a place the dice pick") \
    X(FX_NOISE,   0, "TYPE",     PK_LIST,   0,   3,   0, "HISS|CRACKLE|BURSTS|RISER", "tape hiss, vinyl, bursts on the backbeat, or a whoosh that climbs while held") \
    X(FX_NOISE,   1, "COLOR",    PK_BI,   -50,  50,  20, "", "dark (left) or bright (right)") \
    X(FX_NOISE,   2, "RIDE",     PK_PCT,    0, 100,   0, "", "steady (0), or only where the drums hit, and louder there (100)") \
    X(FX_ECHO,    0, "TIME",     PK_LIST,   0,   4,   3, "1/16|1/8T|1/8|3/16|1/4", "the time between repeats") \
    X(FX_ECHO,    1, "REPEATS",  PK_PCT,    0, 100,  55, "", "how long it goes on: one slap (0) to nearly for ever") \
    X(FX_ECHO,    2, "TONE",     PK_BI,   -50,  50, -15, "", "every repeat darker (left) or thinner (right), the first too") \
    X(FX_VERB,    0, "SIZE",     PK_PCT,    0, 100,  55, "", "the room's size") \
    X(FX_VERB,    1, "DAMP",     PK_PCT,    0, 100,  50, "", "how fast the highs die") \
    X(FX_VERB,    2, "GATED",    PK_LIST,   0,   3,   0, "OFF|1/8|1/16|1/32", "the room, bigger, cut off this long after each hit: the gated snare") \
    X(FX_JAM,     0, "CHANCE",   PK_PCT,    0, 100,  40, "", "how often another groove cuts in") \
    X(FX_JAM,     1, "REACH",    PK_LIST,   0,   2,   1, "NEXT|ANY|FILLS", "the kit's next groove, any of its grooves, or its fills as well") \
    X(FX_JAM,     2, "SIZE",     PK_LIST,   0,   3,   1, "1/8|1/4|1/2|1 BAR", "how long each visit lasts") \
    X(FX_WALK,    0, "STEP",     PK_LIST,   0,   2,   1, "1/8|1/4|1/2", "how far it moves at a time") \
    X(FX_WALK,    1, "RANGE",    PK_LIST,   0,   2,   1, "1/4|1/2|1 BAR", "how far from its place it may stray") \
    X(FX_WALK,    2, "PULL",     PK_PCT,    0, 100,  40, "", "how strongly its own place draws it back") \
    X(FX_MARKOV,  0, "WILD",     PK_PCT,    0, 100,  60, "", "how far it strays from the groove as played") \
    X(FX_MARKOV,  1, "LOOP",     PK_LIST,   0,   3,   1, "1/2|1 BAR|2 BARS|4 BARS", "the line it makes up comes round this often") \
    X(FX_MARKOV,  2, "SOURCE",   PK_LIST,   0,   1,   0, "GROOVE|KIT", "each drum from this groove, or from any of the kit's grooves") \
    X(FX_EUCLID,  0, "HITS",     PK_NUM,    1,  16,   5, "", "how many kicks and snares") \
    X(FX_EUCLID,  1, "STEPS",    PK_NUM,    2,  16,   8, "", "over how many eighth notes they are spread") \
    X(FX_EUCLID,  2, "TURN",     PK_NUM,    0,  15,   0, "", "the pattern starts this many steps later") \
    X(FX_LIFE,    0, "RULE",     PK_LIST,   0,   5,   3, "30|54|90|110|150|184", "how a cell's neighbours decide whether it lives: 30 wild, 90 and 150 in mirrors, 110 in clumps, 184 marches along the bar") \
    X(FX_LIFE,    1, "START",    PK_PCT,    0, 100,  25, "", "how many cells are alive to begin with") \
    X(FX_LIFE,    2, "RATE",     PK_LIST,   0,   3,   1, "2 BARS|1 BAR|1/2|1/4", "how often the colony moves on a generation") \
    X(FX_CHAOS,   0, "CHAOS",    PK_PCT,    0, 100,  35, "", "one slice (0), two, four, then no pattern at all") \
    X(FX_CHAOS,   1, "SPAN",     PK_LIST,   0,   3,   1, "1/4|1/2|1 BAR|2 BARS", "the stretch of the groove it picks from, around where the groove is") \
    X(FX_CHAOS,   2, "SIZE",     PK_LIST,   0,   1,   0, "1/8|1/4", "how long each pick lasts")

/* What the black keys hold until a scene says otherwise: the tape and the cuts under the eight keys that feel
 * pressure, the throws and the switch on the three that do not. */
#define PV_KEYS(X) \
    X(0, FX_ROLL) X(1, FX_BEND) X(2, FX_STOP) X(3, FX_SCRATCH) X(4, FX_STRETCH) X(5, FX_SWEEP) X(6, FX_CRUSH) \
    X(7, FX_COMB) X(8, FX_ECHO) X(9, FX_VERB) X(10, FX_REVERSE)

enum {
#define X(id, name, button) id,
    PV_PAGES(X)
#undef X
    PG_COUNT
};
enum {
#define X(id, page, slot, name, kind, lo, hi, def, list, help) id,
    PV_PARAMS(X)
#undef X
    P_NGLOBAL
};
enum {
#define X(id, name, tag, group, fam, gw, glo, ghi, gsh, x0, floor, what, press, more) id,
    PV_FX(X)
#undef X
    FX_COUNT
};
enum {
#define X(id) id,
    PV_ACTIONS(X)
#undef X
    A_COUNT
};

/* A scene's numbers: the settings above, then four a key (its effect and that effect's three settings), then the
 * locks: a bit a key for locked on, and two bits a key (a bit in each of two numbers) for its part lock. They are
 * settings like the others: SAVE keeps them, a scene brings them, RESET puts them back. */
#define P_KEY(k)     (P_NGLOBAL + 4 * (k))          /* key k's effect, 0..FX_COUNT-1 */
#define P_KEYP(k, i) (P_NGLOBAL + 4 * (k) + 1 + (i))   /* its setting i, 0..2 */
#define P_LOCKS      (P_NGLOBAL + 4 * PV_NKEYS)     /* bit k: key k is locked on */
#define P_ODDS       (P_LOCKS + 1)                  /* bit k of this one and of the next: key k's part lock, 1..3 */
#define P_COUNT      (P_ODDS + 2)

/* A key's lock, 0..PV_LOCK_ON (pv_lock_get, pv_lock_put): 0 free, PV_LOCK_ON locked on, and between them the part
 * locks: the effect is on for level / PV_LOCK_ON of the PV_LOCK_BEATS beats of a two-bar phrase, on the beats the dice
 * rank first for that key. A ranking is held for at least PV_LOCK_HOLD phrases, and then for as long as DRIFT says. */
#define PV_LOCK_ON    4
#define PV_LOCK_BEATS 8
#define PV_LOCK_HOLD  2

/* The numbers a scene of 3.2 and 3.3 had, and how many of them were the panel's settings (the rest: the keys and the
 * locks, as now). 3.1's had two fewer at the end. pv_scenes_grow makes this version's scenes of them. */
#define PV_COUNT_33   70
#define PV_NGLOBAL_33 23
