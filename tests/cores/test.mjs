// app.cores(3): do the copies of a website work together? node tests/cores/test.mjs [compiler]
import { spawn, execFileSync, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
const windows = process.platform === 'win32', compiler = process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan')
const root = process.cwd(), folder = root + '/build/cores-test', port = 21000 + Math.floor(Math.random() * 8000), site = `http://localhost:${port}`
let bad = 0, count = 0
const check = (name, ok, more) => { count++; if (!ok) { bad++; console.log(`FAIL cores: ${name}`, more ?? '') } }
const wait = ms => new Promise(r => setTimeout(r, ms))
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })
const program = folder + (windows ? '/site.exe' : '/site')
const made = spawnSync(compiler, ['build', 'tests/cores/site.an', '-o', program], { encoding: 'utf8' })
if (made.status) { console.log('FAIL cores: build', made.stdout, made.stderr); process.exit(1) }

// Each visit is a new connection, so any copy can get it.
const visit = (path, how = {}) => new Promise(done => {
  const fail = e => done({ status: 0, text: path + " " + (e.code ?? e.message), headers: {} })
  const body = how.body && new URLSearchParams(how.body).toString()
  const r = http.request(site + path, { agent: false, method: body !== undefined ? 'POST' : 'GET', headers: { ...(body !== undefined && { 'content-type': 'application/x-www-form-urlencoded', 'content-length': Buffer.byteLength(body), origin: site }), ...how.headers } }, a => {
    let text = ''; a.setEncoding('utf8'); a.on('data', x => text += x); a.on('end', () => done({ status: a.statusCode, text, headers: a.headers })); a.on('error', fail) })
  r.on('error', fail); r.setTimeout(3000, () => r.destroy(new Error('too slow'))); r.end(body)
})
const many = (n, make) => Promise.all(Array.from({ length: n }, (_, i) => make(i)))
// The system decides which copy gets a visit, so one copy can get none for a while: at least n visits, and more until all three answered.
const names = async n => { const all = new Set(); for (let i = 0; i < n || (all.size < 3 && i < 3000); i += 30) for (const a of await many(30, () => visit('/copy'))) all.add(a.text); return all }
const copies = id => windows
  ? execFileSync('powershell', ['-NoProfile', '-Command', `(Get-CimInstance Win32_Process -Filter "ParentProcessId=${id}" | Where-Object Name -eq 'site.exe').ProcessId`], { encoding: 'utf8' }).split(/\s+/).filter(Boolean).map(Number)
  : spawnSync('pgrep', ['-P', '' + id], { encoding: 'utf8' }).stdout.split(/\s+/).filter(Boolean).map(Number)
const runs = id => { try { process.kill(id, 0); return true } catch { return false } }

async function start(more = {}) {
  const s = { said: '', wrong: '' }
  s.program = spawn(program, [], { cwd: folder, env: { ...process.env, PORT: port, ASAAN_CHECK_MEMORY: '1', ...more } })
  s.ended = new Promise(r => s.program.on('exit', code => r(s.code = code)))
  s.program.stdout.on('data', x => s.said += x); s.program.stderr.on('data', x => s.wrong += x)
  for (let i = 0; i < 100 && !s.said.includes('Ctrl+C') && s.code === undefined; i++) await wait(100)
  return s
}
async function stop(s) { await visit('/-stop').catch(() => {}); return Promise.race([s.ended, wait(12000).then(() => 'still runs')]) }

let s = await start()
check('starts', s.said.includes('It uses 3 cores') && s.said.split('Your website is ready').length === 2, s.said + s.wrong)
for (let i = 0; i < 40 && copies(s.program.pid).length < 2; i++) await wait(100)
await wait(1000)
const before = copies(s.program.pid)
check('two more programs', before.length === 2, before)
let found = await names(300)
check('all three answer', found.size === 3, [...found].join())

// limit 5 per minute is for all copies together
const few = await many(30, () => visit('/few'))
check('limit counts together', few.filter(a => a.status === 200).length === 5 && few.filter(a => a.status === 429).length === 25, few.map(a => a.status).join())

// What one copy removes is removed in all of them
const old = await names(150)
await visit('/forget', { body: {} }); await wait(300)
const now = await names(150)
check('cache.remove is for all', now.size === 3 && ![...now].some(n => old.has(n)), { before: [...old], after: [...now], stillOld: [...now].filter(n => old.has(n)) })

