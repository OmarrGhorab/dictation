import * as THREE from 'three';
import { stage } from './state.js';
import { WHITE, calm, clamp, hopLetters, byId, ink2d, easing, STEPPED, clock } from './motion.js';
import { sfx } from './sound.js';
import {
  aimCamera,
  vec3,
  renderer,
  cameraSprings,
  camera,
  CAMERA_DISTANCE,
  worldX,
  worldY,
  keyLight,
  rimLight,
  floor,
  world,
} from './studio.js';
import { kickDust, stepParticles } from './confetti.js';
import {
  body,
  bodyTarget,
  mouthTarget,
  handTarget,
  cuffTarget,
  moveBody,
  squash,
  setMood,
  jump,
  pointer,
} from './body-state.js';
import { bodyMaterial, contactShadow } from './body.js';
import { pose } from './hands.js';
import { stepCharacter, placeCharacter } from './character.js';
import { placeSpeech } from './speech.js';
import { hero } from './sections/hero.js';
import { tryIt } from './sections/try.js';
import { assistant } from './sections/assistant.js';
import { offline } from './sections/offline.js';
import { languages } from './sections/languages.js';
import { rooms } from './sections/rooms.js';
import { questions } from './sections/questions.js';
import { download } from './sections/download.js';
import { ending } from './sections/end.js';
import { fitMark } from './wordmark.js';

/* ---------- moving between sections, input, and the loop ---------- */
export const SECTIONS = [hero, tryIt, assistant, offline, languages, rooms, questions, download, ending];

export function goTo(s, again) {
  if (stage.section === s && !again) return;
  const o = stage.section,
    a = s.a;
  if (o && o.leave) o.leave();
  stage.visit++;
  stage.holding = false;
  stage.talking = 0;
  stage.lookAt = null;
  stage.pointAt = null;
  stage.poseEnds = 0;
  stage.moodEnds = 0;
  stage.restMood = '';
  stage.leap = null;
  stage.keyboardAt = null;
  body.rz.t = body.ry.t = body.rx.t = body.z.t = 0;
  body.bar.t = 0;
  stage.fillAlpha = 0;
  if (stage.sayEnds) stage.sayEnds = stage.time;
  stage.section = s;
  stage.handsShown = true;
  castShadows();
  bodyMaterial.clippingPlanes = null;
  bodyTarget.set(s.body);
  mouthTarget.set(s.mouth);
  handTarget.set(WHITE);
  cuffTarget.set(s.cuff);
  moveBody({
    w: a.w,
    h: a.h,
  });
  if (s.boot) return;
  const vt = scrollY / stage.scale,
    vb = (scrollY + stage.height) / stage.scale;
  if (body.y.v < vt - 300 || body.y.v > vb + 300) {
    body.y.v = body.y.t = body.y.v < vt ? vt - 200 : vb + 200;
    body.x.v = body.x.t = a.x;
  }
  const dy = Math.abs(a.y - body.y.v);
  squash(8);
  pose('up');
  setMood('wow', 700);
  sfx.leap();
  stage.floorPx = a.floor;
  aimCamera({
    x: a.px || a.x,
    y: a.py || a.y,
    p: s.p,
  });
  jump(
    a.x,
    a.y,
    calm ? 1 : clamp(560 + dy * 0.35, 560, 900),
    again ? 120 : clamp(170 - dy * 0.1, 60, 170),
    () => {
      stage.cameraShake = 0.6;
      sfx.land();
      if (a.edge) {
        stage.perchEdge = a.y - a.edge;
      } else kickDust(a.x, a.floor - 6, 16);
      pose(s.pose || 'rest');
      stage.moodEnds = 0;
      if (!again && s !== hero) hopLetters(document.querySelector('#' + s.id + ' h2'));
      s.enter();
    },
    calm ? 0 : a.x < body.x.v ? -1 : 1,
  );
  if (a.edge) stage.perchEdge = a.y - a.edge;
}
/* only the current section's props throw shadows, so they never land on a neighbour */

