import * as THREE from 'three';
import { stage } from './state.js';
import { clamp } from './motion.js';
import { body, face, mouthColor } from './body-state.js';

/* its face lives under the glass, drawn fresh every frame */
const FACE_W = 1024;

const FACE_H = 768;

const faceCanvas = document.createElement('canvas');

faceCanvas.width = FACE_W;

faceCanvas.height = FACE_H;

const facePen = faceCanvas.getContext('2d');

export const faceTexture = new THREE.CanvasTexture(faceCanvas);

faceTexture.colorSpace = THREE.SRGBColorSpace;

faceTexture.generateMipmaps = false;

faceTexture.minFilter = THREE.LinearFilter;

const pill = (x, y, w, h, r) => {
  facePen.beginPath();
  facePen.roundRect(x, y, w, h, Math.max(0, Math.min(r, w / 2, h / 2)));
  facePen.fill();
};

export function drawFace(w, h, b) {
  facePen.setTransform(1, 0, 0, 1, 0, 0);
  facePen.clearRect(0, 0, FACE_W, FACE_H);
  const sx = FACE_W / w,
    sy = FACE_H / h;
  facePen.setTransform(sx, 0, 0, sy, FACE_W / 2, FACE_H / 2);
  const f = 1 - clamp(b * 2.2);
  if (f > 0) {
    facePen.globalAlpha = f;
    const ox = body.lx.v * w * 0.045,
      oy = body.ly.v * h * 0.05 - h * 0.03,
      low = clamp(face.low.v),
      bl = stage.blink < 0 ? 1 : 0;
    if (face.blush.v > 0.02) {
      facePen.globalAlpha = f * clamp(face.blush.v) * 0.5;
      facePen.fillStyle = '#' + mouthColor.getHexString();
      for (const s of [-1, 1]) {
        facePen.beginPath();
        facePen.ellipse(ox + s * w * 0.245, oy + h * 0.1, w * 0.045, h * 0.032, 0, 0, 7);
        facePen.fill();
      }
      facePen.globalAlpha = f;
    }
    for (const s of [-1, 1]) {
      const wk = clamp(s > 0 ? face.wink.v : 0),
        L = Math.max(low, wk),
        ew = w * 0.074 * face.big.v,
        eh = Math.max(
          ew * 0.5,
          h * 0.285 * face.big.v * face.open.v * (1 - clamp(L * 1.75)) * (bl ? 0.12 : 1),
        ),
        x = ox + s * w * 0.158,
        y = oy - h * 0.085;
      facePen.save();
      facePen.translate(x, y);
      facePen.fillStyle = facePen.strokeStyle = '#fff';
      if (L > 0.5) {
        const k = (L - 0.5) * 2,
          z = w * 0.056 * (0.7 + 0.3 * k),
          cv = h * 0.07 * k;
        facePen.lineWidth = ew * 0.62;
        facePen.lineCap = 'round';
        facePen.beginPath();
        facePen.moveTo(-z, cv * 0.5);
        facePen.bezierCurveTo(-z * 0.62, -cv * 0.95, z * 0.62, -cv * 0.95, z, cv * 0.5);
        facePen.stroke();
      } else {
        facePen.beginPath();
        facePen.rect(-w * 0.13, -h * 0.3, w * 0.26, h * 0.6);
        facePen.clip();
        pill(-ew / 2, -eh / 2, ew, eh, ew / 2);
        const lid = clamp(face.lid.v) * (1 - L * 2);
        if (!bl && (lid > 0.01 || Math.abs(face.tilt.v) > 0.01)) {
          facePen.globalCompositeOperation = 'destination-out';
          facePen.translate(0, -eh / 2 + eh * lid);
          facePen.rotate(s * face.tilt.v);
          facePen.fillRect(-ew * 3, -eh * 2, ew * 6, eh * 2 - (lid < 0.01 ? eh * 0.02 : 0));
        }
      }
      facePen.restore();
    }
    const o = clamp(face.o.v, 0, 1.2),
      mw = w * 0.027;
    facePen.fillStyle = '#' + mouthColor.getHexString();
    facePen.shadowColor = facePen.fillStyle;
    facePen.shadowBlur = 16 + 30 * stage.loudness;
    for (let i = 0; i < 7; i++) {
      const u = (i - 3) / 3,
        env = 1 - 0.55 * u * u,
        curve = -face.smile.v * (u * u - 0.45) * h * 0.052 * (1 - stage.loudness * 0.7) * (1 - o),
        v =
          mw +
          h *
            (0.3 * stage.loudness * env * (0.45 + 0.55 * Math.abs(Math.sin(stage.time * 0.012 + i * 1.9))) +
              0.21 * o * Math.sqrt(Math.max(0, 1 - u * u * 0.93)));
      pill(ox + u * w * 0.092 - mw / 2, oy + h * 0.215 - v / 2 + curve, mw, v, mw / 2);
    }
    facePen.shadowBlur = 0;
  }
  const g = clamp(b * 2.4 - 1.4);
  if (g > 0) {
    facePen.globalAlpha = g;
    facePen.fillStyle = '#7F9DFF';
    for (let i = 0; i < 14; i++) {
      const v =
        3 +
        19 *
          stage.loudness *
          Math.abs(Math.sin(stage.time * 0.01 + i * 1.7)) *
          (1 - (0.5 * Math.abs(i - 6.5)) / 7);
      pill(-94 + i * 7, -v / 2, 3, v, 1.5);
    }
    facePen.font = '500 15px Geist, sans-serif';
    facePen.fillStyle = '#C3C9D4';
    facePen.textBaseline = 'middle';
    facePen.fillText(
      '0:0' + (stage.talking ? Math.floor((stage.time - stage.talkingSince) / 1000) % 10 : 0),
      18,
      1,
    );
    facePen.fillStyle = '#333B4B';
    pill(60, -12, 36, 24, 6);
    facePen.fillStyle = '#F5F7FB';
    facePen.font = '600 13px Geist, sans-serif';
    facePen.textAlign = 'center';
    facePen.fillText(stage.langCode, 78, 1);
    facePen.textAlign = 'left';
  }
  facePen.globalAlpha = 1;
  faceTexture.needsUpdate = true;
}
