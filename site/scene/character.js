import { stage } from './state.js';
import { clamp, stepSprings, lerp, easing, random, calm } from './motion.js';
import { sfx } from './sound.js';
import { cameraSprings, worldX, worldY, floor } from './studio.js';
import {
  face,
  CALM_FACE,
  MOODS,
  moodNow,
  floorT,
  body,
  squash,
  pretendVoice,
  pointer,
  mouthColor,
  mouthTarget,
  bodyColor,
  bodyTarget,
  handTarget,
  cuffTarget,
} from './body-state.js';
import { drawFace } from './face.js';
import { bodyMesh, bodyUniforms, bodyMaterial, contactShadow } from './body.js';
import { stepHands, gloveMaterial, cuffMaterial, placeHands } from './hands.js';

export function stepCharacter(dt) {
  if (!stage.talking) stage.talkingSince = stage.time;
  if (stage.time < stage.moodEnds)
    for (const k in face)
      face[k].t = {
        ...CALM_FACE,
        ...MOODS[moodNow],
      }[k];
  else
    for (const k in face)
      face[k].t = {
        ...CALM_FACE,
        ...(MOODS[stage.restMood] || {}),
      }[k];
  if (floorT !== null) {
    stage.floorPx += (floorT - stage.floorPx) * clamp(dt / 140);
  }
  const px = body.x.v,
    n = Math.max(1, Math.ceil(dt / 8)),
    h = dt / n / 1000;
  for (let j = 0; j < n; j++) {
    stepSprings(body, h);
    stepSprings(face, h);
    stepSprings(cameraSprings, h);
    stepHands(h);
  }
  if (stage.leap) {
    const k = clamp((stage.time - stage.leap.at) / stage.leap.ms);
    body.x.v = body.x.t = lerp(stage.leap.x0, stage.leap.x, k);
    body.y.v = body.y.t = lerp(stage.leap.y0, stage.leap.y, k) - Math.sin(Math.PI * k) * stage.leap.h;
    body.x.u = body.y.u = 0;
    stage.leap.ang = stage.leap.spin * 6.2832 * easing.io(k);
    if (k >= 1) {
      const d = stage.leap.done;
      stage.leap = null;
      squash(8);
      d && d();
    }
  }
  body.jx.t = clamp(((px - body.x.v) / Math.max(1, dt)) * 0.32, -0.6, 0.6);
  stage.loudness += ((stage.talking ? pretendVoice(stage.time) : 0) - stage.loudness) * clamp(dt / 60);
  if (stage.talking && stage.soundOn && Math.random() < dt / 110) sfx.talk();
  stage.blink -= dt / 1000;
  if (stage.blink < -0.13) stage.blink = Math.random() < 0.2 ? 0.12 : random(1.6, 4.4);
  const tgt =
      stage.lookAt ||
      (stage.time - pointer.on < 4000
        ? pointer
        : {
            x: body.x.v + Math.sin(stage.time * 0.0009) * 200,
            y: body.y.v + Math.sin(stage.time * 0.0013) * 60,
          }),
    dx = tgt.x - body.x.v,
    dy = tgt.y - body.y.v,
    dl = Math.hypot(dx, dy) || 1,
    m = Math.min(1, dl / 260);
  body.lx.t = (dx / dl) * m;
  body.ly.t = (dy / dl) * m;
  const a = clamp(dt / 130);
  mouthColor.lerp(mouthTarget, a);
  bodyColor.lerp(bodyTarget, a);
  gloveMaterial.color.lerp(handTarget, a);
  cuffMaterial.color.lerp(cuffTarget, a);
  stage.cameraShake *= Math.exp(-dt / 130);
}

export function placeCharacter() {
  const breathe = calm ? 0 : Math.sin(stage.time * 0.0026) * 0.012,
    q = clamp(body.q.v * 0.085 + breathe - stage.loudness * 0.03, -0.4, 0.5),
    b = clamp(body.bar.v),
    w = body.w.v * (1 + q),
    h = body.h.v * (1 - q),
    d = lerp(Math.min(w, h) * 0.88, 30, b);
  const bob = calm || b > 0.5 ? 0 : Math.sin(stage.time * 0.0026) * 4,
    x = worldX(body.x.v),
    y = worldY(body.y.v + bob + (body.h.v - h) / 2),
    z = body.z.v / 100;
  bodyMesh.position.set(x, y, z);
  const f = 1 - b;
  bodyMesh.rotation.set(
    (body.rx.v + body.ly.v * 0.3) * f,
    (body.ry.v + body.lx.v * 0.52) * f + (stage.leap ? stage.leap.ang || 0 : 0),
    body.rz.v * 0.12 - body.lx.v * 0.03 * f,
    'YXZ',
  );
  const H = [w / 200, h / 200, d / 200],
    k = easing.io(b);
  H.forEach((v, i) => {
    const r = lerp(v, Math.min(v, 0.13), k);
    bodyUniforms.uRad.value.setComponent(i, r);
    bodyUniforms.uCore.value.setComponent(i, v - r);
    bodyUniforms.uHalf.value.setComponent(i, v);
  });
  bodyUniforms.uP.value = lerp(3.05, 2.2, k);
  bodyUniforms.uJ.value.set(body.jx.v * f * (h / 240), 0, 0.05 * f);
  bodyMaterial.color.copy(bodyColor);
  bodyUniforms.uT.value = stage.time / 1000;
  bodyUniforms.uFill.value = stage.fill;
  bodyUniforms.uFillA.value = stage.fillAlpha;
  const fl = worldY(stage.floorPx),
    up = Math.max(0, y - H[1] - fl),
    bs = clamp(1 - up / 3.2);
  contactShadow.position.set(x, fl + 0.006, z);
  contactShadow.scale.set((w / 100) * (1.15 + up * 0.2), (d / 100) * (1.3 + up * 0.2), 1);
  contactShadow.material.opacity = 0.62 * bs * bs * (1 - b);
  floor.position.y = fl;
  drawFace(w, h, b);
  placeHands();
}

/* speech bubble */
