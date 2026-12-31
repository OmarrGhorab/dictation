import { stage } from '../state.js';
import {
  byId,
  INK,
  SKY,
  stageBox,
  after,
  BLUE,
  pageRect,
  addElement,
  tween,
  calm,
  swapHeadline,
  easing,
} from '../motion.js';
import { sfx } from '../sound.js';
import { LANGS, langNamed, flagTexture } from '../studio.js';
import { setMood, squash, body } from '../body-state.js';
import { pose } from '../hands.js';
import { addRing } from '../rings.js';
import { say } from '../speech.js';
import { clothFlag, nameTag, holdFlag } from '../props.js';
import { perchOn, stand, inSection, dispose, mouthOnPage } from './shared.js';
import { goTo } from '../director.js';

/* the app window: Blood draws the rooms, this makes the character live in them */
const roomView = byId('main');

const ROOMS = {
  Home: {
    body: INK,
    mouth: '#7C9BFF',
    cuff: SKY,
    at: () => {
      const p = stageBox('#main .panel');
      return perchOn(
        p.r - (stage.width < 900 ? 120 : 196),
        p.t,
        stage.width < 900 ? 180 : 236,
        stage.width < 900 ? 143 : 187,
      );
    },
    on() {
      pose('perch');
      after(500, () => {
        setMood('happy', 1500);
        say('Read it all back here.', 2300);
      });
    },
  },
  'Voice control': {
    body: INK,
    mouth: '#7C9BFF',
    cuff: BLUE,
    at: () => ROOMS.Home.at(),
    on() {
      pose('perch');
      after(500, () => {
        setMood('happy', 1500);
        say('I’m all ears.', 2000);
      });
    },
  },
  Dictionary: {
    body: BLUE,
    mouth: '#FFFFFF',
    cuff: INK,
    at: () => {
      const b = stageBox('#main .spot');
      return stand(b, stage.width < 900 ? 150 : 200, stage.width < 900 ? 120 : 158, 26);
    },
    on() {
      pose('rest');
      ['Priyanka', 'Kestrel', 'Siobhan'].forEach((t, i) => after(100 + i * 160, () => rooms.hang(t)));
      after(900, () => {
        /* somebody was quicker and taught it a name already */
        if (rooms.hung > 3) return;
        setMood('happy', 1500);
        pose('rest', 'wave', 1500, ['rest', 'rest']);
        say('Teach me yours!', 2200);
      });
    },
  },
  Snippets: {
    body: INK,
    mouth: '#7C9BFF',
    cuff: BLUE,
    at: () => {
      const p = stageBox('#main .panel button:nth-child(' + (stage.width < 521 ? 1 : 2) + ')');
      return perchOn(
        p.r - (stage.width < 900 ? 100 : 120),
        p.t,
        stage.width < 900 ? 150 : 198,
        stage.width < 900 ? 119 : 156,
      );
    },
    on() {
      pose('perch');
      after(500, () => setMood('happy', 1300));
    },
  },
  Languages: {
    body: INK,
    mouth: '#FFFFFF',
    cuff: BLUE,
    at: () => {
      const b = stageBox('#main .spot');
      return {
        ...stand(b, stage.width < 900 ? 156 : 214, stage.width < 900 ? 124 : 170, 36),
        x: b.x - (stage.width < 900 ? 40 : 112),
      };
    },
    on() {
      after(200, () => rooms.wave(roomView.dataset.speak));
    },
  },
  Settings: {
    body: BLUE,
    mouth: '#FFFFFF',
    cuff: SKY,
    at: () => {
      const b = stageBox('#main .spot');
      return stand(b, stage.width < 900 ? 160 : 220, stage.width < 900 ? 128 : 176, 60);
    },
    on() {
      pose('ear');
      const go = () => {
        stage.talking = 1;
        addRing('rgba(143,169,255,.5)');
        setMood('listen', 1700);
        after(1700, () => {
          stage.talking = 0;
          after(1300, go);
        });
      };
      after(600, go);
      after(500, () => say('I hear you well.', 2200));
    },
  },
};

