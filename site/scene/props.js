import * as THREE from 'three';
import { stage } from './state.js';
import { BLUE, clamp, random, INK, oneOf, lerp, easing } from './motion.js';
import { sfx } from './sound.js';
import {
  worldX,
  worldY,
  addMesh,
  solid,
  glossy,
  color,
  flagTexture,
  canvasTexture,
  vec3,
  project,
} from './studio.js';
import { matrix } from './confetti.js';
import { pointer, body } from './body-state.js';
import { keyTaps, rightHand } from './hands.js';

// the 3D props of the current step
const prop = (x = 0, y = 0, z = 0, par = stage.propParent) => {
  const g = new THREE.Group();
  g.position.set(x, y, z);
  par.add(g);
  return g;
};

export function keyboard(px, py, z) {
  const g = prop(worldX(px), worldY(py), z);
  g.rotation.x = 0.62;
  addMesh(
    solid(3.1, 0.2, 1.42, 0.1, {
      p: 2.4,
      n: 17,
    }),
    glossy('#DCE4FF', {
      roughness: 0.45,
    }),
    g,
  );
  const kg = solid(0.235, 0.15, 0.235, 0.06, {
      p: 2.5,
      n: 9,
      taper: 0.14,
    }),
    n = 31,
    im = new THREE.InstancedMesh(
      kg,
      glossy('#fff', {
        roughness: 0.5,
      }),
      n,
    );
  im.castShadow = im.receiveShadow = true;
  g.add(im);
  const ks = [];
  for (let r = 0; r < 3; r++)
    for (let i = 0; i < 10; i++)
      ks.push({
        x: -1.27 + i * 0.27 + r * 0.05,
        z: -0.43 + r * 0.27,
        w: 1,
        d: 0,
      });
  ks.push({
    x: 0,
    z: 0.4,
    w: 5.2,
    d: 0,
  });
  const a = color('#fff'),
    b = color(BLUE).multiplyScalar(1.5);
  const k = {
    g,
    im,
    press: (i) => {
      ks[i].d = 1;
      sfx.tap();
      const H = keyTaps[ks[i].x > 0 ? 1 : 0];
      H.x = clamp(ks[i].x, -1.2, 1.2);
      H.at = stage.time;
    },
    any: () => k.press(Math.random() < 0.16 ? 30 : Math.floor(random(0, 30))),
    frame(dt) {
      ks.forEach((q, i) => {
        q.d = Math.max(0, q.d - dt / 230);
        im.setMatrixAt(i, matrix.makeScale(q.w, 1, 1).setPosition(q.x, 0.15 - q.d * 0.08, q.z));
        im.setColorAt(i, a.clone().lerp(b, clamp(q.d * 1.3)));
      });
      im.instanceMatrix.needsUpdate = true;
      im.instanceColor.needsUpdate = true;
      stage.keyboardAt =
        g.scale.x > 0.5
          ? {
              x: g.position.x,
              y: g.position.y,
              z: g.position.z,
            }
          : stage.keyboardAt;
    },
  };
  k.frame(0);
  return k;
}

const coinShape = (() => {
  const p = [
      [0, -0.06],
      [0.4, -0.06],
      [0.455, -0.05],
      [0.485, -0.02],
      [0.485, 0.02],
      [0.455, 0.05],
      [0.43, 0.056],
      [0.415, 0.04],
      [0, 0.04],
    ].map(([a, b]) => new THREE.Vector2(a, b)),
    g = new THREE.LatheGeometry(p, 56);
  g.rotateX(Math.PI / 2);
  return g;
})();

const coinFace = new THREE.CircleGeometry(0.418, 56);

export function coin(f) {
  const g = new THREE.Group();
  addMesh(
    coinShape,
    glossy('#fff', {
      roughness: 0.22,
      clearcoat: 1,
    }),
    g,
  );
  const m = glossy('#fff', {
    map: flagTexture(f),
    roughness: 0.42,
    clearcoat: 0.8,
    clearcoatRoughness: 0.12,
  });
  addMesh(coinFace, m, g, 0, 0, 0.043, false);
  const b = addMesh(coinFace, m, g, 0, 0, -0.062, false);
  b.rotation.y = Math.PI;
  stage.propParent.add(g);
  return g;
}

