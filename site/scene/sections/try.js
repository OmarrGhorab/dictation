import { stage } from '../state.js';
import { INK, BLUE, stageBox, after, byId, clearWords, tween, flyWords, WHITE, SKY } from '../motion.js';
import { sfx } from '../sound.js';
import { addMesh, solid, glossy, worldX, worldY } from '../studio.js';
import { kickDust, throwConfetti } from '../confetti.js';
import { jump, body, moveBody, squash, setMood } from '../body-state.js';
import { pose } from '../hands.js';
import { addRing } from '../rings.js';
import { say } from '../speech.js';
import { bigKey } from '../props.js';
import { dispose, inSection, sentence, mouthOnPage } from './shared.js';

const APPS = {
  Chat: {
    t: [['Maya', 'How did the demo go?']],
    l: [
      'it went well, can we talk on thursday?',
      'two o\u2019clock works, i\u2019ll bring the new screens',
      'thanks maya, see you then',
    ],
    r: ['That was quick! Is two o\u2019clock good?', 'Perfect. Bring snacks too.', 'See you!'],
  },
  Mail: {
    to: 'To: Sam. Subject: The invoice',
    t: [],
    l: [
      'hi sam, the invoice is attached',
      'could you check the second page before friday?',
      'thanks, and have a good weekend',
    ],
  },
  Notes: {
    t: [
      ['', 'Call the framer'],
      ['', 'Book the dentist'],
    ],
    l: ['milk, eggs and coriander', 'return the blue lamp', 'ask priyanka about the kestrel files'],
  },
};

