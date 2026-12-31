import { clamp } from './motion.js';

/*
 * The assistant's drop as a liquid: a ball of gel, and a small one that leaves it with the pointer.
 * It only follows the page: where `#drop` and `#hand` are, and `data-stage`. The app draws the same surface in `app/kit/drop.blood`.
 */
const SURFACE = `precision highp float;
uniform vec2 c, p, q;
uniform float px, r, d, t, voice, thinks, joy, swing;

float flow(float a, float b, float k) {
  float h = max(k - abs(a - b), 0.) / k;
  return min(a, b) - h * h * k * .25;
}
/* How far a place is from the liquid. */
float away(vec3 at) {
  vec3 o = vec3(at.xy - c, at.z) / r;
  float l = length(o);
  vec3 u = o / max(l, .001);
  float a = atan(u.y, u.x), e = 1. - u.z * u.z;
  float w = .022 * sin(u.x * 3. + t * 1.5) * cos(u.y * 3.4 - t * 1.1) + .02 * sin(u.y * 4. + u.z * 3. + t * 1.9);
  w += voice * (.05 * sin(u.x * 5. + t * 7.) * sin(u.y * 6. - t * 6.) + .05);
  w += thinks * .035 * sin(2. * a + t * 5.) * e + swing * .09 * cos(2. * a) * e;
  w += e * (.05 + .012 * voice) * sin(5. * a + .5 * sin(t * .7) + t * (.35 + 1.4 * thinks)) + .02;
  float m = (l - 1. - w) * r * .82;
  if (d > .1) {
    m = flow(m, length(vec3(at.xy - p, at.z)) - d, r * .62);
    m = flow(m, length(vec3(at.xy - q, at.z)) - d * .55, r * .3);
  }
  return m;
}
vec3 facing(vec3 at) {
  vec2 e = vec2(.6, -.6);
  return normalize(e.xyy * away(at + e.xyy) + e.yyx * away(at + e.yyx) + e.yxy * away(at + e.yxy) + e.xxx * away(at + e.xxx));
}
vec3 color(vec3 at, vec3 n) {
  /* A drop that left has its own light. */
  float part = d > .1 ? smoothstep(-.35 * r, .6 * r, length(at.xy - c) - r - length(at.xy - p) + d) : 0.;
  vec2 o = mix((at.xy - c) / r, (at.xy - p) / max(d, 1.), part);
  float h = o.y * .5 + .5;
  vec3 x = mix(vec3(.13, .28, .96), vec3(.3, .66, 1.), smoothstep(0., .62, h));
  x = mix(x, vec3(.68, .9, 1.), smoothstep(.55, 1.08, h));
  vec2 g = o - vec2(.32 * sin(t * (.8 + 2. * thinks)), .05 + .3 * cos(t * (.9 + 2. * thinks)));
  x += vec3(.42, .5, .35) * exp(-dot(g, g) * 3.4) * (.62 + .5 * voice + .4 * joy);
  x = mix(x, vec3(.8, .95, 1.), pow(1. - max(n.z, 0.), 2.6) * .62);
  x += pow(max(dot(n, normalize(vec3(-.45, .7, .62))), 0.), 26.) * .62;
  return min(x * (.93 + .12 * n.y), 1.);
}
void main() {
  vec2 g = gl_FragCoord.xy * px;
  float near = min(length(g - c) - r * 1.35, d > .1 ? min(length(g - p) - d * 1.4, length(g - q) - d * .77) : 1e4);
  float reach = r * 1.05;
  gl_FragColor = vec4(0.);
  if (near > reach) return;
  vec3 from = vec3(g, r * 1.6), best = from;
  float m = 1e4, z = 0.;
  for (int i = 0; i < 46; i++) {
    vec3 at = from - vec3(0., 0., z);
    float far = away(at);
    if (far < m) { m = far; best = at; }
    if (far < .04 || z > r * 2.9) break;
    z += max(far, .03);
  }
  float seen = 1. - smoothstep(0., px * 1.3, m);
  if (seen > 0.) gl_FragColor = vec4(color(best, facing(best)), 1.) * seen;
  float halo = exp(-max(m, 0.) / (r * .3)) * (1. - smoothstep(reach * .45, reach, near)) * .42 * (1. + .6 * voice + .5 * joy);
  gl_FragColor += vec4(.2, .42, 1., 1.) * halo * (1. - gl_FragColor.a);
}`;