/* A cloth flag on a pole. droop 0 flies, 1 hangs. */

/* A cloth flag on a pole. droop 0 flies, 1 hangs. */
export function clothFlag(f) {
  const g = prop(0, 0, 0),
    W = 1.72,
    HH = 1.16,
    nx = 30,
    ny = 14,
    geo = new THREE.PlaneGeometry(W, HH, nx, ny),
    P = geo.attributes.position,
    B = P.array.slice();
  addMesh(
    new THREE.CapsuleGeometry(0.036, 2.05, 6, 14),
    glossy('#fff', {
      roughness: 0.25,
    }),
    g,
    0,
    0.5,
    0,
  );
  addMesh(
    new THREE.SphereGeometry(0.078, 24, 16),
    glossy('#fff', {
      roughness: 0.2,
      clearcoat: 1,
    }),
    g,
    0,
    1.6,
    0,
  );
  const cl = addMesh(
    geo,
    new THREE.MeshStandardMaterial({
      map: flagTexture(f, true),
      roughness: 0.62,
      side: THREE.DoubleSide,
    }),
    g,
    0,
    0.94,
    0,
  );
  const o = {
    g,
    cl,
    open: 0,
    droop: 0,
    dt: 0,
    frame() {
      const O = clamp(o.open),
        D = o.droop;
      for (let i = 0; i < P.count; i++) {
        const u = (B[i * 3] + W / 2) / W,
          v = B[i * 3 + 1],
          amp = (0.05 + 0.16 * u) * u * (1 - D * 0.55),
          ph = stage.time * 0.0068 - u * 5.4 + v * 0.6,
          ang = D * 1.28 * (0.35 + 0.65 * u),
          x = u * W * O * Math.cos(ang),
          y = v - u * W * O * Math.sin(ang) * 0.95 + D * u * 0.12 * Math.sin(v * 9);
        P.setXYZ(
          i,
          0.04 + x + D * Math.sin(v * 7 + u * 3) * 0.05 * u,
          y + Math.sin(ph * 0.8) * 0.05 * u * (1 - D),
          Math.sin(ph) * amp + D * Math.cos(v * 8 + u * 9) * 0.09 * u,
        );
      }
      P.needsUpdate = true;
      geo.computeVertexNormals();
    },
  };
  return o;
}

const legend = (s) =>
  canvasTexture(512, 448, (c, w, h, bg, fg) => {
    c.fillStyle = bg;
    c.fillRect(0, 0, w, h);
    c.fillStyle = fg;
    c.font = '600 104px Geist, sans-serif';
    c.textBaseline = 'alphabetic';
    c.save();
    c.scale(1, 1.22);
    c.fillText(s, 78, (h - 84) / 1.22);
    c.restore();
  });

export function bigKey(s, x, y, z) {
  const g = prop(x, y, z),
    t = legend(s);
  t.redraw('#ffffff', INK);
  const m = addMesh(
    solid(2.42, 0.92, 2.12, 0.26, {
      p: 2.6,
      n: 27,
      taper: 0.2,
      dish: 0.11,
      uv: 'y',
    }),
    glossy('#fff', {
      map: t,
      roughness: 0.42,
      clearcoat: 0.5,
    }),
    g,
  );
  let last = -1;
  const A = color('#ffffff'),
    B = color(BLUE),
    C1 = color(INK),
    q = color();
  return {
    g,
    m,
    d: 0,
    n: 0,
    lit: 0,
    frame(hold, lit) {
      this.d += ((hold ? 1 : this.n) - this.d) * 0.35;
      this.lit += ((lit ? 1 : 0) - this.lit) * 0.25;
      m.position.y = -this.d * 0.3;
      const k = Math.round(this.lit * 10);
      if (k !== last) {
        last = k;
        t.redraw(
          '#' +
            q
              .copy(A)
              .lerp(B, k / 10)
              .getHexString(),
          '#' +
            q
              .copy(C1)
              .lerp(A, k / 10)
              .getHexString(),
        );
      }
    },
  };
}

/* A field of sound bars that rise out of the floor around the character. */