/* only the current section's props throw shadows, so they never land on a neighbour */
function castShadows() {
  for (const s of SECTIONS)
    s.g.traverse((o) => {
      if (o.isMesh) {
        if (o._c === undefined) o._c = o.castShadow;
        o.castShadow = o._c && s === stage.section;
      }
    });
}

const perchClip = [new THREE.Plane(vec3(0, 1, 0), 0)];

/* put everything where the page's boxes are */

/* put everything where the page's boxes are */
let fittedWidth = 0;

export function fit(force) {
  const w = document.documentElement.clientWidth,
    h = innerHeight;
  if (!force && w === fittedWidth && Math.abs(h - stage.height) < 130) return;
  fittedWidth = w;
  stage.width = w;
  stage.height = h;
  stage.pad = Math.round(stage.height * 0.14);
  stage.scale =
    stage.width < 900 ? clamp(stage.width / 640, 0.55, 1.05) : clamp(stage.width / 1280, 0.74, 1.45);
  fitMark();
  const cs = [byId('gl'), byId('fx')];
  cs.forEach((c) => {
    c.style.width = stage.width + 'px';
    c.style.height = stage.height + 2 * stage.pad + 'px';
  });
  byId('fx').width = stage.width;
  byId('fx').height = stage.height + 2 * stage.pad;
  renderer.setPixelRatio(clamp(devicePixelRatio || 1, 1, 1.75) * stage.quality);
  renderer.setSize(stage.width, stage.height + 2 * stage.pad, false);
  for (const s of SECTIONS) {
    s.el = byId(s.id);
    const b = s.el.getBoundingClientRect();
    s.t = b.top + scrollY;
    s.b = s.id === 'try' || s.id === 'lang' ? s.b : 0;
    s.top = (b.top + scrollY) / stage.scale;
    s.bot = (b.bottom + scrollY) / stage.scale;
    s.a = s.at();
    s.layout && s.layout(s.a);
  }
  if (stage.section) {
    const a = stage.section.a;
    stage.leap = null;
    body.x.v = body.x.t = a.x;
    body.y.v = body.y.t = a.y;
    stage.floorPx = a.floor;
    cameraSprings.x.v = cameraSprings.x.t = a.px || a.x;
    cameraSprings.y.v = cameraSprings.y.t = a.py || a.y;
    const c = stage.section;
    goTo(c, true);
  }
}

export const nearestSection = () => {
  const m = (scrollY + stage.height * 0.52) / stage.scale;
  let b = null,
    d = 1e9;
  for (const s of SECTIONS) {
    let k = Math.abs(s.a.y - m);
    if (m > s.top && m < s.bot) k *= 0.55;
    if (s === stage.section) k -= 70;
    if (k < d) {
      d = k;
      b = s;
    }
  }
  return scrollY + stage.height > document.documentElement.scrollHeight - 60 ? ending : b;
};

function effects(dt) {
  const d = dt / 1000;
  ink2d.setTransform(1, 0, 0, 1, 0, 0);
  ink2d.clearRect(0, 0, stage.width, stage.height + 2 * stage.pad);
  ink2d.setTransform(stage.scale, 0, 0, stage.scale, 0, -stage.top);
  for (const r of stage.rings) {
    r.a += d;
    ink2d.strokeStyle = r.c;
    ink2d.globalAlpha = clamp(1 - r.a / 1.1) ** 1.5;
    ink2d.lineWidth = 2 + 7 * clamp(1 - r.a);
    ink2d.beginPath();
    ink2d.arc(r.x, r.y, r.r0 + easing.out(clamp(r.a / 1.3)) * 330, 0, 7);
    ink2d.stroke();
    ink2d.globalAlpha = 1;
  }
  stage.rings = stage.rings.filter((r) => r.a < 1.1);
}