const NUMBERS = ['px', 'r', 'd', 't', 'voice', 'thinks', 'joy', 'swing'];
const PLACES = ['c', 'p', 'q'];

/** Makes `canvas` ready. Returns what draws one picture, or nothing where that can't be done. */
function painter(canvas) {
  const gl = canvas.getContext('webgl', { antialias: false, preserveDrawingBuffer: true });
  if (!gl) return null;
  const program = gl.createProgram();
  for (const [kind, source] of [
    [gl.VERTEX_SHADER, 'attribute vec2 a; void main() { gl_Position = vec4(a, 0., 1.); }'],
    [gl.FRAGMENT_SHADER, SURFACE],
  ]) {
    const shader = gl.createShader(kind);
    gl.shaderSource(shader, source);
    gl.compileShader(shader);
    gl.attachShader(program, shader);
  }
  gl.bindAttribLocation(program, 0, 'a');
  gl.linkProgram(program);
  if (!gl.getProgramParameter(program, gl.LINK_STATUS)) return null;
  gl.useProgram(program);
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
  gl.enableVertexAttribArray(0);
  gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
  const at = Object.fromEntries([...NUMBERS, ...PLACES].map((n) => [n, gl.getUniformLocation(program, n)]));
  return (now) => {
    gl.viewport(0, 0, canvas.width, canvas.height);
    for (const n of NUMBERS) gl.uniform1f(at[n], now[n]);
    for (const n of PLACES) gl.uniform2f(at[n], now[n][0], now[n][1]);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  };
}

/** The pointer's drop, and its middle from the pointer's tip, in parts of the large one. */
const SMALL = 0.56;
const FROM_TIP = [0.29, 0.34];

/** Follows the pretend screen. Call the result once a picture, with the milliseconds that passed. */
export function gelOn(screen) {
  const canvas = screen.querySelector('#gel');
  const paint = painter(canvas);
  if (!paint) return () => {};
  document.body.classList.add('liquid');
  const now = { t: 0, voice: 0, thinks: 0, joy: 0, swing: 0 };
  let was = null,
    out = false,
    left = 9;
  return (ms) => {
    const box = screen.getBoundingClientRect();
    if (box.bottom < 0 || box.top > innerHeight || !box.width) return;
    const s = Math.min(ms, 40) / 1000;
    const stage = screen.dataset.stage;
    const near = (from, to, speed) => from + (to - from) * (1 - Math.exp(-s * speed));
    const drop = screen.querySelector('#drop').getBoundingClientRect();
    const hand = screen.querySelector('#hand').getBoundingClientRect();
    const r = drop.width / 2;
    const c = [drop.left + r - box.left, box.bottom - drop.top - r];
    const p = [hand.left - box.left + r * FROM_TIP[0], box.bottom - hand.top - r * FROM_TIP[1]];
    const far = Math.hypot(p[0] - c[0], p[1] - c[1]);
    now.t += s;
    left += s;
    if (far > r * 0.5 !== out) {
      out = !out;
      left = 0;
    }
    now.voice = near(
      now.voice,
      stage === 'hearing'
        ? 0.35 + 0.65 * Math.abs(Math.sin(now.t * 7.3) * Math.cos(now.t * 3.1))
        : stage === 'asking'
          ? 0.2 + 0.2 * Math.sin(now.t * 5.7)
          : 0,
      14,
    );
    now.thinks = near(now.thinks, stage === 'thinking' ? 1 : 0, 9);
    now.joy = near(now.joy, stage === 'done' && !screen.classList.contains('rest') ? 1 : 0, 9);
    now.swing = Math.exp(-left * 3.4) * Math.sin(left * 17);
    was = was ? [near(was[0], p[0], 16), near(was[1], p[1], 16)] : p;
    const px = 1 / clamp(devicePixelRatio || 1, 1, 1.5);
    const [w, h] = [Math.round(box.width / px), Math.round(box.height / px)];
    if (canvas.width !== w || canvas.height !== h) Object.assign(canvas, { width: w, height: h });
    paint({
      ...now,
      px: box.width / w,
      c,
      p,
      q: was,
      r: r * (1 + 0.04 * now.voice) * (out ? 0.95 : 1),
      d: far > 6 ? r * clamp(0.25 + (far / r) * 0.2, 0.25, SMALL) : 0,
    });
  };
}
