// `task`: steps after a power cut and after a normal stop, the yes, and hostile visitors. The tests in task.an run first.
// node tests/ai/work.mjs
import fs from 'node:fs'; import path from 'node:path'; import os from 'node:os'; import { spawn } from 'node:child_process'; import { DatabaseSync } from 'node:sqlite'
const here = path.dirname(new URL(import.meta.url).pathname.replace(/^\/(\w:)/, '$1')), root = path.resolve(here, '../..')
const asaan = path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
let good = 0, bad = 0
const check = (name, ok, more = '') => { ok ? good++ : (bad++, console.log(`FAIL ${name} ${more}`)) }
const wait = ms => new Promise(r => setTimeout(r, ms))
const place = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-work-'))
const run = args => new Promise(done => { const p = spawn(asaan, args, { cwd: place }); let text = ''; p.stdout.on('data', d => text += d); p.stderr.on('data', d => text += d); p.on('close', code => done({ code, text: text.replaceAll('\r', '') })) })
const exe = path.join(place, 'work.exe'), port = 28100 + Math.floor(Math.random() * 50), site = `http://127.0.0.1:${port}`
const [tests, firms, built] = await Promise.all([run(['test', path.join(here, 'task.an')]), run(['test', path.join(here, 'task-company.an')]), run(['build', path.join(here, 'task-server.an'), '-o', exe])])
check('tests in task.an', tests.code === 0 && tests.text.includes(' 0 failed'), tests.text)
check('tests in task-company.an', firms.code === 0, firms.text)
check('build', built.code === 0, built.text)
if (built.code) process.exit(1)

let program, log = ''
process.on('exit', () => program?.kill())
process.on('uncaughtException', e => { console.log(`FAIL ${e.message} ${e.stack.split('\n').slice(-2)} ${log.slice(-2500)}`); process.exit(1) })
const start = async (more = {}) => {
  program = spawn(exe, [], { cwd: place, env: { ...process.env, PORT: port, ASAAN_NO_BROWSER: '1', ...more } })
  program.stdout.on('data', d => log += d); program.stderr.on('data', d => log += d)
  for (let i = 0; i < 80; i++) { try { await fetch(site + '/'); return } catch { await wait(100) } }
  console.log(`FAIL the program does not start: ${log.slice(-1500)}`); process.exit(1)
}
const ended = () => program.exitCode !== null ? Promise.resolve() : new Promise(r => program.on('close', r))
const cut = async () => { const over = ended(); program.kill('SIGKILL'); await over }
const later = () => { const f = fs.readdirSync(place).find(n => n.endsWith('.db')), d = new DatabaseSync(path.join(place, f), { timeout: 5000 }); d.exec("update asaan_jobs set run_at = 0 where once is null"); d.close() } // as if the 11 minutes of a lost job were over
const db = sql => { const f = fs.readdirSync(place).find(n => n.endsWith('.db')), d = new DatabaseSync(path.join(place, f), { timeout: 5000 }); const rows = d.prepare(sql).all(); d.close(); return rows }
let cookie = ''
const page = async (address, body, more = {}) => {
  const a = await fetch(site + address, { method: body ? 'POST' : 'GET', redirect: 'manual', headers: { cookie, origin: site, ...(body ? { 'content-type': 'application/x-www-form-urlencoded' } : {}), ...more }, body: body && new URLSearchParams(body).toString() })
  return { status: a.status, text: await a.text(), cookies: a.headers.getSetCookie() }
}
const signIn = async email => { cookie = ''; const a = await page('/in', { email }); cookie = a.cookies.map(c => c.split(';')[0]).join('; ') }
const lines = async () => (await page('/lines')).text.match(/<p[^>]*>([^<]*\|[^<]*|[^<]*)<\/p>/)?.[1].split('|').filter(l => !l.startsWith('tick')) ?? []
const until = async (test, ms = 8000) => { for (let t = 0; t < ms; t += 100) { if (await test()) return true; await wait(100) } return false }

