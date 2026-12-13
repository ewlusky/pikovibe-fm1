# PIKOVIBE for the FM-1

A break machine that you play together with a ghost. It runs inside the FM-1, on its own chip, with no computer.

It holds nine drum kits. A kit is one set of drums at one tempo with two to four grooves, A to D (a verse, a chorus,
a bridge), and most have a recorded fill. OCT+ and OCT- step through the kit's grooves and ARP plays its fill; each
lands on the next eighth note at the same place in the bar, so the beat never breaks.

The groove that plays is cut into sixteen slices across the white keys. The black keys are eleven effect keys. Each
holds one of a library of thirty-eight punch-in effects, for as long as you hold it, and eight of them listen to how hard you lean
on the key. Hold a key and the knobs are that key's own: K1 to K3 shape its effect, K4 locks it on with a twist to
the right and lets it go with a twist to the left (or, a click at a time, locks it part of the way, so that it comes
and goes with the beats as the dice fall), and SELECT gives the key another effect. One knob brings in the
ghost: a second, invisible player who presses those same slices and effect keys for you, in time, in the tape-glitch
manner of the Erica Synths Pikocore XL. Every press it makes shows on the key lights. A line on the screen follows the
place the sound is really read from, so rolls, reverses, brakes and scratches all show. One button keeps what just
happened going round, one grabs it to tape, and one puts everything back.

This is version 4.2.1 (the change list is at the end): the cymbals' air rebuilt over every part kept at a low rate, a
voice of its own for the FM-1's built-in speaker, stereo by the kind of each slice on headphones, kits matched in loudness, and each part's rate and coding chosen by ear. Since 4.0, every effect has three settings, and each one changes the
sound so that it is heard (a test turns every one of the 114 and listens); the long holds have jobs of their own:
PLAIN (FX), KEEP four and eight bars (SEQ) and SYNC (SEL), so the FM-1 follows a MIDI clock; and while an effect
sounds, a little picture of it moves in the header in time with the music. The bank has nine kits. Version 3.0 brought the library of thirty-two effects (after the Pocket Operators' punch-in
effects and the effects DJ mixers and DJ software share), any of them on any key, each key with settings and a lock
of its own. 3.1 turned its ten breaks into six kits with sections: the same drums in a main groove, a B, a C and a
fill, to move between as a song does. The two buttons that were the pitch are the section now; a BEND key with its
lock on is the transpose. 3.2 adds the part lock, the first thing here that plays by chance and is not the ghost: a
key locked at 25, 50 or 75 % has its effect for that share of the beats, on beats picked by dice that repeat before
they change (`app/db_dice.h`, the dice of dicebox, the library of chance FMLOOP and FINGERPAINT share). 3.3 adds six effects that play by a rule
of their own, the RULE kind at the end of the library: JAM cuts the kit's other grooves in, WALK lets the groove
wander off and come home, MARKOV plays it again by its own habits, EUCLID spreads its kicks and snares evenly, LIFE
grows ratchets that live and die, and CHAOS is one knob from a tight loop to no pattern at all. They roll the same
dice, so what they play comes round again, and the row of steps on the screen shows where they acted. 3.4 gives
the dice a page of their own (LFO twice): what the ghost, the rules and the part locks play is a PATTERN with a
number, PHRASE long, that moves on as fast as DRIFT says, from never to always, and HUMAN plays its hits as a hand
would. And the fill can come by itself (hold ARP: EVERY so many bars, CHANCE, SIZE, and THEN the next groove), so
a kit left alone plays on as a song. 3.5 has new kits, nine of them: the breaks off the records (Think, Apache,
Scorpio, The Champ, the Funky Drummer), a jazz-hop band and a fast live kit beside the Amen and the funk kit. 3.6 is the bank for the release: seven kits, and all but THINK
have four grooves, A to D, and a fill the band plays into: the Amen, Think and Scorpio off the records, a chip song
over a live break (HERO), RJPasin's guitars over a rolling break (RJPASIN), a late-night jazz bump on vinyl (BUMP) and a
game tune over a jungle break (FATED). The bank after 3.6 has nine: a jazz break with RJPasin's guitar at 125
(KENSHIN) and the Apache break with its bongos at 116 (APACHE) fill the gap between the funk records and the fast kits;
HERO and BUMP move through chords from groove to groove, a near copy is gone from SCORPIO, and each part is kept at the
rate its own sound needs. It is built on [fm1-base](https://github.com/charlesvestal/fm1-base), in floating point and
in stereo, with recorded drums.

## Install

Open **https://evanlusky.com/fm1/native/** in a browser that speaks Web MIDI (Chrome or Edge on a computer, the
MIDIWeb app on an iPhone), plug the FM-1 in by USB and press Install under PIKOVIBE. The page restarts the FM-1 into
its update mode and writes the package; the FM-1 comes back as PIKOVIBE. Any other FM-1 firmware goes back on the same
way.

The kits take most of the FM-1's flash (the megabyte holds 729 KB of drums), so PIKOVIBE's code reaches further up
than most firmwares'. Installing it writes over what another firmware saved in that part of the flash on the same
FM-1, a song FMLOOP kept, for one. The panel calibration is kept. Scenes saved with 3.0 are replaced by 3.1's
factory scenes, because a scene now names a kit and a section.

## In a minute

1. **PLAY.** The kit's groove A runs. At first the ghost only touches it now and then.
2. **A white key** plays its slice at once, louder the harder you hit it. Hold it and it repeats; hold several and
   they take turns. Let go and the groove is where it would have been: you never lose the beat.
3. **A black key** is an effect for as long as it is down. The first eight read pressure: lean on ROLL and it rolls
   faster, on BEND and the tape sinks deeper.
4. **Hold a black key and turn K1, K2 or K3**: the screen names the effect and the knobs are its settings. The key
   keeps them.
5. **Hold a black key and twist K4 to the right**: the effect is locked on and you can let go. The key's light stays
   at half and its box on the screen turns amber. Hold the key and twist K4 to the left to let it go, or tap **FX**
   and every locked key lets go at once.
   **Turn K4 one click at a time instead** and the lock goes OFF, 25%, 50%, 75%, ON. In between, the effect comes
   and goes by itself: it is there for two, four or six of every eight beats, on beats the dice picked. The key's
   light blinks the pattern, its box on the screen fills on those beats, and under K4 eight pips show them. The
   pattern plays twice at least, and DRIFT (step 13) says how long it stays after that. Like it? Tap **SEQ** (KEEP)
   and it stays. Had enough? FX. Stop and **PLAY** rolls new dice; hold **HOME** and the locks are the scene's
   again, as saved.
6. **Hold a black key and turn SELECT**: the key takes the next effect of the library, thirty-eight of them in eight
   kinds (CUT, TAPE, FILTER, DIRT, MOTION, LEVEL, SPACE, RULE). One effect can sit on two keys with different
   settings: a ROLL in sixteenths beside a ROLL in triplets. The six rules are the last ones, so one turn of SELECT
   to the left from ROLL is CHAOS and six are JAM.
7. **K1 on the first page is GHOST.** Turn it up and the ghost plays more: cuts, and whatever is on the black keys.
   At 0 the groove is plain. **Hold FX** for PLAIN at any time: the ghost goes quiet and KEEP lets go, and every
   knob stays where you put it (hold FX again, or turn GHOST, and the ghost is back). Holding **HOME** is the other
   way back: the whole scene as it was saved.
8. **OCT+ is the kit's next groove**: B, then C and D where the kit has them, then round to A. **OCT-** is the one
   before, and both together are A. The change comes on the next eighth note at the same place in the bar, so it
   works in the middle of a bar too. The two buttons' lights say which groove plays: neither for A, OCT+ for B, OCT-
   for C, both for D.
9. **ARP is FILL.** Tap it and the kit's fill plays from the next eighth note to the bar line, then the groove is
   back. Hold it and the fill plays on, bar after bar. Tap ARP and then OCT+, and the fill leads into the next
   groove. A kit with no fill (THINK) has the ghost go all in for as long as ARP is held (a quick tap: for the next
   eighth note).
   **While ARP is held the four knobs are the fill's own page.** Turn K1 (EVERY) and the fill comes by itself at the
   end of every 2, 4, 8 or 16 bars. K2 (CHANCE) is how often it really does, K3 (SIZE) how much of that bar it takes,
   and K4 (THEN) what follows it: the same groove, the kit's next one, or any other. EVERY 8 BARS with THEN at NEXT
   is a song that walks through the kit's grooves by itself. EVERY back at OFF and it is yours alone again.
10. **SEQ is KEEP**: the last two bars of cuts and keys, the ghost's and yours, go round and round. A slice you
    play over them joins in; an effect you press over them is heard and not kept, so the loop stays as it was. SEQ
    again sets it free.
