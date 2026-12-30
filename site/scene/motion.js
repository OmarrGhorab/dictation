import { stage } from './state.js';

export const byId = (i) => document.getElementById(i);

export const ink2d = byId('fx').getContext('2d');

export const BLUE = '#3B66F5';

export const INK = '#12151C';

export const SKY = '#8FA9FF';

export const WHITE = '#FFFFFF';

/** Tests open the page with #frames and move time forward themselves, so every picture is repeatable. */
export const STEPPED = location.hash.includes('frames');

export const calm = matchMedia('(prefers-reduced-motion: reduce)').matches && !STEPPED;

export const random = (a, b) => a + Math.random() * (b - a);

export const clamp = (v, a = 0, b = 1) => Math.max(a, Math.min(b, v));

export const lerp = (a, b, k) => a + (b - a) * k;

export const oneOf = (a) => a[Math.floor(Math.random() * a.length)];

export const easing = {
  out: (k) => 1 - (1 - k) ** 3,
  back: (k) => 1 + 2.2 * (k - 1) ** 3 + 1.2 * (k - 1) ** 2,
  io: (k) => (k < 0.5 ? 4 * k * k * k : 1 - (-2 * k + 2) ** 3 / 2),
  lin: (k) => k,
  in: (k) => k * k * k,
  spring: (k) => (k >= 1 ? 1 : 1 - Math.exp(-6.5 * k) * Math.cos(9 * k)),
};

/* Everything moves on one clock: tweens for page elements and 3D objects, and timers. */
const timers = [];

const applyPose = (e) => {
  const t = e._t;
  if (e.isObject3D) {
    e.position.set(t.x, t.y, t.z);
    e.rotation.set(t.rx, t.ry, t.rz);
    e.scale.setScalar(Math.max(t.s, 1e-4));
    return;
  }
  e.style.transform = `${t.ry || t.rx ? 'perspective(1100px) ' : ''}translate(${t.x}px,${t.y}px) rotate(${t.r}deg)${t.ry ? ` rotateY(${t.ry}deg)` : ''}${t.rx ? ` rotateX(${t.rx}deg)` : ''} scale(${t.s})`;
  e.style.opacity = t.o;
};

const poseOf = (e) =>
  e._t ||
  (e._t = e.isObject3D
    ? {
        x: e.position.x,
        y: e.position.y,
        z: e.position.z,
        rx: e.rotation.x,
        ry: e.rotation.y,
        rz: e.rotation.z,
        s: e.scale.x,
      }
    : {
        x: 0,
        y: 0,
        r: 0,
        rx: 0,
        ry: 0,
        s: 1,
        o: 1,
      });

export function tween(e, to, ms = 500, delay = 0, ease = 'back', done, arc) {
  poseOf(e);
  for (const k in to) if (Array.isArray(to[k])) e._t[k] = to[k][0];
  applyPose(e);
  stage.tweens.push({
    e,
    to,
    ms,
    at: stage.time + delay,
    ease: easing[ease],
    done,
    g: stage.visit,
    arc,
    from: null,
  });
}

export const after = (ms, f) =>
  timers.push({
    at: stage.time + ms,
    f,
    g: stage.visit,
  });

export function clock() {
  for (const t of timers.filter((t) => stage.time >= t.at)) {
    timers.splice(timers.indexOf(t), 1);
    if (t.g === stage.visit) t.f();
  }
  const fin = [],
    keep = stage.tweens.filter((w) => {
      if (stage.time < w.at) return true;
      const t = w.e._t;
      if (!w.from) {
        w.from = {};
        for (const k in w.to) w.from[k] = t[k];
      }
      const k = clamp((stage.time - w.at) / w.ms),
        q = w.ease(k);
      for (const p in w.to) {
        const to = Array.isArray(w.to[p]) ? w.to[p][1] : w.to[p];
        t[p] = lerp(w.from[p], to, p === 'o' ? clamp(k * 1.6) : q);
      }
      if (w.arc) {
        const a = Math.sin(Math.PI * k) * w.arc,
          y = t.y;
        t.y += w.e.isObject3D ? a : -a;
        applyPose(w.e);
        t.y = y;
      } else applyPose(w.e);
      if (k >= 1) {
        if (w.done) fin.push(w);
        return false;
      }
      return true;
    });
  stage.tweens = keep;
  for (const w of fin) if (w.g === stage.visit || w.g < 0) w.done();
}

export const spring = (v, k = 170, d = 17) => ({
  v,
  t: v,
  u: 0,
  k,
  d,
});