const shiftLens = () => {
  const hw = stage.width / stage.scale / 200,
    hh = (stage.height + 2 * stage.pad) / stage.scale / 200,
    n = 0.5,
    f = 120,
    nx = ((cameraSprings.x.v * stage.scale) / stage.width) * 2 - 1,
    ny = 1 - ((cameraSprings.y.v * stage.scale - stage.top) / (stage.height + 2 * stage.pad)) * 2;
  camera.projectionMatrix.set(
    CAMERA_DISTANCE / hw,
    0,
    -nx,
    0,
    0,
    CAMERA_DISTANCE / hh,
    -ny,
    0,
    0,
    0,
    -(f + n) / (f - n),
    (-2 * f * n) / (f - n),
    0,
    0,
    -1,
    0,
  );
  camera.projectionMatrixInverse.copy(camera.projectionMatrix).invert();
};

export function placeCamera() {
  const y = cameraSprings.yw.v + cameraSprings.px.v * 0.05,
    p = Math.max(0.01, cameraSprings.p.v + cameraSprings.py.v * 0.025),
    sx = Math.sin(stage.time * 0.09) * stage.cameraShake * 0.07,
    sy = Math.cos(stage.time * 0.113) * stage.cameraShake * 0.09,
    cx = worldX(cameraSprings.x.v),
    cy = worldY(cameraSprings.y.v);
  /* the camera circles a pivot, and the lens shifts so the pivot stays glued to its place on the page */
  camera.position.set(
    cx + Math.sin(y) * Math.cos(p) * CAMERA_DISTANCE + sx,
    cy + Math.sin(p) * CAMERA_DISTANCE + sy,
    Math.cos(y) * Math.cos(p) * CAMERA_DISTANCE,
  );
  camera.lookAt(cx + sx, cy + sy, 0);
  camera.updateMatrixWorld();
  shiftLens();
  keyLight.target.position.set(cx, cy, 0);
  keyLight.position.set(cx - 3.2, cy + 10, 7.5);
  rimLight.target.position.set(cx, cy, 0);
  rimLight.position.set(cx + 6, cy + 3, -6);
  floor.position.x = cx;
}

export function step(dt) {
  stage.time += dt;
  if (STEPPED) stage.top = scrollY - stage.pad;
  clock();
  const a = scrollY / stage.scale - 400,
    b = (scrollY + stage.height) / stage.scale + 400;
  for (const s of SECTIONS) {
    const v = s.bot > a && s.top < b;
    s.g.visible = v;
    if (v && s.frame) s.frame(dt);
  }
  if (stage.section && !hero.boot) {
    const n = nearestSection();
    if (n !== stage.section) goTo(n);
  }
  stepCharacter(dt);
  placeSpeech();
  stepParticles(dt);
  cameraSprings.px.t = calm ? 0 : (pointer.cx / stage.width) * 2 - 1;
  cameraSprings.py.t = calm ? 0 : (pointer.cy / stage.height) * 2 - 1;
  pointer.vx *= 0.8;
  const e = stage.section && stage.section.a.edge;
  if (e && (!stage.leap || stage.time - stage.leap.at > stage.leap.ms * 0.6)) {
    perchClip[0].constant = -worldY(e);
    bodyMaterial.clippingPlanes = perchClip;
  } else bodyMaterial.clippingPlanes = null;
  contactShadow.visible = floor.visible = !e;
}

const raycaster = new THREE.Raycaster();

const floorPlane = new THREE.Plane(vec3(0, 1, 0), 0);

const screenPoint = new THREE.Vector2();

export function draw() {
  stage.top = scrollY - stage.pad;
  const t = `translateY(${stage.top}px)`;
  renderer.domElement.style.transform = t;
  ink2d.canvas.style.transform = t;
  placeCamera();
  placeCharacter();
  effects(stage.frameMs);
  if (stage.time - pointer.on < 1500 && stage.section === offline) {
    screenPoint.set(
      ((pointer.x * stage.scale) / stage.width) * 2 - 1,
      1 - ((pointer.y * stage.scale - stage.top) / (stage.height + 2 * stage.pad)) * 2,
    );
    raycaster.setFromCamera(screenPoint, camera);
    floorPlane.constant = -worldY(stage.floorPx);
    pointer.w = raycaster.ray.intersectPlane(floorPlane, pointer.w || vec3());
  }
  renderer.render(world, camera);
}