// Live messages: 12 listeners hear every message once, whichever copy it came from
const heard = Array.from({ length: 12 }, () => '')
const lines = await many(12, i => new Promise(done => { const r = http.get(site + '/news', { agent: false }, a => { a.on('data', x => heard[i] += x); a.on('error', () => {}); done(r) }); r.on('error', () => {}) }))
await wait(300)
await many(40, i => visit('/tell', { body: { text: `m${i}.` } })); await wait(700)
check('every listener hears every message once', heard.every(h => Array.from({ length: 40 }, (_, i) => h.split(`data: m${i}.\n`).length === 2).every(Boolean)), heard[0].slice(0, 300))
const big = 'x'.repeat(200000)
await visit('/tell', { body: { text: big } }).then(a => check('a long message is taken', a.status && a.status < 400, a.text)); await wait(500)
check('a long message arrives', heard.every(h => h.includes(big)))
lines.forEach(r => r.destroy())

// Sockets
const sockets = await many(12, () => new Promise((done, fail) => { const w = new WebSocket(site.replace('http', 'ws') + '/chat'); w.got = []; w.onmessage = e => w.got.push(e.data); w.onopen = () => done(w); w.onerror = fail }))
sockets.forEach((w, i) => w.send(`s${i}`)); await wait(700)
check('sendAll reaches every socket once', sockets.every(w => w.got.length === 12 && new Set(w.got).size === 12), sockets.map(w => w.got.length).join())
sockets.forEach(w => w.close())

// The mistakes of a form are there, whichever copy gets the next visit
let right = 0
for (let i = 0; i < 20; i++) {
  const a = await visit('/save', { body: { n: `9${i}` }, headers: { referer: site + '/form', accept: 'text/html' } })
  const cookie = (a.headers['set-cookie'] ?? []).map(c => c.split(';')[0]).join('; ')
  const page = await visit('/form', { headers: { cookie } })
  right += page.text.includes(`value="9${i}"`) && /<b>[^<]+<\/b>/.test(page.text)
}
check('forms keep their mistakes', right === 20, right)

// The database: 60 rows from all copies
const saved = await many(60, i => visit('/notes', { body: { text: `note ${i}` } }))
check('rows are saved', saved.every(a => a.status && a.status < 400), saved.map(a => a.status).join())
check('all rows are there', (await visit('/count')).text === '60', (await visit('/count')).text)
check('visits count together', +(await visit('/visits')).text > 700, (await visit('/visits')).text)

// A login is good in every copy, and wrong passwords count together: 10 for one address and account
const cookie = ((await visit('/signup', { body: { email: 'a@b.co', password: 'a long good password' } })).headers['set-cookie'] ?? []).map(c => c.split(';')[0]).join('; ')
const mine = await many(30, () => visit('/me', { headers: { cookie } }))
check('a login is good everywhere', mine.every(a => a.text === '"a@b.co"'), mine[0])
const tries = await many(24, () => visit('/login', { body: { email: 'a@b.co', password: 'wrong wrong wrong' } }))
check('wrong passwords count together', tries.filter(a => a.text.includes('Too many tries')).length === 14, tries.map(a => a.status + a.text.slice(0, 40)).join('; '))

// `every 1 second` runs only in one copy
let ticks = s.said.split('tick').length; await wait(4000); ticks = s.said.split('tick').length - ticks
check('every runs once', ticks >= 3 && ticks <= 5, ticks)

// A copy that ends by mistake starts again
await wait(1500)
process.kill(before[0]); await wait(3000) // on Linux and macOS it is asked to end, on Windows it just ends
const after = copies(s.program.pid)
check('a lost copy starts again', after.length === 2 && !after.includes(before[0]) && s.wrong.includes('It starts again'), [before, after, s.wrong])
found = await names(300)
check('all three answer again', found.size === 3, found.size)
process.kill(after[0], 'SIGKILL'); await wait(3000)
const last = copies(s.program.pid)
check('also after a hard end', last.length === 2 && !last.includes(after[0]), [after, last])

check('stops', await stop(s) === 0, s.code + s.wrong)
await wait(300)
check('no copy is left', !last.some(runs), last)
check('nothing is wrong', s.wrong.replace(/Copy \d of the website ended by mistake\. It starts again\s*/g, '').trim() === '', s.wrong)

// When the first copy is killed, the others stop too
s = await start(); await wait(1500)
const left = copies(s.program.pid)
s.program.kill('SIGKILL'); await wait(2500)
check('others stop without the first', left.length === 2 && !left.some(runs), left)

// One core, and mistakes in the setting
s = await start({ CORES: '1' })
check('CORES=1 is one program', !s.said.includes('cores') && copies(s.program.pid).length === 0, s.said)
check('one core stops', await stop(s) === 0, s.wrong)
s = await start({ CORES: 'many' })
check('a wrong number says so', s.code === 1 && s.wrong.includes('The number of cores must be from 1 to 64'), s.wrong)
s = await start({ DATABASE_URL: 'sqlite::memory:' })
check('a database in memory says so', s.code === 1 && s.wrong.includes('can only use one core'), s.wrong)
console.log(bad ? `cores: ${bad} of ${count} are wrong` : `cores: all ${count} good`)
process.exit(bad ? 1 : 0)
