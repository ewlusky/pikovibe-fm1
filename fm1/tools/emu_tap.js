// SPDX-License-Identifier: MIT
// PIKOVIBE for the FM-1: measuring a firmware's sound in the FM-1 emulator's page (joakimeriksson.github.io/fm1-emu),
// the same way for any firmware, so two of them can be laid side by side (DESIGN.md, "Beside CHOPPAH").
//
// Paste this into the page's console BEFORE pressing Start. It takes the sound on its way to the loudspeaker (and
// mutes it), keeps the last three minutes, and gives:
//
//   __pv.marks.plain = __pv.now()          a mark, in the sound's own time
//   __pv.all('plain', 170, 22.59)          what the 22.59 s from that mark hold, at 170 BPM (16 bars)
//   __pv.tap(' ')                          a computer key, as the page takes them (Space is PLAY)
//   __pv.wheel(...__pv.K[4], 25)           KNOB 4 turned 25 clicks (fast: a firmware may speed the knob up)
//   __pv.wheelSlow(...__pv.K[1], 43)       the same, a click every 140 ms
//
// Do not measure while a recording you mean to use is still running: the sums hold the page's one thread, and the
// sound that arrives meanwhile is lost (all() lists such holes under "dropped").
//
// What all() gives: the peak and the level (dBFS) and their difference; the side against the middle (-160: mono); the
// share of the energy below 60 Hz, to 250, to 2 kHz, to 6 kHz and above; the middle of the spectrum and the frequency
// 95 % of the energy lies under; drum hits a bar (rises in the spectrum); and how alike the level's shape is to
// itself one, two and four bars later (1: it repeats, 0: nothing comes back). tools/compare.py makes the same
// measurements of the engine on the bench.
(() => {
  if (window.__pv) return 'already there';
  const pv = window.__pv = { L: [], R: [], T: [], ac: null, marks: {}, res: {} };
  const orig = AudioNode.prototype.connect;
  AudioNode.prototype.connect = function (target, ...rest) {
    if (target instanceof AudioDestinationNode && !this.__pvTap) {
      const ac = this.context;
      pv.ac = ac;
      const sp = ac.createScriptProcessor(1024, 2, 1);
      sp.onaudioprocess = (e) => {
        pv.L.push(new Float32Array(e.inputBuffer.getChannelData(0)));
        pv.R.push(new Float32Array(e.inputBuffer.getChannelData(1)));
        pv.T.push(e.playbackTime);
        if (pv.L.length > 9000) { pv.L.splice(0, 1000); pv.R.splice(0, 1000); pv.T.splice(0, 1000); }
      };
      const g = ac.createGain(); g.gain.value = 0;
      orig.call(this, sp); orig.call(sp, g); orig.call(g, ac.destination);
      sp.__pvTap = true; g.__pvTap = true;
      return target;
    }
    return orig.call(this, target, ...rest);
  };
  pv.now = () => pv.ac ? pv.ac.currentTime : -1;
  pv.take = (t0, t1) => {
    const l = [], r = [];
    for (let i = 0; i < pv.T.length; i++) if (pv.T[i] >= t0 && pv.T[i] < t1) { l.push(pv.L[i]); r.push(pv.R[i]); }
    const n = l.length * 1024, L = new Float32Array(n), R = new Float32Array(n);
    l.forEach((a, i) => L.set(a, i * 1024)); r.forEach((a, i) => R.set(a, i * 1024));
    return [L, R];
  };
  const fft = (re, im) => {
    const n = re.length;
    for (let i = 1, j = 0; i < n; i++) {
      let bit = n >> 1;
      for (; j & bit; bit >>= 1) j ^= bit;
      j ^= bit;
      if (i < j) { let t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (let len = 2; len <= n; len <<= 1) {
      const ang = -2 * Math.PI / len, wr = Math.cos(ang), wi = Math.sin(ang), h = len / 2;
      for (let i = 0; i < n; i += len) {
        let cr = 1, ci = 0;
        for (let k = 0; k < h; k++) {
          const ur = re[i + k], ui = im[i + k];
          const vr = re[i + k + h] * cr - im[i + k + h] * ci, vi = re[i + k + h] * ci + im[i + k + h] * cr;
          re[i + k] = ur + vr; im[i + k] = ui + vi; re[i + k + h] = ur - vr; im[i + k + h] = ui - vi;
          const t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
        }
      }
    }
  };
  const db = (v) => +(20 * Math.log10(Math.max(v, 1e-9))).toFixed(1);
  const hann = (n) => { const w = new Float32Array(n); for (let i = 0; i < n; i++) w[i] = 0.5 - 0.5 * Math.cos(2 * Math.PI * i / n); return w; };
  pv.an = (t0, t1, bpm) => {
    const [L, R] = pv.take(t0, t1), n = L.length, sr = pv.ac.sampleRate;
    if (!n) return { n: 0 };
    let pk = 0, sq = 0, sd = 0, md = 0, clip = 0;
    const M = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      const a = L[i], b = R[i]; M[i] = 0.5 * (a + b);
      const m = Math.max(Math.abs(a), Math.abs(b)); if (m > pk) pk = m; if (m >= 0.999) clip++;
      sq += a * a + b * b; sd += 0.25 * (a - b) * (a - b); md += M[i] * M[i];
    }
    const rms = Math.sqrt(sq / (2 * n));
    /* the spectrum of the middle, averaged */
    const N = 4096, H = 2048, win = hann(N), P = new Float64Array(N / 2);
    for (let s = 0; s + N <= n; s += H) {
      const re = new Float64Array(N), im = new Float64Array(N);
      for (let i = 0; i < N; i++) re[i] = M[s + i] * win[i];
      fft(re, im);
      for (let k = 0; k < N / 2; k++) P[k] += re[k] * re[k] + im[k] * im[k];
    }
    const edges = [0, 60, 250, 2000, 6000, sr / 2], bands = [0, 0, 0, 0, 0];
    let tot = 0, cen = 0, roll = 0, acc = 0;
    for (let k = 1; k < N / 2; k++) {
      const f = k * sr / N; tot += P[k]; cen += f * P[k];
      for (let b = 0; b < 5; b++) if (f >= edges[b] && f < edges[b + 1]) bands[b] += P[k];
    }
    for (let k = 1; k < N / 2; k++) { acc += P[k]; if (acc >= 0.95 * tot) { roll = k * sr / N; break; } }
    /* hits: where the spectrum rises (the log of it, 1024 samples every 512) */
    const n2 = 1024, h2 = 512, w2 = hann(n2), flux = [];
    let prev = null;
    for (let s = 0; s + n2 <= n; s += h2) {
      const re = new Float64Array(n2), im = new Float64Array(n2), mag = new Float32Array(n2 / 2);
      for (let i = 0; i < n2; i++) re[i] = M[s + i] * w2[i];
      fft(re, im);
      let f = 0;
      for (let k = 0; k < n2 / 2; k++) {
        mag[k] = Math.log(1 + 100 * Math.sqrt(re[k] * re[k] + im[k] * im[k]));
        if (prev && mag[k] > prev[k]) f += mag[k] - prev[k];
      }
      flux.push(f); prev = mag;
    }
    const sorted = Array.from(flux).sort((a, b) => a - b), med = sorted[sorted.length >> 1], hi = sorted[Math.floor(sorted.length * 0.98)];
    let ons = 0, strong = 0, last = -99;
    for (let i = 3; i < flux.length - 3; i++) {
      let mx = true, mean = 0, c = 0;
      for (let j = -3; j <= 3; j++) if (flux[i + j] > flux[i]) mx = false;
      for (let j = -10; j <= 10; j++) if (flux[i + j] !== undefined) { mean += flux[i + j]; c++; }
      mean /= c;
      if (mx && flux[i] > 1.4 * mean && flux[i] > med + 0.12 * (hi - med) && i - last >= 3) {
        ons++; last = i;
        if (flux[i] > med + 0.5 * (hi - med)) strong++;
      }
    }
    const secs = n / sr, bar = bpm ? 240 / bpm : 0;
    const wn = Math.floor(0.4 * sr), lv = [];
    for (let s = 0; s + wn <= n; s += wn) { let q = 0; for (let i = s; i < s + wn; i++) q += M[i] * M[i]; lv.push(db(Math.sqrt(q / wn))); }
    lv.sort((a, b) => a - b);
    return {
      secs: +secs.toFixed(2), sr, peak_db: db(pk), level_db: db(rms), crest_db: +(db(pk) - db(rms)).toFixed(1), clipped: clip,
      side_vs_mid_db: +(db(Math.sqrt(sd / n)) - db(Math.sqrt(md / n))).toFixed(1),
      bands_db: bands.map(b => +(10 * Math.log10(Math.max(b / tot, 1e-12))).toFixed(1)), centroid_hz: Math.round(cen / tot), rolloff95_hz: Math.round(roll),
      onsets_per_bar: bar ? +(ons / secs * bar).toFixed(1) : null, strong_per_bar: bar ? +(strong / secs * bar).toFixed(1) : null,
      level_p10_db: lv[Math.floor(lv.length * 0.1)], level_p90_db: lv[Math.floor(lv.length * 0.9)]
    };
  };
  /* digital silence of 64 samples and more, in ms: an emulator that fell behind */
  pv.zeros = (t0, t1) => {
    const [L, R] = pv.take(t0, t1);
    let run = 0, total = 0;
    for (let i = 0; i < L.length; i++) { if (L[i] === 0 && R[i] === 0) run++; else { if (run >= 64) total += run; run = 0; } }
    if (run >= 64) total += run;
    return +(total / pv.ac.sampleRate * 1000).toFixed(1);
  };
  /* how alike the level's shape (256 samples a point) is to itself 1, 2 and 4 bars later */
  pv.selfsim = (t0, t1, bpm) => {
    const [L, R] = pv.take(t0, t1), sr = pv.ac.sampleRate, hop = 256, env = [], out = {};
    for (let s = 0; s + hop <= L.length; s += hop) { let q = 0; for (let i = s; i < s + hop; i++) { const m = 0.5 * (L[i] + R[i]); q += m * m; } env.push(Math.sqrt(q / hop)); }
    const mean = env.reduce((a, b) => a + b, 0) / env.length, e = env.map(v => v - mean);
    for (const bars of [1, 2, 4]) {
      const lag0 = bars * 240 / bpm * sr / hop;
      let best = -1;
      for (let lag = Math.floor(lag0 * 0.99); lag <= Math.ceil(lag0 * 1.01); lag++) {
        let c = 0, a = 0, b = 0;
        for (let i = 0; i + lag < e.length; i++) { c += e[i] * e[i + lag]; a += e[i] * e[i]; b += e[i + lag] * e[i + lag]; }
        const v = c / Math.sqrt(a * b);
        if (v > best) best = v;
      }
      out['bars' + bars] = +best.toFixed(3);
    }
    return out;
  };
  pv.all = (name, bpm, secs) => {
    const t0 = pv.marks[name], t1 = t0 + secs, r = pv.an(t0, t1, bpm), st = {};
    r.zeros_ms = pv.zeros(t0, t1); r.selfsim = pv.selfsim(t0, t1, bpm);
    for (let i = 1; i < pv.T.length; i++) if (pv.T[i] >= t0 && pv.T[i] < t1) {
      const d = Math.round((pv.T[i] - pv.T[i - 1]) * pv.ac.sampleRate);
      if (Math.abs(d - 1024) > 300) st[d] = (st[d] || 0) + 1;
    }
    r.dropped = st;
    return r;
  };
  /* playing the page: its computer keys, and the wheel over a knob of the flat panel (places as shares of the panel) */
  pv.code = (key) => key === ' ' ? 'Space' : /^[0-9]$/.test(key) ? 'Digit' + key : key.length === 1 && /[a-z]/i.test(key) ? 'Key' + key.toUpperCase() : key;
  pv.down = (key, shift) => window.dispatchEvent(new KeyboardEvent('keydown', { key, code: pv.code(key), bubbles: true, cancelable: true, shiftKey: !!shift }));
  pv.up = (key, shift) => window.dispatchEvent(new KeyboardEvent('keyup', { key, code: pv.code(key), bubbles: true, cancelable: true, shiftKey: !!shift }));
  pv.sleep = (ms) => new Promise(r => setTimeout(r, ms));
  pv.tap = async (key, ms = 120, shift) => { pv.down(key, shift); await pv.sleep(ms); pv.up(key, shift); await pv.sleep(60); };
  pv.wheelSlow = async (fx, fy, clicks, gap = 140) => {
    const c = document.querySelector('#panel'), r = c.getBoundingClientRect();
    for (let i = 0; i < Math.abs(clicks); i++) {
      c.dispatchEvent(new WheelEvent('wheel', { clientX: r.x + fx * r.width, clientY: r.y + fy * r.height, deltaY: clicks > 0 ? -40 : 40, bubbles: true, cancelable: true }));
      await pv.sleep(gap);
    }
  };
  pv.wheel = (fx, fy, clicks) => pv.wheelSlow(fx, fy, clicks, 25);
  pv.K = { 1: [0.719, 0.168], 2: [0.787, 0.168], 3: [0.858, 0.168], 4: [0.926, 0.168] };
  return 'the tap is in: press Start';
})()