/* A field of sound bars that rise out of the floor around the character. */
export function barField(px0, cz, cx = 0) {
  const NX = stage.width < 900 ? 31 : 61,
    NZ = 17,
    n = NX * NZ,
    im = new THREE.InstancedMesh(
      new THREE.CapsuleGeometry(0.092, 3.4, 3, 9),
      new THREE.MeshPhysicalMaterial({
        roughness: 0.4,
        clearcoat: 0.4,
        envMapIntensity: 0.55,
      }),
      n,
    );
  im.frustumCulled = false;
  stage.propParent.add(im);
  const cl = new THREE.Plane(vec3(0, 1, 0), 0);
  im.material.clippingPlanes = [cl];
  const a = color('#161F3D'),
    b = color('#2F58EA'),
    c = color('#DCE6FF').multiplyScalar(1.5),
    q = color(),
    bars = [];
  for (let j = 0; j < NZ; j++)
    for (let i = 0; i < NX; i++) {
      const x = (i - (NX - 1) / 2) * 0.292,
        z = -3.9 + j * 0.36;
      bars.push({
        x,
        z,
        d: Math.hypot(x - cx, (z - cz) * 1.15),
        r: Math.random(),
        h: 0,
        cap: z > cz && Math.abs(x - cx) < 2.3 ? 0.34 + Math.max(0, Math.abs(x - cx) - 1.3) * 0.9 : 9,
        far: 1 - 0.55 * clamp((-z - 0.5) / 3.4),
      });
    }
  return {
    im,
    amp: 0,
    to: 1,
    waves: [],
    hit() {
      this.waves.push({
        t: stage.time,
        s: 1.5,
      });
    },
    frame(dt) {
      this.amp += (this.to - this.amp) * clamp(dt / 500);
      const fl = worldY(stage.floorPx);
      cl.constant = -fl;
      im.position.y = fl;
      im.position.x = worldX(px0);
      this.waves = this.waves.filter((w) => stage.time - w.t < 2600);
      bars.forEach((o, i) => {
        const hole = clamp((o.d - 1.15) * 1.6),
          wv = 0.5 + 0.5 * Math.sin(stage.time * 0.0068 - o.d * 1.75);
        let h =
          0.05 +
          this.amp *
            hole *
            (0.1 +
              stage.loudness *
                1.5 *
                wv *
                wv *
                Math.exp(-Math.max(0, o.d - 1.2) * 0.2) *
                (0.55 + 0.45 * Math.sin(o.r * 40 + stage.time * 0.009)));
        for (const w of this.waves) {
          const r = ((stage.time - w.t) / 1000) * 5.2;
          h += hole * w.s * Math.exp(-((o.d - r) ** 2) * 3) * Math.exp(-r * 0.16);
        }
        if (stage.time - pointer.on < 1400) {
          const p = pointer.w;
          if (p) h += 0.75 * hole * Math.exp(-((o.x + worldX(px0) - p.x) ** 2 + (o.z - p.z) ** 2) * 1.5);
        }
        h = Math.min(h, o.cap);
        o.h += (h - o.h) * clamp(dt / 55);
        im.setMatrixAt(i, matrix.makeTranslation(o.x, o.h - 1.792, o.z));
        const k = o.h;
        im.setColorAt(
          i,
          q
            .copy(a)
            .lerp(b, clamp(k * 2 - 0.08))
            .lerp(c, clamp((k - 0.5) * 1.05))
            .multiplyScalar(o.far),
        );
      });
      im.instanceMatrix.needsUpdate = true;
      im.instanceColor.needsUpdate = true;
    },
  };
}

/* A name on a string. */