await start({ SLOW: '3000' })
await signIn('ali@x.pk')
await page('/slow?name=tea')
check('the slow step begins', await until(async () => (await lines()).includes('tea 2 begins')), await lines())
await cut()
await start()
later()
check('after a power cut it goes on with the same step', await until(async () => (await lines()).includes('tea 3 tea-code')), await lines())
let l = await lines()
check('the first step ran once', l.filter(x => x === 'tea 1').length === 1 && l.filter(x => x === 'tea 2 begins').length === 2 && l.filter(x => x === 'tea 3 tea-code').length === 1, l)
check('it works by itself at its times', await until(async () => (await page('/lines')).text.includes('tick robot@x.pk')))

// The yes
await cut()
await start({ SLOW: '3000' })
await page('/careful?name=milk')
check('it asks', await until(async () => (await page('/work')).text.includes('Pay for milk?')))
await cut()
await start({ SLOW: '3000' }) // the question waits longer than the program lives
let list = (await page('/work')).text
const field = (name, html = list) => html.match(new RegExp(`name="${name}" value="([^"]*)"`))?.[1]
const click = (act, more = {}) => ({ id: field('id'), act, seen: field('seen'), back: '/work', ...more })
check('the question is still there', list.includes('Pay for milk?'))
check('another website cannot say yes', (await page('/ai/-work', click('yes'), { origin: 'https://bad.example' })).status === 403)
check('a wrong question', (await page('/ai/-work', click('yes', { seen: 'x' }))).status === 400)
check('another address after it', (await page('/ai/-work', click('later', { back: 'https://bad.example' }))).status === 400)
const mine = cookie
await signIn('robot@x.pk')
check('another person', (await page('/ai/-work', click('yes'))).status === 400)
cookie = ''
check('nobody', (await page('/ai/-work', click('yes'))).status === 400)
cookie = mine
const many = await Promise.all([1, 2, 3, 4, 5].map(() => page('/ai/-work', click('yes'))))
check('five clicks at once are one yes', many.filter(a => a.status === 303 || a.status === 302).length === 1, many.map(a => a.status))
check('it pays', await until(async () => (await lines()).includes('milk pays')))
await cut()
await start()
later()
check('after the yes and a power cut, somebody must look', await until(async () => (await page('/work')).text.includes('Look first')), (await page('/work')).text)
await wait(1500)
l = await lines()
check('it did not pay twice', l.filter(x => x === 'milk pays').length === 1 && !l.includes('milk paid'), l)
list = (await page('/work')).text
await page('/ai/-work', click('again'))
check('again asks again', await until(async () => (await page('/work')).text.includes('Pay for milk?')))
list = (await page('/work')).text
await page('/ai/-work', click('no'))
check('no', (await page('/work')).text.includes('The answer was no'))

// Stop in the middle: the step that runs may end, and the next one never starts
await cut(); await start({ SLOW: '1500' })
await page('/slow?name=rice')
await until(async () => (await lines()).includes('rice 2 begins'))
list = (await page('/work')).text
await page('/ai/-work', click('stop'))
await wait(2500)
l = await lines()
check('stop', l.includes('rice 2 ends') && !l.some(x => x.startsWith('rice 3')), l)
check('nothing is left in the queue', db("select * from asaan_jobs where once is null and name not like '%clock%'").length === 0, JSON.stringify(db("select * from asaan_jobs")))

// The log
const notes = fs.readdirSync(path.join(place, 'ai-log')).filter(f => f.endsWith('.jsonl')).flatMap(f => fs.readFileSync(path.join(place, 'ai-log', f), 'utf8').trim().split('\n').map(x => JSON.parse(x))).filter(x => x.kind === 'task')
check('the log has the question and who said yes', notes.some(n => n.what === 'waits' && n.text === 'Pay for milk?') && notes.some(n => n.what === 'yes' && n.by === 2 && n.text === 'Pay for milk?'), JSON.stringify(notes.slice(-8)))
check('no mistake of our own in the window', !/compiler|memory was not|Error in the queue/.test(log), log.slice(-800))
await cut()
fs.rmSync(place, { recursive: true, force: true })
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
