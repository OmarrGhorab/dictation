import { stage } from '../state.js';
import {
  INK,
  BLUE,
  stageBox,
  spring,
  after,
  clearWords,
  byId,
  SKY,
  flyWords,
  calm,
  clamp,
  easing,
  random,
} from '../motion.js';
import { sfx } from '../sound.js';
import { LANGS, flagTexture, worldX, worldY, project } from '../studio.js';
import { throwConfetti, kickDust } from '../confetti.js';
import { setMood, fillColor, squash, jump, body } from '../body-state.js';
import { pose } from '../hands.js';
import { addRing } from '../rings.js';
import { say } from '../speech.js';
import { clothFlag, coin, holdFlag } from '../props.js';
import { dispose, inSection, mouthOnPage } from './shared.js';

export const languages = {
  id: 'lang',
  body: INK,
  mouth: '#FFFFFF',
  cuff: BLUE,
  p: 0.13,
  pose: 'out',
  at() {
    const b = stageBox('#orbit'),
      n = stage.width < 900;
    this.b = b;
    this.rx = n ? Math.min(b.w / 2 - 54, 250) : Math.min(470, b.w / 2 - 80);
    this.ry = n ? Math.min(290, b.h / 2 - 90) : Math.min(170, b.h / 2 - 104);
    const h = n ? 120 : 142;
    return {
      x: b.x,
      y: b.y + 24,
      w: n ? 152 : 180,
      h,
      floor: b.y + 24 + h / 2 + 40,
    };
  },
  layout() {
    if (this.B) this.B.forEach((o) => dispose(o.c));
    if (!this.F)
      inSection(this, () => {
        this.F = clothFlag(LANGS[0]);
        this.F.g.visible = false;
      });
    const A = [];
    let L = 0;
    for (let i = 0; i <= 360; i++) {
      const t = (i / 360) * 6.2832;
      if (i)
        L += Math.hypot(
          this.rx * (Math.cos(t) - Math.cos(t - 0.01745)),
          this.ry * (Math.sin(t) - Math.sin(t - 0.01745)),
        );
      A.push(L);
    }
    this.ang = (s) => {
      s = (((s % 1) + 1) % 1) * L;
      const i = Math.max(
        1,
        A.findIndex((v) => v >= s),
      );
      return ((i - 1 + (s - A[i - 1]) / (A[i] - A[i - 1])) / 360) * 6.2832;
    };
    this.rot = this.rot || 0;
    this.sp = 1;
    this.B = LANGS.map((l, i) => {
      const e = l.e,
        c = inSection(this, () => coin(l)),
        r = 50 * stage.scale * (stage.width < 900 ? 0.9 : 1.02),
        o = {
          l,
          e,
          c,
          i,
          hv: spring(1, 240, 15),
          spin: 0,
        };
      e.style.marginTop = -r + 'px';
      e.style.paddingTop = r * 2 + 6 + 'px';
      e.onclick = () => this.pick(o);
      e.onpointerenter = e.onfocus = () => {
        this.hov = o;
        o.spin += 6.2832;
        sfx.tap();
        if (stage.section === languages) {
          setMood('happy', 900);
          stage.lookAt = {
            x: o.x,
            y: o.y,
          };
        }
      };
      e.onpointerleave = e.onblur = () => {
        if (this.hov === o) {
          this.hov = null;
          stage.lookAt = null;
        }
      };
      return o;
    });
  },
  enter() {
    after(300, () => {
      pose('out', 'out', 1500, ['rest', 'rest']);
      setMood('happy', 1500);
    });
    after(2300, () => {
      if (!this.got && !this.hov) this.pick(this.B[2]);
    });
  },
  pick(o) {
    if (stage.section !== languages) return;
    stage.visit++;
    stage.leap = null;
    this.got = o;
    o.spin += 12.566;
    const l = o.l;
    stage.langCode = l.code.toUpperCase();
    sfx.leap();
    setMood('wow', 700);
    stage.lookAt = {
      x: o.x,
      y: o.y,
    };
    pose('rest', 'raise');
    flagTexture(l, true);
    fillColor.set(BLUE);
    stage.fillAlpha = 1;
    stage.fill = 0;
    this.f0 = stage.time;
    this.F.g.visible = false;
    clearWords(byId('greet'));
  },
  done() {
    this.f0 = 0;
    stage.fill = 1;
    this.dr = stage.time;
    const l = this.got.l,
      t = flagTexture(l, true),
      cols = t.cols || [BLUE, INK, SKY];
    this.F.cl.material.map = t;
    this.F.cl.material.needsUpdate = true;
    this.o0 = stage.time;
    this.F.g.visible = true;
    stage.lookAt = null;
    setMood('happy', 2600);
    squash(12);
    throwConfetti(this.a.x, this.a.y - 50, stage.width < 900 ? 50 : 90, [...cols, ...cols, BLUE]);
    addRing('rgba(59,102,245,.5)');
    pose('up', 'raise', 2400, ['rest', 'raise']);
    say(l.g + '!', 2400);
    jump(this.a.x, this.a.y, 520, 60, () => kickDust(this.a.x, stage.floorPx, 10), 1);
    const g = byId('greet');
    g.dir = l.dir;
    after(350, () => flyWords(g, l.phrase, mouthOnPage, () => squash(1.5), 0, 150));
  },
  frame(dt) {
    this.sp += ((this.hov ? 0 : 1) - this.sp) * 0.08;
    this.rot += calm ? 0 : 0.0000135 * dt * this.sp;
    const bl = this.b.l * stage.scale,
      bt = this.b.t * stage.scale;
    for (const o of this.B) {
      const t = o.hv;
      t.t = this.hov === o ? 1.2 : 1;
      t.u += (((t.t - t.v) * t.k - t.u * t.d) * dt) / 1000;
      t.v += (t.u * dt) / 1000;
      const q = this.ang(o.i / this.B.length + 0.02 + this.rot),
        z = Math.sin(q) * (stage.width < 900 ? 0.5 : 1.1);
      o.x = this.b.x + Math.cos(q) * this.rx;
      o.y = this.b.y + Math.sin(q) * this.ry;
      o.spin *= 1 - clamp(dt / 210);
      o.c.position.set(worldX(o.x), worldY(o.y) + Math.sin(stage.time * 0.002 + o.i) * 0.03, z);
      o.c.rotation.set(0, Math.sin(stage.time * 0.0011 + o.i * 1.3) * 0.32 + o.spin, 0);
      o.c.scale.setScalar(t.v * (stage.width < 900 ? 0.86 : 0.94));
      const p = project(o.c.position.x, o.c.position.y, z);
      o.e.style.transform = `translate(${p.x * stage.scale - bl}px,${p.y * stage.scale - bt}px)`;
    }
    if (stage.section !== this) return;
    if (this.f0) {
      const k = clamp((stage.time - this.f0) / 1100);
      stage.fill = easing.io(k) * 0.97;
      if (Math.random() < dt / 200) body.jx.u += random(-1, 1);
      if (k >= 1) this.done();
    }
    if (this.dr) {
      stage.fillAlpha = 1 - clamp((stage.time - this.dr) / 900);
      if (!stage.fillAlpha) this.dr = 0;
    }
    holdFlag(this.F, this.o0 || 0, stage.width < 900 ? 0.78 : 1);
  },
  leave() {
    stage.fillAlpha = 0;
    this.f0 = this.dr = 0;
    this.got = null;
    this.hov = null;
    this.F.g.visible = false;
  },
};

/* the app window: Blood draws the rooms, this makes the character live in them */
