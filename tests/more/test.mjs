// The debugger, tools for AI assistants (MCP), parallel in a website, and `asaan db --copy-from`.
//   node tests/more/test.mjs
import { createRequire } from 'node:module'
import { spawn, spawnSync } from 'node:child_process'
import path from 'node:path'; import fs from 'node:fs'
import { cLibraries } from './c_libraries.mjs'
const { Debugger } = createRequire(import.meta.url)('../../editor/vscode/debug.js')
const root = path.resolve(import.meta.dirname, '../..'), windows = process.platform === 'win32', asaan = path.join(root, 'build', windows ? 'asaan.exe' : 'asaan'), work = path.join(root, 'build', 'more-test')
fs.rmSync(work, { recursive: true, force: true }); fs.cpSync(import.meta.dirname, work, { recursive: true })
let good = 0, bad = 0
const same = (name, got, want) => { const a = JSON.stringify(got), b = JSON.stringify(want); if (a === b) good++; else { bad++; console.log(`FAIL ${name}\n  got  ${a}\n  want ${b}`) } }
const has = (name, got, want) => { if (String(got).includes(want)) good++; else { bad++; console.log(`FAIL ${name}\n  got  ${got}\n  want ${want}`) } }
const env = { ...process.env, ASAAN_CHECK_MEMORY: '1' }

async function debugging() {
  const file = path.join(work, 'debug.an'), waits = [], seen = [], open = new Map()
  let n = 1, text = ''
  const d = new Debugger(asaan, m => {
    if (m.type === 'response') return open.get(m.request_seq)(m)
    if (m.event === 'output') return text += m.body.output
    const i = waits.findIndex(w => w.name === m.event)
    if (i >= 0) waits.splice(i, 1)[0].done(m.body); else seen.push(m)
  })
  const ask = (command, args) => new Promise(done => { open.set(n, m => done(m.success ? m.body : m.message)); d.handle({ type: 'request', seq: n++, command, arguments: args }) })
  const event = name => { const i = seen.findIndex(m => m.event === name); return i >= 0 ? Promise.resolve(seen.splice(i, 1)[0].body) : new Promise(done => waits.push({ name, done })) }
  const stop = async () => { const s = await event('stopped'), t = await ask('stackTrace', {}); return [s.reason, ...t.stackFrames.map(f => `${f.name}:${f.line}`)] }
  const values = async id => { const { scopes } = await ask('scopes', { frameId: id }), { variables } = await ask('variables', { variablesReference: scopes[0].variablesReference }); return variables.map(v => `${v.name}=${v.value}`) }
  await ask('initialize', {})
  await ask('launch', { program: file, console: 'internalConsole' })
  await event('initialized')
  same('breakpoints', (await ask('setBreakpoints', { source: { path: file }, breakpoints: [{ line: 6 }, { line: 10 }, { line: 900 }] })).breakpoints.map(b => b.verified && b.line), [6, 10, false])
  await ask('configurationDone')
  same('the first stop', await stop(), ['breakpoint', 'total:6', 'main:14'])
  same('its values', await values(1), ['pens=[Pen, Pen]', 'tax=0.5'])
  same('values of the caller', (await values(2))[1], 'ages={"ali": 5, "sara": 7}')
  same('inside a value', (await ask('evaluate', { expression: 'pens[1].name', frameId: 1 })).result, '"blue"')
  await ask('next'); same('the next line', await stop(), ['step', 'total:7', 'main:14'])
  await ask('continue'); same('another breakpoint', await stop(), ['breakpoint', 'total:10', 'main:14'])
  await ask('stepOut'); same('out of the function', await stop(), ['step', 'main:15'])
  await ask('continue'); same('a mistake', await stop(), ['exception', 'main:18'])
  await ask('continue'); await event('terminated')
  has('what it wrote', text, 'all 5.5'); has('the mistake', text, 'Position 2 is not in this list')
}

