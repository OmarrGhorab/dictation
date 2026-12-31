import { stage } from '../state.js';
import { byId, BLUE, INK, stageBox, after } from '../motion.js';
import { sfx } from '../sound.js';
import { setMood, squash } from '../body-state.js';
import { pose } from '../hands.js';
import { say } from '../speech.js';
import { perchOn } from './shared.js';
import { gelOn } from '../gel.js';

/* the assistant: Blood works the pretend computer, the character sits on it and watches */
const screen = byId('screen');

const MOODS = { hearing: 'listen', thinking: 'think', working: 'focus', asking: 'wow' };

export const assistant = {
  id: 'do',
  body: INK,
  mouth: '#7C9BFF',
  cuff: BLUE,
  p: 0.1,
  pose: 'perch',
  init() {
    this.gel = gelOn(screen);
    /* Blood changes this after it has redrawn the screen */
    new MutationObserver(() => stage.section === this && this.react()).observe(screen, {
      attributes: true,
      attributeFilter: ['data-stage'],
    });
  },
  at() {
    const p = stageBox('#screen');
    return stage.width < 900 ? perchOn(p.r - 110, p.t - 6, 168, 134) : perchOn(p.r - 160, p.t - 8, 190, 150);
  },
  enter() {
    this.react();
  },
  react() {
    const now = screen.dataset.stage;
    stage.restMood = MOODS[now] || '';
    if (now === 'working') sfx.pop();
    if (now === 'asking') say('Shall I?', 2200);
    if (now === 'refused') setMood('wink', 1400);
    if (now === 'done') {
      squash(8);
      setMood('happy', 2200);
      pose('perch', 'thumb', 1500, ['perch', 'perch']);
      after(60, () => stage.section === this && say('There you go.', 1900));
    }
  },
  frame(ms) {
    this.gel(ms);
    if (stage.section !== this) return;
    const hand = byId('hand');
    stage.lookAt = hand ? stageBox(hand) : null;
  },
};
