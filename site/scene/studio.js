import * as THREE from 'three';
import { stage } from './state.js';
import { byId, STEPPED, spring, random } from './motion.js';

/* ---------- the 3D stage: 1 unit = 100 px on the page ---------- */
export const worldX = (px) => px / 100;

export const worldY = (py) => -py / 100;

export const vec3 = (x = 0, y = 0, z = 0) => new THREE.Vector3(x, y, z);

export const color = (c) => new THREE.Color(c);

export const renderer = new THREE.WebGLRenderer({
  canvas: byId('gl'),
  alpha: true,
  antialias: true,
  powerPreference: 'high-performance',
  preserveDrawingBuffer: STEPPED,
});

renderer.setClearColor(0, 0);

renderer.toneMapping = THREE.NeutralToneMapping;

renderer.toneMappingExposure = 1.02;

renderer.shadowMap.enabled = true;

renderer.shadowMap.type = THREE.PCFShadowMap;

renderer.localClippingEnabled = true;

export const world = new THREE.Scene();

export const camera = new THREE.PerspectiveCamera(26, 1, 0.5, 120);

export const CAMERA_DISTANCE = 3.6 / Math.tan((13 * Math.PI) / 180);

export const cameraSprings = {
  x: spring(0, 60, 16),
  y: spring(0, 60, 16),
  p: spring(0.12, 46, 13),
  yw: spring(0, 46, 13),
  px: spring(0, 30, 11),
  py: spring(0, 30, 11),
};

export const aimCamera = (o) => {
  for (const k in o) cameraSprings[k].t = o[k];
};

/* A softbox studio to reflect in the glossy surfaces. */

/* A softbox studio to reflect in the glossy surfaces. */
{
  const s = new THREE.Scene(),
    b = (w, h, x, y, z, c, i) => {
      const m = new THREE.Mesh(
        new THREE.PlaneGeometry(w, h),
        new THREE.MeshBasicMaterial({
          color: color(c).multiplyScalar(i),
          side: 2,
          toneMapped: false,
        }),
      );
      m.position.set(x, y, z);
      m.lookAt(0, 0, 0);
      s.add(m);
    };
  const sky = new THREE.Mesh(
    new THREE.SphereGeometry(30, 32, 16),
    new THREE.ShaderMaterial({
      side: 1,
      vertexShader:
        'varying vec3 p;void main(){p=normalize(position);gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);}',
      fragmentShader:
        'varying vec3 p;void main(){vec3 a=vec3(.10,.13,.24),b=vec3(.62,.70,.95);gl_FragColor=vec4(mix(a,b,smoothstep(-.35,.9,p.y)),1.);}',
    }),
  );
  s.add(sky);
  b(9, 5, -4, 11, 5, '#ffffff', 7);
  b(2, 11, -12, 2, 3, '#ffffff', 5.5);
  b(2, 12, 12, 3, -2, '#8FA9FF', 9);
  b(14, 2, 0, 2, -13, '#8FA9FF', 4);
  b(6, 1.2, 6, 7, 10, '#ffffff', 4);
  const g = new THREE.PMREMGenerator(renderer);
  world.environment = g.fromScene(s, 0.025).texture;
  world.environmentIntensity = 0.72;
  g.dispose();
}

export const keyLight = new THREE.DirectionalLight('#ffffff', 2.1);

keyLight.position.set(-3.2, 10, 7.5);

keyLight.castShadow = true;

keyLight.shadow.mapSize.set(2048, 2048);

Object.assign(keyLight.shadow.camera, {
  left: -9,
  right: 9,
  top: 8,
  bottom: -8,
  near: 1,
  far: 30,
});

keyLight.shadow.radius = 7;

keyLight.shadow.bias = -0.0004;

keyLight.shadow.normalBias = 0.03;

export const rimLight = new THREE.DirectionalLight('#8FA9FF', 1.6);

rimLight.position.set(6, 3, -6);

world.add(
  keyLight,
  keyLight.target,
  rimLight,
  rimLight.target,
  new THREE.HemisphereLight('#ffffff', '#5a6a9a', 0.55),
);

export const floor = new THREE.Mesh(
  new THREE.PlaneGeometry(60, 40),
  new THREE.ShadowMaterial({
    color: '#0B1230',
    opacity: 0.2,
  }),
);

floor.rotation.x = -Math.PI / 2;

floor.receiveShadow = true;

world.add(floor);