async function website() {
  const made = spawnSync(asaan, ['build', 'site.an'], { cwd: work, encoding: 'utf8' })
  if (made.status) return same('build the website', made.stderr, '')
  const server = spawn(path.join(work, windows ? 'site.exe' : 'site'), { cwd: work, env, stdio: ['ignore', 'pipe', 'pipe'] })
  let text = ''
  server.stdout.on('data', x => text += x); server.stderr.on('data', x => text += x)
  const url = 'http://localhost:18463'
  for (let i = 0; i < 100; i++) try { await fetch(url); break } catch { await new Promise(r => setTimeout(r, 100)) }
  try {
    const rpc = async (method, params, headers = {}) => { const r = await fetch(url + '/mcp', { method: 'POST', headers: { 'content-type': 'application/json', accept: 'application/json, text/event-stream', ...headers }, body: JSON.stringify({ jsonrpc: '2.0', id: 1, method, params }) }); const t = await r.text(); return { status: r.status, ...(t ? JSON.parse(t) : {}) } }
    const call = async (name, args = {}, headers) => { const r = (await rpc('tools/call', { name, arguments: args }, headers)); return r.result ? [r.result.isError, r.result.content[0].text] : r.error ?? r.status }
    same('initialize', (await rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '1' } })).result.capabilities, { tools: {} })
    const { tools } = (await rpc('tools/list')).result
    same('the tools', tools.map(t => t.name), ['findNotes', 'heavyWork', 'mine', 'bad'])
    same('the inputs of a tool', tools[0].inputSchema, { type: 'object', properties: { word: { type: 'string', maxLength: 20 }, size: { type: 'string', enum: ['small', 'large'] }, most: { type: 'integer' } }, required: ['word'] })
    same('a call', await call('findNotes', { word: 'tea "x"' }), [false, '[{"id":1,"text":"about tea \\"x\\""}]'])
    same('a wrong call', (await call('findNotes', { word: 'x'.repeat(21) }))[0], true)
    same('it fails', await call('bad'), [true, '{"error":"no luck"}'])
    same('parallel in a website', await call('heavyWork'), [false, JSON.stringify([100000, 200000, 7].map(n => { let s = 0; for (let i = 1; i <= n; i++) s += i % 7; return s }))])
    const refused = await call('mine'); same('without a token', refused[0] ?? refused, true)
    same('an unknown tool', (await call('nothing')).code, -32602)
    same('a mistake in another copy', (await fetch(url + '/crash')).status, 500)
    same('parallel after that', (await call('heavyWork'))[0], false)
    same('GET', (await fetch(url + '/mcp')).status >= 400, true)
  } finally { server.kill() }
}

function copying() {
  const run = (db, ...args) => { const r = spawnSync(asaan, args, { cwd: work, encoding: 'utf8', env: { ...env, DATABASE_URL: `sqlite:${db}` } }); return (r.stdout + r.stderr).replaceAll('\r', '') }
  same('make rows', run('old.db', 'run', 'copy.an'), 'rows 0\n500\n')
  has('copy them', run('new.db', 'db', 'copy.an', '--copy-from', 'old.db'), 'Done: 503 rows')
  same('they are there', run('new.db', 'run', 'copy.an'), 'rows 500\n500\n')
  has('not a second time', run('new.db', 'db', 'copy.an', '--copy-from', 'old.db'), 'has rows already')
  has('no file', run('new2.db', 'db', 'copy.an', '--copy-from', 'none.db'), 'There is no file')
}

// Another program, and C code: on every system
function others() {
  const run = file => { const r = spawnSync(asaan, ['run', file], { cwd: work, encoding: 'utf8', env }); return (r.stdout + r.stderr).replaceAll('\r', '') }
  has('program.run', run('programs.an'), 'true\nfailed: true\nThe program `node` took too long')
  const mac = process.platform === 'darwin', lib = path.join(work, 'lib', windows ? 'shapes.dll' : mac ? 'shapes.dylib' : 'shapes.so')
  fs.mkdirSync(path.dirname(lib))
  const cc = process.env.ASAAN_CC || (windows ? 'gcc' : 'cc'), made = spawnSync(cc, ['-shared', ...(windows ? [] : ['-fPIC']), '-o', lib, 'shapes.c'], { cwd: work, encoding: 'utf8' })
  same('make the library', made.status, 0)
  same('C library', run('library.an'), '12\nred box\ntrue\n6\n')
  const built = spawnSync(asaan, ['build', 'library.an'], { cwd: work, encoding: 'utf8' }), done = spawnSync(path.join(work, windows ? 'library.exe' : 'library'), { cwd: root, encoding: 'utf8', env })
  same('C library, a finished program', [built.status, done.stdout?.replaceAll('\r', ''), done.stderr], [0, '12\nred box\ntrue\n6\n', ''])
  const compile = name => spawnSync(cc, ['-shared', ...(windows ? [] : ['-fPIC']), '-o', lib.replace('shapes', name), name + '.c'], { cwd: work, encoding: 'utf8' }).status
  cLibraries({ asaan, work, env, windows, compile, run, same, has, spawnSync })
}

const late = setTimeout(() => { console.log('FAIL it took too long'); process.exit(1) }, 100000)
for (const part of [debugging, website, copying, others]) try { await part() } catch (e) { bad++; console.log(`FAIL ${part.name}: ${e.stack}`) }
clearTimeout(late)
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
