import * as THREE from 'three';
import { stage } from './state.js';
import { WHITE, BLUE, spring, clamp, stepSprings } from './motion.js';
import { glossy, solid, world, addMesh, worldX, worldY } from './studio.js';
import { hang, body } from './body-state.js';

/* two gloves that act */
export const gloveMaterial = glossy(WHITE, {
  roughness: 0.5,
  clearcoat: 0.35,
  clearcoatRoughness: 0.3,
});

export const cuffMaterial = glossy(BLUE, {
  roughness: 0.35,
});

const handShapes = {
  palm: solid(0.52, 0.46, 0.3, 0.23, {
    p: 2.35,
    n: 17,
  }),
  f1: new THREE.CapsuleGeometry(0.098, 0.07, 8, 20),
  f2: new THREE.CapsuleGeometry(0.097, 0.045, 8, 20),
  cuff: solid(0.44, 0.16, 0.36, 0.08, {
    p: 2.3,
    n: 13,
  }),
};

function makeHand(s) {
  const g = new THREE.Group(),
    n = new THREE.Group();
  n.scale.x = s;
  g.add(n);
  world.add(g);
  addMesh(handShapes.palm, gloveMaterial, n);
  addMesh(handShapes.cuff, cuffMaterial, n, 0, -0.26, 0);
  const fin = (x, y, rz, k = 1) => {
    const a = new THREE.Group();
    a.position.set(x, y, 0);
    a.rotation.z = rz;
    a.scale.setScalar(k);
    n.add(a);
    addMesh(handShapes.f1, gloveMaterial, a, 0, 0.05, 0);
    const b = new THREE.Group();
    b.position.y = 0.105;
    a.add(b);
    addMesh(handShapes.f2, gloveMaterial, b, 0, 0.045, 0);
    return [a, b];
  };
  const f = [
    fin(-0.158, 0.15, 0.16),
    fin(0, 0.185, 0, 1.05),
    fin(0.158, 0.15, -0.16),
    fin(-0.225, -0.04, 1.02, 1),
  ];
  return {
    g,
    s,
    f,
    p: {
      x: spring(0, 150, 17),
      y: spring(0, 150, 17),
      z: spring(0, 150, 17),
      rx: spring(0, 130, 15),
      ry: spring(0, 130, 15),
      rz: spring(0, 130, 14),
      c0: spring(0, 220, 22),
      c1: spring(0, 220, 22),
      c2: spring(0, 220, 22),
      c3: spring(0, 220, 22),
      k: spring(0, 190, 15),
    },
  };
}

const leftHand = makeHand(-1);

export const rightHand = makeHand(1);

const hands = [leftHand, rightHand];

let poseL = 'rest';

let poseR = 'rest';

let poseAfter = null;

export const pose = (l, r = l, ms = 0, back) => {
  if (ms) {
    poseAfter = back || (stage.poseEnds && poseAfter) || [poseL, poseR];
    stage.poseEnds = stage.time + ms;
  } else {
    stage.poseEnds = 0;
    poseAfter = null;
  }
  poseL = l;
  poseR = r;
};
/* perching: the body hides behind an edge, EDGE is that edge measured from the body's centre */

export const keyTaps = [
  {
    x: -0.62,
    at: -999,
  },
  {
    x: 0.62,
    at: -999,
  },
];

