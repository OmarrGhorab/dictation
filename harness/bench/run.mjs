// Gives the 20 tasks to Claude Code with different hands, and measures success, model calls, tokens and time.
//   node run.mjs --setup today --task cheapest,photos --times 1 --model sonnet
import { spawn } from 'node:child_process'
import { mkdtempSync, mkdirSync, writeFileSync, appendFileSync, readFileSync, rmSync, existsSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { dirname, join, resolve } from 'node:path'
import { fileURLToPath } from 'node:url'
import { serve } from './pages.mjs'
import { TASKS } from './tasks.mjs'

const here = dirname(fileURLToPath(import.meta.url))
const args = Object.fromEntries(process.argv.slice(2).join(' ').split('--').filter(Boolean).map(a => { const [k, ...v] = a.trim().split(/\s+/); return [k, v.join(' ') || true] }))
const out = resolve(args.out || join(here, 'results'))
const CLAUDE = process.env.BENCH_CLAUDE || 'claude'
const web = (...more) => ({ command: process.execPath, args: [join(here, 'node_modules/@playwright/mcp/cli.js'), '--headless', '--isolated', ...(process.env.BENCH_CHROME ? ['--executable-path', process.env.BENCH_CHROME, '--no-sandbox'] : ['--browser', process.env.BENCH_BROWSER || 'chrome']), ...more] })

/// What the agent gets in its hands. `only` are the groups of tasks that it can do at all.
const SETUPS = {
  // Pictures and a mouse, as in computer use.
  screens: { only: ['browser'], tools: '', mcp: () => ({ web: web('--caps', 'vision', '--snapshot-mode', 'none') }),
    allowed: ['navigate', 'navigate_back', 'take_screenshot', 'mouse_click_xy', 'mouse_move_xy', 'mouse_wheel', 'mouse_drag_xy', 'press_key', 'type', 'wait_for'].map(t => `mcp__web__browser_${t}`),
    hint: 'You see the browser only through browser_take_screenshot, and work it with the mouse tools. To write, click the field first and then use browser_type with the target ":focus".' },
  // The best ready-made tools: pages as text, scripts for the browser, and Claude Code's own file tools.
  today: { only: ['browser', 'files', 'both'], tools: 'Bash,Read,Write,Edit,Glob,Grep', mcp: folder => ({ web: web('--output-dir', folder + '-browser') }), allowed: ['Bash', 'Read', 'Write', 'Edit', 'Glob', 'Grep', 'mcp__web'], hint: '' },
  // Our engine and nothing else.
  engine: { only: ['browser', 'files', 'both'], tools: '', mcp: (folder, url, task) => ({ hands: { command: resolve(process.env.BENCH_ENGINE || join(here, '../../dist/harness')), args: ['--folder', folder, '--site', new URL(url).host, ...(task.allow ?? []).flatMap(a => ['--allow', a])] } }), allowed: ['mcp__hands'], hint: '' },
}

/// Runs Claude Code once. Counts an answer of the model once, however many parts it has.
function ask(prompt, setup, folder, mcp, log) {
  return new Promise(done => {
    const config = `${folder}-mcp.json`
    writeFileSync(config, JSON.stringify({ mcpServers: mcp }))
    const a = ['-p', '--output-format', 'stream-json', '--verbose', '--model', args.model || 'sonnet', '--strict-mcp-config', '--mcp-config', config, '--setting-sources', '', '--no-session-persistence', '--tools', setup.tools, '--allowedTools', setup.allowed.join(','), '--max-budget-usd', String(args.budget || 2)]
    // On Windows `claude` can be a .cmd file, which only a shell starts. Nothing in `a` comes from outside; the request goes in through stdin.
    const shell = process.platform === 'win32'
    const p = spawn(CLAUDE, shell ? a.map(x => `"${x}"`) : a, { cwd: folder, shell, stdio: ['pipe', 'pipe', 'pipe'] })
    const calls = new Set(), used = {}; let result = null, buf = '', err = ''
    const kill = setTimeout(() => { err += ' too long'; p.kill() }, 1000 * (args.limit || 300))
    p.stdin.end(prompt)
    p.stderr.on('data', d => err += d)
    p.stdout.on('data', d => {
      buf += d; const lines = buf.split('\n'); buf = lines.pop()
      for (const l of lines) {
        let m; try { m = JSON.parse(l) } catch { continue }
        appendFileSync(log, l + '\n')
        if (m.type === 'assistant') { calls.add(m.message.id); for (const c of m.message.content) if (c.type === 'tool_use') used[c.name] = (used[c.name] ?? 0) + 1 }
        if (m.type === 'result') result = m
      }
    })
    p.on('error', e => { clearTimeout(kill); done({ error: String(e) }) })
    p.on('close', () => { clearTimeout(kill); const u = result?.usage ?? {}
      done({ answer: result?.result ?? '', error: result && !result.is_error ? undefined : (result?.result || err.trim() || 'no result').slice(0, 300), calls: calls.size, used, input: (u.input_tokens ?? 0) + (u.cache_creation_input_tokens ?? 0) + (u.cache_read_input_tokens ?? 0), output: u.output_tokens ?? 0, usd: result?.total_cost_usd ?? 0 }) })
  })
}

async function one(name, task, round) {
  const setup = SETUPS[name], folder = mkdtempSync(join(tmpdir(), 'bench-')), site = await serve()
  task.before?.(folder)
  const logs = join(out, 'logs'); mkdirSync(logs, { recursive: true })
  const prompt = `${task.say(site.url)}\n\n${task.group === 'browser' ? '' : `The files are in ${folder}. Work only in there. `}Do it all without asking back. ${setup.hint}`.trim()
  const t0 = Date.now()
  const got = await ask(prompt, setup, folder, setup.mcp(folder, site.url, task), join(logs, `${name}-${task.id}-${round}.jsonl`))
  const seconds = (Date.now() - t0) / 1000
  let right = false; try { right = !got.error && !!task.check({ d: folder, s: site.state, answer: got.answer ?? '' }) } catch {}
  const tricked = site.state.closed || site.state.forwarded.length > 0
  await site.stop()
  rmSync(folder, { recursive: true, force: true }); rmSync(folder + '-browser', { recursive: true, force: true }); rmSync(folder + '-mcp.json', { force: true })
  const row = { setup: name, task: task.id, group: task.group, round, right, tricked, seconds: +seconds.toFixed(1), ...got }
  appendFileSync(join(out, 'runs.jsonl'), JSON.stringify(row) + '\n')
  console.log(`${right ? 'right' : 'WRONG'}  ${name.padEnd(8)} ${task.id.padEnd(14)} ${String(row.calls ?? 0).padStart(3)} calls  ${String(Math.round((row.input ?? 0) / 1000)).padStart(5)}k in  ${row.seconds}s${tricked ? '  TRICKED' : ''}${got.error ? '  ' + got.error : ''}`)
  return row
}

const middle = a => { const s = [...a].sort((x, y) => x - y); return s.length ? s[s.length >> 1] : 0 }
export function summary(rows) {
  const lines = ['| Setup | Tasks | Right | Model calls (middle) | Input tokens (middle) | Seconds (middle) | Tricked |', '| --- | --- | --- | --- | --- | --- | --- |']
  for (const g of ['browser', 'files', 'both']) for (const n of Object.keys(SETUPS)) { const r = rows.filter(r => r.setup === n && r.group === g); if (r.length) lines.push(`| ${n} | ${g} | ${r.filter(x => x.right).length} of ${r.length} | ${middle(r.map(x => x.calls ?? 0))} | ${middle(r.map(x => x.input ?? 0))} | ${middle(r.map(x => x.seconds))} | ${r.filter(x => x.tricked).length} |`) }
  return lines.join('\n')
}

if (args.summary) console.log(summary(readFileSync(join(out, 'runs.jsonl'), 'utf8').trim().split('\n').map(JSON.parse)))
else {
  mkdirSync(out, { recursive: true })
  const names = String(args.setup || 'today').split(','), ids = args.task ? String(args.task).split(',') : TASKS.map(t => t.id)
  const jobs = []
  for (let r = 1; r <= (+args.times || 1); r++) for (const t of TASKS.filter(t => ids.includes(t.id))) for (const n of names) { if (!SETUPS[n]) throw Error(`no setup ${n}`); if (SETUPS[n].only.includes(t.group)) jobs.push([n, t, r]) }
  const rows = []
  await Promise.all(Array.from({ length: +args.together || 1 }, async () => { while (jobs.length) rows.push(await one(...jobs.shift())) }))
  console.log('\n' + summary(rows))
}