11. **REC** grabs the bars you just heard as a tape loop that keeps running in time. REC again adds a layer. Hold REC
    and the loop is wiped. Turn ALGORITHM and play another kit over your own loop.
12. **Hold HOME** and everything is back as the scene was saved: each key's effect, settings and lock, KEEP let go,
    the ghost and every echo cleared, the bar starting again. **Hold SAVE** and the scene is what you have now.
13. **LFO a second time is the DICE page.** What plays by chance here (the ghost, the six rules, the part locks) is
    not noise: it is a pattern, and this page is its four knobs.
    - **PHRASE** (K3) is how long the pattern is before it comes round: 2, 4, 8 or 16 bars.
    - **DRIFT** (K2) is how fast it moves on. At 0 it never changes: the ghost is a sequence the dice wrote once. In
      between, every so often two bars of the phrase are rolled again, and you hear the new version twice at least
      before the next change. At 100 nothing ever comes back.
    - **PATTERN** (K1) says which dice. At NEW every PLAY rolls one of ninety-nine, and the small number beside NEW
      says which one is playing. Like it? One click of K1 to the right and it is that number from now on, the same at
      every PLAY and after every power-up once the scene is saved. Any other number is another pattern to try.
    - **HUMAN** (K4) plays the ghost's and the rules' hits as a hand would: softer and duller on some steps, hardly
      at all on the beat, by a pattern that comes round with the phrase. The groove itself is not touched.
    Hold **HOME** and the pattern starts again from its first bar, whatever DRIFT has done to it since.

SELECT by itself is the tempo (or tap SEL), ALGORITHM picks the kit, PRESETS picks one of sixteen scenes, each with
its own set of effects on the keys.

## The screen

From the top: the name, or what you just did, with the tempo and a square that blinks on the beat. While an effect
sounds, the name gives way to a little picture of it, moving with the music, and its name: CUT effects stack the
slice's copies and light the one that plays, TAPE effects turn two reels with the sound's own playhead (so STOP winds
them down and REVERSE and SCRATCH turn them back), a FILTER moves its curve, DIRT bends a wave, MOTION lays waves over
each other, LEVEL pumps, pans, chops or hisses, SPACE throws copies or rooms, and a RULE lights its cells. The fill
is two sticks on a drum, and when a scene lands a light runs across the groove. Then the groove's
outline in its sixteen slices. **The white line is where the sound is read from at this instant**, and the thin grey
one is where the groove is underneath; when they part, something is bending time. The slice that sounds is lit: white
when your key plays it, pink when the ghost cut to it. Under it, the sixteen steps of the two bars: which one is now,
and what happened at each (pink the ghost, white you, green while KEEP is on; where a rule acted, an amber pip for
another slice, a thin line for a step it let go by, a box in two, three or four pieces for a step it played that many
times). Then the eleven black keys, each with
three letters for the effect it holds: white under your finger, pink under the ghost's, amber when locked (a part
lock is an amber frame that fills on its beats), with a bar for the pressure. Then the pages and the four knobs of
the page shown (the LFO button has two pages: its tab reads GHOST or DICE, and the two pips beside the name show
which; while ARP is held the line reads FILL and the knobs are the fill's). While a black key is held that line names
the key's effect and says what it does, and the four knobs
under it are the key's: its three settings, and LOCK (for a part lock, eight pips: the beats its effect is there for,
the tall one the beat it is at). Then the
tape loop, and at the foot the kit, the letters of its grooves with the one that plays lit (FILL in pink while a fill
plays), the scene and a hint for the way back.

The last line is the hint's. Figures of the machine itself show there only when they are news, in red: **CPU** when
the load passes 85 percent, **LAG** when the buttons and knobs went unread for 40 ms or more, and **OVER** counting
blocks that took too long; none should show. (A key press reaches the sound within one block and the wait for it,
about 3 ms: the keys are read a thousand times a second by a timer of their own, so the screen can never make one
late.)

## Every control

Each setting is on one control and each control has one job on a page. The tables below are made from the same file
the firmware is built from (`app/pv_map.h`), and the build fails when a setting is on two controls, a button is
idle, an effect or one of its settings is read by nothing, or this page no longer matches.

<!-- map:begin (made by tools/check_map.py from app/pv_map.h: change that file, then run check_map.py --write) -->

### Buttons

| Button | What it does |
|---|---|
| PLAY | Start and stop. Every start rolls new dice, unless the DICE page's PATTERN names one |
| REC | Tape: grab the last bars as a loop. Again: add a layer, again: the layer is done. Hold: wipe the loop |
| SEL | Tap tempo. Hold: SYNC on or off. On (as it starts), a MIDI clock that comes in sets the tempo and keeps the bars in line, and its START and STOP start and stop |
| SEQ | KEEP: the last two bars of cuts and keys, the ghost's and yours, go round and round. Again: free. Hold: KEEP four bars, hold again eight, then two: the bars up to the press |
| ARP | FILL: the kit's fill, from the next eighth note to the bar line; held on, it plays on. A kit with no fill: the ghost goes all in instead. While it is held the knobs are the FILL page: the fill that comes by itself |
| FX | Every lock lets go, the part locks too. Hold: PLAIN, the bare break: the ghost goes quiet and KEEP lets go, and every knob stays where it is. Hold again, or turn GHOST: the ghost is back |
| HOME | PLAY page. Hold: RESET, back to the scene as saved: the keys' effects and locks, KEEP let go, the ghost and every tail cleared, the bar starts again |
| LFO | GHOST page. Again: the DICE page |
| ENV | FEEL page |
| EDIT | SLICE page |
| GLO | TAPE page |
| SAVE | Hold: save the scene, with what is on the keys (the sound stops for a moment while the flash is written). Hold it with FX held too: the sixteen factory scenes are back as this version has them, and what was saved is gone |
| OCT- | SECTION: the kit's groove before this one, round to the last. With OCT+: back to A |
| OCT+ | SECTION: the kit's next groove, round to A. With OCT-: back to A |

### Knobs and keys

| Control | What it does |
|---|---|
| SELECT | TEMPO. With a black key held: the effect on that key, through the whole library |
| ALGORITHM | KIT: a change lands on the next eighth note |
| PRESETS | SCENE 1 to 16: loads on the next bar, at once when stopped |
| K1 | the first setting of the page shown, or of the key held |
| K2 | the second |
| K3 | the third |
| K4 | the fourth setting of the page shown. With a black key held: its lock. A twist to the right locks the effect on, a twist to the left lets it go. A click at a time it goes OFF, 25%, 50%, 75%, ON: between the ends the effect is on for that share of the beats, two, four or six of every eight, on beats the dice pick. More lock adds beats to the ones already there. The pattern is two bars, and DRIFT (DICE page) says how often the dice pick again. KEEP holds the pattern; PLAY rolls new dice |
| White keys (16) | Play slice 1 to 16 at once. Hold to repeat it, hold several to cycle them. Let go: the groove carries on where it would have been |
| Black keys (11) | The effects, for as long as they are held; the first eight answer pressure. Hold one: K1 to K3 shape it, K4 locks it (all the way, or part of the way), SELECT gives the key another effect |
| MASTER | Volume |

### Pages (K1 to K4)

**PLAY** (HOME)

| Knob | Setting | Range | Starts at | What it does |
|---|---|---|---|---|
| K1 | GHOST | 0 to 100 | 25 | how much the ghost plays the slices and the black keys for you |
| K2 | DJ FILTER | -50 to +50 | 0 | left: low-pass, middle: off, right: high-pass |
| K3 | DRIVE | 0 to 100 | 20 | clean, then saturated, then folded |
| K4 | GATE | 5 to 100 | 100 | how much of each slice sounds |

**GHOST** (LFO)

| Knob | Setting | Range | Starts at | What it does |
|---|---|---|---|---|
| K1 | CUTS | 0 to 100 | 60 | how often the ghost jumps to another slice |
| K2 | ROLLS | 0 to 100 | 50 | how often it reaches for the keys that repeat and rearrange: roll, bounce, triplet, shuffle, half, and the rules (jam, walk, markov, euclid, life, chaos) |
| K3 | WARPS | 0 to 100 | 35 | how often it reaches for the keys that move the tape: bend, stop, scratch, stretch, reverse |
| K4 | COLORS | 0 to 100 | 35 | how often it reaches for the keys that colour the sound: filters, dirt, motion, level, space |

**FEEL** (ENV)

| Knob | Setting | Range | Starts at | What it does |
|---|---|---|---|---|
| K1 | SWING | 0 to 100 | 0 | pushes every second eighth note late |
| K2 | AGE | 0 to 100 | 10 | tape wow, hiss and dullness |
| K3 | WIDTH | 0 to 100 | 50 | how far the slices spread across the stereo field |
| K4 | TOUCH | OFF, LIGHT, NORMAL, FIRM | NORMAL | how the keys answer velocity and pressure |

