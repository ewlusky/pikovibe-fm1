# PIKOVIBE for the FM-1: how it is made, and why

## Why it was written again

The 0.9 edition worked and was no fun. Its code says why: its four breaks were made of sines and noise; three jobs
(gate, filter, echo) each sat on two controls; the line across the wave only counted time, whatever the sound did;
and the platform under it had whole numbers only, which left every effect thin. 2.0 keeps none of it.

The aim: the tape-glitch break style of the Erica Synths Pikocore XL, as an instrument for the hands. Fun before
anything, nothing to learn before the first sound, every control with one job, and a way back from anything.

## What 3.0 changed, and why

2.0 had eleven effects, one fixed to each black key, four knobs each, and a latch on FX. Played, that was too few
sounds and too much to remember. Evan's brief for 3.0: far more effects, drawn from the Pocket Operators' punch-in
lists and from what DJ mixers and DJ software share; while a key is held the knobs alter that effect, "except the 4th
knob would always just be used to lock the effect in place"; and SELECT cycles through all the effects and gives the
one chosen to the key being pressed.

So a black key is now a slot: an effect, three settings and a lock. The library has thirty-two effects in seven kinds
(thirty-eight in eight since 3.3).
One effect can sit on several keys with different settings ("repeat 8" beside "repeat 6"). The lock replaced the
latch, and the two-bar pattern loop on SEQ, which 2.0 called LOCK, is now KEEP, so that "lock" means one thing.
Two 2.0 settings went with the fourth knob: ROLL's SWEEP and ECHO's WOBBLE.

## What 3.1 changed, and why

Evan's brief again: "it'd be really fun if you could quickly switch between a main beat and a fill or version B or C
of that beat. Same kit just like, chorus verse bridge kind of stuff." The ten breaks of 3.0 were ten drummers in ten
rooms, so a change of break was a change of band. 3.1 carries six **kits** instead. A kit is one set of drums at one
tempo: two to four grooves, A to D, and for most a recorded fill.

- **OCT- and OCT+ are the SECTION**, round the kit's grooves, both together for A. They were the pitch; a BEND key
  with GLIDE at 0 and its lock on is a transpose, so the pitch needed no control of its own, and no setting is on two
  controls.
- **ARP is FILL.** In 3.0 it sent the ghost all in. Now it plays the kit's own fill: tapped, from the next eighth
  note to the bar line; held, bar after bar. A kit with no fill keeps 3.0's way.
- **Everything lands on the next eighth note, in place.** The step clock already decided at every eighth note what
  sounds; a new section is one more thing it reads there, and the new section starts at the bar's own step, not at
  its first. A section asked for during a fill comes in at the bar line the fill ends on, so ARP and then OCT+ is a
  fill into the chorus.
- **A groove of one bar** is kept once and played twice in the two bars; a fill is one bar. That is half the flash
  for those.
- **The ghost stays in the kit.** Its jump into another sample (the Pikocore's tunnel) picks another of the kit's
  sections now, so it never brings in another drummer.
- **The flash.** Nine kits are 695 KB (each part at the rate its sound needs, chosen by ear), which is why the app area is the largest fm1-base gives (`app_end = 0xDC000`).
  An install therefore writes over whatever another firmware kept between 0x97000 and 0xDC000 on that FM-1.

The Drum Pad Machine, which Evan pointed at, works the same way round: a pack is one kit in one key and tempo, and its
pads are that kit's parts. Its record, loop and layer side is a later step.

## What 3.2 changed, and why

Evan asked for "non-deterministic", "probabilistic, generative" playing, after Vald Labs' Ravik and Vekte, the OXI
One's stochastic modes, the Hapax's chance effects and Mr-Roboto's fm1-tangram, under his standing rules: one job a
control, and anything random easy to clear. 3.2 is the first two pieces of that.

**The dice (`app/db_dice.h`, dicebox).** One header, whole numbers only, no state. A roll is not the next number out of a
generator; it is worked out from where it is asked: `dice_roll(lane, a, b)` for a lane (one stream of chance, made
from the seed and a name) and two numbers, say the bar and the step. That one rule is what makes chance easy to
live with on an instrument:

- the same seed plays the same thing again, however it was got to (a new seed is a re-roll, the old seed is the way
  back, and nothing has to be undone);
- two streams never disturb each other: asking one more often does not move the other;
- **ranked thinning** (`dice_rank`, `dice_keep`): the things in a group are ranked by their rolls and the first few
  kept. A density of a half keeps exactly half, never by luck none; turning it up adds to what was there and turning
  it back restores it exactly;
- **repeat before change** (`dice_var`): a variation is named by `cycle / hold`, so it plays `hold` times before the
  next. This is tangram's "legitimize" idea: a variation heard once is noise, heard twice it is a phrase;
- a **slow mover** (`dice_drift`): a value that wanders smoothly between rolls, for a chance that breathes, and a ring
  of **finds** (`dice_finds_t`): the last sixteen seeds worth going back to. Both are tested and not yet used here.

It is a header so that FMLOOP and FINGERPAINT can take the same file. The ideas are tangram's Legitimizer, Vekte's
and Ravik's seeded patterns and the Hapax's chance lanes; the code is this project's own (tangram is GPL, this is MIT).

**The part lock.** K4 with a key held was a switch, locked or free. It is now five places: OFF, 25%, 50%, 75%, ON.
A quick twist still goes straight to the end, so 3.1's gesture is unchanged; single clicks step. In between, the key
is a locked key that comes and goes by the beat.

- **It is still K4's one job** (the key's lock), and FX still frees every lock. No control was added.
- **Exact, not a coin per beat.** A 25 % lock that flips a coin each beat is silent for two bars one time in ten and
  solid another. Here the eight beats of two bars are ranked by the key's dice and the first two, four or six are
  the effect's. More lock only adds beats.
