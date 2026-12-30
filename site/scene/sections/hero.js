import { stage } from '../state.js';
import { INK, SKY, stageBox, after, addElement, clamp, tween, random, byId, flyWords } from '../motion.js';
import { sfx } from '../sound.js';
import { body, setMood, squash } from '../body-state.js';
import { pose } from '../hands.js';
import { keyboard } from '../props.js';
import { dispose, inSection } from './shared.js';

export const hero = {
  id: 'hero',
  body: INK,
  mouth: '#7C9BFF',
  cuff: SKY,
  p: 0.17,
  pose: 'type',
  at() {
    const b = stageBox('#hero .spot'),
      n = stage.width < 900,
      w = n ? 230 : Math.min(330, b.w * 0.62, b.h * 0.62),
      h = w * 0.79;
    return {
      x: b.x + (n ? 0 : 10),
      y: n ? b.b - 64 - h * 0.72 : Math.max(b.t + h * 0.5 + 70, b.b - 150 - h * 0.68),
      w,
      h,
      floor: b.b + 30,
    };
  },
  layout(a) {
    if (this.k) dispose(this.k.g);
    inSection(this, () => {
      this.k = keyboard(a.x, a.y + a.h * 0.68, 1.15);
      if (stage.width < 900) this.k.g.scale.setScalar(0.8);
    });
  },
  L: [
    ['Mail to Sam', 'yes, thursday works', 'Yes, Thursday works.'],
    ['Family chat', 'running five minutes late', 'Running five minutes late.'],
    ['Shopping list', 'milk, eggs and coriander', 'Milk, eggs and coriander.'],
    ['Chat with Priyanka', 'can you send me the file?', 'Can you send me the file?'],
    ['Notes', 'call the framer before lunch', 'Call the framer before lunch.'],
  ],
  i: 1,
  enter() {
    pose('type');
    after(this.boot ? 2400 : 700, () => this.go());
    this.boot = 0;
  },
  go() {
    const [app, a, b] = this.L[this.i++ % this.L.length],
      side = stage.width < 600 ? (this.i % 2 ? 1 : -1) : 1,
      e = addElement('<div class="bub"></div>');
    e.textContent = '\u201C' + a + '\u201D';
    this.e = e;
    const w = e.offsetWidth,
      cx = body.x.v * stage.scale,
      cy = body.y.v * stage.scale,
      r = (body.w.v / 2) * stage.scale,
      x = clamp(side > 0 ? stage.width - w - 24 : 20, 12, stage.width - w - 12),
      y = cy - r * (stage.width < 900 ? 1.05 : 1.12) - 60 - (this.i % 2) * 26;
    e.style.left = x + 'px';
    e.style.top = y + 'px';
    stage.lookAt = {
      x: (x + w / 2) / stage.scale,
      y: y / stage.scale,
    };
    setMood('wow', 500);
    sfx.swish();
    tween(
      e,
      {
        x: [side * (w + 60), 0],
        r: [side * 12, random(-3, 3)],
        o: [0, 1],
      },
      800,
      0,
      'spring',
    );
    after(520, () => {
      setMood('listen', 1500);
      side > 0 ? pose('type', 'ear') : pose('ear', 'type');
    });
    after(1500, () => {
      const tx = cx + side * (r + 4) - x - w / 2,
        ty = cy - 20 * stage.scale - y - 22;
      tween(
        e,
        {
          x: tx,
          y: ty,
          s: 0.12,
          r: side * 20,
        },
        420,
        0,
        'in',
        () => {
          e.remove();
          squash(7);
          sfx.pop();
          setMood('focus', 1700);
          pose('type');
          stage.lookAt = {
            x: body.x.v - 40,
            y: body.y.v + 260,
          };
          byId('where').textContent = app;
          for (let q = 0; q < 13; q++)
            after(120 + q * random(70, 86), () => {
              this.k.any();
              body.jx.u += random(-1.6, 1.6);
            });
          after(330, () =>
            flyWords(
              byId('paper'),
              b,
              () => ({
                x: cx + random(-90, 90) * stage.scale,
                y: cy + body.h.v * 0.66 * stage.scale,
              }),
              0,
              () => {
                after(350, () => {
                  stage.lookAt = null;
                  setMood('proud', 1300);
                  squash(3);
                });
                after(2300, () => this.go());
              },
              150,
            ),
          );
        },
      );
    });
  },
  frame(dt) {
    this.k.frame(dt);
  },
  leave() {
    this.e && this.e.remove();
    stage.keyboardAt = null;
  },
};
