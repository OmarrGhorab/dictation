import { stage } from './state.js';
import { spring, BLUE, INK, WHITE, clamp } from './motion.js';
import { project, worldX, worldY, color } from './studio.js';

/* ---------- the character: the dictation bar, awake ---------- */
export const body = {
  x: spring(560),
  y: spring(330),
  z: spring(0),
  w: spring(232),
  h: spring(46),
  ry: spring(0, 120, 14),
  rx: spring(0, 120, 14),
  rz: spring(0, 120, 9),
  q: spring(0, 320, 12),
  jx: spring(0, 150, 9),
  lx: spring(0, 90, 16),
  ly: spring(0, 90, 16),
  bar: spring(1, 120, 18),
};

export const face = {
  open: spring(1, 300, 24),
  big: spring(1, 260, 16),
  lid: spring(0, 200, 24),
  low: spring(0, 260, 24),
  tilt: spring(0, 200, 22),
  blush: spring(0, 90, 18),
  smile: spring(0.25, 200, 22),
  o: spring(0, 300, 22),
  wink: spring(0, 300, 26),
};

export const CALM_FACE = {
  open: 1,
  big: 1,
  lid: 0,
  low: 0,
  tilt: 0,
  blush: 0,
  smile: 0.25,
  o: 0,
  wink: 0,
};

export const MOODS = {
  happy: {
    low: 1,
    smile: 1,
    blush: 1,
  },
  wow: {
    big: 1.24,
    o: 0.95,
    smile: 0,
  },
  think: {
    lid: 0.3,
    tilt: -0.18,
    smile: -0.15,
    big: 1.02,
  },
  worried: {
    tilt: 0.42,
    lid: 0.12,
    smile: -0.7,
    big: 1.06,
  },
  focus: {
    lid: 0.3,
    tilt: -0.1,
    smile: 0.15,
    o: 0.12,
  },
  wink: {
    wink: 1,
    smile: 0.9,
    blush: 0.6,
  },
  proud: {
    low: 1,
    smile: 0.8,
    blush: 0.7,
  },
  listen: {
    big: 1.1,
    smile: 0.35,
  },
  sleepy: {
    lid: 0.62,
    smile: 0,
  },
};

export let moodNow = '';

export const floorT = null;

export const bodyOnPage = () => project(worldX(body.x.v), worldY(body.y.v), body.z.v / 100);

export const setMood = (n, ms = 1800) => {
  moodNow = n;
  stage.moodEnds = stage.time + ms;
};

export const pointer = {
  x: 560,
  y: 300,
  cx: 0,
  cy: 0,
  on: -9999,
  vx: 0,
};

export const fillColor = color(BLUE);

export const mouthColor = color('#6E92FF');

export const mouthTarget = color('#6E92FF');

export const bodyColor = color(INK);

export const bodyTarget = color(INK);

export const handTarget = color(WHITE);

export const cuffTarget = color(BLUE);

export const hang = 0;

export const moveBody = (o) => {
  for (const k in o) body[k].t = o[k];
};

export const squash = (q = 6, a = 0) => {
  body.q.u += q;
  body.rz.u += a;
};

export function jump(x, y, ms, hgt, done, spin = 0) {
  stage.leap = {
    x0: body.x.v,
    y0: body.y.v,
    x,
    y,
    ms,
    h: hgt,
    at: stage.time,
    done,
    spin,
  };
  squash(-6);
}

export const pretendVoice = (t) =>
  clamp(
    0.35 + 0.4 * Math.sin(t * 0.011) + 0.35 * Math.sin(t * 0.023 + 1) + 0.25 * Math.sin(t * 0.047),
    0.06,
    1,
  );

/* its face lives under the glass, drawn fresh every frame */