/* Rounded solids. Every direction on a cube-sphere is pushed out to a rounded box; normals come from the surface itself. */
export function solid(w, h, d, r, { p = 2.5, n = 15, taper = 0, dish = 0, uv = '' } = {}) {
  const g = new THREE.BoxGeometry(2, 2, 2, n, n, n),
    P = g.attributes.position,
    N = g.attributes.normal,
    U = g.attributes.uv,
    hx = w / 2,
    hy = h / 2,
    hz = d / 2,
    rx = Math.min(r, hx),
    ry = Math.min(r, hy),
    rz = Math.min(r, hz);
  const f = (v) => {
    const l = (Math.abs(v.x) ** p + Math.abs(v.y) ** p + Math.abs(v.z) ** p) ** (-1 / p),
      o = vec3(
        Math.sign(v.x) * (hx - rx) + v.x * l * rx,
        Math.sign(v.y) * (hy - ry) + v.y * l * ry,
        Math.sign(v.z) * (hz - rz) + v.z * l * rz,
      );
    if (taper) {
      const k = 1 - taper * (o.y / h + 0.5);
      o.x *= k;
      o.z *= k;
    }
    if (dish && o.y > 0) {
      const a = o.x / hx,
        b = o.z / hz;
      o.y -= dish * Math.max(0, 1 - a * a * 1.5) * Math.max(0, 1 - b * b * 1.5) * (o.y / hy);
    }
    return o;
  };
  const v = vec3(),
    a = vec3(),
    b = vec3(),
    e = 0.012;
  for (let i = 0; i < P.count; i++) {
    v.fromBufferAttribute(P, i).normalize();
    a.set(v.y, v.z, -v.x).cross(v).normalize();
    b.crossVectors(v, a);
    const s = (q, k) => f(v.clone().addScaledVector(q, k)),
      A = s(a, e).sub(s(a, -e)),
      B = s(b, e).sub(s(b, -e)),
      o = f(v),
      m = A.cross(B).normalize();
    P.setXYZ(i, o.x, o.y, o.z);
    if (m.lengthSq() > 0.5) N.setXYZ(i, m.x, m.y, m.z);
    else N.setXYZ(i, v.x, v.y, v.z);
    if (uv === 'z') U.setXY(i, o.x / w + 0.5, o.y / h + 0.5);
    if (uv === 'y') U.setXY(i, o.x / w + 0.5, 0.5 - o.z / d);
  }
  g.computeBoundingSphere();
  return g;
}

export const glossy = (c, o = {}) =>
  new THREE.MeshPhysicalMaterial({
    color: c,
    roughness: 0.38,
    clearcoat: 0.6,
    clearcoatRoughness: 0.18,
    ...o,
  });

export const addMesh = (g, m, par, x = 0, y = 0, z = 0, sh = true) => {
  const q = new THREE.Mesh(g, m);
  q.position.set(x, y, z);
  q.castShadow = sh;
  q.receiveShadow = true;
  par && par.add(q);
  return q;
};

export const canvasTexture = (w, h, draw) => {
  const c = document.createElement('canvas');
  c.width = w;
  c.height = h;
  const t = new THREE.CanvasTexture(c);
  t.colorSpace = THREE.SRGBColorSpace;
  t.anisotropy = 4;
  t.redraw = (...a) => {
    draw(c.getContext('2d'), w, h, ...a);
    t.needsUpdate = true;
  };
  return t;
};

/* Flags for the coins and the cloth, drawn from the same files as the list. The ten languages come from the page. */

/* Flags for the coins and the cloth, drawn from the same files as the list. The ten languages come from the page. */
export const LANGS = [...document.querySelectorAll('#orbit .lg')].map((e) => ({
  e,
  n: e.dataset.name,
  g: e.querySelector('b').textContent,
  code: e.dataset.code,
  flag: e.dataset.flag,
  phrase: e.dataset.phrase,
  dir: e.dataset.dir,
}));

export const langNamed = (n) => LANGS.find((l) => l.n === n);

const flagTextures = {};

export function flagTexture(l, cloth) {
  const id = l.flag + (cloth ? 1 : 0);
  if (flagTextures[id]) return flagTextures[id];
  const w = cloth ? 640 : 320,
    h = cloth ? 448 : 320,
    t = canvasTexture(w, h, (c, w, h, im) => {
      c.fillStyle = '#EEF0F4';
      c.fillRect(0, 0, w, h);
      if (im) c.drawImage(im, 0, 0, w, h);
    });
  t.redraw();
  const im = new Image();
  im.width = w;
  im.height = h;
  im.onload = () => {
    t.redraw(im);
    try {
      const d = t.image.getContext('2d').getImageData(0, 0, w, h).data,
        m = {};
      for (let i = 0; i < 4000; i++) {
        const q = 4 * Math.floor(random(0, w * h)),
          k = [d[q] >> 5, d[q + 1] >> 5, d[q + 2] >> 5].join();
        (m[k] = m[k] || [0, d[q], d[q + 1], d[q + 2]])[0]++;
      }
      t.cols = Object.values(m)
        .sort((a, b) => b[0] - a[0])
        .slice(0, 4)
        .filter((c) => c[0] > 120)
        .map((c) => `rgb(${c[1]},${c[2]},${c[3]})`);
    } catch {
      t.cols = null; // no colors: the confetti falls back to its own
    }
  };
  im.src = l.flag;
  return (flagTextures[id] = t);
}

/* a point in 3D to stage pixels on the page */
const projected = vec3();

export const project = (x, y, z) => {
  projected.set(x, y, z).project(camera);
  return {
    x: ((projected.x + 1) * stage.width) / stage.scale / 2,
    y: (((1 - projected.y) * (stage.height + 2 * stage.pad)) / 2 + stage.top) / stage.scale,
  };
};