/* A name on a string. */
export function nameTag(name, blue, px, len, top) {
  const g = prop(worldX(px), worldY(top), random(-0.5, 0.3)),
    c = document.createElement('canvas').getContext('2d');
  c.font = '600 92px Geist, sans-serif';
  const tw0 = c.measureText(name).width,
    w = Math.min(3.2, (tw0 / 92) * 0.36 + 0.62),
    h = 0.74,
    cw = Math.round(w * 256),
    t = canvasTexture(cw, Math.round(h * 256), (c, W, H) => {
      c.fillStyle = blue ? BLUE : INK;
      c.fillRect(0, 0, W, H);
      c.fillStyle = '#fff';
      c.font = '600 92px Geist, sans-serif';
      c.letterSpacing = '-2px';
      c.textAlign = 'center';
      c.textBaseline = 'middle';
      c.fillText(name, W / 2, H / 2 + 18, W - 70);
      c.fillStyle = 'rgba(255,255,255,.34)';
      c.beginPath();
      c.roundRect(W / 2 - 26, 22, 52, 14, 7);
      c.fill();
    });
  t.redraw();
  const L = len / 100 + 0.5,
    p = prop(0, 0, 0, g);
  addMesh(
    new THREE.CylinderGeometry(0.014, 0.014, L, 8),
    glossy('#8B96AB', {
      roughness: 0.6,
    }),
    p,
    0,
    -L / 2,
    0,
  );
  const b = addMesh(
    solid(w, h, 0.13, 0.16, {
      p: 2.6,
      n: 19,
      uv: 'z',
    }),
    glossy('#fff', {
      map: t,
      roughness: 0.32,
      clearcoat: 0.9,
    }),
    p,
    0,
    -L - h / 2 + 0.12,
    0,
  );
  return {
    g,
    p,
    b,
    px,
    L,
    name,
    a: random(0.2, 0.36) * oneOf([-1, 1]),
    u: 0,
    tw: random(-1.4, 1.4),
    tu: 0,
    y: L + 1.4,
    v: 0,
    frame(d) {
      this.v += (-this.y * 120 - this.v * 10) * d;
      this.y += this.v * d;
      const Q = project(g.position.x + Math.sin(this.a) * L, g.position.y - L - 0.3, g.position.z);
      const near =
        stage.time - pointer.on < 120 && Math.abs(pointer.x - Q.x) < w * 55 && Math.abs(pointer.y - Q.y) < 60
          ? pointer.vx * 0.0032
          : 0;
      this.u += (-this.a * (980 / (L * 100 + 60)) - this.u * 0.6) * d + near;
      this.a += this.u * d;
      this.tu += (-this.tw * 16 - this.tu * 1.1) * d + near * 3.4;
      this.tw += this.tu * d;
      p.position.y = this.y;
      p.rotation.set(0, this.tw * 0.55, this.a);
    },
  };
}

export function bigSwitch(px, py, z) {
  const g = prop(worldX(px), worldY(py), z);
  addMesh(
    solid(3.7, 1.5, 0.7, 0.75, {
      p: 2.15,
      n: 27,
    }),
    glossy('#3A4356', {
      roughness: 0.45,
      clearcoat: 0.6,
    }),
    g,
  );
  const inset = addMesh(
    solid(3.34, 1.14, 0.2, 0.57, {
      p: 2.1,
      n: 23,
    }),
    glossy('#222938', {
      roughness: 0.7,
      clearcoat: 0.2,
    }),
    g,
    0,
    0,
    0.29,
  );
  const k = addMesh(
    solid(1.0, 1.0, 0.62, 0.46, {
      p: 2.2,
      n: 19,
    }),
    glossy('#fff', {
      roughness: 0.28,
      clearcoat: 1,
    }),
    g,
    -1.08,
    0,
    0.5,
  );
  const a = color('#222938'),
    b = color(BLUE);
  return {
    g,
    k,
    v: 0,
    frame() {
      k.position.x = lerp(-1.08, 1.08, this.v);
      k.rotation.z = -this.v * 1.2;
      inset.material.color.copy(a).lerp(b, this.v);
      inset.material.emissive.copy(b).multiplyScalar(this.v * 0.35);
    },
  };
}

export function holdFlag(F, t0, s) {
  if (!F.g.visible) return;
  const h = rightHand.p;
  F.open = easing.out(clamp((stage.time - t0) / 620));
  F.g.position.set(h.x.v + 0.02, h.y.v - 0.06, h.z.v + 0.02);
  F.g.rotation.set(0.05, -0.12, h.rz.v * 0.7 - body.jx.v * 0.3);
  F.g.scale.setScalar(Math.max(0.001, s * easing.spring(clamp((stage.time - t0) / 800))));
  F.frame();
}

/* ---------- the page's scenes: one job for the character in every section ---------- */
