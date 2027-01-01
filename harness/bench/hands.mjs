// A small MCP client for the engine, for the checks here that need no model.
import { spawn } from 'node:child_process'
import { createInterface } from 'node:readline'
import { fileURLToPath } from 'node:url'

export const ENGINE = process.env.BENCH_ENGINE || fileURLToPath(new URL(`../../dist/harness/harness${process.platform === 'win32' ? '.exe' : ''}`, import.meta.url))

export async function hands(args, env = {}) {
  const p = spawn(ENGINE, args, { stdio: ['pipe', 'pipe', 'inherit'], env: { ...process.env, ...env } })
  const waiting = new Map(); let id = 0
  createInterface({ input: p.stdout }).on('line', l => { const m = JSON.parse(l); waiting.get(m.id)?.(m); waiting.delete(m.id) })
  const ask = (method, params) => new Promise((ok, no) => { const n = ++id; waiting.set(n, m => m.error ? no(Error(m.error.message)) : ok(m.result)); p.stdin.write(JSON.stringify({ jsonrpc: '2.0', id: n, method, params }) + '\n') })
  p.on('exit', code => { for (const w of waiting.values()) w({ error: { message: `the engine ended with ${code}` } }) })
  await ask('initialize', { protocolVersion: '2025-11-25', capabilities: {}, clientInfo: { name: 'bench', version: '1' } })
  p.stdin.write('{"jsonrpc":"2.0","method":"notifications/initialized"}\n')
  const call = async (name, args) => { const r = await ask('tools/call', { name, arguments: args }); return { failed: !!r.isError, text: r.content.filter(c => c.type === 'text').map(c => c.text).join('\n'), pictures: r.content.filter(c => c.type === 'image').map(c => c.data) } }
  return { tools: () => ask('tools/list', {}), run: (script, goals) => call('run', goals ? { script, goals } : { script }), look: (url, more = {}) => call('look', { url, ...more }), stop: () => new Promise(ok => { p.on('exit', ok); p.stdin.end() }) }
}