**SLICE** (EDIT)

| Knob | Setting | Range | Starts at | What it does |
|---|---|---|---|---|
| K1 | START | 1 to 16 | 1 | which slice is step 1 |
| K2 | LENGTH | 1 to 16 | 16 | how many steps the groove loops over |
| K3 | SNAP | 0 to 100 | 100 | slices start on the even grid (0) or on the drum hits (100) |
| K4 | TIME | TAPE, GRAIN | TAPE | TAPE: pitch follows tempo. GRAIN: pitch stays |

**TAPE** (GLO)

| Knob | Setting | Range | Starts at | What it does |
|---|---|---|---|---|
| K1 | BARS | 1, 2, 4 | 2 | how many bars REC grabs |
| K2 | LEVEL | 0 to 100 | 80 | the tape loop's volume |
| K3 | SPEED | HALF, NORMAL, DOUBLE, REVERSE | NORMAL | the tape loop's speed |
| K4 | FADE | 0 to 100 | 0 | how much the old layers fade when a new one is added |

**DICE** (LFO again)

| Knob | Setting | Range | Starts at | What it does |
|---|---|---|---|---|
| K1 | PATTERN | NEW to 99 | NEW | which dice everything that plays by chance uses. NEW (0): every PLAY rolls one of the ninety-nine. 1 to 99: that one, the same every time. From NEW, one click to the right takes the one that plays now |
| K2 | DRIFT | 0 to 100 | 25 | how fast what the dice made moves on. 0: it stays as it is. Higher: now and then two bars of the phrase are rolled again, and heard twice before the next. 100: nothing comes back |
| K3 | PHRASE | 2 BARS, 4 BARS, 8 BARS, 16 BARS | 4 BARS | how long the ghost's and the rules' pattern is before it comes round |
| K4 | HUMAN | 0 to 100 | 0 | the ghost's and the rules' hits softer and duller on some steps, as a drummer's ghost notes, by a pattern that comes round with the phrase |

**FILL** (ARP held)

| Knob | Setting | Range | Starts at | What it does |
|---|---|---|---|---|
| K1 | EVERY | OFF, 2 BARS, 4 BARS, 8 BARS, 16 BARS | OFF | the fill comes by itself, at the end of every so many bars |
| K2 | CHANCE | 0 to 100 | 100 | how often it does come when its bar is there |
| K3 | SIZE | 1/4, 1/2, 1 BAR | 1/2 | how much of that bar the fill takes: its last quarter, its second half, all of it |
| K4 | THEN | STAY, NEXT, ANY | STAY | after a fill that came by itself: the same groove, the kit's next one, or any other of its grooves |

### The top row

| Setting | Control | Range | Starts at | What it does |
|---|---|---|---|---|
| TEMPO | SELECT | 60 to 300 | 165 | beats a minute |
| KIT | ALGORITHM | the kits | the first | which kit plays: one set of drums, its grooves and its fill; a change lands on the next eighth note, with no gap |
| SECTION | OCT- and OCT+ | A, B, C, D | A | which of the kit's grooves plays (a kit has two to four); a change lands on the next eighth note, in place |

### The effects (SELECT's order)

Any of them can sit on any black key. K1 to K3 are the effect's own settings while its key is held; K4 is the key's lock (a quick twist: on or off; click by click: 25%, 50%, 75%, where the effect comes and goes). The last column is the GHOST page's knob that decides how often the ghost reaches for a key with that effect.

