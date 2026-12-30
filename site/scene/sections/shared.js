import * as THREE from 'three';
import { stage } from '../state.js';
import { world } from '../studio.js';
import { body } from '../body-state.js';

/* ---------- the page's scenes: one job for the character in every section ---------- */
export const mouthOnPage = () => ({
  x: (body.x.v + body.lx.v * 20) * stage.scale,
  y: (body.y.v + body.h.v * 0.22) * stage.scale,
});

export const sentence = (s) => {
  s = s.trim();
  return s ? s[0].toUpperCase() + s.slice(1) + (/[.?!]$/.test(s) ? '' : '.') : s;
};
/* stand on the floor of a box, or look over an edge */

/* stand on the floor of a box, or look over an edge */
export const stand = (b, w, h, lift = 44) => ({
  x: b.x,
  y: b.b - lift - h / 2,
  w,
  h,
  floor: b.b + 6,
});

export const perchOn = (x, edge, w, h) => ({
  x,
  y: edge - h * 0.31,
  w,
  h,
  edge,
  floor: edge + 400,
});

export const group = () => {
  const g = new THREE.Group();
  world.add(g);
  return g;
};

export const inSection = (s, f) => {
  const o = stage.propParent;
  stage.propParent = s.g;
  const r = f();
  stage.propParent = o;
  return r;
};

export const dispose = (g) => {
  g.traverse((o) => {
    if (o.isMesh && o.geometry.type !== 'LatheGeometry' && o.geometry.type !== 'CircleGeometry')
      o.geometry.dispose();
  });
  g.removeFromParent();
};