- **The pattern plays twice** (`PV_LOCK_HOLD`), four bars, then the dice rank the beats again. (Since 3.4: twice at
  least, and then for as long as DRIFT leaves it.)
- **Easy to clear, easy to keep.** The dice are the ghost's seed: PLAY rolls new ones, RESET replays, FX frees, and
  KEEP holds the pattern of the two bars it keeps, with everything else it holds.
- **It is seen.** The key's light is at half on its beats and dark between them (a locked key is steady, a free one
  glows); its box on the screen is an amber frame that fills; under K4 eight pips are the pattern, the tall one now.
- **It is the scene's.** Two more numbers a scene (`P_ODDS`, two bit planes beside `P_LOCKS`, which means what it
  did). The scenes an FM-1 saved under 3.1 are kept: `pk_load` grows them in place.
- **Cost.** The dice are asked once per key when its pattern changes (every four bars); between, a lock is one shift
  and a mask in the engine's block.

## What 3.3 changed, and why

The next piece of the same wish: effects that decide what a step plays by a rule. They are effects like the other
thirty-two, at the end of the library in a kind of their own (RULE), so nothing about the panel had to be learnt
again: a key holds one, K1 to K3 shape it, K4 locks it (all the way or by the beat), SELECT reaches it, the ghost
may throw it (ROLLS), a scene keeps it. No control was added.

| | The rule | K1 | K2 | K3 | Pressure |
|---|---|---|---|---|---|
| **JAM** | a window of the phrase at a time, the dice say whether the same place in another of the kit's grooves plays instead | CHANCE | REACH: the next groove, any groove, the fills too | SIZE of the window | more often |
| **WALK** | the groove from a little earlier or later: every STEP the dice may move it one STEP on, RANGE is as far as it goes, and every four bars it is home | STEP | RANGE | PULL towards home | more restless |
| **MARKOV** | which drum follows which is counted from the groove itself (a first-order table of kick, snare, hat, rest); the line is then rolled from that table, each drum taken from the nearest place the groove plays it | WILD: how often the table decides | LOOP: how long before the line repeats | | wilder |
| **EUCLID** | HITS as evenly as they go over STEPS (3 over 8 is the tresillo); a hit is the groove's next kick or snare, and the steps between start nothing | HITS | STEPS | TURN | louder |
| **LIFE** | a one-dimensional cellular automaton on a ring of the sixteen steps; a live cell's step plays twice (or three or four times); a generation every RATE | RULE: 30, 54, 90, 110, 150, 184 | START: how many cells to begin with | RATE | more hits each |
| **CHAOS** | the logistic map x → r·x·(1 − x) picks the place in a span of the bar: at r under 3 one place, then two, four, and from 3.57 no pattern | CHAOS (r from 2.8 to 4) | SPAN | SIZE | more chaos |

What they have in common, and why:

- **A pattern, not noise.** Every roll is `dice_roll(lane, a, b)` of the rule's own lane and the place in a four-bar
  phrase: nothing is drawn from a generator that moves on. JAM at CHANCE 40 is the same four bars every time round,
  and CHANCE turned up adds windows to the ones that were there. The same dice (the ghost's seed: PLAY rolls, RESET
  replays) give the same pattern.
- **Never a hole where a hit was.** MARKOV and CHAOS never put a rest on a step where the groove has a drum; EUCLID's
  rests are its point, and what sounds runs on through them.
- **One at a time.** A rule answers "what does this step play", so only one can be in force: the one under a finger,
  else a locked one, else the ghost's; of two fingers the later.
- **They sit under everything else.** A slice played by hand, a ROLL or a held tape take the step as before; the
  rule has it otherwise. The break underneath keeps its place, so letting go of a rule is the groove where it would
  have been.
- **The playhead tells the truth.** A rule starts a slice through the same heads as a key does, so the white line
  is at the place the sound is read from, and the row of steps marks where a rule acted: an amber pip for another
  slice, a thin line for a rest, a box in pieces for a ratchet.
- **The step is asked at the step.** A part lock's beat and the ghost's throw reach `keys_update` a block after the
  step they start on, which is nothing for a filter and a whole step late for something that only acts on the step.
  So the rule asks the lock itself (`lock_now`) and works out its key's depth itself, at the tick.
