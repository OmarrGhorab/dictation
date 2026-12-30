import { stage } from './state.js';
import { byId, clamp, random, oneOf } from './motion.js';
import { sfx } from './sound.js';
import { kickDust } from './confetti.js';
import { pointer, bodyOnPage, body, squash, setMood, jump } from './body-state.js';
import { tryIt } from './sections/try.js';
import { offline } from './sections/offline.js';
import { questions } from './sections/questions.js';
import { download } from './sections/download.js';
import { ending } from './sections/end.js';
import { goTo } from './director.js';

/* input */
const setHold = (d) => {
  if (stage.section !== tryIt || stage.holding === d) return;
  stage.holding = d && !tryIt.busy;
  if (stage.holding || !d) tryIt.hold(d);
};

const holdButton = byId('holdkeys');

holdButton.addEventListener('pointerdown', (e) => {
  if (e.button) return;
  holdButton.setPointerCapture(e.pointerId);
  if (stage.section !== tryIt) goTo(tryIt);
  if (!stage.leap || tryIt.i) setHold(true);
});

holdButton.addEventListener('contextmenu', (e) => e.preventDefault());

for (const n of ['pointerup', 'pointercancel', 'blur'])
  addEventListener(n, () => stage.holding && setHold(false));

const inControl = (e) => e.target.closest && e.target.closest('input,button:not(#holdkeys),a,summary,dialog');

addEventListener('keydown', (e) => {
  if (e.code === 'Space' && stage.section === tryIt && !inControl(e)) {
    e.preventDefault();
    if (!e.repeat) setHold(true);
  }
});

addEventListener('keyup', (e) => {
  if (e.code === 'Space' && stage.holding) {
    e.preventDefault();
    setHold(false);
  }
});

const trackPointer = () => {
  pointer.x = (pointer.cx + scrollX) / stage.scale;
  pointer.y = (pointer.cy + scrollY) / stage.scale;
};

addEventListener(
  'pointermove',
  (e) => {
    pointer.vx = clamp((e.clientX - pointer.cx) / stage.scale, -60, 60);
    pointer.cx = e.clientX;
    pointer.cy = e.clientY;
    trackPointer();
    pointer.on = stage.time;
  },
  {
    passive: true,
  },
);

addEventListener('scroll', trackPointer, {
  passive: true,
});

let pokes = 0;

addEventListener('pointerdown', (e) => {
  if (e.target.closest('button,a,input,summary,dialog')) return;
  pointer.cx = e.clientX;
  pointer.cy = e.clientY;
  trackPointer();
  const c0 = bodyOnPage();
  if (
    Math.abs(pointer.x - c0.x) < body.w.v * 0.6 &&
    Math.abs(pointer.y - c0.y) < Math.max(40, body.h.v * 0.6)
  ) {
    if (stage.section === ending) return ending.poke();
    pokes++;
    squash(12, random(-14, 14));
    setMood(oneOf(['happy', 'wow', 'wink']), 1300);
    sfx.pop();
    if (!stage.leap && pokes % 3 === 0 && !stage.section.a.edge)
      jump(body.x.v, body.y.v, 560, 80, () => kickDust(body.x.v, stage.floorPx), 1);
  } else if (stage.section.tap) stage.section.tap();
});

const picker = byId('picker');

const OS_BUTTON = '#os button,#chip button';

/* Blood owns the choice of computer. A click reaches it first, then the character reacts. */
document.addEventListener('click', (e) => {
  if (!e.isTrusted) return;
  if (e.target.closest(OS_BUTTON + ',#fdl a[href^="#"]')) download.pick(picker.dataset.pick);
});

byId('net').onclick = () => offline.flip();

[...byId('tabs').children].forEach(
  (b) =>
    (b.onclick = () => {
      if (tryIt.busy) return;
      tryIt.app = b.textContent;
      tryIt.show();
    }),
);

document
  .querySelectorAll('details')
  .forEach((d) => d.addEventListener('toggle', () => d.open && questions.open(d)));

byId('snd').onclick = () => {
  stage.soundOn = !stage.soundOn;
  if (stage.soundOn) {
    stage.audio = stage.audio || new (window.AudioContext || window.webkitAudioContext)();
    stage.audio.resume();
    sfx.pop();
  }
  byId('snd').textContent = stage.soundOn ? 'Turn sound off' : 'Turn sound on';
  byId('snd').setAttribute('aria-pressed', stage.soundOn);
};