| Effect | Kind | What it does | Pressing harder | Its knobs while the key is held | Ghost |
|---|---|---|---|---|---|
| ROLL | CUT | The slice that sounds repeats. The repeats keep to the bar's grid, so 3/16 or a triplet rate lands back on the one. | faster | K1 **RATE** (1/2, 3/8, 1/4, 3/16, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T, 1/64, 1/64T, 1/128, starts at 1/16): how often it repeats; pressure makes it faster<br>K2 **BEND** (-50 to +50, starts at 0): each repeat lower (left) or higher (right)<br>K3 **RAMP** (-50 to +50, starts at 0): the repeats fade away (left) or swell up from quiet (right), slower further out: up to two bars | ROLLS |
| BOUNCE | CUT | Repeats like a bouncing ball. They speed up over the first half of OVER and slow down over the second, quieter in the middle, as the Pocket Operator's bouncing ball. | (no change) | K1 **OVER** (1/2, 1 BAR, 2 BARS, starts at 1 BAR): it speeds up over the first half of this and slows down over the second<br>K2 **TOP** (1/16, 1/32, 1/64, 1/128, starts at 1/64): the fastest it gets<br>K3 **BEND** (-50 to +50, starts at 0): the pitch falls (left) or climbs (right) with the speed | ROLLS |
| BUILD | CUT | A riser: repeats double, the lows drain. Quarters, eighths, sixteenths, thirty-seconds over OVER while a high-pass climbs. Let go on the one. The ghost leaves this one to you. | (no change) | K1 **OVER** (1 BAR, 2 BARS, 4 BARS, 8 BARS, starts at 2 BARS): how long the build takes to reach the top<br>K2 **LIFT** (0 to 100, starts at 70): how far the lows drain away on the way up<br>K3 **RISE** (0 to 100, starts at 30): how far the pitch climbs | never |
| TRIPLET | CUT | The beat in triplets. Three of every four sixteenths, evenly spaced across the beat (the Pocket Operator's 6/8). | (no change) | K1 **PICK** (1 2 3, 1 2 4, 1 3 4, 2 3 4, starts at 1 2 3): which three of a beat's four sixteenths play<br>K2 **GRID** (1/8T, 1/16T, 1/4T, starts at 1/8T): three a beat, six a beat, or three across two beats<br>K3 **ACCENT** (0 to 100, starts at 30): the first of every three loud, the other two softer, down to ghost notes | ROLLS |
| SHUFFLE | CUT | The steps trade places. A pattern, not noise: DICE and the step decide, so the same number is always the same shuffle. | more of them | K1 **SIZE** (1/8, 1/4, 1/2, starts at 1/8): the pieces that trade places: an eighth, a beat or half a bar<br>K2 **REACH** (BEAT, BAR, ANY, starts at BAR): how far away a step's stand-in comes from<br>K3 **DICE** (1 to 16, starts at 1): which shuffle: a number is always the same one | ROLLS |
| HALF | CUT | The groove slowed down: half time. The groove at half speed (or SPEED's); at the start of every window it catches up with the bar. GRAIN keeps the pitch where it was. | (no change) | K1 **WINDOW** (1/4, 1/2, 1 BAR, starts at 1/2): the first half of every window is what plays<br>K2 **SPEED** (1/2, 2/3, 3/4, 1/4, starts at 1/2): how slow: half (an octave down), two thirds (a fifth), three quarters (a fourth) or a quarter<br>K3 **PITCH** (TAPE, GRAIN, starts at TAPE): the pitch falls with the tape, or grains keep it where it was | ROLLS |
| BEND | TAPE | The pitch falls or climbs, in time. The tape's speed, so the groove still lands on the beat. At GLIDE 0 with its lock on it is a transpose. | further | K1 **DEPTH** (-24 to +24, starts at -12): how many semitones the tape falls (left) or climbs (right) at full pressure<br>K2 **GLIDE** (0 to 100, starts at 30): how slowly it gets there<br>K3 **CYCLE** (HOLD, 1 BAR, 1/2, 1/4, 1/8, starts at HOLD): stays bent, or dives from the pitch to DEPTH again every bar, half bar, beat or eighth | WARPS |
| STOP | TAPE | Tape brake; lets go with a spin-up. | a harder brake | K1 **BRAKE** (0 to 100, starts at 40): how long the tape takes to stop; pressure brakes harder<br>K2 **SPIN-UP** (0 to 100, starts at 20): how long it takes to come back<br>K3 **THEN** (STAY, REWIND, AGAIN, starts at STAY): once stopped: silence, the record spun back, or up to speed and braked again | WARPS |
| SCRATCH | TAPE | The record is pushed and pulled. | faster | K1 **RATE** (1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, starts at 1/8): one push and pull lasts this long; pressure makes it faster<br>K2 **REACH** (0 to 100, starts at 50): how far the record moves<br>K3 **EDGE** (0 to 100, starts at 0): smooth, or chopped as with a crossfader | WARPS |
| STRETCH | TAPE | Grainy slow motion, down to a freeze. | slower | K1 **AMOUNT** (0 to 100, starts at 50): how slow; full pressure freezes<br>K2 **GRAIN** (0 to 100, starts at 40): the grains' size<br>K3 **SPRAY** (0 to 100, starts at 10): how far the grains scatter | WARPS |
| REVERSE | TAPE | Plays backwards, in time. Each eighth backwards, or a whole beat, half bar or bar mirrored (LENGTH), still landing on the beat. ODDS leaves some pieces the right way round: the dice pick which, the same each time round. | (no change) | K1 **LENGTH** (1/8, 1/4, 1/2, 1 BAR, starts at 1/8): what plays backwards: each eighth, or a whole beat, half bar or bar mirrored<br>K2 **SWELL** (0 to 100, starts at 0): each backwards piece fades in from nothing, as a reversed cymbal<br>K3 **ODDS** (10 to 100, starts at 100): how many of the pieces play backwards; the dice pick which, the same each time round | WARPS |
| SWEEP | FILTER | A filter sweep: low, high, band, notch. With TIME it sweeps by itself over that long each time the key goes down. | further | K1 **TYPE** (LOW, HIGH, BAND, NOTCH, starts at LOW): a low-pass that closes, a high-pass that opens, a band or a notch that climbs<br>K2 **PEAK** (0 to 100, starts at 60): the resonance<br>K3 **TIME** (NOW, 1/4, 1/2, 1 BAR, 2 BARS, 4 BARS, starts at NOW): how long the sweep takes by itself. NOW: as fast as the key | COLORS |
| WAH | FILTER | A filter that swings in time. Or climbs, jumps from place to place, or opens with every drum hit (an envelope filter). | deeper | K1 **RATE** (2 BARS, 1 BAR, 1/2, 1/4, 1/8, 1/8T, 1/16, starts at 1/4): one swing there and back lasts this long<br>K2 **SHAPE** (SWING, CLIMB, JUMP, DRUMS, starts at SWING): there and back, a climb, a new place every time, or opened by each drum hit<br>K3 **PEAK** (0 to 100, starts at 55): the resonance | COLORS |
| VOWEL | FILTER | A mouth: the beat says A, E, I, O, U. | more of it | K1 **VOWEL** (0 to 100, starts at 20): A, E, I, O, U and everything between<br>K2 **TALK** (STILL, 2 BARS, 1 BAR, 1/2, 1/4, 1/8, starts at STILL): the mouth moves in time, from VOWEL on<br>K3 **PEAK** (0 to 100, starts at 60): how sharp the vowel is | COLORS |
| KILL | FILTER | Lows, mids, highs or all of it drops out. A kill switch: echoes and the room ring on through the gap. FLICK throws it in and out in time, as a DJ does on the EQ. | (no change) | K1 **BAND** (LOWS, MIDS, ALL, HIGHS, starts at ALL): what drops out<br>K2 **FADE** (0 to 100, starts at 10): how slowly it goes and comes back<br>K3 **FLICK** (HOLD, 1/4, 1/8, 1/16, starts at HOLD): held out, or flicked out and back in time | COLORS |
| RADIO | FILTER | A small speaker, with grit. | narrower | K1 **TUNE** (0 to 100, starts at 50): where the band sits, low to high<br>K2 **NARROW** (0 to 100, starts at 60): how narrow the band is<br>K3 **GRIT** (0 to 100, starts at 40): how hard the little speaker is driven; past the middle the station drops in and out | COLORS |
| FUZZ | DIRT | Hard distortion. | more | K1 **GAIN** (0 to 100, starts at 60): how hard<br>K2 **BAND** (-50 to +50, starts at 0): only the lows are distorted (left), everything (middle), only the highs (right)<br>K3 **OCTAVE** (0 to 100, starts at 0): an octave above, as from an octave fuzz | COLORS |
| CRUSH | DIRT | Sample rate and bit depth fall. | lower | K1 **RATE** (0 to 100, starts at 60): how far the sample rate falls<br>K2 **BITS** (0 to 100, starts at 40): how far the bit depth falls: down to one, a square buzz, at any loudness<br>K3 **DROPS** (0 to 100, starts at 0): the digital line breaks up: samples stick and drop out, as a scratched CD | COLORS |
| RING | DIRT | A ring modulator: bells, metal, robots. MELODY makes it sing: the note hops around a minor pentatonic in time. | more | K1 **NOTE** (E1 to E6, starts at A3): the note it is multiplied by<br>K2 **WAVE** (SINE, SQUARE, SAW, NOISE, starts at SINE): what it is multiplied by: bells, robots, a buzz, or static<br>K3 **MELODY** (OFF, 1 BAR, 1/2, 1/4, 1/8, starts at OFF): the note hops around a minor pentatonic from NOTE, in time, as the dice say | COLORS |
| COMB | DIRT | A tuned metallic ring. What goes in while the key is down rings on after it. | more ring | K1 **NOTE** (E1 to E5, starts at A2): the note it rings at<br>K2 **RING** (0 to 100, starts at 70): how long it rings<br>K3 **SPREAD** (0 to 100, starts at 30): left and right tuned apart | COLORS |
| FLANGE | MOTION | A jet passing over. | deeper | K1 **RATE** (8 BARS, 4 BARS, 2 BARS, 1 BAR, 1/2, 1/4, starts at 2 BARS): one sweep there and back lasts this long<br>K2 **MANUAL** (0 to 100, starts at 0): how long the delay it sweeps around: a jet (short) or a slow metal chorus (long)<br>K3 **FEEDBACK** (-50 to +50, starts at +30): the jet's whistle: hollow (left) or sharp (right) | COLORS |
| PHASE | MOTION | A slow swirl. | deeper | K1 **RATE** (8 BARS, 4 BARS, 2 BARS, 1 BAR, 1/2, 1/4, starts at 1 BAR): one swirl there and back lasts this long<br>K2 **STAGES** (2, 4, 6, 8, starts at 4): how many all-passes: a hint, a swirl, or deep notches<br>K3 **FEEDBACK** (0 to 100, starts at 50): how strongly it sings | COLORS |
| WOW | MOTION | The pitch wobbles in time. | deeper | K1 **RATE** (1 BAR, 1/2, 1/4, 1/8, 1/8T, 1/16, 1/32, starts at 1/8): one wobble lasts this long<br>K2 **SPREAD** (0 to 100, starts at 0): left and right wobble against each other: seasick and wide<br>K3 **SHAPE** (SINE, TRILL, DRUNK, starts at SINE): smooth, between two pitches, or wherever it likes | COLORS |
| FM | MOTION | The pitch wobbles at a note's speed. Growls at low notes, bells at high ones. | deeper | K1 **NOTE** (E1 to E6, starts at A2): how fast the wobble is, as a note<br>K2 **WAVE** (SINE, SQUARE, SAW, starts at SINE): the wobble round, hard or buzzing<br>K3 **ZAP** (OFF, 1/4, 1/8, 1/16, starts at OFF): the wobble falls from high to NOTE every beat, eighth or sixteenth: a laser | COLORS |
| UNISON | MOTION | Copies of it, detuned and wide. | more | K1 **DETUNE** (0 to 100, starts at 40): how far apart the copies are tuned<br>K2 **VOICES** (2, 4, 6, starts at 2): how many copies<br>K3 **SPREAD** (0 to 100, starts at 80): the copies in the middle, or out to the sides | COLORS |
| OCTAVE | MOTION | A second voice, above or below. A fourth, a fifth or an octave away, still in time. SECOND adds a third voice (a chord); CLIMB feeds the voice back so it spirals on up or down. | more of it | K1 **SHIFT** (-12, -7, -5, +5, +7, +12, starts at +12): the second voice's interval in semitones<br>K2 **SECOND** (OFF, +7, +5, -5, -7, +12, -12, starts at OFF): a third voice at another interval: a chord<br>K3 **CLIMB** (0 to 100, starts at 0): the voice fed back into itself: it climbs (or falls) on and on | COLORS |
| CHOP | LEVEL | A trance gate: cut up in time. | deeper | K1 **RATE** (1/4, 1/8, 1/8T, 1/16, 1/16T, 1/32, starts at 1/16): how often it chops<br>K2 **RHYTHM** (EVEN, 3-3-2, OFFBEAT, DICE, starts at EVEN): every piece, x..x..x., the offbeats, or a rhythm the dice wrote<br>K3 **SOFT** (0 to 100, starts at 0): hard edges, or a tremolo | COLORS |
| PUMP | LEVEL | Ducks on every beat, as under a kick. Or under the kicks that really play (SOURCE KICKS): a sidechain. | deeper | K1 **RATE** (1/2, 1/4, 1/8, 1/16, starts at 1/4): how often it ducks<br>K2 **SOURCE** (BEAT, KICKS, starts at BEAT): it ducks on the beat (RATE), or under the kicks that really play<br>K3 **CURVE** (DIP, BREATH, HOLD, BACK, starts at DIP): a quick dip, a long breath, held down until just before the next, or backwards: it sinks into the next beat | COLORS |
| PAN | LEVEL | Left and right, in time. | wider | K1 **RATE** (1 BAR, 1/2, 1/4, 1/8, 1/16, starts at 1/8): one trip there and back lasts this long<br>K2 **SHADE** (0 to 100, starts at 0): the side it leaves goes dark instead of quiet, as a speaker turning away<br>K3 **SHAPE** (SMOOTH, HARD, HITS, DICE, starts at SMOOTH): gliding, jumping, a side for each hit, or a place the dice pick | COLORS |
| NOISE | LEVEL | Noise: hiss, vinyl, bursts or a riser. BURSTS land on the backbeat like an extra snare; RISER climbs for as long as the key is held, for a build. | louder | K1 **TYPE** (HISS, CRACKLE, BURSTS, RISER, starts at HISS): tape hiss, vinyl, bursts on the backbeat, or a whoosh that climbs while held<br>K2 **COLOR** (-50 to +50, starts at +20): dark (left) or bright (right)<br>K3 **RIDE** (0 to 100, starts at 0): steady (0), or only where the drums hit, and louder there (100) | COLORS |
| ECHO | SPACE | A throw into a tape echo that rings on. Only what plays while the key is down goes in; the repeats carry on after it. | (no change) | K1 **TIME** (1/16, 1/8T, 1/8, 3/16, 1/4, starts at 3/16): the time between repeats<br>K2 **REPEATS** (0 to 100, starts at 55): how long it goes on: one slap (0) to nearly for ever<br>K3 **TONE** (-50 to +50, starts at -15): every repeat darker (left) or thinner (right), the first too | COLORS |
| VERB | SPACE | A throw into a room. Only what plays while the key is down goes in; the tail carries on after it. GATED cuts the room off a fixed time after each hit, as on the 80s gated snare. | (no change) | K1 **SIZE** (0 to 100, starts at 55): the room's size<br>K2 **DAMP** (0 to 100, starts at 50): how fast the highs die<br>K3 **GATED** (OFF, 1/8, 1/16, 1/32, starts at OFF): the room, bigger, cut off this long after each hit: the gated snare | COLORS |
| JAM | RULE | The kit's other grooves cut in. The same place in another of the kit's grooves for as long as SIZE says, then back, with no gap. Which beats jam is a pattern as long as the PHRASE (DICE page), not noise. | more often | K1 **CHANCE** (0 to 100, starts at 40): how often another groove cuts in<br>K2 **REACH** (NEXT, ANY, FILLS, starts at ANY): the kit's next groove, any of its grooves, or its fills as well<br>K3 **SIZE** (1/8, 1/4, 1/2, 1 BAR, starts at 1/4): how long each visit lasts | ROLLS |
| WALK | RULE | The groove wanders off and back. The groove is played from a little earlier or later, a STEP at a time, as recorded. At every PHRASE (DICE page) it starts from its own place again, so the walk is a pattern. | more restless | K1 **STEP** (1/8, 1/4, 1/2, starts at 1/4): how far it moves at a time<br>K2 **RANGE** (1/4, 1/2, 1 BAR, starts at 1/2): how far from its place it may stray<br>K3 **PULL** (0 to 100, starts at 40): how strongly its own place draws it back | ROLLS |
| MARKOV | RULE | The groove re-played by its own habits. It has learnt what follows a kick, a snare and a hat in this groove, and makes up a line of its own from that, each drum taken from the nearest place it is played. | wilder | K1 **WILD** (0 to 100, starts at 60): how far it strays from the groove as played<br>K2 **LOOP** (1/2, 1 BAR, 2 BARS, 4 BARS, starts at 1 BAR): the line it makes up comes round this often<br>K3 **SOURCE** (GROOVE, KIT, starts at GROOVE): each drum from this groove, or from any of the kit's grooves | ROLLS |
| EUCLID | RULE | Kicks and snares, evenly spaced. HITS spread as evenly as they go over STEPS: 3 over 8, 5 over 8, 7 over 16. Each one starts the groove's next kick or snare; STEPS that do not divide the bar turn against it. | louder | K1 **HITS** (1 to 16, starts at 5): how many kicks and snares<br>K2 **STEPS** (2 to 16, starts at 8): over how many eighth notes they are spread<br>K3 **TURN** (0 to 15, starts at 0): the pattern starts this many steps later | ROLLS |
| LIFE | RULE | Ratchets that live and die by a rule. Sixteen cells, one a step of the two bars. A live cell plays its step twice (harder: three, four times). Every RATE the colony moves on a generation by RULE; one that dies out or stands still starts again. | more hits each | K1 **RULE** (30, 54, 90, 110, 150, 184, starts at 110): how a cell's neighbours decide whether it lives: 30 wild, 90 and 150 in mirrors, 110 in clumps, 184 marches along the bar<br>K2 **START** (0 to 100, starts at 25): how many cells are alive to begin with<br>K3 **RATE** (2 BARS, 1 BAR, 1/2, 1/4, starts at 1 BAR): how often the colony moves on a generation | ROLLS |
| CHAOS | RULE | One knob from a tight loop to chaos. The logistic map picks the slice. Low, it settles on one: a stutter. Further, it flips between two, then four, then never repeats. | more chaos | K1 **CHAOS** (0 to 100, starts at 35): one slice (0), two, four, then no pattern at all<br>K2 **SPAN** (1/4, 1/2, 1 BAR, 2 BARS, starts at 1/2): the stretch of the groove it picks from, around where the groove is<br>K3 **SIZE** (1/8, 1/4, starts at 1/8): how long each pick lasts | ROLLS |

### What the black keys hold in each factory scene

Left to right. The first eight keys feel pressure; the last three are switches.

| Scene | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 AMEN | ROLL | BEND | STOP | SCRATCH | STRETCH | SWEEP | CRUSH | COMB | ECHO | VERB | REVERSE |
| 2 THINK | ROLL | BOUNCE | BEND | STOP | TRIPLET | SWEEP | PHASE | COMB | ECHO | VERB | REVERSE |
| 3 HERO | ROLL | TRIPLET | BEND | STOP | OCTAVE | SWEEP | CRUSH | PUMP | ECHO | VERB | KILL |
| 4 SCORPIO | ROLL | TRIPLET | BEND | SCRATCH | WAH | VOWEL | FLANGE | FUZZ | ECHO | VERB | KILL |
| 5 RJPASIN | ROLL | JAM | CHAOS | STOP | SCRATCH | STRETCH | CRUSH | CHOP | ECHO | VERB | REVERSE |
| 6 BUMP | ROLL | HALF | BEND | STOP | STRETCH | SWEEP | OCTAVE | NOISE | ECHO | VERB | BUILD |
| 7 RUSH | ROLL | ROLL | LIFE | TRIPLET | SCRATCH | CRUSH | RING | CHOP | ECHO | BUILD | REVERSE |
| 8 WARP | ROLL | CHAOS | STRETCH | SCRATCH | FM | VOWEL | CRUSH | RING | ECHO | VERB | REVERSE |
| 9 SWUNG | ROLL | EUCLID | BEND | STOP | WAH | SWEEP | UNISON | PUMP | ECHO | VERB | HALF |
| 10 WIDE | ROLL | HALF | BEND | STOP | WOW | WAH | PHASE | PAN | ECHO | VERB | REVERSE |
| 11 DUB | ROLL | HALF | BEND | STOP | SWEEP | PHASE | FLANGE | COMB | ECHO | VERB | KILL |
| 12 MASH | ROLL | JAM | WALK | SCRATCH | STRETCH | CRUSH | RING | CHOP | ECHO | BUILD | REVERSE |
| 13 TAPE | ROLL | HALF | BEND | STOP | SCRATCH | STRETCH | WOW | FLANGE | ECHO | VERB | REVERSE |
| 14 GLITCH | ROLL | MARKOV | LIFE | SCRATCH | CRUSH | FM | RING | CHOP | ECHO | KILL | REVERSE |
| 15 HALF | ROLL | TRIPLET | BEND | STOP | STRETCH | SWEEP | FUZZ | OCTAVE | ECHO | VERB | REVERSE |
| 16 BLANK | ROLL | BEND | STOP | SCRATCH | STRETCH | SWEEP | CRUSH | COMB | ECHO | VERB | REVERSE |

<!-- map:end -->

## The effect keys

- **A key holds an effect and three settings of its own.** The same effect on another key has other settings.
  When SELECT moves a key on to another effect and later comes back to the first, it returns with the settings it
  last had on a key (until the FM-1 is switched off; a saved scene keeps what is on its keys for good).
- **A locked key** sounds as it does held down without pressure. Press it and your finger takes over, pressure and
  all; let go and it is still locked. FX lets every lock go; K4 to the left lets the held key's go.
- **A part-locked key** is a locked key that comes and goes. At 25, 50 and 75 % its effect is on for exactly two,
  four and six of the eight beats of every two bars, never by luck none or all. Each key has its own dice. More lock
  only adds beats to the ones that were there, so 25 % up to 75 % and back is the same 25 %. A pattern plays twice
  (four bars) before the next, so the ear gets it before it moves. KEEP holds the pattern of its two bars; the same
  dice are the ghost's, so each PLAY rolls new ones and RESET replays them from the top. Stopped, it keeps time with
  the tempo all the same. Try it on SWEEP, CRUSH, ECHO or HALF.
- **The rules** (JAM, WALK, MARKOV, EUCLID, LIFE, CHAOS) are held, shaped and locked like any effect, and one is
  in force at a time: the one under your finger, else a locked one, else the ghost's. What a rule plays is worked
  out from the dice and the place in the four bars, so it is a pattern, not noise: it comes round, and a knob turned
  back gives back what was there. A part lock is good on them: JAM at 50 % is the other grooves for half of the
  beats. KEEP keeps what a rule played while you or the ghost held it; a rule that is locked stays on over KEEP,
  still answers its knobs, and its two bars go round too. Each PLAY rolls new dice, RESET the same ones again.
- **Two keys with one effect, both on:** there is one of each effect in the machine, so one key's settings count.
  A key under your finger comes before a locked one, a locked one before the ghost's, and the later press before
  the earlier.
- **The ghost plays what is on the keys.** On the GHOST page, ROLLS is how often it reaches for the keys that repeat
  and rearrange, WARPS for the ones that move the tape, COLORS for all the others; the table above says which is
  which. Put other effects on the keys and the ghost plays those. It leaves BUILD to you.
- **A scene keeps all of it**: which effect is on each key, the settings, the locks. Hold SAVE to keep them, hold
  HOME to have the scene's back.
- ECHO, VERB and COMB take in only what plays while their key is on; what they made rings on after it.

## Scenes

A scene is every setting at once: the kit and its groove, the tempo, the ghost, its dice (the DICE page) and the
fill that comes by itself (the FILL page), the effect on each key with its settings and its lock. PRESETS steps through sixteen; while it plays, the new one lands on the next bar. Hold SAVE to keep the
settings as they are in the scene shown (a `*` by its number means it has changes you have not saved). Hold HOME to
throw the changes away.

| | Scene | What it is |
|---|---|---|
| 1 | AMEN | the AMEN kit at 165, a little ghost |
| 2 | THINK | the Think break at 113, the shouts and the tambourine left in, a little worn; BOUNCE and TRIPLET on the keys; the kit has no fill, so every four bars the ghost goes all in for half a bar |
| 3 | HERO | the chip song over a live break at 160, driven; TRIPLET, OCTAVE, CRUSH, PUMP and KILL; a fill every four bars and then the next part: left alone it plays the song through |
| 4 | SCORPIO | the band at 119, worn and warm; WAH, VOWEL, FLANGE, FUZZ, KILL; the ghost's hits as a hand's (HUMAN 40), a fill every four bars |
| 5 | RJPASIN | RJPasin's guitars over a rolling break at 170, the chords moving from A to D; JAM, CHAOS, STRETCH, CRUSH, CHOP: the ghost in glitches, and a fill every four bars into the next part |
| 6 | BUMP | late-night jazz on vinyl at 97: upright bass, then the piano, the keys, the trumpet and the guitar over a slowed break; OCTAVE, NOISE and BUILD; every eight bars a fill and then the next part: left alone it plays on as a song |
| 7 | RUSH | the AMEN's B at 174, two ROLL keys (sixteenths, sixteenth triplets), LIFE, RING, CHOP and BUILD; a pattern that moves on fast (DRIFT 60) |
| 8 | WARP | FATED's B at 186, the game tune bent in time and coloured by the ghost; CHAOS, FM, VOWEL, RING |
| 9 | SWUNG | BUMP's C at 100, the trumpet, swung; EUCLID, WAH, UNISON, PUMP, HALF; HUMAN 60, and a fill at the end of six in ten of its four bars |
| 10 | WIDE | SCORPIO's C at 112, the whole band, wide and worn; WOW, WAH, PHASE, PAN |
| 11 | DUB | KENSHIN at 125: the jazz guitar and its break in echoes; PHASE, FLANGE, COMB, KILL |
| 12 | MASH | HERO at 180, the ghost nearly all in; JAM, WALK, RING, CHOP, BUILD; nothing comes back (DRIFT 100), and every second bar may end in a short fill and another part |
| 13 | TAPE | SCORPIO's B at 119, the band in bends, brakes and scratches; WOW and FLANGE; a phrase of sixteen bars |
| 14 | GLITCH | the AMEN's C at 160: grains and crushed rolls; MARKOV, LIFE, FM, RING, CHOP, KILL; PATTERN 14 with DRIFT at 0: two bars the dice wrote once, the same at every PLAY |
| 15 | HALF | the AMEN at 84, half speed and an octave down; FUZZ and OCTAVE |
| 16 | BLANK | the AMEN with no ghost: yours to shape |

## The kits

Nine kits. A kit is one set of drums at one tempo: its grooves (two bars each) and its fill (one bar). Every
section is cut on its drum hits and brought to the same loudness, and each slice is marked kick, snare or hat, so
that when the ghost swaps one for another it still sounds like drumming. When the ghost cuts to another section it
stays inside the kit. With TIME at TAPE the pitch follows the tempo, as a record's would; at GRAIN the pitch stays.
Turning ALGORITHM changes the kit and leaves the tempo where it is.

| Kit | Played at | Grooves | Fill | What it is |
|---|---|---|---|---|
| AMEN | 165 | A B C | yes | three cuts of the Amen |
| THINK | 113 | A B | no | Lyn Collins, Think (About It): the drums with the tambourine and the shouts; FILL sends the ghost all in |
| HERO | 160 | A B C D | yes | a chip song (1UP Sample Pack, Hero) over a live break: bass, then keys, organ, synth chords; the chords move i, iv, v, i from A to D |
| SCORPIO | 119 | A B C | yes | Dennis Coffey, Scorpio: A the drums alone, then the congas, bass and guitar come in |
| RJPASIN | 170 | A B C D | yes | RJPasin's guitar over a rolling drum-and-bass break: rhythm guitar, the lead from C, an octave up at D |
| BUMP | 97 | A B C D | yes | a late-night bump on vinyl over the Roach Clip break: upright bass, piano, keys, trumpet, guitar; D goes up a fourth |
| FATED | 193 | A B C D | yes | PPEAK's game tune "fated encounter" over a jungle break |
| KENSHIN | 125 | A B C | yes | a jazz break under RJPasin's guitar loop "Kenshin", the chords i, iv, v; the fill builds back to A |
| APACHE | 116 | A B | no | the Incredible Bongo Band, Apache: the drums and the bongos; FILL sends the ghost all in |

The kits are the ones the repository's owner kept after listening to a hundred and eighteen, picked so that each
sounds like no other. A fill is a transition: the band plays into it. Each part is kept at the rate its own sound
needs (tools/prep_bank.py `rate=auto`): the lowest of 11,025 to 22,050 Hz at which it loses no more than -8.75 dB of
what the ear hears of it (its A-weighted energy: the ear hears 1 to 6 kHz best and the bass little), so the hats and
cymbals decide, not the bass. A dark record or a low-passed band costs half the room of a bright one, and nine kits
fit where seven did. The kits are matched in loudness (BS.1770, as heard on headphones and through a small speaker),
each moved as a whole so its build-up from A to D stays, and every part is coded with its noise shaped to sit under
the drums' loud bands.
No two grooves of a kit are near copies: prep_bank measures every pair (the bands, the chords two beats at a time, the
kinds of the slices) and names any that are. A scene saved by an earlier version plays the kit now in its place, and
FX held with SAVE held brings the factory scenes of this version.

Where each comes from: [bank/SOURCES.md](bank/SOURCES.md).

## MIDI

Notes play it too, over USB or the MIDI jack: 36 to 51 (C1 up) are the sixteen slices, with velocity; 60 to 70 (C4
up) are the eleven black keys. ALL NOTES OFF and ALL SOUND OFF (CC 123 and 120, what a DAW sends when it stops) let
go of everything a note holds. To a computer or a phone the FM-1 is also a USB sound card, so it can be recorded
with no other cable.

A MIDI clock is followed (SYNC, on as it starts; hold SEL to turn it off and on). The tempo comes from the clock's last
eight beats, timed where they landed, to the hundredth of a beat a minute (TEMPO shows it to the nearest whole one);
the steps are pulled gently to the clock's bar lines, counted from its START; START and CONTINUE start PIKOVIBE and
STOP stops it. When the clock stops for a second, TEMPO stays where the clock left it.

## What it does with the FM-1's chip

| The board has | PIKOVIBE uses it for |
|---|---|
| Key velocity and pressure, read from the key matrix with no change to the hardware (20 of the 27 keys) | Slices that answer how hard they are hit; eight effect keys that answer how hard they are leant on |
| A floating-point unit | The whole engine in floating point: interpolated tape speed, smooth filters, real saturation, thirty-eight effects, the top of each part rebuilt over its cut as it plays |
| Two processor cores | The reverb runs on the second core beside everything else (a unit whose second core fails plays on with one) |
| Stereo output | WIDTH (each slice placed by its kind, in two bands), a ping-pong echo, a stereo comb and room, PAN, UNISON |
| The headphone jack's switch | Stereo on headphones. With the jack empty, the built-in speaker (which plays the left channel only, nothing under about 280 Hz, and peaks at 560-700 Hz) gets the sound in mono with a voice of its own: the bass it cannot play taken out, the peak halved, 7 dB more and a limiter near the top of MASTER, each groove and fill trimmed for it |
| Audio in blocks of 128 frames, half the usual | A key reaches the sound one block sooner |
| Flash that is read in place | The kits stay packed in the flash (695 KB of the megabyte) and are unpacked a piece at a time, so any slice of any section is ready at once and changing the kit or the section leaves no gap |

## Building and testing it

```
sh fm1/build.sh check     # the one-job-per-control check and the engine's bench tests: a C compiler, Python 3, numpy
sh fm1/build.sh host      # the whole firmware in fm1-base's simulator, played by the scripts in fm1/app/tests
sh fm1/build.sh           # the FM-1 package, fm1/out/pikovibe-fm1-<version>.fwsc (needs JieLi's toolchain, Linux)
```

`.github/workflows/fm1-build.yml` does all three on GitHub for every push that touches `fm1/`.

- `tools/check_map.py` reads the control table and fails when a setting is listed twice, two settings share a knob,
  a button or a knob has no job or two, the firmware handles a button's action anywhere but in its one place, an
  effect or a setting of one is read by nothing, a name does not fit the screen, a factory scene asks for something
  the library or the bank does not have, or the tables above are out of step. It then breaks each rule on purpose and checks
  that it notices.
- `test/test_engine.py` plays scripts through the real engine and measures what comes out: that the sound is the
  groove at the place the playhead says (every groove of every kit, plain, played by hand, and with the ghost all
  in), that the groove underneath never loses its place, that a new section, a new kit and the fill land on the next
  eighth note in place and the fill ends on the bar line, that RESET gives the very samples of a fresh start, that every setting changes the sound and
  no two in the same way, that nothing clips, that the tape loop never drifts from the beat. For the library: that
  each of the thirty-eight effects changes the sound, stays within its level and lets go cleanly, that each of their
  hundred settings does something no other does, that a locked key sounds exactly as a held one, and that the
  ghost plays what is on the keys. For the part lock: that it is on for exactly its share of the beats, that more
  lock only adds beats, that each pattern plays twice at least, stays for good at DRIFT 0 and never comes back at
  100, that the same seed gives the same samples, and that KEEP holds it and RESET restarts it. For the pattern:
  that the ghost's and a rule's steps come round with a PHRASE of 2, 4, 8 and 16 bars at DRIFT 0, in pairs between
  and never at 100; that PATTERN names the dice whatever PLAY rolled; that HUMAN softens hits and changes none. For
  the fill that comes by itself: that it is on its bar and its part of the bar and nowhere else, as often as CHANCE
  says, and that THEN moves the groove. For the rules: that JAM, EUCLID and LIFE play step for step what the same rule
  written again in the test says, that the same dice give the same pattern, that the sound stays at the playhead and
  at the groove's level, that KEEP keeps them and that a part lock plays them on its beats only. `test/dicetest.c`
  holds the dice themselves to twenty promises.
- `app/tests/*.txt` press the simulated FM-1's buttons, keys and knobs and check what the firmware did, with
  screenshots and recordings.
- `tools/demos.py OUTDIR` plays the sixteen scenes, every effect and the ghost through the engine by itself and
  writes them as WAV: what it sounds like, before anything is installed.
- `tools/emu_tap.js`, pasted into the FM-1 emulator's page, measures what any firmware sounds like there (level, tone,
  width, hits a bar, how much comes back two bars later), and `tools/compare.py` takes the same figures of the engine
  on the bench: PIKOVIBE beside CHOPPAH is in [DESIGN.md](DESIGN.md).
- `tools/hw_panel.js` plays a real FM-1 from a web page over USB (its buttons, keys, knobs and MASTER, and what its
  screen reader says), and `tools/hw_an.py` takes the same figures from a recording of the FM-1's own USB sound: the
  real unit beside the bench is in [DESIGN.md](DESIGN.md), "On the real FM-1".

How it is made, what was learned from the Pikocore, CHOPPAH and LOAF BREAKER sources, and how each part goes back to
the VIBE edition: [DESIGN.md](DESIGN.md).

## Licence and credits

MIT (the repository's `LICENSE`). Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal
and [felucca-bsp](https://github.com/hugelton/felucca-bsp) by Leo Kuroshita, both MPL-2.0, fetched at pinned commits
when it is built; nothing of theirs is copied into this repository. The ghost's manner follows the open
[pikocore](https://github.com/schollz/pikocore) and [zeptocore](https://github.com/schollz/_core) firmwares by Zack
Scholl, read for how they decide and written anew. The effect library's list follows the punch-in effects of Teenage
Engineering's Pocket Operators and the effects catalogued in pestrela's
[DJ knowledge base](https://pestrela.github.io/dj_kb/effects/); every effect is written here from its description.
The dice and the rules owe their ideas to Mr-Roboto's [fm1-tangram](https://github.com/Mr-Roboto/fm1-tangram) (seeds
by lane, and a change that is heard twice before the next), to Vald Labs' [Vekte](https://valdlabs.com/) and Ravik
(the families of generators, density apart from chance), to the OXI One's stochastic modes and to Squarp's Hapax
(chance by the beat); the code is written here.
The kits are listed in [bank/SOURCES.md](bank/SOURCES.md).

## Changes in 4.2.1

The same PIKOVIBE as 4.2, sound for sound, built on fm1-base's newest code (a62027d, 13 Dec; it was 0a31f39 of
29 Nov), and with a fault mended that only a real FM-1 showed:

- **No late blocks at the end of HERO's bar.** Each of the three heads keeps eight pieces of 1,024 samples decoded.
  Until now a piece had one place among the eight, by its number, and a section 33 pieces long (HERO's) put its last
  piece and its first in the same place, so a head reading across the loop's end decoded both again for every sample:
  up to 33 pieces in one block, 4.8 ms of its 2.9, about once a bar (6 times in two minutes of the sixteen scenes, all
  on HERO). Now a piece goes in any of the eight, over the one read longest ago. The same samples are read, so the
  sound is the same; the rest of the time the heads are a little quicker too (the four points a sample reads are found
  once, not four times).

What the new fm1-base brings:

- **No hung notes from the TRS jack.** A byte coming in on the MIDI jack could be missed, so a last note-off or a Stop
  from a keyboard or a DAW was lost.
- **Installing over another firmware is safe.** Two different firmwares installed one after the other without a
  power-off could leave the FM-1 in the chip's update mode at its first start (the boot guard read the other build's
  words as its own count of failed starts).
- A USB recording no longer drops sound while the flash is written (SAVE of a scene).

And the development readout (`F0 7D 4C 47 F7` over USB MIDI, every fm1-base firmware answers it) now gives the
render's own time, so the load can be measured on a real FM-1 with nobody at its screen: `blk max 812 avg 640 of 2901
n 1723` (microseconds since the last readout: the longest block, the average, a block's budget, the blocks),
`over 0 cpu 22 two 1` (late blocks, the platform's load figure, the second core on), `kit 1 sect 0 run 1 spk 1`,
`big 0 late 0` (blocks over 2 ms and over 90 % of their time) and where the longest block's time went (`w beg .. hd
.. co .. mn ..`: the engine's start, the heads, the colours, the rest; `w job .. end .. out .. on2 ..`: the room or
the wait for the second core, the engine's end, the speaker and the output; `w trig .. step .. dec ..`: slices
started, steps and pieces of ADPCM decoded in it).

## Changes in 4.2

**The highs rebuilt.** Most parts are kept at 11,025 to 15,750 Hz to fit nine kits in the flash, so everything over
about half that rate was gone: the air of the hats and cymbals, 10 to 22 dB under the whole of each part but what makes
a break sound open. The engine now puts it back as it plays: noise over the part's cut (which moves with the speed the
tape is read at, so BEND and the tape tricks carry it along), under a ceiling as high as the recording went, shaped by
the level of the octave just under the cut, so it comes and goes with each hat and crash. Each slice has its own level
(three bits in a spare corner of its section's entry, so the bank is not a byte bigger), set by tools/prep_bank.py to
make the rebuilt top as loud as the recording's own top was in that slice, measured as the engine plays it, and the
bench holds the engine to those levels on every groove. A slice's top is the same noise every time it plays, as a recorded top
would be, so RESET, KEEP and the patterns repeat to the sample. Picked by ear, on an A/B of every kit.

**A voice for the built-in speaker.** Measured on a real FM-1 (a microphone 15 cm in front of it, the jack empty, against
its own USB sound): the speaker plays nothing useful under about 280 Hz (-22 dB at 300 Hz, -8 dB at 400), is level from
about 450 Hz with a bump of +9 dB at 560-700 Hz, and nothing limits it. A break's loudest part is its kick and bass,
under 300 Hz, so on the speaker most of the level went into sound nobody heard. With the jack empty (and no computer
recording the USB sound, which gets the sound as it is), the mono sound now goes through
[app/spk_voice.h](app/spk_voice.h):

- a high-pass at 270 Hz (4th order): what the speaker cannot play no longer uses up the room;
- -5 dB at 590 Hz: half the bump (all of it would cost level where the speaker is strongest);
- +7 dB, and a limiter that looks 1.45 ms ahead, so no sample is clipped and the drums keep their attack. The voice
  comes before MASTER, so the limiter is set by MASTER: it only takes what would clip at the output, which happens
  near the top of the pot. Short of it, the +7 dB and the trims come through whole and nothing pumps;
- each groove and fill's own trim for the speaker (-3.2 to +6 dB; bank.json `speaker_db` for each section): what the
  part loses through the speaker's curve against what the bank's parts usually lose is given back, so the speaker
  keeps the balance the headphones have. A jazz groove that is mostly upright bass (BUMP B) loses 14 LU there and a
  break with its cymbals 2. The kits, 2 LU apart on headphones, come out 1.8 LU apart through the speaker's curve
  (without the trims: 4 LU, and the grooves 13).

Checked on a real FM-1 with a microphone 15 cm from the speaker, every kit at its own tempo, at a third of MASTER:
4.2 is 2.9 LU (AMEN) to 8.7 LU (BUMP) louder than 4.1.1, the most where the speaker lost the most, and nothing is
limited at that volume. Through the speaker the kits are 2.9 LU apart (leaving out RJPASIN, whose takes varied by
2.7 LU), as in the USB recording (2.8); without the voice they were 8.9 apart. The speaker's curve predicted each
groove's loss within about 1 LU for most kits; where the microphone heard more, it decides (kits.txt `spk=`): BUMP's
A, 2.3 LU under in two rounds, gets 2 dB more, and RJPASIN's A, about 2 LU over, 2 dB less. The voice switches off for a USB recording, and the high-pass costs nothing that was heard.
Headphones and the USB sound do not change. The voice is one header with no platform calls, for the other firmwares
to copy.

## Changes in 4.1.1

Measured on a real FM-1 (12-10, a microphone at its speaker, the jack empty): the built-in speaker plays the left
channel only. With the jack empty the sound is now folded to mono, each side (L + R) / 2, gliding over a few ms when a
plug goes in or out, so whatever sits to the right (PAN, the echo's right taps, UNISON's copies, a hat placed wide) is
no longer lost or quieter on the speaker. Headphones keep the stereo. (4.1 gave the speaker a third of WIDTH, which on
one channel only tilted the hits' levels by where they stood.)

## Changes in 4.1

From an outside review of the sound (12-10):

- **Stereo by kind.** Each slice sits between the speakers by what it is, in two bands split at 2 kHz: a kick's body in
  the middle with the hats over it a little to one side, a snare's crack off to one side (beat 2 and beat 4 opposite),
  hats and rests wide, eighth by eighth; the ghost's cuts and a roll's repeats swing body and all. The slices used to
  carry the whole mix, so 4.0 was close to mono (sides 19 dB under the middle even at WIDTH 100). The two sides always
  add up to the mono sound, so nothing is lost on a speaker that plays both. The FM-1 reads its headphone jack: on the
  speaker, which may play one side only, the spread is a third of WIDTH's.
- **The kits match in loudness.** Kits were 3.1 LU apart on headphones and 7.4 LU on a small speaker (the bass-heavy
  ones lost most); now 2.0 and 2.6. Each kit moves as a whole (AMEN -2.9 dB to APACHE +2.1 dB), so A to D still
  builds.
- **The rates go by ear.** A part's rate is chosen by what it loses of its A-weighted energy, not of its energy, which
  the bass decides. The parts that lost most of their top (RJPASIN A to D, BUMP A, KENSHIN: up to 28 % of what the ear
  hears) now lose at most 13 %; bright parts that had room to spare give it back. 21 parts are kept at 11,025 Hz
  instead of 26, and the bank is 8 KB smaller (695 KB).
- **Quieter coding.** The ADPCM encoder searches 8 paths at a time for the codes whose error, weighed by the part's own
  spectrum, is least, so the noise sits under the drums' loud bands. Measured against the same parts coded the old
  way: the share of the sound where the noise rises over the masking threshold drops from 7.2 % to 2.5 % (median of
  the 36 parts), and the noise above 2 kHz is 1.3 dB lower. The firmware decodes it as before.
- **The status line is the hint's.** KEY and CPU are gone from the corner; CPU, LAG and OVER show only when they are
  news.

## Changes in 4.0.1

Found by running 4.0 on the FM-1's chip in the emulator, driven by the remote panel:

- FX held for PLAIN let every lock go first (FX's press is its tap). The hold now puts the locks back as they were,
  and the scene's SAVE mark too; a tap of FX still lets them go.
- After SEQ held, the screen said KEEP THE LAST 2 BARS over KEEP 4 BARS. It says the bars KEEP really holds.

## Changes in 4.0

- **Every effect has three settings, and each is heard.** The eleven effects that had a DEPTH or MIX knob doing what
  pressure does got a setting with a job of its own instead, and every effect that had fewer than three got the rest.
  Some of them: TRIPLET plays 1/8T, 1/16T or 1/4T with an ACCENT; HALF slows to 1/2, 2/3, 3/4 or 1/4, by tape or
  grain; STOP can THEN rewind or spin up AGAIN; REVERSE has a LENGTH, a SWELL and ODDS; SWEEP is a low-pass, a
  high-pass, a band or a notch; KILL takes the lows, the mids, the highs or all of it, held or FLICKed in time; RING
  has four waves and a MELODY; UNISON has 2, 4 or 6 voices; OCTAVE adds a SECOND voice (a chord) and can CLIMB; CHOP
  has RHYTHMs; PUMP has four CURVEs (DIP, BREATH, HOLD, BACK) and can duck under the KICKS that really play; PAN can
  turn its far side dark (SHADE) or jump with the HITS; NOISE is hiss, crackle, bursts on the backbeat or a riser,
  and can RIDE the hits; ECHO goes from one slap to nearly for ever, its TONE on every repeat; VERB can be GATED;
  RADIO's GRIT drops the station in and out; MARKOV can learn from the whole KIT. The test in `test/test_engine.py`
  turns every setting of every effect to its far end and checks that the difference is heard.
- **FX held: PLAIN.** The ghost goes quiet and KEEP lets go; every knob stays where it is. Held again, or GHOST
  turned, and the ghost is back. (HOME held is still RESET, the scene as saved.)
- **SEQ held: KEEP four bars**, held again eight, then two again: the bars up to the press of SEQ.
- **SEL held: SYNC**, and the FM-1 follows a MIDI clock: its tempo, its bar lines, its START and STOP.
- **A picture for every effect** in the header while it sounds, moving in time; drumsticks for the fill; a light
  across the groove when a scene lands.
- **Nine kits.** KENSHIN (a jazz break with RJPasin's guitar through i, iv, v at 125) and APACHE (the break with its
  bongos at 116) join; HERO and BUMP move through chords from groove to groove; SCORPIO's near copy is gone. Each
  part is kept at the rate its own sound needs, so nine fit where seven did.
- **PUMP's quick rates stutter**: at 1/8 and 1/16 the dip takes more of its step.

## Changes in 3.6.1 (the QA pass)

3.6's kits and scenes, unchanged; what a player could trip over is mended:

- After an update that did not go through (the installer stopped, the wrong file), the sound came back at once
  instead of staying silent until the FM-1 was switched off and on.
- SAVE held just after PRESET was turned while playing (the next scene waits for the bar) says SAVE AFTER THE BAR
  and writes nothing; it used to write the last scene's settings over the next one.
- WOW and FM fade out with the key instead of jumping back to full depth for a moment (a click and a lurch).
- BEND at a slow GLIDE gets all the way back to the tape's own speed.
- A MIDI note let go while a finger holds the same black key is let go; ALL NOTES OFF is obeyed.
- A save the flash refuses leaves every scene as the store has it (a failed factory restore no longer leaves the
  factory scenes in memory for the next save to write over yours).
- On a kit with no fill (THINK), a quick tap of ARP between two steps is heard.
- Reads one past the end of the sine table and of the delay lines (FM, COMB, ECHO) are gone.

