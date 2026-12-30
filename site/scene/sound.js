import { stage } from './state.js';
import { random } from './motion.js';

function tone(f, ms = 90, type = 'sine', v = 0.12, to = f, at = 0) {
  if (!stage.soundOn || !stage.audio) return;
  const t = stage.audio.currentTime + at,
    o = stage.audio.createOscillator(),
    g = stage.audio.createGain();
  o.type = type;
  o.frequency.setValueAtTime(f, t);
  o.frequency.exponentialRampToValueAtTime(Math.max(30, to), t + ms / 1000);
  g.gain.setValueAtTime(0, t);
  g.gain.linearRampToValueAtTime(v, t + 0.008);
  g.gain.exponentialRampToValueAtTime(0.0008, t + ms / 1000);
  o.connect(g).connect(stage.audio.destination);
  o.start(t);
  o.stop(t + ms / 1000 + 0.02);
}

export const sfx = {
  tap: () => tone(random(1100, 1700), 35, 'triangle', 0.05),
  pop: () => tone(300, 120, 'sine', 0.16, 760),
  leap: () => tone(220, 260, 'sine', 0.12, 620),
  land: () => tone(170, 180, 'sine', 0.25, 60),
  win: () => [523, 659, 784, 1047].forEach((f, i) => tone(f, 320, 'triangle', 0.1, f, i * 0.08)),
  talk: () => tone(random(260, 420), 90, 'triangle', 0.05, random(260, 420)),
  clunk: () => {
    tone(140, 120, 'square', 0.06, 70);
    tone(900, 30, 'triangle', 0.05);
  },
  oh: () => tone(420, 320, 'sine', 0.12, 210),
  swish: () => tone(900, 180, 'sine', 0.03, 260),
};

/* ---------- the 3D stage: 1 unit = 100 px on the page ---------- */