export const tryIt = {
  id: 'try',
  body: INK,
  mouth: '#7C9BFF',
  cuff: BLUE,
  p: 0.42,
  pose: 'rest',
  app: 'Chat',
  n: {
    Chat: 0,
    Mail: 0,
    Notes: 0,
  },
  at() {
    const b = stageBox('#try .spot');
    this.b = b;
    const y = b.b - 150;
    return {
      x: b.x - 136,
      y: y - 206,
      w: 158,
      h: 126,
      floor: y + 30,
      px: b.x,
      py: y - 60,
    };
  },
  layout(a) {
    const x = this.b.x,
      y = a.floor - 20;
    if (this.o) this.o.forEach(dispose);
    inSection(this, () => {
      const b = addMesh(
        solid(5.9, 0.5, 3.0, 0.24, {
          p: 2.6,
          n: 23,
        }),
        glossy(INK, {
          roughness: 0.4,
        }),
        stage.propParent,
        worldX(x),
        worldY(y) - 0.86,
        0,
      );
      this.k = ['Ctrl', 'Win'].map((n, i) => bigKey(n, worldX(x - 136 + i * 272), worldY(y) - 0.06, 0));
      this.o = [b, ...this.k.map((k) => k.g)];
    });
    if (!this.drawn) {
      this.drawn = 1;
      this.show();
    }
  },
  enter() {
    this.i = 0;
    after(500, () => this.hopOn());
  },
  hopOn() {
    if (stage.holding || this.busy) return;
    const i = this.i++ % 2,
      x = this.b.x - 136 + i * 272;
    pose('up');
    jump(
      x,
      this.a.y + 20,
      560,
      130,
      () => {
        this.k[i].n = 1;
        sfx.clunk();
        stage.cameraShake = 0.25;
        kickDust(x, this.a.y + 100, 8);
        pose('rest');
        after(230, () => (this.k[i].n = 0));
        after(620, () => this.hopOn());
      },
      i ? 1 : -1,
    );
  },
  show() {
    const A = APPS[this.app],
      p = byId('pane');
    p.replaceChildren();
    if (A.to) {
      const d = document.createElement('div');
      d.className = 'to';
      d.textContent = A.to;
      p.append(d);
    }
    A.t.forEach((m) => this.add(m[1], m[0] === 'me'));
    clearWords(byId('out'));
    [...byId('tabs').children].forEach((b) => b.setAttribute('aria-pressed', b.textContent === this.app));
  },
  add(t, me, pop) {
    const d = document.createElement('div');
    d.className = this.app === 'Chat' ? 'm' + (me ? ' me' : '') : this.app === 'Notes' ? 'li' : 'pp';
    d.textContent = t;
    byId('pane').append(d);
    byId('pane').scrollTop = 1e5;
    if (pop)
      tween(
        d,
        {
          s: [0.4, 1],
          y: [30, 0],
          o: [0, 1],
        },
        600,
        0,
        'spring',
      );
    return d;
  },
  hold(d) {
    if (this.busy) return;
    const A = APPS[this.app];
    if (d) {
      stage.leap = null;
      this.t0 = stage.time;
      this.c = 0;
      this.w = A.l[this.n[this.app] % A.l.length].split(' ');
      body.x.u = body.y.u = 0;
      moveBody({
        x: this.b.x - 136,
        y: this.a.y,
        ry: 0,
        w: 178,
        h: 140,
      });
      pose('mega');
      squash(-9);
      stage.talking = 1;
      setMood('wow', 700);
      sfx.clunk();
      stage.cameraShake = 0.4;
      addRing('rgba(59,102,245,.6)', this.b.x - 136, this.a.y - 8);
      this.live('\u2026');
    } else {
      stage.talking = 0;
      moveBody({
        w: 158,
        h: 126,
      });
      const n = this.c;
      this.hush();
      if (n < 2) {
        setMood('worried', 1200);
        pose('rest');
        say('Keep holding while you talk.', 1900);
        after(1500, () => this.hopOn());
        return;
      }
      this.send(
        sentence(
          this.w
            .slice(0, n)
            .join(' ')
            .replace(/,$/, '')
            .replace(/thursday/, 'Thursday')
            .replace(/friday/, 'Friday')
            .replace(/\b(maya|priyanka|sam|kestrel)\b/g, (m) => m[0].toUpperCase() + m.slice(1))
            .replace(/\bi\u2019ll/, 'I\u2019ll'),
        ),
        n,
      );
    }
  },
  live(t) {
    const n = byId('live');
    n.textContent = t;
    const l = (this.b.x - 136 + (stage.width < 900 ? 112 : 128)) * stage.scale;
    n.style.left = l + 'px';
    n.style.maxWidth = Math.min(330, stage.width - l - 14) + 'px';
    n.style.top = (this.a.y - 8) * stage.scale - n.offsetHeight / 2 + 'px';
    if (!this.on) {
      this.on = 1;
      tween(
        n,
        {
          s: [0.5, 1],
          o: [0, 1],
        },
        300,
      );
    }
  },
  hush() {
    if (this.on) {
      this.on = 0;
      tween(
        byId('live'),
        {
          o: 0,
          s: 0.7,
        },
        180,
        0,
        'in',
      );
    }
  },
  send(s, n) {
    this.busy = 1;
    this.n[this.app]++;
    const A = APPS[this.app],
      k = this.n[this.app] - 1,
      sec = Math.max(0.4, (stage.time - this.t0) / 1000),
      app = this.app;
    pose('rest', 'present');
    setMood('focus', 1500);
    const o = stageBox('#out');
    stage.lookAt = {
      x: o.x,
      y: o.y,
    };
    flyWords(
      byId('out'),
      s,
      mouthOnPage,
      () => {
        squash(1.6);
        sfx.tap();
      },
      () =>
        after(420, () => {
          clearWords(byId('out'));
          A.t.push(['me', s]);
          if (this.app === app) this.add(s, 1, 1);
          byId('time').textContent =
            `${n} words in ${sec.toFixed(1)} seconds. At 40 words a minute, typing takes ${Math.round((n / 40) * 60)}.`;
          stage.lookAt = null;
          setMood('happy', 2600);
          pose('up', 'up', 1700, ['rest', 'rest']);
          throwConfetti(this.b.x - 136, this.a.y - 40, 70, [BLUE, INK, WHITE, SKY], 1);
          jump(
            this.b.x - 136,
            this.a.y + 20,
            640,
            120,
            () => {
              stage.cameraShake = 0.3;
              this.k[0].d = 1;
              this.busy = 0;
              this.i = 1;
              after(1500, () => this.hopOn());
            },
            1,
          );
          const r = A.r && A.r[k];
          if (r) {
            A.t.push(['Maya', r]);
            after(1300, () => {
              if (this.app === app) this.add(r, 0, 1);
              sfx.pop();
              squash(6);
            });
          }
        }),
      80,
    );
  },
  frame() {
    this.k.forEach((k) => k.frame(stage.holding, stage.holding));
    if (stage.holding) {
      const n = Math.min(this.w.length, Math.floor((stage.time - this.t0 - 200) / 250) + 1);
      if (n > this.c) {
        this.c = n;
        this.live(this.w.slice(0, n).join(' '));
        squash(1.4);
      }
      if (Math.floor(stage.time / 420) !== Math.floor((stage.time - 16) / 420))
        addRing('rgba(59,102,245,.45)', body.x.v, body.y.v, 90);
    }
  },
  leave() {
    this.hush();
    this.busy = 0;
    clearWords(byId('out'));
    this.k.forEach((k) => (k.n = 0));
  },
};
