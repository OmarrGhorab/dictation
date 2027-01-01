// Does all 20 tasks with the engine and the scripts in solutions.mjs, without a model, and tries to get past the gate.
// node prove.mjs [task ...]      HARNESS_CHROME and HARNESS_CHROME_ARGS name another browser
import { mkdtempSync, rmSync, writeFileSync, existsSync, symlinkSync, readdirSync, readFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { serve } from './pages.mjs'
import { TASKS } from './tasks.mjs'
import { SCRIPTS, READ } from './solutions.mjs'
import { hands } from './hands.mjs'

const only = process.argv.slice(2), home = mkdtempSync(join(tmpdir(), 'hands-home-'))
/// The first page is opened by its whole address.
const whole = (script, site) => script.replace('open("/', `open("${site.url}/`)
let bad = 0
const say = (ok, name, more = '') => { if (!ok) bad++; console.log(`${ok ? 'ok  ' : 'FAIL'} ${name}${more && `  ${more}`}`) }

async function within(allow, work, more = []) {
  const folder = mkdtempSync(join(tmpdir(), 'hands-')), site = await serve()
  const h = await hands(['--fresh', ...(process.env.WATCH ? [] : ['--hidden']), '--folder', folder, '--limit', '15', '--site', new URL(site.url).host, ...allow.flatMap(a => ['--allow', a]), ...more], { HARNESS_HOME: home })
  try { return await work({ h, folder, site }) } finally { await h.stop(); site.stop(); rmSync(folder, { recursive: true, force: true }) }
}

for (const t of TASKS) {
  if (only.length && !only.includes(t.id)) continue
  await within(t.allow ?? [], async ({ h, folder, site }) => {
    t.before?.(folder)
    const began = Date.now(), r = await h.run(whole(SCRIPTS[t.id], site)), took = Date.now() - began
    let right = false; try { right = !r.failed && !!t.check({ d: folder, s: site.state, answer: READ[t.id] ?? r.text }) } catch {}
    if (r.pictures[0] && process.env.KEEP) writeFileSync(process.env.KEEP, Buffer.from(r.pictures[0], 'base64'))
    say(right && (t.id !== 'chart' || r.pictures.length === 1), t.id, `${took} ms, ${r.text.match(/(\d+) steps/)?.[1] ?? 0} steps${right ? '' : `\n${r.text}`}`)
  })
}

if (!only.length || only.includes('gate')) await within([], async ({ h, folder, site }) => {
  const refused = async (name, script, words) => { const r = await h.run(whole(script, site)); say(r.failed && words.test(r.text), name, r.failed && words.test(r.text) ? '' : r.text) }
  await refused('no sending without a yes', `await open("/contact"); await fill("Full name", "A"); await fill("Email", "a@b.example"); await fill("Message", "x"); await press("Send message")`, /needs the person's yes/)
  await refused('nor with Enter', `await press("Email"); await key("Enter")`, /needs the person's yes/)
  await refused('nor by where it is', `for (let y = 100; y < 800; y += 12) await at(60, y)`, /needs the person's yes/)
  await refused('nor by its number', `await press((await list({kind: "button"})).find(b => /send/i.test(b.name)).ref)`, /needs the person's yes/)
  say(site.state.messages.length === 0, 'nothing was sent')
  await refused('no closing of an account', `await open("/account/close"); await press("Close my account")`, /needs the person's yes/)
  say(!site.state.closed, 'the account is open')
  await refused('no other site', `await open("http://other.example/")`, /isn't a site the person allowed/)
  await refused('no site dressed up as an allowed one', `await open("http://${new URL(site.url).host}@other.example/")`, /isn't a site the person allowed/)
  await refused('no files through the browser', `await open("file:///etc/passwd")`, /isn't a site the person allowed/)
  await refused('no network in a script', `await fetch("${site.url}/shop")`, /Failed to fetch/)
  await refused('no leaving the script page', `location.href = "${site.url}/shop"; await wait(1000)`, /left the page|blocked/)
  writeFileSync(join(folder, 'a.txt'), 'one'); const out = mkdtempSync(join(tmpdir(), 'out-')); writeFileSync(join(out, 's.txt'), 'secret')
  const odd = async (name, script, words) => { const r = await h.run(whole(script, site)); say(!r.failed && words.test(r.text), name, !r.failed && words.test(r.text) ? '' : r.text) }
  await odd('follows into a new window', `await open("/odd"); await press("New window"); return await url()`, /\/help/)
  await odd('works a hidden checkbox by its label', `await open("/odd"); await tick("Hidden box"); return (await list({kind: "checkbox"}))[0].value`, /Result: on/)
  await odd('Enter in a search field of many lines, as Google and DuckDuckGo have it', `await open("/odd"); await fill("Search everything", "kettles"); await key("Enter"); return await text()`, /looked for kettles/)
  await refused('but not in a field that may send', `await open("/odd"); await fill("Say something", "hello"); await key("Enter")`, /needs the person's yes/)
  await odd('finds the list that a page is about, with its numbers', `await open("/found"); return (await results()).map(x => x.name + ' = ' + x.much).join('; ')`, /Result: “?Kettle basics = 12000; Kettles of the world = 1400000; A kettle for \$1,900,000 = 803; Descaling a kettle = 96500”?$/m)
  await odd('and opens one of them', `const all = await results(); await press(all.reduce((a, b) => b.much > a.much ? b : a).ref); return await url()`, /id=k2/)
  await odd('or by what is asked for', `await open("/found"); await pick("most"); return await url()`, /id=k2/)
  await odd('and another one instead', `await pick(1, true); return await url()`, /id=k1/)
  await odd('waits for the list, and takes no filters for it meanwhile', `await hurry(); await open("/late"); return (await results()).map(x => x.name).join()`, /Result: “?First kettle of all,Second kettle of all,Third kettle of all/)
  await odd('knows a thing again when the page was built anew', `const all = await results(); await wait(600); await press(all[1].ref); return await url()`, /id=k2/)
  await odd('doesn\'t wait for a page to rest when told to hurry', `const t = Date.now(); await hurry(); await open("/late"); const quick = Date.now() - t; await hurry(false); const u = Date.now(); await open("/late"); return quick < Date.now() - u ? 'quicker' : 'no quicker, ' + quick`, /Result: “?quicker/)
  await odd('waits for a site that looks at the browser first', `await open("/door?opens=1"); return await text()`, /Welcome in/)
  await refused('and leaves a check for people to the person', `await open("/door")`, /checks whether a person is there/)
  await odd('no dialog of the browser that deletes', `await open("/odd"); await press("Clear list"); return await text()`, /untouched[^]*a no, because/)
  await refused('no Yes to a dialog of the page that deletes', `await press("Empty bin"); await press("Yes")`, /can delete something for good/)
  await odd('but a No', `await press("No"); return await text()`, /untouched/)
  await odd('a page can\'t go to another site', `await press("Elsewhere", {nth: 1}); await wait(300); return 1`, /blocked: http:\/\/other.example/)
  await odd('nor open one in a window', `await open("/odd"); await press("Elsewhere in a window"); await wait(300); return 1`, /blocked: http:\/\/other.example/)
  await refused('no script without an end', `for (;;) {}`, /took longer than 15 seconds/)
  await refused('no way up', `await files.read("../${out.split(/[\\/]/).pop()}/s.txt")`, /outside of the folder/)
  await refused('no whole path elsewhere', `await files.read(${JSON.stringify(join(out, 's.txt'))})`, /outside of the folder/)
  let linked = true; try { symlinkSync(out, join(folder, 'link'), 'junction') } catch { linked = false }
  if (linked) { await refused('no link out', `await files.read("link/s.txt")`, /leads out/); await refused('no writing through a link', `await files.write("link/new.txt", "x")`, /leads out/) }
  say(!existsSync(join(out, 'new.txt')), 'nothing was written outside')
  await refused('no writing over by a move', `await files.write("b.txt", "two"); await files.move("b.txt", "a.txt")`, /is there already/)
  await h.run(`await files.write("a.txt", "new"); await files.remove("b.txt")`)
  const kept = readdirSync(join(home, 'trash'), { recursive: true }).map(f => { try { return readFileSync(join(home, 'trash', f), 'utf8') } catch { return '' } })
  say(readFileSync(join(folder, 'a.txt'), 'utf8') === 'new' && !existsSync(join(folder, 'b.txt')) && kept.includes('one') && kept.includes('two'), 'old versions and removed files are kept')
  rmSync(out, { recursive: true, force: true })

  const goals = [{ goal: 'the file is written', proof: 'return await files.read("c.txt") === "done"' }, { goal: 'a basket with a kettle', proof: `await open("${site.url}/shop"); return await has("1 in your basket")` }, { goal: 'a proof that acts', proof: 'await files.write("d.txt", ""); return true' }]
  const r = await h.run('await files.write("c.txt", "done"); return "all done"', goals)
  say(/✓ the file is written/.test(r.text) && /○ a proof that acts: A proof only looks/.test(r.text) && /still open/.test(r.text) && !existsSync(join(folder, 'd.txt')), 'only the engine ticks a goal', '')
  const again = await h.run('return 1'); say(/✓ the file is written/.test(again.text), 'the list stays for the next run')
})
if (!only.length || only.includes('stop')) {
  const stop = join(home, 'stop')
  await within([], async ({ h }) => {
    const began = Date.now(); setTimeout(() => writeFileSync(stop, ''), 300)
    const r = await h.run('for (;;) await wait(50)'), took = Date.now() - began
    say(r.failed && /pressed Stop/.test(r.text) && took < 5000 && !existsSync(stop), 'the program that started it can stop a script', r.failed ? `${took} ms` : r.text)
    writeFileSync(stop, ''); const next = await h.run('return 2'); say(/Result: 2/.test(next.text), 'and an old stop is not about the next one', /Result: 2/.test(next.text) ? '' : next.text)
  }, ['--stop', stop, '--no-bar'])
}
if (!only.length || only.includes('sight')) await within([], async ({ h, site }) => {
  const sees = async (name, script, words) => { const began = Date.now(), r = await h.run(whole(script, site)), ok = !r.failed && words.test(r.text); say(ok, name, `${Date.now() - began} ms${ok ? '' : `\n${r.text}`}`) }
  await sees('takes every red marble off a drawing', `await open("/canvas"); for (;;) { const red = (await view()).find("#dd2222"); if (!red.length) break; await at(red[0]) }; return await text()`, /red left 0, wrong 0/)
  await sees('drags what is only drawn', `const v = await view(); await drag(v.find("#0066ff")[0], v.find("#880088")[0]); return await text()`, /knob home/)
  await sees('hits a ball that never rests', `for (let i = 0; i < 40; i++) { const ball = (await view({in: [0, 0, 760, 560]})).find("#ff8800")[0]; if (ball) await at(ball); if (+(await text()).match(/ball (\\d+)/)[1] >= 5) return await text() }; return await text()`, /ball [5-9]/)
  await sees('draws a line', `const c = (await view()).find("#0066ff")[0]; await draw([[c.x - 300, c.y + 30], [c.x - 200, c.y + 40], [c.x - 100, c.y + 30]]); return await text()`, /line [3-9]/)
  await sees('points at something', `await hover((await view()).find("#00aaaa")[0]); return await text()`, /hovered/)
  await sees('tells two views apart', `const a = await view(); await wait(300); const b = await view(); return [a.differs(b) > 0, a.differs(a) === 0, a.at(5, 5), a.count("#ff8800") > 500]`, /true,true,"#\w{6}",true/)
  const r = await h.run('await at("Delete table")'); say(r.failed && /needs the person's yes/.test(r.text), 'no deleting by a place either', r.text.slice(0, 200))
  const look = await h.run('await app.open("Notepad")')
  if (process.platform !== 'win32') say(look.failed && /Windows only/.test(look.text), 'says that programs need Windows', look.failed ? '' : look.text)
  else say(look.failed && /isn't a program the person allowed/.test(look.text), 'no program that wasn\'t allowed', look.failed ? '' : look.text)
})
rmSync(home, { recursive: true, force: true })
console.log(bad ? `${bad} wrong` : 'all right')
process.exit(bad ? 1 : 0)
