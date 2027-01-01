// Talks to the harness: steps are done while the person is still speaking, and what takes thinking goes to an agent.
// node talk.mjs --ears LIVE --model PACK (--wav SAID.wav | --mic COMMAND) [--show] [--lang en] [--port 7071] [--out FOLDER]
import { spawn } from 'node:child_process'
import { createInterface } from 'node:readline'
import { createServer } from 'node:http'
import { appendFileSync, existsSync, mkdirSync, mkdtempSync, readFileSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { fileURLToPath } from 'node:url'
import { parseArgs } from 'node:util'
import { hands } from '../hands.mjs'

const { values: o } = parseArgs({ options: { ears: { type: 'string' }, model: { type: 'string' }, wav: { type: 'string' }, mic: { type: 'string' }, show: { type: 'boolean' }, lang: { type: 'string', default: 'en' }, port: { type: 'string', default: '7071' }, out: { type: 'string' } } })
if (!o.ears || !o.model || !o.wav === !o.mic) { console.error('node talk.mjs --ears LIVE --model PACK (--wav SAID.wav | --mic COMMAND) [--show] [--lang en] [--port 7071] [--out FOLDER]'); process.exit(2) }
const here = f => fileURLToPath(new URL(f, import.meta.url)), REPO = here('../../../'), EXE = process.platform === 'win32' ? '.exe' : ''
const out = o.out ?? mkdtempSync(join(tmpdir(), 'talk-')); mkdirSync(join(out, 'folder'), { recursive: true })
const now = () => Date.now(), sleep = ms => new Promise(ok => setTimeout(ok, ms))
const events = [], watchers = new Set()
const tell = (kind, more = {}) => { const e = { at: now(), kind, ...more }; events.push(e); appendFileSync(join(out, 'events.jsonl'), JSON.stringify(e) + '\n'); for (const w of watchers) w.write(`data: ${JSON.stringify(e)}\n\n`) }

// ---- What is meant: tools/aloud
const mind = spawn(join(REPO, `dist/harness/aloud${EXE}`), [], { stdio: ['pipe', 'pipe', 'inherit'] }), answers = []; let lines = []
createInterface({ input: mind.stdout }).on('line', l => { if (!l) { answers.shift()(lines); lines = []; return } const [words, how, marks, a = '', b = '', c = ''] = l.split('\t'); lines.push({ words, how, marks, a, b, c }) })
const understand = (kind, words) => new Promise(ok => { answers.push(ok); mind.stdin.write(`${kind}\t${words}\n`) })

// ---- Hands: one step after the other
const h = await hands([...(o.show ? [] : ['--hidden']), '--folder', join(out, 'folder'), '--limit', '60', '--site', '*'])
const STEPS = readFileSync(here('steps.js'), 'utf8'), q = JSON.stringify
const script = s => {
  switch (s.how) {
    case 'open': return `await go(${q(s.a)})`
    case 'search': return `await search(${q(s.b)}, ${q(s.c)}, ${q(s.a)})`
    case 'then': return /^result /.test(s.a) ? `await pick(${q(s.a.slice(7))}, ${s.marks.includes('i') && !/back/.test(newest?.script ?? '')})` : undefined
    case 'scroll': return `await scroll(${{ 1: 600, '-1': -600, 2: 1e6, '-2': -1e6 }[s.a] ?? 600})`
    case 'keys': return s.a === 'alt+left' ? 'await back()' : undefined
  }
}
const queue = [], resting = []; let working, newest, count = 0
const work = async () => {
  if (working) return
  while (working = queue.shift()) {
    const j = working, began = now(); tell('begins', { id: j.id })
    const r = await h.run(`${STEPS}\n${j.looks ? j.script : `const r = ${j.script}; return (r ? r + ' | ' : '') + await url()`}`)
    tell(r.failed ? 'failed' : 'done', { id: j.id, ms: now() - began, text: r.text.slice(0, 300) }); j.then?.(r)
  }
  for (const ok of resting.splice(0)) ok()
}
const rest = () => working || queue.length ? new Promise(ok => resting.push(ok)) : undefined
const add = (words, script, more = {}) => { const j = newest = { id: ++count, words, script, ...more }; tell('step', { id: j.id, words, how: more.how, why: more.why }); queue.push(j); work(); return j }

// ---- What takes thinking: kept for the agent, with the page as it was when this was its turn
const asks = []; let agent, asked
const ask = (s, i) => {
  begun[i] = { key: 'asks' }
  // The rest of what was asked last, after a breath.
  const was = s.marks.includes('j') && asked; if (was && !was.taken) { was.words = s.words; tell('asks', { words: s.words }); return }
  const a = asked = { words: s.words }; tell('asks', { words: s.words })
  add(s.words, `return (await text()).slice(0, 6500)`, { how: 'reads', looks: true, then: r => { a.page = r.text; asks.push(a); agent?.() } })
}

// ---- Words become steps. `begun`: what was already handed over, by its place in this sentence.
let begun = []; const said = []
const consider = (items, how) => items.forEach((s, i) => {
  const over = how === 'last', whole = over || i + 1 < items.length, was = begun[i], key = `${s.how} ${s.a}`
  if (s.how === 'stop') { if (how !== 'heard' && !was) { begun[i] = { key }; for (const j of queue.splice(0)) tell('dropped', { id: j.id }) } return }
  if (s.how === 'asks') { if (over && !was && !s.marks.includes('h') && s.words.replace(/[^\p{L}]/gu, '').length > 3) ask(s, i); return }
  if (!script(s) || was?.key === key || was && !whole && how !== 'pause') return
  // Names of sites and places in a list are beyond doubt at once. What is looked for may go on until somebody pauses, and so may
  // "go back". What goes on from words that hung in the air is only certain at the end.
  const sure = whole || (s.a === 'alt+left' ? false : s.marks.includes('g') || s.how === 'keys' ? how === 'pause' : s.marks.includes('o') || s.how === 'then' || how !== 'heard')
  if (!sure || s.marks.includes('j') && !over && i + 1 === items.length) return
  items.slice(0, i).forEach((x, k) => { if (x.how === 'asks' && !begun[k] && !x.marks.includes('h')) ask(x, k) })
  if (queue.includes(was?.job)) { queue.splice(queue.indexOf(was.job), 1); tell('dropped', { id: was.job.id }) }
  begun[i] = { key, job: add(s.words, script(s), { how: s.how, why: how + (was ? ', changed' : '') }) }
})

// ---- What is heard: tools/tryhearing/live.c
const ears = spawn(o.ears, [o.model, join(REPO, 'app/assets/speech'), o.lang], { stdio: ['pipe', 'pipe', 'inherit'] })
let heard = Promise.resolve(), ready; const listens = new Promise(ok => ready = ok)
createInterface({ input: ears.stdout }).on('line', l => heard = heard.then(async () => {
  const [kind, , a = '', b = ''] = l.split('\t'), how = { H: 'heard', S: 'still', P: 'pause', L: 'last' }[kind]
  if (kind === 'R') return ready()
  if (kind === 'V') { begun = []; return }
  const words = (kind === 'L' ? b : `${a} ${b}`).trim()
  const items = words ? await understand(kind === 'L' ? 'keep' : 'so', words) : []
  tell(how, { words }); consider(items, how)
  if (kind === 'L') { if (words) said.push(words); begun = [] }
}))

// ---- The panel that people watch, and the door for the agent
const body = async r => { let b = ''; for await (const d of r) b += d; return b }
const server = createServer(async (r, a) => {
  if (r.url === '/') { a.writeHead(200, { 'content-type': 'text/html; charset=utf-8' }); return a.end(readFileSync(here('panel.html'))) }
  if (r.url === '/font') { a.writeHead(200, { 'content-type': 'font/ttf' }); return a.end(readFileSync(join(REPO, 'app/assets/fonts/Geist-Medium.ttf'))) }
  if (r.url === '/events') { a.writeHead(200, { 'content-type': 'text/event-stream' }); for (const e of events) a.write(`data: ${JSON.stringify(e)}\n\n`); watchers.add(a); r.on('close', () => watchers.delete(a)); return }
  // Waits until something takes thinking.
  if (r.url === '/ask') { if (!asks.length) await new Promise(ok => { agent = ok; setTimeout(ok, 90000) }); for (const x of asks) x.taken = true; return a.end(asks.splice(0).map(x => `“${x.words}”, on this page:\n${x.page}\n`).join('\n') + `All that was said: ${said.join(' ')}`) }
  if (r.method === 'POST' && r.url === '/note') { const text = await body(r); tell('note', { text }); writeFileSync(join(out, 'folder', 'note.md'), text + '\n'); return a.end('ok') }
  a.writeHead(404); a.end()
}).listen(+o.port, '127.0.0.1')

await listens; await h.run('return 1')
console.log(`listening, http://127.0.0.1:${o.port}`)
const stop = async code => { await heard; await rest(); await h.stop(); process.exit(code) }
if (o.mic) { const mic = spawn(o.mic, { shell: true, stdio: ['ignore', 'pipe', 'inherit'] }); mic.stdout.pipe(ears.stdin); tell('clock'); process.on('SIGINT', () => { mic.kill(); stop(0) }) }
else {
  // The recording comes in at the pace at which it was spoken, and then it is quiet for a while.
  const wav = readFileSync(o.wav); if (wav.readUInt32LE(24) !== 16000 || wav.readUInt16LE(22) !== 1) { console.error('the recording has to be 16 kHz with one channel'); await stop(2) }
  const pcm = Buffer.concat([wav.subarray(wav.indexOf('data') + 8), Buffer.alloc(1500 * 32)]); tell('clock'); const zero = now()
  for (let sent = 0; sent < pcm.length; await sleep(5)) { const due = Math.min((now() - zero) * 32, pcm.length); ears.stdin.write(pcm.subarray(sent, due)); sent = due }
  await heard; await rest(); report(zero); await stop(events.some(e => e.kind === 'failed') ? 1 : 0)
}

/// When each step began. With SAID.json beside the recording, [{"w": word, "to": second when it is over}], also how long after its last word.
function report(zero) {
  const file = o.wav.replace(/\.wav$/i, '.json'), words = existsSync(file) ? JSON.parse(readFileSync(file, 'utf8')) : []
  const bare = w => w.toLowerCase().replace(/[^\p{L}\p{N} ]/gu, ''), all = words.map(w => bare(w.w)); let from = 0
  for (const s of events.filter(e => e.kind === 'step')) {
    const of = k => events.find(e => e.id === s.id && k.includes(e.kind)), began = of(['begins']), end = of(['done', 'failed']); if (!began) continue
    const want = bare(s.words).split(' '), i = all.findIndex((w, i) => i >= from && w === want.at(-1) && (want.length < 2 || all[i - 1] === want.at(-2))); if (i >= 0) from = i
    console.log(`${((began.at - zero) / 1000).toFixed(2).padStart(6)} s${i < 0 ? '' : `  ${String(Math.round(began.at - zero - words[i].to * 1000)).padStart(5)} ms after its last word`}  took ${String(end.ms).padStart(5)} ms  ${end.kind === 'done' ? 'ok  ' : 'FAIL'} ${s.words}${end.kind === 'done' ? '' : `\n${end.text}`}`)
  }
}
