// SPDX-License-Identifier: MIT
// PIKOVIBE for the FM-1: playing a real FM-1 from a web page, to test it with nobody at its panel (DESIGN.md, "On the
// real FM-1"). Every fm1-base firmware answers these over USB MIDI: the remote panel (buttons, keys, knobs, MASTER),
// the readout (crashes, the timer's longest gap) and the screen reader (the firmware says what it shows).
//
// Paste this into the console of a page that may use Web MIDI with SysEx, with the FM-1 plugged in. Then:
//
//   hw.where()                                   the reader says where things stand; hw.said holds [ms, words]
//   await hw.readout()                           the readout's lines
//   hw.plan([[0, 'master', 2048],                steps, each [ms from now, what, ...], sent with MIDI's own times so a
//            [100, 'turn', 'PRESET', 15],        hidden tab's slow timers do not matter:
//            [3000, 'tap', 'PLAY'],                'tap' BUTTON [ms]     'down' / 'up' BUTTON     'both' (OCT- and OCT+)
//            [9000, 'tap', 'OCTUP'],               'turn' KNOB clicks    'kdown' / 'kup' key (0 = the lowest, F)
//            [15000, 'down', 'ARP'],               'master' 0..4096      'where'
//            [18000, 'up', 'ARP']])
//   hw.end()                                     MASTER back to the FM-1's own knob, nothing held, the reader let go
//
// MASTER's gain is its position squared over 4096 squared: 2048 is 12.0 dB down. Always call hw.end(): a MASTER set from
// here stays until the firmware is told the knob is its own again. A black key held with K4 turned steps its
// lock, as single clicks do on the panel: OFF, 25%, 50%, 75%, ON ('turn' sends a click every 140 ms, never a twist),
// so ['turn', 'K4', 4] locks the effect on and ['turn', 'K4', -4] frees it. A remote key has no velocity or pressure of its own, and makes no sound in the room to
// time a finger by: the key-to-sound time needs a hand and a microphone.
window.hw = await (async () => {
  if (window.hw && window.hw.timer) clearInterval(window.hw.timer);
  const acc = await navigator.requestMIDIAccess({ sysex: true });
  const find = (m) => [...m.values()].find((p) => /FM-1/i.test(p.name));
  const out = find(acc.outputs), inp = find(acc.inputs);
  if (!out || !inp) return { err: 'no FM-1 port', ports: [...acc.inputs.values()].map((p) => p.name) };
  await out.open();
  await inp.open();
  const h = { out, inp, said: [], lines: [], hello: [], acks: 0, t0: performance.now() };
  inp.onmidimessage = (e) => {
    const d = e.data;
    if (d[0] !== 0xF0 || d[1] !== 0x7D) return;
    const text = (from) => String.fromCharCode(...d.slice(from, -1));
    if (d[2] === 0x53 && d[3] === 0x52) (d[4] === 16 ? h.said : h.hello).push([Math.round(e.timeStamp - h.t0), text(d[4] === 16 ? 6 : 5)]);
    else if (d[2] === 0x4C && d[3] === 0x47) h.lines.push(text(4));
    else if (d[2] === 0x4C && d[3] === 0x43) h.acks++;
  };
  const sx = (b, at) => out.send([0xF0, 0x7D, ...b, 0xF7], at);
  const seven = (v, n) => Array.from({ length: n }, (_, i) => (v >> (7 * i)) & 127);
  h.B = { FX: 0, SEL: 1, ENV: 2, LFO: 3, EDIT: 4, GLO: 5, HOME: 6, SAVE: 7, ARP: 8, SEQ: 9, PLAY: 10, REC: 11, OCTDN: 12, OCTUP: 13 };
  h.E = { SELECT: 0, ALGO: 1, PRESET: 2, K1: 3, K2: 4, K3: 5, K4: 6 };
  h.BLACK = [1, 3, 5, 8, 10, 13, 15, 17, 20, 22, 25];                      // the eleven effect keys, left to right
  h.WHITE = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26];    // the sixteen slices
  h.sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  h.where = (at) => sx([0x53, 0x52, 3], at);
  h.btn = (mask, at) => sx([0x4C, 0x43, 1, ...seven(mask, 2)], at);
  h.keys = (mask, at) => sx([0x4C, 0x43, 2, ...seven(mask, 4)], at);
  h.turn = (role, d, at) => sx([0x4C, 0x43, 3, role, d + 64], at);
  h.master = (v, at) => sx([0x4C, 0x43, 4, ...seven(v, 2)], at);
  h.readout = async () => { h.lines = []; sx([0x4C, 0x47]); await h.sleep(500); return h.lines.slice(); };
  h.plan = (steps) => {
    const base = performance.now() + 150;
    let held = 0, keys = 0, end = 0;
    h.planT0 = Math.round(base - h.t0);                                    // hw.said's times count from h.t0
    for (const [ms, what, a, b] of steps) {
      const at = base + ms;
      end = Math.max(end, ms);
      if (what === 'tap') { h.btn(held | (1 << h.B[a]), at); h.btn(held, at + (b || 70)); }
      else if (what === 'down') h.btn(held |= 1 << h.B[a], at);
      else if (what === 'up') h.btn(held &= ~(1 << h.B[a]), at);
      else if (what === 'both') { h.btn(held | (1 << 12), at); h.btn(held | (3 << 12), at + 30); h.btn(held, at + 150); }
      else if (what === 'kdown') h.keys(keys |= 1 << a, at);
      else if (what === 'kup') h.keys(keys &= ~(1 << a), at);
      else if (what === 'turn') {                                          // a click every 140 ms: no knob speed-up
        for (let i = 0; i < Math.abs(b); i++) h.turn(h.E[a], Math.sign(b), at + i * 140);
        end = Math.max(end, ms + Math.abs(b) * 140);
      } else if (what === 'master') h.master(a, at);
      else if (what === 'where') h.where(at);
    }
    return { planT0: h.planT0, ends_ms: end };
  };
  h.end = async () => {
    h.btn(0); h.keys(0); h.master(5000);                                   // over 4096: the knob's own again
    clearInterval(h.timer);
    sx([0x53, 0x52, 2]);                                                   // the reader's goodbye
    await h.sleep(300);
    inp.onmidimessage = null;
    await inp.close(); await out.close();
  };
  sx([0x53, 0x52, 1, 1]);                                                  // the reader's hello, and again: it stops
  h.timer = setInterval(() => sx([0x53, 0x52, 1, 1]), 1500);               // talking 5 s after the last one
  return h;
})();