export const rooms = {
  id: 'app',
  room: 'Home',
  speak: 'English',
  tags: [],
  hung: 0,
  p: 0.1,
  get R() {
    return ROOMS[this.room];
  },
  get body() {
    return this.R.body;
  },
  get mouth() {
    return this.R.mouth;
  },
  get cuff() {
    return this.R.cuff;
  },
  init() {
    inSection(this, () => {
      this.F = clothFlag(LANGS[0]);
      this.F.g.visible = false;
    });
    this.room = roomView.dataset.room;
    this.speak = roomView.dataset.speak;
    this.bg = getComputedStyle(byId('win')).backgroundColor;
    /* Blood changes these attributes after it has redrawn the room */
    new MutationObserver((all) =>
      all.forEach((m) => {
        if (m.attributeName === 'data-room') this.go(roomView.dataset.room);
        if (m.attributeName === 'data-speak') this.said(roomView.dataset.speak);
        if (m.attributeName === 'data-added' && roomView.dataset.added)
          this.taught(roomView.dataset.added.replace(/^\d+ /, ''));
      }),
    ).observe(roomView, {
      attributes: true,
    });
    roomView.addEventListener('click', (e) => {
      const b = e.target.closest('.tg,.snip .panel button');
      if (!b) return;
      if (b.matches('.tg')) {
        const v = b.getAttribute('aria-pressed') === 'true';
        sfx.clunk();
        setMood(v ? 'happy' : 'think', 1100);
        squash(6);
      } else this.recite(b);
    });
    roomView.addEventListener('input', (e) => {
      if (e.target.id === 'find') setMood('think', 900);
    });
  },
  clean() {
    this.tags.forEach((t) => dispose(t.g));
    this.tags = [];
    this.hung = 0;
    this.F.g.visible = false;
    this.busy = 0;
  },
  go(r) {
    if (r === this.room) return;
    const w = byId('win'),
      old = this.bg;
    this.room = r;
    this.clean();
    w.style.background = '';
    this.bg = getComputedStyle(w).backgroundColor;
    const a = pageRect(w),
      b = addElement(
        '<i class="wipe"></i>',
        `background:${this.bg};left:${body.x.v * stage.scale - a.x}px;top:${body.y.v * stage.scale - a.y}px`,
        w.querySelector('.wipes'),
      );
    w.style.background = old;
    tween(
      b,
      {
        s: [2, Math.hypot(a.w, a.h) / 4.6],
      },
      calm ? 1 : 640,
      0,
      'io',
      () => {
        if (this.room === r) w.style.background = '';
        b.remove();
      },
    );
    stage.tweens[stage.tweens.length - 1].g = -1;
    const h = roomView.querySelector('h3'),
      p = roomView.querySelector('.panel');
    swapHeadline(h, h.innerHTML);
    this.a = this.at();
    goTo(rooms, true);
    tween(
      p,
      {
        y: [60, 0],
      },
      520,
      0,
      'out',
    );
  },
  at() {
    return this.R.at();
  },
  layout() {
    this.clean();
  },
  enter() {
    this.R.on();
  },
  /* Dictionary: a name tag drops from the ceiling */
  hang(t) {
    const b = stageBox('#main .spot'),
      n = stage.width < 900,
      i = this.hung++,
      top = n ? b.t : stageBox('#main').t,
      x = b.l + b.w * [0.27, 0.83, 0.55][i % 3],
      len = (n ? [60, 40, 110] : [165, 120, 235])[i % 3],
      o = inSection(rooms, () => nameTag(t, i % 3 === 1, x, len, top));
    o.y = 0;
    o.sc = 0;
    if (n) o.g.scale.setScalar(0.85);
    this.tags.push(o);
    if (this.tags.length > 3) dispose(this.tags.shift().g);
    stage.lookAt = {
      x,
      y: top + len,
    };
    after(900, () => (stage.lookAt = null));
  },
  taught(v) {
    const c = roomView.querySelector('.chips span');
    if (c)
      tween(
        c,
        {
          s: [0.3, 1],
          o: [0, 1],
        },
        600,
        0,
        'spring',
      );
    if (stage.section !== rooms) return;
    this.hang(v);
    setMood('happy', 1700);
    pose('up', 'up', 1300, ['rest', 'rest']);
    squash(8);
    say('Got it, ' + v + '!', 2000);
  },
  /* Languages: wave the flag of the one it speaks now */
  wave(n) {
    const l = langNamed(n);
    this.F.cl.material.map = flagTexture(l, true);
    this.F.cl.material.needsUpdate = true;
    this.F.g.visible = true;
    this.o0 = stage.time;
    pose('hip', 'raise');
    setMood('happy', 1800);
    say(l.g + '!', 1900);
    squash(8);
  },
  said(n) {
    if (n === this.speak) return;
    this.speak = n;
    stage.langCode = langNamed(n).code.toUpperCase();
    const h = roomView.querySelector('h3');
    swapHeadline(h, h.innerHTML);
    if (stage.section === rooms) this.wave(n);
  },
  /* Snippets: say the short bit, then the long one flies out word by word */
  recite(b) {
    if (this.busy || stage.section !== rooms) return;
    this.busy = 1;
    b.classList.add('go');
    const t = b.querySelector('.t'),
      text = t.textContent;
    t.style.minHeight = t.offsetHeight + 'px';
    stage.talking = 1;
    say(b.querySelector('b').textContent, 1700);
    stage.lookAt = stageBox(b);
    after(1000, () => {
      stage.talking = 0;
      setMood('focus', 1200);
      const ws = text.split(' ');
      t.replaceChildren(
        ...ws.flatMap((w) => {
          const s = document.createElement('span');
          s.style.display = 'inline-block';
          s.textContent = w;
          s.style.opacity = 0;
          return [s, ' '];
        }),
      );
      const m = mouthOnPage();
      [...t.children].forEach((s, k) => {
        const p = pageRect(s);
        tween(
          s,
          {
            x: [m.x - p.x, 0],
            y: [m.y - p.y, 0],
            s: [0.2, 1],
            o: [0, 1],
          },
          calm ? 1 : 480,
          k * 36,
          'io',
          k === ws.length - 1
            ? () => {
                this.busy = 0;
                b.classList.remove('go');
                stage.lookAt = null;
                setMood('proud', 1300);
                squash(5);
              }
            : null,
          40,
        );
      });
    });
  },
  frame(dt) {
    const n = Math.ceil(dt / 8);
    for (const t of this.tags) {
      t.sc = Math.min(1, t.sc + dt / 600);
      t.p.scale.setScalar(Math.max(0.001, easing.spring(t.sc)));
      for (let i = 0; i < n; i++) t.frame(Math.min(0.03, dt / n / 1000));
      t.p.position.y = 0;
    }
    if (stage.section === this) holdFlag(this.F, this.o0 || 0, stage.width < 900 ? 0.75 : 0.88);
  },
  leave() {
    this.clean();
    roomView.querySelectorAll('.go').forEach((b) => b.classList.remove('go'));
  },
};
