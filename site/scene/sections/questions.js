import { stage } from '../state.js';
import { INK, BLUE, stageBox, after } from '../motion.js';
import { body, setMood, squash } from '../body-state.js';
import { pose } from '../hands.js';
import { stand } from './shared.js';

export const questions = {
  id: 'faq',
  body: INK,
  mouth: '#7C9BFF',
  cuff: BLUE,
  p: 0.12,
  pose: 'rest',
  at() {
    const b = stageBox('#faq .spot');
    return stand(
      {
        ...b,
        b: Math.min(b.b, b.t + 430),
      },
      stage.width < 900 ? 180 : 236,
      stage.width < 900 ? 143 : 187,
    );
  },
  enter() {
    const go = () => {
      body.rz.t = 1.1;
      setMood('think', 2300);
      pose('rest', 'chin', 2300, ['rest', 'rest']);
      after(2500, () => {
        body.rz.t = 0;
        after(2600, go);
      });
    };
    after(500, go);
  },
  open(d) {
    if (stage.section !== questions) return;
    stage.visit++;
    body.rz.t = 0;
    const b = stageBox(d);
    stage.lookAt = {
      x: b.x,
      y: b.y,
    };
    setMood('happy', 1500);
    pose('rest', 'present', 1500, ['rest', 'rest']);
    squash(7);
    after(1700, () => {
      stage.lookAt = null;
      this.enter();
    });
  },
  leave() {
    body.rz.t = 0;
  },
};