export const stepSprings = (o, h) => {
  for (const k in o) {
    const s = o[k];
    s.u += ((s.t - s.v) * s.k - s.u * s.d) * h;
    s.v += s.u * h;
  }
};

export function addElement(html, css = '', parent = document.body) {
  const d = document.createElement('div');
  d.innerHTML = html.trim();
  const n = d.firstElementChild;
  n.style.cssText += ';' + css;
  parent.append(n);
  return n;
}
/* Headlines are split into letters so they can hop when the character lands. The words stay readable to screen readers. */

/* Headlines are split into letters so they can hop when the character lands. The words stay readable to screen readers. */
function splitLetters(n) {
  if (n._l) return n._l;
  const txt = n.innerHTML.split(/<br\s*\/?>/);
  n.setAttribute('aria-label', n.textContent);
  n._l = [];
  n.replaceChildren();
  txt.forEach((l, k) => {
    if (k) n.append(document.createElement('br'));
    const d = document.createElement('i');
    d.innerHTML = l;
    d.textContent.split(' ').forEach((w, j) => {
      if (j) n.append(' ');
      const s = document.createElement('span');
      s.setAttribute('aria-hidden', 'true');
      for (const c of w) {
        const q = document.createElement('span');
        q.textContent = c;
        s.append(q);
        n._l.push(q);
      }
      n.append(s);
    });
  });
  return n._l;
}

export const hopLetters = (n, d = 0) => {
  if (!calm && n)
    splitLetters(n).forEach((q, i) => {
      tween(
        q,
        {
          y: -16,
          r: random(-5, 5),
        },
        130,
        d + i * 16,
        'out',
      );
      tween(
        q,
        {
          y: 0,
          r: 0,
        },
        620,
        d + 130 + i * 16,
        'spring',
      );
    });
};

export const dropLetters = (n, d = 0) =>
  splitLetters(n).forEach((q, i) =>
    tween(
      q,
      {
        y: [90, 0],
        o: [0, 1],
        r: [random(-16, 16), 0],
        s: [0.6, 1],
      },
      900,
      d + i * 26,
      'spring',
    ),
  );

export const swapHeadline = (n, html) => {
  n._l = null;
  n.removeAttribute('aria-label');
  n.innerHTML = html;
  if (!calm)
    splitLetters(n).forEach((q, i) =>
      tween(
        q,
        {
          y: [40, 0],
          o: [0, 1],
          r: [random(-12, 12), 0],
        },
        700,
        i * 16,
        'spring',
      ),
    );
};
/* where something is on the page: page pixels, and stage pixels */

/* where something is on the page: page pixels, and stage pixels */
export const pageRect = (n) => {
  const a = n.getBoundingClientRect();
  return {
    x: a.left + scrollX,
    y: a.top + scrollY,
    w: a.width,
    h: a.height,
  };
};

export const stageBox = (n) => {
  const p = pageRect(typeof n === 'string' ? document.querySelector(n) : n);
  return {
    x: (p.x + p.w / 2) / stage.scale,
    y: (p.y + p.h / 2) / stage.scale,
    w: p.w / stage.scale,
    h: p.h / stage.scale,
    l: p.x / stage.scale,
    t: p.y / stage.scale,
    r: (p.x + p.w) / stage.scale,
    b: (p.y + p.h) / stage.scale,
  };
};
/* Words fly from a point (the mouth or the keyboard) into a text field. */

/* Words fly from a point (the mouth or the keyboard) into a text field. */
export const clearWords = (f) => f.querySelectorAll('span').forEach((n) => n.remove());

export function flyWords(f, str, from, each, done, gap = 120) {
  clearWords(f);
  const c = f.querySelector('.caret'),
    ws = str.split(' ').map((w) => {
      const s = document.createElement('span');
      s.textContent = w;
      s.style.opacity = 0;
      f.insertBefore(s, c);
      f.insertBefore(document.createTextNode(' '), c);
      return s;
    });
  ws.forEach((s, i) =>
    after(i * gap, () => {
      const m = from(),
        p = pageRect(s);
      each && each(i);
      tween(
        s,
        {
          x: [m.x - p.x - p.w / 2, 0],
          y: [m.y - p.y - p.h / 2, 0],
          s: [0.2, 1],
          r: [random(-50, 50), 0],
          o: [0, 1],
        },
        calm ? 1 : 560,
        0,
        'io',
        i === ws.length - 1 ? done : null,
        random(50, 110),
      );
    }),
  );
}

/* Small synthesised sounds, off until asked for. */
