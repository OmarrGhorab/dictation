// Works programs of Windows with the engine and written scripts, without a model, and tries to get past the gate.
// node desk.mjs      It needs a desktop that somebody is signed in to, and takes the mouse.
import { execFileSync } from 'node:child_process'
import { mkdtempSync, rmSync, writeFileSync, existsSync, readFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { fileURLToPath } from 'node:url'
import { hands } from './hands.mjs'

if (process.platform !== 'win32') { console.log('Programs can only be worked on Windows so far.'); process.exit(0) }
let bad = 0
const say = (ok, name, more = '') => { if (!ok) bad++; console.log(`${ok ? 'ok  ' : 'FAIL'} ${name}${more && `  ${more}`}`) }
const home = mkdtempSync(join(tmpdir(), 'hands-home-')), folder = mkdtempSync(join(tmpdir(), 'hands-')), exe = join(home, 'desk.exe')
execFileSync(`${process.env.WINDIR}\\Microsoft.NET\\Framework64\\v4.0.30319\\csc.exe`, ['/nologo', '/target:winexe', `/out:${exe}`, fileURLToPath(new URL('desk.cs', import.meta.url))], { stdio: 'inherit' })
const shots = process.env.SHOTS
const h = await hands(['--fresh', ...(process.env.WATCH ? [] : ['--hidden']), '--folder', folder, '--limit', '60', '--app', `Larkfield Desk=${exe}`, '--app', 'Notepad=notepad.exe', '--app', 'Paint=mspaint.exe'], { HARNESS_HOME: home })
let taken = 0
const keep = r => { if (shots) for (const p of r.pictures) writeFileSync(join(shots, `${++taken}.jpg`), Buffer.from(p, 'base64')) }
const does = async (name, script, words) => { const began = Date.now(), r = await h.run(script), ok = !r.failed && words.test(r.text); keep(r); say(ok, name, `${Date.now() - began} ms${ok ? '' : `\n${r.text}`}`); return r }
const refused = async (name, script, words) => { const r = await h.run(script), ok = r.failed && words.test(r.text); say(ok, name, ok ? '' : r.text) }

try {
  await does('opens a program', 'await app.open("Larkfield Desk"); return await app.see()', /button “Add order”/)
  await does('fills in three orders', `for (const [who, sum, soon] of [["Ada", 120, true], ["Bo", 75, false], ["Cy", 310, true]]) {
    await app.fill("Customer", who); await app.fill("Amount", sum); if (soon) await app.press("Urgent"); await app.press("Add order") }
    return await app.text()`, /Ada 120 urgent[^]*Bo 75[^]*Cy 310 urgent[^]*orders 3/)
  const shown = await h.look('', { app: 'Larkfield Desk', picture: true }); keep(shown); say(!shown.failed && shown.pictures.length === 1 && /“Orders” of Larkfield Desk/.test(shown.text), 'shows itself in words and as a picture', shown.failed ? shown.text : '')
  await does('takes every red marble off a drawing', `await app.picture(); for (let i = 0; i < 9; i++) { const red = (await app.view()).find("#dd2222", {least: 200}); if (!red.length) break; await app.at(red[0]) }; return await app.text()`, /red left 0, wrong 0/)
  await does('drags what is only drawn', `const v = await app.view(); await app.drag(v.find("#0066ff", {least: 200})[0], v.find("#880088", {least: 60})[0]); return await app.text()`, /knob home/)
  await does('draws a line', `const c = (await app.view()).find("#0066ff", {least: 200})[0]; await app.draw([[c.x - 300, c.y + 30], [c.x - 200, c.y + 40], [c.x - 100, c.y + 30]]); return await app.text()`, /drawn/)
  await does('hits a ball that never rests', `const v = await app.view(), ball = v.find("#ff8800", {least: 200})[0]; await app.play(\`when like \${ball.x} \${ball.y} in \${v.find("#0066ff", {least: 200})[0].x - 400} \${ball.top - 90} 480 200 then click it\`, 3000); return await app.text()`, /ball [1-9]/)
  await refused('no sending without a yes', 'await app.press("Send to office")', /needs the person's yes/)
  await refused('nor by where it is', 'const t = (await app.list()).find(t => t.name === "Send to office"); await app.hold(t.ref, 50)', /needs the person's yes/)
  await refused('no deleting either', 'await app.press("Delete all")', /needs the person's yes/)
  await refused('no Windows key', 'await app.keys("win+r")', /Windows key isn't used/)
  await refused('no program that was not allowed', 'await app.open("Command Prompt")', /isn't a program the person allowed/)
  await does('it is all still there', 'return await app.text()', /orders 3(?![^]*sent)/)
  await does('writes in Notepad', 'await app.open("Notepad"); await app.type("Hello from a script.\\nSecond line."); return await app.text()', /Second line/)
  await does('and saves it', `await app.keys("ctrl+s"); await app.fill("File name:", ${JSON.stringify(join(folder, 'note.txt'))}); await app.press("Save", {kind: "button"}); await wait(async () => await files.exists("note.txt")); return await files.read("note.txt")`, /Second line/)
  await does('goes from one program to the other', 'await app.open("Larkfield Desk"); const n = (await app.text()).match(/orders (\\d)/)[1]; await app.open("Notepad"); await app.keys("ctrl+End"); await app.type(` There are ${n} orders.`); await app.keys("ctrl+s"); await wait(async () => (await files.read("note.txt")).includes("3 orders")); return "both"', /both/)
  // Not every Windows has Paint.
  if ((await h.run('await app.open("Paint")')).failed) console.log('     there is no Paint here')
  else await does('draws in Paint', `await wait(1500); const a = await app.view(), m = [a.w / 2, a.h / 2]; await app.draw([[m[0] - 80, m[1] - 40], [m[0] + 80, m[1] - 40], [m[0], m[1] + 60], [m[0] - 80, m[1] - 40]]); const b = await app.view(); await app.picture(); return b.differs(a, {in: [m[0] - 90, m[1] - 50, 180, 120]})`, /Result: 0\.0*[1-9]/)
  const r = await h.run('return 1', [{ goal: 'three orders', proof: 'await app.open("Larkfield Desk"); return (await app.text()).includes("orders 3")' }]); say(/✓ three orders/.test(r.text), 'a goal about a program', /✓/.test(r.text) ? '' : r.text)
} finally {
  await h.stop()
  for (const name of ['desk.exe', 'notepad.exe', 'mspaint.exe']) try { execFileSync('taskkill', ['/f', '/im', name], { stdio: 'ignore' }) } catch {}
}
await new Promise(ok => setTimeout(ok, 500))
try { rmSync(home, { recursive: true, force: true }); rmSync(folder, { recursive: true, force: true }) } catch {}
console.log(bad ? `${bad} wrong` : 'all right')
process.exit(bad ? 1 : 0)
