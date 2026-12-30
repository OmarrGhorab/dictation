import { stage } from '../state.js';
import { BLUE, SKY, stageBox, flyWords, byId, after, clamp } from '../motion.js';
import { sfx } from '../sound.js';
import { setMood, squash } from '../body-state.js';
import { pose } from '../hands.js';
import { say } from '../speech.js';
import { barField, bigSwitch } from '../props.js';
import { stand, dispose, inSection, mouthOnPage } from './shared.js';

export const offline = {
  id: 'off',
  body: BLUE,
  mouth: '#FFFFFF',
  cuff: SKY,
  p: 0.34,
  pose: 'ear',
  net: 1,
  i: 0,
  L: [
    'Still writing this down.',
    'No signal needed.',
    'Your words are yours.',
    'Not one of them was sent anywhere.',
    'Even on a plane, or in a tunnel.',
  ],
  at() {
    const b = stageBox('#off .spot');
    return stand(b, stage.width < 900 ? 176 : 220, stage.width < 900 ? 140 : 176, 30);
  },
  layout(a) {
    if (this.o) this.o.forEach(dispose);
    inSection(this, () => {
      this.f = barField(a.x, 0.2);
      const n = stageBox('#net');
      this.s = bigSwitch(n.x, n.t + n.h * 0.42, 0.1);
      this.s.g.scale.setScalar(0.62);
      this.s.v = this.net;
      this.o = [this.f.im, this.s.g];
    });
  },
  enter() {
    stage.talking = 1;
    const go = () => {
      stage.talking = 1;
      this.f.hit();
      pose('ear');
      setMood('listen', 2400);
      flyWords(
        byId('still'),
        this.L[this.i++ % this.L.length],
        mouthOnPage,
        () => squash(1.5),
        () =>
          after(500, () => {
            stage.talking = 0;
            setMood('happy', 900);
            after(1700, go);
          }),
        230,
      );
    };
    after(700, go);
  },
  flip() {
    this.net = 1 - this.net;
    const b = byId('net');
    b.setAttribute('aria-pressed', !!this.net);
    b.textContent = this.net ? 'The internet is on' : 'The internet is off';
    sfx.clunk();
    stage.cameraShake = 0.6;
    this.f.hit();
    if (stage.section === offline) {
      if (!this.net) {
        setMood('wink', 2200);
        pose('hip', 'thumb', 2200, ['ear', 'ear']);
        say('Still here!', 2200);
      } else {
        setMood('happy', 1400);
        pose('rest', 'wave', 1400, ['ear', 'ear']);
        say('Didn\u2019t need it.', 1900);
      }
    }
  },
  tap() {
    this.f.hit();
  },
  frame(dt) {
    this.f.floor = 1;
    const f = stage.floorPx;
    stage.floorPx = this.a.floor;
    this.f.to = stage.section === this ? 1 : 0.25;
    this.f.frame(dt);
    stage.floorPx = f;
    this.s.v += (this.net - this.s.v) * clamp(dt / 90);
    this.s.frame();
  },
};
