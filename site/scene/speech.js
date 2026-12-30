import { stage } from './state.js';
import { byId, tween, clamp } from './motion.js';
import { sfx } from './sound.js';
import { bodyOnPage, body } from './body-state.js';

export const say = (s, ms = 2200) => {
  const n = byId('say');
  n.textContent = s;
  stage.tweens = stage.tweens.filter((w) => w.e !== n);
  tween(
    n,
    {
      s: [0.3, 1],
      o: [0, 1],
      r: [-10, 0],
    },
    700,
    0,
    'spring',
  );
  stage.sayEnds = stage.time + ms;
  sfx.pop();
};

export function placeSpeech() {
  const n = byId('say');
  if (!n._t) return;
  const w = n.offsetWidth,
    q = bodyOnPage();
  n.style.left =
    clamp(q.x * stage.scale - 20 + body.w.v * 0.3 * stage.scale, 12, stage.width - w - 12) + 'px';
  n.style.top = (q.y - body.h.v / 2) * stage.scale - 74 + 'px';
  if (stage.sayEnds && stage.time > stage.sayEnds) {
    stage.sayEnds = 0;
    stage.tweens = stage.tweens.filter((w) => w.e !== n);
    tween(
      n,
      {
        s: 0.6,
        o: 0,
      },
      180,
      0,
      'in',
    );
  }
}

/* ---------- props ---------- */