- **KEEP.** What a rule did while a finger or the ghost had its key goes into the record of the step (`pstep_t.act`:
  a rest, how the slice started, how many times) and a kept pattern plays that again with no new roll, which is the
  only way CHAOS can be kept at all. A locked rule is not recorded: it stays on over KEEP as any locked effect does
  and still answers its knobs. Its clock is then the two bars KEEP took (`rule_step`, as the part locks' is), and
  what it remembers (`rstate_t`: the walk's place, the colony, the map's value) is put back at their first step, so
  those two bars go round as well.
- **Heard, not saved.** Until 3.3 an effect key pressed over a kept pattern joined it. Evan's decision for loops
  (4 December) is that an effect punched over a looped performance is heard and not saved, so the loop stays as it
  was and there is nothing to clear. KEEP now does that; a slice played over it still joins.

Small things with it: EUCLID's hits answer pressure with their level; the manual's sentences (4.7 KB of help text
nobody on the FM-1 could read) are out of the image, which pays for most of the rules; 3.2's dice are used as they
are.

## What 3.4 changed, and why

Until 3.4 the ghost was the one thing here that never came back: it drew from a generator that only moved on, so a
good bar was gone for good unless KEEP caught it, and there was no knob between "all new, always" and "frozen". The
rules and the part locks already rolled stateless dice and came round. 3.4 puts the ghost on the same footing and
gives the three of them one page (LFO pressed a second time, DICE):

| Knob | What it is |
|---|---|
| **PATTERN** | which dice. NEW: every PLAY rolls one of ninety-nine, and the screen shows its number. From NEW one click to the right keeps the one that plays; any other number is that pattern, at every PLAY and after a restart |
| **DRIFT** | how fast the pattern moves on: 0 never, 100 nothing comes back, and between them now and then two bars of the phrase are rolled again and heard twice at least before the next change |
| **PHRASE** | how long the pattern is: 2, 4, 8 or 16 bars |
| **HUMAN** | the ghost's and the rules' hits softer and duller on some steps, hardly at all on the beat, by a pattern that comes round with the phrase |

How, and why this way:

- **The ghost's dice begin again every two bars.** A phrase is made of parts of two bars (a groove's length, and the
  length KEEP and the part locks already go by). At each part's first step the ghost's generator is seeded from the
  pattern, the part's place in the phrase and how often that part has been rolled again (`dice_part`), nothing the
  ghost was doing is carried in, and nothing it starts runs past the part's end. So a part is the same every time it
  comes round, and it stays the same while its neighbours change. The cost is one seed every two bars; the ghost's
  own code is as it was.
