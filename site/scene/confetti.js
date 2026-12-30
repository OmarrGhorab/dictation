import * as THREE from 'three';
import { stage } from './state.js';
import { WHITE, SKY, INK, calm, random, clamp } from './motion.js';
import { sfx } from './sound.js';
import { world, color, worldX, worldY, vec3 } from './studio.js';

/* Confetti, dust and shockwaves. */
const CONFETTI = 260;

const confettiMesh = new THREE.InstancedMesh(
  new THREE.BoxGeometry(0.085, 0.17, 0.012),
  new THREE.MeshStandardMaterial({
    roughness: 0.5,
  }),
  CONFETTI,
);

const PUFFS = 46;

const puffMesh = new THREE.InstancedMesh(
  new THREE.SphereGeometry(1, 16, 12),
  new THREE.MeshStandardMaterial({
    color: '#fff',
    roughness: 1,
    transparent: true,
    opacity: 0.9,
  }),
  PUFFS,
);

confettiMesh.castShadow = true;

confettiMesh.frustumCulled = puffMesh.frustumCulled = false;

world.add(confettiMesh, puffMesh);

const confettiBits = [];

const puffBits = [];

export const matrix = new THREE.Matrix4();

const quaternion = new THREE.Quaternion();

const euler = new THREE.Euler();

const NOWHERE = new THREE.Matrix4().makeScale(0, 0, 0);

for (let i = 0; i < CONFETTI; i++) {
  confettiMesh.setMatrixAt(i, NOWHERE);
  confettiMesh.setColorAt(i, color('#fff'));
}

for (let i = 0; i < PUFFS; i++) puffMesh.setMatrixAt(i, NOWHERE);

let nextConfetti = 0;

let nextPuff = 0;

export const throwConfetti = (px, py, n = 70, cols = [WHITE, SKY, INK], pow = 1) => {
  if (calm) n = 12;
  sfx.win();
  for (let i = 0; i < n; i++) {
    const a = random(-Math.PI * 0.95, -Math.PI * 0.05),
      v = random(3, 9) * pow;
    confettiBits[nextConfetti] = {
      x: worldX(px) + random(-0.3, 0.3),
      y: worldY(py),
      z: random(-0.3, 0.9),
      vx: Math.cos(a) * v,
      vy: -Math.sin(a) * v * 1.15,
      vz: random(-2, 4.5),
      a: random(0, 6),
      b: random(0, 6),
      va: random(-9, 9),
      vb: random(-12, 12),
      l: random(2, 3.4),
      s: random(0.8, 1.7),
    };
    confettiMesh.setColorAt(nextConfetti, color(cols[i % cols.length]));
    nextConfetti = (nextConfetti + 1) % CONFETTI;
  }
  confettiMesh.instanceColor.needsUpdate = true;
};

export const kickDust = (px, py, n = 14) => {
  for (let i = 0; i < n; i++) {
    const a = (i / n) * 6.283;
    puffBits[nextPuff] = {
      x: worldX(px) + Math.cos(a) * 0.6,
      y: worldY(py) + 0.05,
      z: Math.sin(a) * 0.5,
      vx: Math.cos(a) * random(1.6, 3),
      vy: random(0.3, 1.1),
      vz: Math.sin(a) * random(1, 2.4),
      l: 1,
      s: random(0.05, 0.14),
    };
    nextPuff = (nextPuff + 1) % PUFFS;
  }
};

export function stepParticles(dt) {
  const d = dt / 1000,
    fl = worldY(stage.floorPx);
  for (let i = 0; i < CONFETTI; i++) {
    const p = confettiBits[i];
    if (!p) continue;
    p.l -= d;
    p.vy -= 9.5 * d;
    const dr = 1 - 1.4 * d;
    p.vx *= dr;
    p.vz *= dr;
    if (p.vy < -2.6) p.vy = -2.6;
    p.x += p.vx * d + Math.sin(p.a) * 0.5 * d;
    p.y += p.vy * d;
    p.z += p.vz * d;
    p.a += p.va * d;
    p.b += p.vb * d;
    if (p.y < fl + 0.02 && p.vy < 0) {
      p.y = fl + 0.02;
      p.vx *= 0.8;
      p.vz *= 0.8;
      p.va = p.vb = 0;
      p.a = 1.57;
      p.b = 0;
    }
    if (p.l <= 0) {
      confettiBits[i] = null;
      confettiMesh.setMatrixAt(i, NOWHERE);
    } else {
      euler.set(p.a, p.b, p.a * 0.5);
      const s = p.s * clamp(p.l * 3);
      confettiMesh.setMatrixAt(
        i,
        matrix.compose(vec3(p.x, p.y, p.z), quaternion.setFromEuler(euler), vec3(s, s, s)),
      );
    }
  }
  confettiMesh.instanceMatrix.needsUpdate = true;
  for (let i = 0; i < PUFFS; i++) {
    const p = puffBits[i];
    if (!p) continue;
    p.l -= d * 1.7;
    p.vx *= 1 - 3 * d;
    p.vz *= 1 - 3 * d;
    p.x += p.vx * d;
    p.y += p.vy * d;
    p.z += p.vz * d;
    if (p.l <= 0) {
      puffBits[i] = null;
      puffMesh.setMatrixAt(i, NOWHERE);
    } else {
      const s = p.s * Math.sin(Math.PI * clamp(1 - p.l * 0.85)) * 1.2;
      puffMesh.setMatrixAt(i, matrix.makeScale(s, s, s).setPosition(p.x, p.y, p.z));
    }
  }
  puffMesh.instanceMatrix.needsUpdate = true;
}

/* ---------- the character: the dictation bar, awake ---------- */
