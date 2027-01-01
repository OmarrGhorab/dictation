// One run on Windows with somebody watching: the browser, then programs. Then a run that is stopped with the button.
import { execFileSync } from 'node:child_process'
import { mkdtempSync, readFileSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'
import { hands } from '../../harness/bench/hands.mjs'
import { serve } from '../../harness/bench/pages.mjs'
const home = mkdtempSync(join(tmpdir(), 'hands-home-')), folder = mkdtempSync(join(tmpdir(), 'hands-')), exe = join(home, 'desk.exe'), site = await serve()
execFileSync(`${process.env.WINDIR}\\Microsoft.NET\\Framework64\\v4.0.30319\\csc.exe`, ['/nologo', '/target:winexe', `/out:${exe}`, 'harness\\bench\\desk.cs'], { stdio: 'inherit' })
const h = await hands(['--fresh', '--folder', folder, '--limit', '60', '--allow', 'send', '--site', new URL(site.url).host, '--app', `Larkfield Desk=${exe}`, '--app', 'Notepad=notepad.exe'], { HARNESS_HOME: home })
const rest = ms => new Promise(ok => setTimeout(ok, ms))
const did = async (name, script, goals) => { const began = Date.now(), r = await h.run(script, goals); console.log(`${r.failed ? 'FAIL' : 'ok  '} ${name} ${Date.now() - began} ms\n${r.text}`) }
await rest(4000)
await did('browser', `await open("${site.url}/contact"); await fill("Full name", "Lena Hart"); await fill("Email", "lena@hart.example"); await choose("Topic", "Returns"); await fill("Order date", "2027-02-14"); await fill("Message", "The lid doesn't close."); await tick("Email me a copy"); await press("Send message")`, [{ goal: 'three orders', proof: 'await app.open("Larkfield Desk"); return (await app.text()).includes("orders 3")' }])
await rest(1500)
await did('program', `await app.open("Larkfield Desk"); for (const [who, sum, soon] of [["Ada", 120, true], ["Bo", 75, false], ["Cy", 310, true]]) { await app.fill("Customer", who); await app.fill("Amount", sum); if (soon) await app.press("Urgent"); await app.press("Add order") }
  await app.picture(); for (let i = 0; i < 9; i++) { const red = (await app.view()).find("#dd2222", {least: 200}); if (!red.length) break; await app.at(red[0]) }
  const v = await app.view(); await app.drag(v.find("#0066ff", {least: 200})[0], v.find("#880088", {least: 60})[0])`)
await rest(4000)
await did('notepad', 'await app.open("Notepad"); await app.type("Hello from an agent."); return await app.text()')
await rest(1500)
writeFileSync('seen/stop.txt', '') // the script beside this one presses Stop from here on
await did('stopped', `await open("${site.url}/booking"); for (let i = 0; i < 40; i++) { await press("Mon 8 March"); await press("Tue 9 March") }`)
await did('the next one', 'return 5')
await rest(1500)
console.log(readFileSync(join(home, 'log.txt'), 'utf8').split('\n').slice(0, 6).join('\n'))
await h.stop(); site.stop(); process.exit(0)