/* offsets are for the hand on the right of the screen, in px from the body's centre; the other one is mirrored */
const POSES = {
  rest: (w, h, s) => ({
    p: [w / 2 + 34, -h * 0.16 + Math.sin(stage.time * 0.003 + s) * 5, 34],
    r: [2.75, 0, 0.28],
    c: 0.42,
  }),
  wave: (w, h) => ({
    p: [w / 2 + 56, h * 0.36, 46],
    r: [0.05, 0, -0.35 + Math.sin(stage.time * 0.015) * 0.42],
    c: 0.04,
  }),
  up: (w, h, s) => ({
    p: [
      w / 2 + 40 + Math.sin(stage.time * 0.012) * 6,
      h / 2 + 44 + Math.sin(stage.time * 0.024 + s) * 14,
      16,
    ],
    r: [0, 0, -0.4],
    c: 0.02,
  }),
  ear: (w, h, s) => ({
    p: [w / 2 + 20, h * 0.12 + Math.sin(stage.time * 0.005 + s) * 3, 44],
    r: [0, -0.75, -0.12],
    c: 0.3,
  }),
  mega: (w, h) => ({
    p: [w * 0.4, -h * 0.24, 78],
    r: [0.1, -1.15, 0.3],
    c: 0.22,
  }),
  clap: (w, h) => ({
    p: [24 + Math.abs(Math.sin(stage.time * 0.016)) * 46, -h * 0.42, w * 0.36 + 62],
    r: [0.35, -1.35, 0],
    c: 0.06,
  }),
  chin: (w, h) => ({
    p: [24, -h * 0.4, w * 0.3 + 58],
    r: [0.1, 0.2, 0.5],
    c: [0.1, 1.1, 1.1, 0.5],
  }),
  cover: (w, h) => ({
    p: [36, -h * 0.2, w * 0.33 + 44],
    r: [0, 2.95, -1.05],
    c: 0.12,
  }),
  hold: (w, h) => ({
    p: [w / 2 + 50, -h * 0.02 + Math.sin(stage.time * 0.004) * 4, 60],
    r: [0.25, -0.35, -0.08],
    c: 1.25,
  }),
  raise: (w, h) => ({
    p: [w / 2 + 44, h * 0.42 + Math.sin(stage.time * 0.012) * 10, 56],
    r: [0.2, -0.3, -0.18 + Math.sin(stage.time * 0.012) * 0.12],
    c: 1.25,
  }),
  hip: (w, h) => ({
    p: [w / 2 + 8, -h * 0.24, 42],
    r: [2.6, 0.5, 1.2],
    c: 0.9,
  }),
  thumb: (w, h) => ({
    p: [w / 2 + 30, h * 0.02, 80],
    r: [0.1, -0.5, -1.15],
    c: [1.3, 1.3, 1.3, -0.35],
  }),
  out: (w, h, s) => ({
    p: [w / 2 + 56, h * 0.02 + Math.sin(stage.time * 0.004 + s) * 4, 40],
    r: [-0.6, 0, -1.05],
    c: 0.08,
  }),
  present: (w, h) => ({
    p: [w / 2 + 66, h * 0.1, 50],
    r: [-0.35, 0, -0.95],
    c: 0.05,
  }),
  grip: (w, h) => ({
    p: [w / 2 + 10 + hang, -h * (0.05 + 0.0034 * (62 - hang)), 84],
    r: [1.2, -0.9, -0.5],
    c: 1.15,
  }),
  push: (w, h) => ({
    p: [w / 2 + 26 + hang, -h * 0.02, 46],
    r: [0.1, 1.2, -0.25],
    c: 0.12,
  }),
  dive: (w, h) => ({
    p: [24, h / 2 + 62, 30],
    r: [0, 0, 0.2],
    c: 0.02,
  }),
  perch: (w, h, s) => ({
    p: [w / 2 - 6, stage.perchEdge + 16 + Math.sin(stage.time * 0.0026 + s) * 1.5, w * 0.44 + 30],
    r: [2.95, 0, 0.05],
    c: [0.16, 0.16, 0.16, 0.3],
  }),
  point: (w) => ({
    p: [w / 2 + 34, stage.perchEdge + 30, w * 0.44 + 50],
    r: [0.2, 0, 2.35 + Math.sin(stage.time * 0.0156) * 0.08],
    c: [0, 1.25, 1.25, 0.9],
  }),
  type: (w, h, s) => {
    const t = keyTaps[s > 0 ? 1 : 0],
      d = clamp(1 - (stage.time - t.at) / 150);
    return {
      abs: stage.keyboardAt
        ? [stage.keyboardAt.x + t.x, stage.keyboardAt.y + 0.5 - d * 0.2, stage.keyboardAt.z + 0.12]
        : [0, 0, 0],
      r: [1.95, 0, 0.12],
      c: [0.25, 0.32, 0.4, 0.3],
    };
  },
  aim: (w, h, s) => {
    const x = stage.pointAt ? stage.pointAt.x - body.x.v : 200,
      y = stage.pointAt ? stage.pointAt.y - body.y.v : 0,
      a = Math.atan2(-x, -y);
    return {
      p: [w / 2 + 54, clamp(-y * 0.12, -40, 40), 60],
      r: [0, 0, (s > 0 ? 1 : -1) * a],
      c: [0, 1.25, 1.25, 0.9],
    };
  },
};

export function stepHands(h) {
  const w = body.w.v,
    hh = body.h.v,
    b = clamp(body.bar.v),
    yaw = (stage.leap ? stage.leap.ang || 0 : 0) + (body.ry.v * 0.9 + body.lx.v * 0.34) * (1 - b),
    cy = Math.cos(yaw),
    sy = Math.sin(yaw);
  if (stage.poseEnds && stage.time > stage.poseEnds) {
    stage.poseEnds = 0;
    [poseL, poseR] = poseAfter || ['rest', 'rest'];
    poseAfter = null;
  }
  for (const H of hands) {
    const o = (POSES[H.s > 0 ? poseR : poseL] || POSES.rest)(w, hh, H.s),
      t = H.p;
    let q;
    if (o.abs) q = o.abs;
    else {
      const x = (o.p[0] * H.s) / 100,
        z = o.p[2] / 100;
      q = [
        worldX(body.x.v) + x * cy + z * sy,
        worldY(body.y.v) + o.p[1] / 100,
        body.z.v / 100 - x * sy + z * cy,
      ];
    }
    t.x.t = q[0];
    t.y.t = q[1];
    t.z.t = q[2];
    t.rx.t = o.r[0];
    t.ry.t = o.r[1] * H.s + yaw;
    t.rz.t = o.r[2] * H.s;
    for (let i = 0; i < 4; i++) t['c' + i].t = Array.isArray(o.c) ? o.c[i] : o.c;
    t.k.t = stage.handsShown && b < 0.5 ? clamp(w / 215, 0.78, 1.16) : 0;
    if (!stage.handsShown && t.k.v < 0.04) {
      t.x.v = worldX(body.x.v);
      t.y.v = worldY(body.y.v);
      t.z.v = body.z.v / 100;
    }
    stepSprings(t, h);
  }
}

export function placeHands() {
  for (const H of hands) {
    const t = H.p;
    H.g.position.set(t.x.v, t.y.v, t.z.v);
    H.g.rotation.set(t.rx.v, t.ry.v, t.rz.v, 'ZYX');
    H.g.scale.setScalar(Math.max(0.0001, t.k.v));
    H.g.visible = t.k.v > 0.01;
    H.f.forEach(([a, b], i) => {
      const c = t['c' + i].v;
      if (i === 3) {
        a.rotation.x = c * 0.75;
        a.rotation.y = c * 0.5;
        b.rotation.x = c * 0.7;
      } else {
        a.rotation.x = c * 1.05;
        b.rotation.x = c * 1.35;
      }
    });
  }
}
