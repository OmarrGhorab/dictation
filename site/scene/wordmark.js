import { stage } from './state.js';
import { byId, calm, tween, random } from './motion.js';
import { sfx } from './sound.js';

/* the big name fills the width whatever the app ends up being called, and its letters hop under the pointer */
const wordmark = byId('mark');

{
  wordmark.replaceChildren(
    ...[...wordmark.textContent].map((c) => {
      const s = document.createElement('span');
      s.textContent = c;
      s.onpointerenter = () => {
        if (calm) return;
        sfx.tap();
        tween(
          s,
          {
            y: -26,
            r: random(-7, 7),
          },
          130,
          0,
          'out',
        );
        tween(
          s,
          {
            y: 0,
            r: 0,
          },
          760,
          130,
          'spring',
        );
      };
      return s;
    }),
  );
}

export function fitMark() {
  wordmark.style.setProperty('--mark', '100px');
  const r = document.createRange();
  r.selectNodeContents(wordmark);
  const w = r.getBoundingClientRect().width,
    f = (wordmark.clientWidth / w) * 97;
  wordmark.style.setProperty('--mark', Math.min(f, stage.height * 0.52) + 'px');
}

/* ---------- moving between sections, input, and the loop ---------- */
