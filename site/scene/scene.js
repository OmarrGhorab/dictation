import { stage } from './state.js';
import './input.js';
import { STEPPED, addElement, calm, dropLetters, after, clamp } from './motion.js';
import { LANGS, flagTexture, cameraSprings, renderer } from './studio.js';
import { body, bodyColor, bodyTarget, squash, setMood, moveBody } from './body-state.js';
import { pose } from './hands.js';
import { addRing } from './rings.js';
import { say } from './speech.js';
import { group } from './sections/shared.js';
import { hero } from './sections/hero.js';
import { SECTIONS, fit, goTo, nearestSection, step, placeCamera, draw } from './director.js';

/* start: `intro` hides the headline until the letters are ready to drop. If that took too long it is already showing, so leave it. */
const headlineHeld = document.documentElement.classList.contains('intro');

LANGS.forEach((l, i) => setTimeout(() => flagTexture(l, true), STEPPED ? 0 : 1500 + i * 120));

addElement('<div class="bub" id="live"></div>');

for (const s of SECTIONS) {
  s.g = group();
  s.init && s.init();
}

fit(true);

addEventListener('resize', () => fit());

new ResizeObserver(() => {
  const h = document.body.scrollHeight;
  if (Math.abs(h - (fit.h || h)) > 2) {
    fit.h = h;
    fit(true);
  }
  fit.h = h;
}).observe(document.body);

if (
  scrollY < stage.height * 0.4 &&
  !calm &&
  !location.hash.slice(1).match(/try|do|off|lang|app|faq|download|end/)
) {
  const a = hero.a;
  hero.boot = 1;
  goTo(hero);
  body.x.v = body.x.t = a.x;
  body.y.v = scrollY / stage.scale - 60;
  body.y.t = a.y;
  body.w.v = body.w.t = 236;
  body.h.v = body.h.t = 46;
  body.bar.v = body.bar.t = 1;
  stage.floorPx = a.floor;
  stage.handsShown = false;
  pose('type');
  cameraSprings.x.v = cameraSprings.x.t = a.x;
  cameraSprings.y.v = cameraSprings.y.t = a.y;
  cameraSprings.p.v = cameraSprings.p.t = hero.p;
  if (headlineHeld) dropLetters(document.querySelector('h1'), 500);
  document.documentElement.classList.remove('intro');
  bodyColor.copy(bodyTarget);
  after(420, () => (stage.talking = 1));
  after(1150, () => {
    stage.talking = 0;
    squash(-14);
    setMood('wow', 900);
  });
  after(1330, () => {
    moveBody({
      w: a.w,
      h: a.h,
      bar: 0,
    });
    squash(16);
    addRing('rgba(255,255,255,.6)', a.x, a.y);
    stage.handsShown = true;
    stage.blink = -0.05;
    setMood('happy', 1400);
    pose('wave', 'rest', 1300, ['type', 'type']);
    say('Hi!', 1200);
    hero.enter();
  });
} else {
  document.documentElement.classList.remove('intro');
  const s = nearestSection(),
    a = s.a;
  body.x.v = body.x.t = a.x;
  body.y.v = body.y.t = a.y - 10;
  body.bar.v = 0;
  cameraSprings.x.v = a.x;
  cameraSprings.y.v = a.y;
  goTo(s);
}

if (STEPPED) {
  window.run = (ms) => {
    for (let i = 0; i < ms / 16; i++) {
      step(16);
      placeCamera();
    }
    draw();
  };
} else {
  let last = 0,
    slow = 0,
    fr = 0;
  const loop = (t) => {
    requestAnimationFrame(loop);
    const dt = Math.min(40, t - last || 16);
    last = t;
    stage.frameMs = dt;
    step(dt);
    draw();
    if (++fr > 50) {
      slow += ((dt > 24 ? 1 : 0) - slow) * 0.02;
      if (slow > 0.6 && stage.quality > 0.55) {
        stage.quality *= 0.75;
        slow = 0;
        fr = 0;
        if (stage.quality < 0.6) renderer.shadowMap.autoUpdate = false;
        renderer.setPixelRatio(clamp(devicePixelRatio || 1, 1, 1.75) * stage.quality);
        renderer.setSize(stage.width, stage.height + 2 * stage.pad, false);
      }
    }
  };
  requestAnimationFrame(loop);
}
