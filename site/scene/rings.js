import { stage } from './state.js';
import { project, worldX, worldY } from './studio.js';
import { body } from './body-state.js';

export const addRing = (c = 'rgba(255,255,255,.55)', x = body.x.v, y = body.y.v, r0 = 110) => {
  const q = project(worldX(x), worldY(y), 0);
  stage.rings.push({
    x: q.x,
    y: q.y,
    a: 0,
    c,
    r0,
  });
};