- **DRIFT is a counter a part.** Rolling a part again is adding one to its counter, which every roll of that part is
  asked with (the rules' lanes and the part locks' rankings as well as the ghost's seed). The counters move only when
  the phrase has come round twice, each with DRIFT's chance, so a change is always heard twice before the next, the
  idea 3.2's part lock began with. At 100 they move every time. They are the only state: PLAY and RESET clear them,
  so the pattern starts from its first version, and nothing moves under KEEP (the two bars it took may lie across a
  part's edge, so the counters as they were before the last edge are kept beside them).
- **A pattern has a number because a seed has none you can say.** PLAY used to roll thirty-two bits nobody could
  ask for again. Now it rolls a number from 1 to 99 and the seed is made from that, so "the one that was playing" is
  something a knob can hold, a scene can save and a player can tell someone. NEW is the old behaviour, with the
  number shown.
- **HUMAN changes how hard, never what.** It asks stateless dice by the place in the phrase, so it does not disturb
  the ghost's own rolls: the same cuts at the same steps, some of them softer (to a quarter) and darker (a one-pole
  on the head), the off-beats more than the beats. The groove itself, and a slice under a finger, are not touched.
- **PHRASE is the rules' phrase too.** JAM's windows, WALK's way home and EUCLID's bar count go by it, where 3.3 had
  four bars fixed.

**The fill that comes by itself.** While ARP is held the four knobs are the fill's own page (FILL): EVERY 2, 4, 8 or
16 bars, CHANCE, SIZE (the last quarter, half or whole of that bar) and THEN (the same groove, the kit's next, any
other). It is the fill ARP plays, started by the clock in the last bar of every EVERY, so everything proven of the
fill holds: it lands on an eighth note, ends on the bar line, and a kit with no fill has the ghost go all in for
it. THEN moves the SECTION setting at that bar line, as OCT+ would, so the lights and the screen follow, and a kit
left alone with EVERY 8 BARS and THEN at NEXT walks through its grooves as a song does. A fill by hand never moves
the groove. Whether a fill comes is a stateless roll of the bar's number, so the same pattern has the same fills.

**No new buttons were needed, and two got a second job.** LFO again is the DICE page (its tab reads DICE, two pips
say which of the two pages shows, the button's light blinks); ARP held is the FILL page for as long as it is down,
the way a held black key is that key's page. `tools/check_map.py` holds both pages to the rules of the front ones:
four knobs each with a job, no name used twice, the firmware must show them.

**Old scenes are kept, and the new ones can be had.** The eight new numbers sit with the other panel settings, so
the keys' numbers moved up: `pv_scenes_grow` moves a store of 3.1 (68 numbers a scene) or of 3.2 and 3.3 (70) into
place and gives the new settings a fresh scene's values. That keeps a player's scenes over an update, and also
means the update's own new factory scenes never show on a unit that has a store. So FX and SAVE held together bring
the sixteen factory scenes back, as the running version has them (what was saved is gone; the manual says so).

Factory scenes with the new things: 2 a fill every eight bars, 4 HUMAN and a fill every four, 5 (no fill in the
kit) the ghost all in for half a bar every four, 6 a fill every eight bars and then its other groove, 7 a fast
drift, 9 HUMAN and a fill at the end of some of its four bars, 12 nothing comes back and a short fill into another
groove at the end of some second bars, 13 a phrase of sixteen bars, 14 PATTERN 14 with DRIFT at 0: two bars the dice
wrote once.

## What the sources showed

| Read | What it does well | What PIKOVIBE takes |
|---|---|---|
| [pikocore](https://github.com/schollz/pikocore) (the Pikocore XL runs it) | Every eighth note it rolls dice for a jump, a retrigger, a gate, a reverse, a tunnel into another sample. Retriggers bend pitch, filter and volume. One knob scales all of it. | The whole generator, as the ghost |
| [zeptocore](https://github.com/schollz/_core), its break knob | Sixteen effects, each with a length and a rest time, so effects never pile into mush | Every ghost effect has a length and a rest |
| [CHOPPAH](https://github.com/profikid/fm1-break-choppah) | Real Amen breaks matched in loudness, slices on the drum hits, hold a pad and turn a knob to tune it, ADPCM read from the flash in place | The break preparation, hold-and-turn, the flash reading |
| [LOAF BREAKER](https://github.com/FLEXOR-R/loaf-breaker) | The second processor core, the packed memory layout | Both |
| [fm1-base](https://github.com/charlesvestal/fm1-base), [felucca-bsp](https://github.com/hugelton/felucca-bsp) | A float unit, two cores, key velocity and pressure with no change to the hardware, 128-frame audio blocks | See "The chip" |

| Teenage Engineering's Pocket Operators (PO-32, PO-33, PO-35, PO-133 punch-in effects) | Sixteen effects under one finger, each one a musical gesture with no menu: loops of 16 and 12, stutters, scratch, 6/8, a bouncing ball, reverse | The CUT and TAPE kinds: ROLL's grid rates, TRIPLET, BOUNCE, SCRATCH, HALF, REVERSE, UNISON and OCTAVE |
| pestrela's [DJ effects list](https://pestrela.github.io/dj_kb/effects/) (what Traktor, Serato, rekordbox and the mixers share) | The effects a DJ expects by name, and which are tempo-locked | The FILTER, DIRT, MOTION, LEVEL and SPACE kinds: SWEEP, WAH, KILL, FLANGE, PHASE, CHOP (the gater), PUMP, PAN, NOISE, BUILD |

Neither break firmware on the FM-1 reads key pressure, neither has a generator that plays the very keys the player
has, and neither lets a key take any effect of a library. Those are PIKOVIBE's own ground.

## The rules of play

1. **The break is always underneath.** A slice, an effect or the ghost takes the sound somewhere else; the break keeps its
   place in the bar, and when the hand lets go the sound is back where the break would have been. Nothing a player
   does can lose the beat.
2. **The ghost has no powers of its own.** It presses the same sixteen slices and eleven black keys, each key with
   the effect and the settings the player put on it, with a depth where the player has pressure. Give a key another
   effect and the ghost plays that. So everything it does can be seen on the key lights,
   learned from, and done by hand. It listens to the phrase: little on the downbeat, most at the end of every second
   bar; a kick is swapped for a kick; an echo is thrown on a snare.
3. **One control, one job.** A setting is on one knob of one page. A button does one thing when pressed and at most
   one more when held. No setting is reached two ways.
4. **A way back.** GHOST at 0 is the plain break. FX tapped lets every locked key go. SEQ frees KEEP. Hold REC and
   the loop is wiped. Hold HOME and everything is as the scene was saved, each key's effect and lock among it, the
   bar from its start: the same samples a fresh start would give.
5. **A held key owns the knobs, the same way every time.** K1 to K3 are its effect's settings, K4 is its lock, SELECT
   is which effect it holds. No effect has a fourth setting, so K4 never means anything else while a key is down.
6. **The screen tells the truth.** The white line is the position the sound is read from, sent by the engine every
   block. It is not a clock.

## The engine (`app/pv_engine.c`)

Plain C in floating point with nothing of the FM-1 in it: no `double`, no maths library, no 64-bit division. It is
told the sample rate and the block size. The audio side calls `pv_begin`, `pv_main`, `pv_verb`, `pv_end` once a block;
the main loop writes the settings (`pv_val`), sends events (`pv_ev_*`) and reads what to show (`pv_ui`); the keys
have a sender of their own (`pv_hand_*`) with its own queue, so each queue has one writer and one reader and there is
no lock anywhere.

- **The clock** counts eighth-note steps, sixteen to the two bars, with swing. At each step the break moves on a
  slice and one thing decides what sounds: a held white key, the kept pattern, the ghost's cut, or the break.
- **Three heads** read the break and take turns with a 2 ms crossfade, so a cut never clicks. A head decodes its
  ADPCM from the flash 1,024 samples at a time into its own small cache: any slice of any break is at hand, and a
  break change costs nothing and leaves no gap.
- **One tape speed for everything that bends time.** BEND, STOP, SCRATCH, REVERSE and the tape's own wow are one
  signed speed for every sample, which the heads follow with interpolation. STRETCH and TIME at GRAIN read in
  grains. (WOW and FM wobble the pitch after the heads, in a short delay line, so they never move the playhead.)
- **The repeaters** (ROLL, BOUNCE, BUILD, TRIPLET, SHUFFLE, HALF) move the heads. Their clock is the song's, counted
  in steps from the bar, so a roll in 3/16 or in triplets comes back to the one, and letting go lands on the break.
- **The colours** come after, in one order whatever is on: drive, the DJ filter, KILL, RADIO, FUZZ, CRUSH, RING,
  SWEEP, WAH, VOWEL, BUILD's high-pass, PHASE, FLANGE, the pitch wobbles' delay line, UNISON, OCTAVE, NOISE, then
  CHOP, PUMP and PAN, AGE, COMB, the sends to ECHO and VERB, the tape loop, a limiter. An effect that is off costs
  a test and nothing else. ECHO, VERB and COMB are throws: the key opens the send, the tail rings on after it.
- **There is one of each effect.** A key is an effect's number, three settings and a lock; the engine asks, for each
  effect, which key counts: a finger before a lock, a lock before the ghost, the later press before the earlier.
  That key gives the settings and the depth. So two keys may hold the same effect with different settings, and the
  cost is that of the effects, not of the keys.
- **An effect** is "on" and a depth from 0 to 1. The depth is the key's pressure for the player, the effect's usual
  depth for a lock, and a chosen ramp for the ghost. That is the whole interface between the ghost and the sound.
  Each effect was levelled on the bench: held, the break stays between -17 and -10 dB RMS (KILL and STOP aside).
- **The ghost reaches for keys by kind.** An effect belongs to one of three families (the GHOST page's ROLLS, WARPS
  and COLORS) or to none (BUILD, which is the player's), with a weight and a length to hold it. The ghost looks at
  what is on the keys now, so the dice are the same and the sound is the scene's.
- **KEEP** keeps a record of what was cut and which keys were on at each of the last thirty-two steps, and what a
  rule made of the step. SEQ makes the last sixteen the pattern; a slice played over it joins it, an effect pressed
  over it is heard and not kept.
- **The tape loop** always records the output into a ring. REC marks the last one, two or four bars as the loop; it
  is read back by the beat, not by a counter, so it cannot drift from the break whatever the tempo does. A layer is
  the output added into the ring for one pass.
- **RESET** puts every piece of state back: the settings, what is on the keys and their locks, KEEP, the ghost's
  dice, the filters' memories and every delay line.

## The firmware around it (`app/app.c`)

- **One table** (`app/pv_map.h`) lists every setting with its page and knob, every button with its press, held and
  long-hold jobs, every knob, every effect of the library with its three settings, and what the keys hold at the
  start. The firmware's labels, its dispatch, the engine's tables and the manual's tables all come from it. `tools/check_map.py` reads it at every build and fails when a rule of "one control, one job" is broken; it then
  breaks each rule on purpose in a copy and makes sure it would have noticed.
- **The audio interrupt** runs the engine and nothing else. The reverb goes to the second core only while there is
  sound in the room.
- **The keys are read in the 1 kHz timer interrupt** (`app_tick`), right after the key scan in that same interrupt,
  and sent to the engine from there. A slice or an effect key is in the engine's queue within a millisecond, whatever the
  main loop is doing. That matters twice on an FM-1: a strip of the screen takes milliseconds to reach the LCD, and
  while no USB cable is in the platform tries to start USB once a second, which holds the main loop for 25 ms (the
  FM-1 emulator showed it: 28 ms once a second). A firmware that reads its keys in the main loop is late by up to
  that much, once a second, on battery.
- **A scene** is sixty-eight numbers: the panel's twenty-three, four for each key (its effect and three settings)
  and the locks. SELECT with a key held writes the key's four together, with interrupts held off for those four
  stores, so the engine never meets an effect with another's settings. The sixteen scenes are 2,184 bytes of the
  3,840 the store has.
- **The main loop** reads the buttons and the knobs, then draws. The screen is drawn in strips, each only when what
  it shows has changed, and the panel is read again between strips.
- **What it measures of itself**, on the last line of the screen: how long a key waited for its block of audio, the
  load, the longest the buttons and knobs went unread (when over 40 ms), and blocks that took too long.

## The chip

JieLi AC791N: two pi32v2 cores at 360 MHz, a single-precision float unit, 1 MiB of flash, about 464 KB of memory.

| | |
|---|---|
| Audio blocks | 128 frames (2.9 ms), half fm1-base's usual. A key waits at most one block for its sound to start being made |
| Timer | the 1 kHz tick reads the keys and sends them to the engine: at most 1 ms from the scan to the queue, and nothing in the main loop can add to it |
| Second core | the reverb, when the room is not empty; a unit whose second core fails plays on with one |
| Keys | velocity and pressure from fm1-base's touch library: twenty keys are sensed, the eight leftmost black keys among them; the three black keys on the top row are switches, so the factory scenes put ECHO, VERB and REVERSE or KILL there |
| Flash | the bank is 729 KB and stays in the flash; with it the image needs the largest app area fm1-base gives, up to the panel calibration's place (`app_end = 0xDC000`: 880 KB) |
| Memory | 388 KB of the 475 KB are in use and 87 KB free; the engine keeps about 325 KB of it: the tape loop's ring, the echo and room lines, the heads' caches, and 60 KB of delay lines for the library (OCTAVE, UNISON, WOW and FM, FLANGE) |
| Load | on a desk computer the engine takes about 680 instructions a sample playing plainly; an effect adds from nothing (the repeaters) to about 210 (STRETCH), most of them 30 to 130; the eleven dearest locked at once with the ghost all in and the tape running come to about 1,900. One core of the FM-1 has about 8,160 cycles a sample. The FM-1's own figure is the CPU number on its screen |

Held back for later: the 396 MHz clock, and sound coming in over USB as something for the effect keys and the tape to
work on.

## What is proven, and how

| Claim | Proof |
|---|---|
| One job a control, nothing idle | `tools/check_map.py`, at every build, with its own self-test |
| The playhead is where the sound is | `test/test_engine.py`: the output is compared with the section read at the reported position, in 3 ms windows: every groove of every kit plain, then played by hand, and with the ghost all in. (Where the limiter flattens a loud kick's crest the comparison is with the flattened crest.) |
| The groove never loses its place | the same tests: after slices, effects and the ghost, the groove is where a plain run is |
| A section, a kit and the fill land on the next eighth note, in place | asked for in the middle of a step, each is there at the next one with no step lost and the bar's own step playing; a kit with fewer grooves takes its last; a tapped fill ends on the bar line, a held one on the bar line after the hand lets go, two fills take turns, and a section asked for meanwhile comes in at that bar line |
| A one-bar groove fills two bars | its second bar is its first again, and the playhead crosses the screen once in the two |
| The ghost stays in the kit | all in for 128 beats, every section it reads is one of the kit's own |
| No kit is louder than another | every groove through the engine: its loud parts lie within 2.4 dB of each other |
| RESET is complete | after anything, the next bars are the same samples as a fresh start |
| Every setting does something, and no two the same thing | each setting is moved by itself and the change in the sound measured; no two changes are alike |
| Every effect of the library works, at a level that fits the others | each of the thirty-eight is put on a key and held: the sound changes, stays finite and under the limiter, lies between -24 and -8 dB RMS (KILL and STOP aside), answers pressure where the manual says so, and the break is back after it; each of the eighty-three settings changes its effect's sound and no two of an effect's in the same way |
| A lock is a hold | a locked key gives the very samples of the same key held without pressure |
| The dice keep their promises | `test/dicetest.c`, twenty of them: the same answer to the same question, fair bits, lanes that do not follow each other, chance exact at its ends and within six sigma between, ranks a true ordering, a density that keeps exactly its count and restores exactly, variations that hold, a wanderer with no jumps |
| A part lock is exact, repeats, and clears | at 25, 50 and 75 % the effect sounds on exactly 2, 4 and 6 of every 8 beats and not between them; more lock only adds beats; each pattern plays twice at least, at DRIFT 0 it stays for good and at 100 none comes back; the same seed gives the same samples and another seed other beats; KEEP holds the pattern, also across an edge where the dice moved, and RESET restarts it; stopped it still comes and goes |
| The rules play what they say, come round, and can be kept | JAM, EUCLID and LIFE are written a second time in the test and the engine plays the same thing step for step; WALK keeps to its steps and range and is home every fourth bar; MARKOV at WILD 0 is the groove and never leaves a hole; CHAOS repeats every step at 0, every second at 30 and never at 100; the same dice give the same pattern; the sound is at the playhead in 99.8 % of the windows or more (the rest are a new start's first 3 ms) and within 1 dB of the groove; KEEP plays again what a held rule played, loops a locked rule's two bars and lets it go with FX; a part lock plays its rule on its beats only, from each beat's first step |
| What plays by chance is a pattern, PHRASE long, that DRIFT moves on | at DRIFT 0 the ghost's steps (the slice it cut to, the section, the keys it held) are the same every time its 2, 4, 8 or 16 bars come round, for 48 bars, and no shorter round is; at 50 every phrase is heard twice before the next and the changes come a part at a time; at 100 no two bars come back; JAM does the same with a phrase of 2, 4 and 8 bars |
| PATTERN names the dice | PATTERN 37 gives the same samples whatever PLAY rolled, the same as PLAY rolling 37, and not PATTERN 38's; RESET, and the next PLAY, start it from its first bar after DRIFT 100 has moved every part on |
| HUMAN changes how hard, never what | at 100 the ghost's cuts are the same ones at the same steps, 28 of 60 over 3 dB softer, no step louder; with no ghost the samples are the same as at 0 |
| The fill comes by itself where the FILL page says | at EVERY 4 BARS the fill takes exactly the last quarter, half or whole of every fourth bar; EVERY 2, 4, 8 and 16 each on its bar; CHANCE 0 never, 50 eight of sixteen, the same ones for the same dice; THEN goes A B C A or to another groove every time, and a fill by hand leaves the groove; a kit with no fill has the ghost all in for those steps alone; the sound is at the playhead through it |
| The scenes of 3.1 and 3.3 are kept | the bench grows packed rows of 68 and of 70 numbers in place (the keys' numbers move up, the new settings start as a fresh scene's); in the simulator a store written as 3.1 or as 3.3 wrote it starts with the scene, its keys' effects and settings and its locks as saved, and FX with SAVE brings this version's factory scenes back |
| A key takes any effect, and RESET brings the scene's back | a held key is given another effect mid-bar, then RESET: the next bars are the scene's own |
| The ghost plays what is on the keys | with other effects put on the keys the ghost uses every one it may, never BUILD, and none of a family whose knob is at 0 |
| The tape loop stays on the beat | measured over tempo changes |
| The keys' own queue does what the main loop's does | the same playing sent both ways gives the same samples; a burst from both in one block loses nothing |
| The firmware does what the table says | `app/tests/*.txt` in fm1-base's simulator: buttons, keys with velocity and pressure, knobs, K4's lock (the twist and the clicks), SELECT's swap, FX, scenes with their keys and locks, a restart |

In the FM-1 emulator (fm1-emu 0.5.1, the 3.1 package as built, an emulated 240 MHz): it starts from the larger app
area and plays; scene 1 with the ghost at 25 shows 11 % load and measures -15.6 dBFS with peaks at -4.7 and no gaps;
OCT+ goes round the Amen's A, B and C, and both buttons together give A; ARP tapped plays the fill to the bar line
and the groove is back, held it plays on; with ALGORITHM at NEON, the kit with no fill, ARP held is the ghost all in
(15 % load); scene 12, PUNK's one-bar D at 180 with the ghost at 85, shows 14 %. The effects are 3.0's code: there,
with STRETCH, OCTAVE, COMB, NOISE and VOWEL all locked, the load was 25 % and nothing clipped. The table below was
measured on 2.0; the plain groove and the ghost are the same code.

The 3.3 package as built, in the same emulator: it starts and plays (scene 1, -15.1 dBFS, peaks at -5.2, no gaps).
A key held and SELECT turned six clicks left of ROLL is JAM; with CHANCE at 100 and a twist of K4 it is locked, the
row of steps shows a cut at all sixteen, and the level's shape no longer comes back after one bar (0.19, the plain
groove 0.64) but does after four (0.93): the phrase. The load is 11 to 12 % with a rule held or locked and 16 % with
JAM, SWEEP, CRUSH, COMB, ECHO and VERB all locked. LIFE (START up) shows its steps in pieces, EUCLID at five over
eight its hits and its rests; FX frees the locks and RESET puts the key's own effect back.

The 3.4 package as built, in the same emulator: it starts and plays (7 % load stopped, 11 to 14 % playing with the
ghost turned up and the fill coming by itself). LFO twice is the DICE page with its tab's two pips. PLAY shows NEW
and the number rolled (1, 7 and 40 on three starts); a click of K1 to the right says PATTERN 1 KEPT. With DRIFT at 0
and PHRASE at 2 BARS the level's shape comes back after two bars (0.95) and after four (0.95), not after one
(0.70); with DRIFT at 100 it does not (0.43 after two bars, 0.46 after four). ARP held shows the FILL page; with
EVERY at 2 BARS and THEN at NEXT and no hand on ARP the fill came at the end of each two bars and the groove went
on to B and to C. FX held with SAVE held put scene 1 back as the factory has it.

### On the real FM-1

The 3.1 package as built, installed from the install page onto an FM-1 on 4 December 2026 (ten minutes from a Windows
PC whose MIDI goes blind for three minutes after each restart; the larger image starts). The FM-1 was then played
over USB with nobody at its panel: fm1-base's remote panel pressed its buttons and turned its knobs, its screen
reader's words were read back, and its own USB sound was recorded on the PC with MASTER half way (12.0 dB down,
added back below). `tools/hw_panel.js` does the playing and `tools/hw_an.py` the measuring, in the figures the bench
and the emulator are measured in. Nothing was judged by ear.

Scene 16 (the Amen's A, no ghost, 165 BPM), sixteen bars from half a bar in:

| | The engine on the bench | The FM-1 |
|---|---|---|
| Peak, level | -2.9, -12.8 dBFS | -3.0, -12.9 dBFS |
| Energy below 60 Hz, to 250 Hz, to 2 kHz, to 6 kHz, above | -17.7, -3.9, -4.8, -6.6, -15.5 dB | -17.7, -3.9, -4.8, -6.6, -15.5 dB |
| The middle of the spectrum; 95 % of the energy under | 1269 Hz; 5254 Hz | 1269 Hz; 5254 Hz |
| The side against the middle | -21.8 dB | -21.8 dB |
| Hits a bar; alike after 1, 2 and 4 bars | 10.5; 0.72, 0.95, 0.96 | 10.6; 0.72, 0.95, 0.96 |
| Two bars last | 2.9098 s | 2.9098 s |
| Clipped samples; silences of 2 ms or more | 0; none | 0; none |

What else it showed:

- **Sections, the fill, the kits.** While it played, OCT+ gave SECTION B and then C, both buttons A, ARP tapped and
  then held FILL, ALGORITHM the kits JUNGLE, PUNK, FUNK and NEON: each said by the screen reader as it was pressed.
  ARP held on NEON, the kit with no fill, brought the ghost in (the side rose 6 dB against the middle). Through all
  of it, 47 seconds, the sound never fell quiet for 5 ms and never clipped, and its level stayed between -12.9 and
  -14.7 dBFS.
- **The heavy case.** Scene 12 (PUNK's one-bar D at 180, the ghost at 85) with STRETCH, CRUSH, RING, ECHO and BUILD
  locked the panel's own way (the key held, KNOB 4 turned right; the reader said each LOCKED): seventeen seconds
  with no silence of 5 ms, peaks at -1.9 dBFS, nothing clipped. Before the echo was locked the ghost's own chops
  left six gaps of 7 to 39 ms within half a second, as they do on the bench. FX let every lock go and HOME held
  brought the scene back.
- **The framework's readout** after all of it: no crash recorded, the 10 kHz timer's longest gap 102 microseconds,
  none late.

Not measured then: the load (the CPU figure was on the screen only), and the time from a finger to the sound (a
remote press makes no click to time it by).

### The load on a real FM-1 (4.2.1, 13 Dec)

The readout (`F0 7D 4C 47 F7`) now times every audio block of 128 frames (2,901 us at 44,117.647 Hz) and says where
the longest one's time went. A test tool on the PC played all sixteen scenes one after the other with MASTER at 0
(nothing heard, nothing saved), the jack empty so the speaker's voice ran, and read it every 5 seconds (HERO's two
scenes every 2.5):

| | 4.2.1 before the fix (fm1-base a62027d) | 4.2.1 |
|---|---|---|
| Stopped: longest block, average | 650 us, 570 us (20 %) | 685 us, 561 us (19 %) |
| Playing: average over a window | 33 to 44 % | 30 to 39 % |
| Playing: longest block in a window | 1,277 to 4,801 us | 1,269 to 1,951 us (67 %) |
| Blocks late (over 90 % of their time) | 6 and 7 in two runs, all on HERO | 0 |

The longest blocks are the heads (the three readers of the sections, 0.7 to 1.3 ms), then the colours (0.13 to 0.3
ms), the engine's end (0.13), the speaker's voice and the output (0.17), and the rest under 0.1 ms each; the second
core takes the room. The late blocks before the fix were each 16 to 33 pieces of ADPCM decoded in one block, at the
end of a HERO bar: its sections are 33 pieces long, and a piece's place in a head's store was its number's last three
bits, so the last and the first shared one and a head reading across the loop's end decoded both for every sample
(see `hd_miss` in the engine). The framework's 10 kHz timer stayed within 102 us all along, none late, and nothing
crashed.

### Beside CHOPPAH

Both firmwares as they are handed out (CHOPPAH 1.6, PIKOVIBE 2.0), each in the same emulator at 240 MHz with MASTER
where the emulator leaves it, each playing its own Amen at 170 BPM: sixteen bars plain, sixteen with its generator
half up, sixteen with it all the way (CHOPPAH's CMPLX, PIKOVIBE's GHOST). `tools/emu_tap.js` takes the sound on its
way out of the page and measures it; nothing was judged by ear. The method checks itself: PIKOVIBE's plain break
measured through the emulator gives the bench's figures (`tools/compare.py`) to a tenth of a dB in every band, the
level and the peak both 2.3 dB lower (a plain gain: where the emulator leaves MASTER).

| | CHOPPAH, plain | half | all | PIKOVIBE, plain | half | all |
|---|---|---|---|---|---|---|
| Level, dBFS | -18.9 | -19.2 | -18.7 | -15.1 | -15.3 | -14.7 |
| Peak, dBFS | -3.3 | -3.3 | -3.3 | -5.2 | -5.0 | -3.6 |
| Peak over level, dB | 15.6 | 15.9 | 15.4 | 9.9 | 10.3 | 11.1 |
| Side against the middle, dB | -161 (mono) | -161 | -161 | -21.7 | -17.4 | -16.0 |
| Energy under 60 Hz, dB | -20.1 | -20.3 | -20.9 | -18.0 | -16.2 | -15.8 |
| 60 to 250 Hz | -3.8 | -4.3 | -3.9 | -4.0 | -4.0 | -3.9 |
| 250 Hz to 2 kHz | -3.8 | -3.5 | -3.7 | -4.7 | -4.6 | -4.3 |
| 2 to 6 kHz | -9.6 | -8.9 | -9.4 | -6.7 | -7.0 | -7.8 |
| above 6 kHz | -14.1 | -13.6 | -14.0 | -15.0 | -15.2 | -15.2 |
| 95 % of the energy lies under, Hz | 5233 | 5728 | 5286 | 5416 | 5243 | 5179 |
| Drum hits a bar | 10.3 | 10.4 | 10.0 | 10.7 | 11.8 | 12.2 |
| The level's shape, alike two bars later (1: it repeats) | 0.71 | 0.55 | 0.48 | 0.94 | 0.57 | 0.15 |

What it says:

- **Tone:** the same balance to about a dB from 60 Hz to 2 kHz. PIKOVIBE has 2 dB more under 60 Hz, about 3 dB more
  from 2 to 6 kHz and a dB less above. Both stop near 5.3 kHz, as both play 22 kHz recordings.
- **Level:** at the same MASTER, PIKOVIBE is 3.8 dB louder with peaks 1.9 dB lower. Neither clips.
- **The hits are flatter:** 9.9 dB of peak over level against 15.6. Part is the recording (Cyberworm's Amen is 13.6 as
  it lies in the bank; CHOPPAH's is the record), part is DRIVE, which starts at 20: at 0 the bench gives 12.0. It is
  a choice and a knob, and the one figure here that ears should settle.
- **Width:** CHOPPAH is mono to the last bit; PIKOVIBE is stereo, wider as the ghost plays more.
- **How much happens:** CHOPPAH's generator rearranges the break: as many hits, bars less alike. The ghost reaches
  further both ways: at 0 the break is the break (0.94), all the way up almost nothing comes back (0.15) and there
  are more hits a bar (the rolls).
- **What it costs:** while they played, the emulator ran CHOPPAH about 4.7 times as fast as an FM-1 and PIKOVIBE
  about 2.2 times (its status line, a reading each): about twice the work, for the float engine, stereo and the
  room. PIKOVIBE's own meter read 13 % then.

Not measured: a Pikocore XL (no recording of one was at hand), and what either feels like under the fingers.

Still waiting for hands on a real FM-1: the CPU figure on its screen with several effects locked, the key-to-sound
time, the feel of the pressure, and ears.

## Back to the VIBE

The engine goes over whole. What differs:

| Part | Here | On the VIBE |
|---|---|---|
| Kits | carried in the flash, prepared on a computer (`tools/prep_bank.py`: a kit's grooves and fill, loudness, hits, kick / snare / hat) | loaded from the host as WAV (the challenge allows no samples in a firmware), so that preparation has to run inside the firmware when a file arrives, and a kit is the files that arrive together (A, B, C, D, FILL); the heads then read PCM and need no cache |
| Keys | sixteen white, eleven black, pressure on eight | the same notes this edition takes over MIDI (36 to 51 the slices, 60 to 70 the effect keys), which is how an FM-1 under VIBE FM Link plays it; pressure from aftertouch where it is sent, the effect's usual depth where it is not |
| The library | `PV_FX` and `PV_FXP` in `pv_map.h`, the engine's `fx_on`, `fx_x` and `fx_p` | the same tables and the same engine; hold a key, three knobs, a lock and a picker go to whatever the VIBE has four knobs and an encoder for. The same slot idea (an effect, three settings, a lock, SELECT to swap) fits FMLOOP's and FINGERPAINT's punch-in keys: the table and `colours()` have nothing of the break in them |
| Pages and knobs | five buttons, K1 to K4 | the VIBE's page control with the same table of settings |
| Buttons | `PV_BUTTONS` | a table of the VIBE's own controls, held to the same check |
| Second core | the reverb | one thread: `pv_verb` called in line |
| Tape loop | 120,000 bytes, 8 bits | more memory: longer, 16 bits |
| Screen | 240 x 240, in strips | the VIBE's display, and the FM-1's Link screen for the knobs |
| Decays | the engine's own maths | the same: it does not use the SDK's `vd_exp2`, which cannot make a long decay |
