import { stage } from '../state.js';
import { INK, BLUE, stageBox, after, oneOf } from '../motion.js';
import { moveBody, body, setMood, jump, squash } from '../body-state.js';
import { pose } from '../hands.js';
import { addRing } from '../rings.js';
import { say } from '../speech.js';

export const ending = {
  id: 'end',
  body: INK,
  mouth: '#7C9BFF',
  cuff: BLUE,
  p: 0.05,
  pose: 'up',
  at() {
    const b = stageBox('#end .spot');
    return {
      x: b.x,
      y: b.b - 30,
      w: 210,
      h: 168,
      y0: b.b - 116,
      floor: b.b - 4,
    };
  },
  enter() {
    moveBody({
      y: this.a.y0,
    });
    body.y.v = body.y.t;
    setMood('happy', 1300);
    pose('wave', 'up');
    say('Whenever you need me.', 1700);
    after(1700, () => this.nap());
  },
  nap() {
    this.up = 0;
    setMood('focus', 700);
    pose('dive');
    after(260, () =>
      jump(
        this.a.x,
        this.a.y,
        620,
        120,
        () => {
          moveBody({
            w: 236,
            h: 46,
            bar: 1,
          });
          stage.handsShown = false;
          squash(12);
          stage.cameraShake = 0.4;
          addRing('rgba(18,21,28,.4)', this.a.x, this.a.y, 60);
          const go = () => {
            stage.talking = 1;
            after(2200, () => {
              stage.talking = 0;
              after(1600, go);
            });
          };
          after(700, go);
        },
        1,
      ),
    );
  },
  poke() {
    if (this.up) return;
    this.up = 1;
    stage.visit++;
    stage.talking = 0;
    moveBody({
      w: 190,
      h: 152,
      bar: 0,
      y: this.a.y0,
    });
    stage.handsShown = true;
    setMood('wink', 1700);
    pose('wave', 'thumb');
    say(oneOf(['Hello again!', 'Ready when you are.', 'You called?']), 1700);
    after(1900, () => this.nap());
  },
};

/* the big name fills the width whatever the app ends up being called, and its letters hop under the pointer */
