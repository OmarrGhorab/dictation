import { stage } from '../state.js';
import { OS } from '../computer.js';
import {
  INK,
  SKY,
  stageBox,
  byId,
  after,
  flyWords,
  pageRect,
  addElement,
  tween,
  calm,
  clearWords,
} from '../motion.js';
import { sfx } from '../sound.js';
import { setMood, squash, jump } from '../body-state.js';
import { pose } from '../hands.js';
import { say } from '../speech.js';
import { perchOn } from './shared.js';

const PICKED = {
  win: ['Windows', 'Hello from Windows.', 'Windows it is.'],
  mac: ['Mac', 'Hello from your Mac.', 'M1 or newer? Nice.'],
  'mac-intel': ['Mac', 'Hello from your Intel Mac.', 'Intel works too.'],
  linux: ['Linux', 'Hello from Linux.', 'Linux it is.'],
};

export const download = {
  id: 'download',
  body: INK,
  mouth: '#7C9BFF',
  cuff: SKY,
  p: 0.08,
  pose: 'perch',
  i: 0,
  L: ['It sits right here.', 'Click anywhere, hold two keys, talk.', 'No window to keep open.'],
  at() {
    const p = stageBox('#lap'),
      w = stage.width < 900 ? 200 : Math.min(262, p.w * 0.5);
    return perchOn(p.x, p.t + 3, w, w * 0.79);
  },
  init() {
    this.bg = getComputedStyle(byId('scr')).backgroundColor;
  },
  type(t, then) {
    stage.talking = 1;
    setMood('listen', 1300);
    const n = byId('pill');
    after(900, () =>
      flyWords(
        byId('typed'),
        t,
        () => {
          const p = pageRect(n);
          return {
            x: p.x + p.w / 2,
            y: p.y,
          };
        },
        () => squash(1.2),
        () => {
          stage.talking = 0;
          setMood('happy', 1200);
          then && after(2200, then);
        },
        150,
      ),
    );
  },
  loop() {
    this.type(this.L[this.i++ % this.L.length], () => this.loop());
  },
  enter() {
    after(500, () => {
      const b = stageBox('#dbtn');
      stage.lookAt = {
        x: b.x,
        y: b.y,
      };
      say(OS ? PICKED[OS][0] + ', right?' : 'Which one\u2019s yours?', 2300);
      setMood('happy', 900);
    });
    after(2700, () => {
      stage.lookAt = null;
      this.loop();
    });
  },
  /* Blood has already switched the picture; the new wallpaper grows over the old one */
  pick(k) {
    const s = byId('scr'),
      t = PICKED[k][1],
      old = this.bg;
    s.style.background = '';
    this.bg = getComputedStyle(s).backgroundColor;
    const b = addElement(
        '<i class="wipe"></i>',
        `background:${this.bg};left:50%;top:0`,
        s.querySelector('.wipes'),
      ),
      r = s.getBoundingClientRect();
    s.style.background = old;
    tween(
      b,
      {
        s: [2, Math.hypot(r.width, r.height) / 4],
      },
      calm ? 1 : 520,
      0,
      'io',
      () => {
        s.style.background = '';
        b.remove();
      },
    );
    stage.tweens[stage.tweens.length - 1].g = -1;
    if (stage.section !== this) return;
    stage.visit++;
    stage.lookAt = null;
    stage.talking = 0;
    stage.leap = null;
    clearWords(byId('typed'));
    sfx.pop();
    pose('up');
    jump(this.a.x, this.a.y, 480, 70, () => {
      pose('perch');
      squash(10);
      stage.cameraShake = 0.25;
      this.type(t, () => this.loop());
    });
    say(PICKED[k][2], 1900);
  },
  frame() {
    const on = stage.section === this;
    [...byId('pill').children].forEach((b, i) => {
      if (i < 9)
        b.style.height =
          (on ? 4 + 20 * stage.loudness * Math.abs(Math.sin(stage.time * 0.01 + i * 1.7)) : 4) + 'px';
    });
  },
};
