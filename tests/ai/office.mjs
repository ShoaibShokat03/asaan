// The login of the company (OpenID Connect), sending the log, keeping it for some days, and the rules with versions.
// With a stand-in for the login service and for the log system. node tests/ai/office.mjs (about 2 minutes: the log goes once a minute)
import http from 'node:http'; import fs from 'node:fs'; import path from 'node:path'; import os from 'node:os'; import { spawn } from 'node:child_process'
const here = path.dirname(new URL(import.meta.url).pathname.replace(/^\/(\w:)/, '$1')), root = path.resolve(here, '../..')
const asaan = path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
let good = 0, bad = 0
const check = (name, ok, more = '') => { ok ? good++ : (bad++, console.log(`FAIL ${name} ${typeof more === 'string' ? more : JSON.stringify(more)}`)) }
const wait = ms => new Promise(r => setTimeout(r, ms))
const until = async (f, ms) => { for (const end = Date.now() + ms; Date.now() < end; await wait(200)) if (await f()) return true; return false }
const place = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-office-'))
const run = args => new Promise(done => { const p = spawn(asaan, args, { cwd: place }); let text = ''; p.stdout.on('data', d => text += d); p.stderr.on('data', d => text += d); p.on('close', code => done({ code, text: text.replaceAll('\r', '') })) })
const listen = f => new Promise(r => { const s = http.createServer(f); s.listen(0, '127.0.0.1', () => r(s)) })

// ---------- The stand-ins ----------
let sso, change = {}, person = {}, drop = [], tokens = 0
const card = o => ['{"alg":"none"}', JSON.stringify(o), 'sign'].map(t => Buffer.from(t).toString('base64url')).join('.')
const nonces = new Map()
const login = await listen((q, a) => {
  const at = `http://localhost:${login.address().port}`, u = new URL(q.url, at)
  const json = o => { a.writeHead(200, { 'content-type': 'application/json' }); a.end(JSON.stringify(o)) }
  if (u.pathname === '/.well-known/openid-configuration') return json({ issuer: change.owner ?? at, authorization_endpoint: at + '/in', token_endpoint: at + '/token', userinfo_endpoint: at + '/me' })
  if (u.pathname === '/me') return json({ sub: '77', name: 'Ali', email: 'ali@shop.com', ...person })
  let body = ''; q.on('data', d => body += d); q.on('end', () => {
    tokens++
    const code = new URLSearchParams(body).get('code'), says = { iss: at, aud: 'office-app', exp: Math.floor(Date.now() / 1000) + 300, sub: '77', nonce: nonces.get(code), email: 'ali@shop.com', groups: ['Bosses'], ...change.says }
    for (const k of drop) delete says[k]
    json({ access_token: 't', ...(change.noCard ? {} : { id_token: card(says) }) })
  })
})
const got = []; let logStatus = 503
const logs = await listen((q, a) => { let body = ''; q.on('data', d => body += d); q.on('end', () => { if (logStatus === 200) got.push({ key: q.headers.authorization, body }); a.writeHead(logStatus); a.end() }) })

// ---------- The program ----------
fs.copyFileSync(path.join(here, 'office-server.an'), path.join(place, 'site.an'))
let b = await run(['build', 'site.an', '-o', 'site.exe'])
check('build', !b.code, b.text); if (b.code) process.exit(1)
const port = 28130 + Math.floor(Math.random() * 10), site = `http://localhost:${port}`
let program, log = ''
process.on('exit', () => program?.kill())
process.on('uncaughtException', e => { console.log(`FAIL ${e.stack.split('\n').slice(0, 4)} ${log.slice(-2000)}`); process.exit(1) })
const start = async (more = {}) => {
  program = spawn(path.join(place, 'site.exe'), [], { cwd: place, env: { ...process.env, PORT: port, ASAAN_NO_BROWSER: '1', SSO: `http://localhost:${login.address().port}`, SSO_ID: 'office-app', SSO_SECRET: 's', LOG_TO: `http://127.0.0.1:${logs.address().port}/in`, LOG_KEY: 'log-key', ...more } })
  program.stdout.on('data', d => log += d); program.stderr.on('data', d => log += d)
  check('it starts', await until(() => fetch(site + '/login').then(a => a.text()).then(() => true, () => false), 10000), log)
}
const stop = async () => { const over = new Promise(r => program.on('close', r)); program.kill('SIGKILL'); await over }
await start()

// ---------- Login ----------
const signIn = async (says = {}, more = {}) => {
  change = { ...more, says }; person = more.person ?? {}; drop = more.drop ?? []
  const first = await fetch(site + '/login/office', { redirect: 'manual' })
  if (first.status !== 302 && first.status !== 303) return { status: first.status, text: await first.text(), role: '' }
  const cookie = first.headers.getSetCookie().map(c => c.split(';')[0]).join('; '), to = new URL(first.headers.get('location')), code = String(Math.random())
  nonces.set(code, more.nonce ?? to.searchParams.get('nonce'))
  const back = await fetch(`${site}/login/office/done?code=${code}&state=${more.state ?? to.searchParams.get('state')}`, { redirect: 'manual', headers: { cookie } })
  const mine = back.headers.getSetCookie().map(c => c.split(';')[0]).filter(c => !c.endsWith('=')).join('; ')
  const text = await back.text(), page = await (await fetch(site + '/', { redirect: 'manual', headers: { cookie: mine } })).text()
  return { status: back.status, text, role: page.match(/ali\S*@\S+ (\w+)/)?.[1] ?? '', url: to }
}
let r = await signIn()
check('a boss gets in, with the role of the group', r.role === 'boss', r)
check('the card is asked for this login only', r.url.searchParams.get('nonce')?.length === 64 && r.url.searchParams.get('scope').includes('openid'))
r = await signIn({ groups: ['Office'] }); check('another group, another role', r.role === 'clerk', r)
r = await signIn({ groups: undefined, roles: ['bosses'] }); check('roles count too, in small letters', r.role === 'boss', r)
r = await signIn({ email: undefined, preferred_username: 'Ali@SHOP.com' }, { person: { email: undefined } }); check('the name of Microsoft', r.role === 'boss', r)
const now = Math.floor(Date.now() / 1000)
for (const [name, says, more] of [
  ['a card for another program', { aud: 'other-app' }], ['for two programs, and made for the other', { aud: ['office-app', 'other'], azp: 'other' }], ['from another service', { iss: 'https://evil.example' }], ['too old', { exp: now - 1000 }], ['no time', { exp: undefined }],
  ['of another login', {}, { nonce: 'x'.repeat(64) }], ['no nonce', { nonce: undefined }], ['of another person', { sub: '78' }], ['no card', {}, { noCard: true }], ['another address', { email: 'ali@other.com' }], ['a tricky address', { email: 'ali@shop.com@other.com' }], ['another tricky address', { email: 'ali@notshop.com' }],
  ['a part of the address', { email: 'ali@x.shop.com' }], ['not confirmed', { email_verified: false }], ['too many groups', { groups: undefined, _claim_names: { groups: 'src1' } }], ['a wrong state', {}, { state: 'abc' }], ['a service with another name', {}, { owner: 'https://evil.example' }],
]) { r = await signIn(says, more); check(`refused: ${name}`, r.role === '' && r.status >= 400, r) }
let t = tokens; r = await signIn({}, { state: 'zzz' }); check('a wrong state does not even ask the service', tokens === t)

// ---------- Rules with versions ----------
let v = await run(['ai', 'rules', 'site.an'])
check('the first version', v.code === 0 && v.text.includes('   1   20'), v.text)
const code = fs.readFileSync(path.join(place, 'site.an'), 'utf8')
await stop(); await start()
check('the same rules are no new version', !(await run(['ai', 'rules', 'site.an'])).text.includes('   2   20'))
await stop()
fs.writeFileSync(path.join(place, 'site.an'), code.replace('allow role("boss") { ask', 'allow user { ask').replace('heading("Sign in")', 'heading("Hello")'))
b = await run(['build', 'site.an', '-o', 'site.exe']); check('build again', !b.code, b.text)
await start()
v = await run(['ai', 'rules', 'site.an', '1', '2'])
check('what changed', v.text.includes('- action pay "Pays a bill" (id: int) allow role("boss")') && v.text.includes('+ action pay "Pays a bill" (id: int) allow user') && !v.text.includes('heading'), v.text)
const today = new Date().toISOString().slice(0, 10)
v = await run(['ai', 'rules', 'site.an', today]); check('of a day', v.text.includes('Version 1') && v.text.includes('Version 2') && v.text.includes('rules: "You help the office."'), v.text)
v = await run(['ai', 'rules', 'site.an', '2020-01-01']); check('of a day before', v.code === 1, v.text)
const file = path.join(place, 'ai-log/rules/1.txt'), whole = fs.readFileSync(file, 'utf8')
fs.writeFileSync(file, whole.replace('boss', 'user')); v = await run(['ai', 'rules', 'site.an', '1']); check('a changed file is seen', v.text.includes('WARNING'), v.text); fs.writeFileSync(file, whole)

// ---------- Sending the log ----------
const lines = () => fs.readdirSync(path.join(place, 'ai-log')).filter(n => n.endsWith('.jsonl')).sort().map(n => fs.readFileSync(path.join(place, 'ai-log', n), 'utf8')).join('')
check('it says that the log system is away', await until(() => log.includes('The log system answers with status 503'), 70000), log.slice(-600))
logStatus = 200
check('all lines go, once', await until(() => got.length, 70000) && got.map(g => g.body).join('') === lines() && got.every(g => g.key === 'Bearer log-key'), got)
// The file of today becomes one of 60 days ago
await stop()
const old = new Date(Date.now() - 60 * 86400000).toISOString().slice(0, 10), dir = path.join(place, 'ai-log')
const day = fs.readdirSync(dir).find(n => n.endsWith('.jsonl')), before = lines()
fs.renameSync(path.join(dir, day), path.join(dir, old + '.jsonl')); fs.writeFileSync(path.join(dir, 'sent'), `${old}.jsonl ${Buffer.byteLength(before)}`)
fs.appendFileSync(path.join(place, 'site.an'), '\n// more\n'); got.length = 0
fs.writeFileSync(path.join(place, 'site.an'), fs.readFileSync(path.join(place, 'site.an'), 'utf8').replace('You help the office.', 'You help the big office.'))
b = await run(['build', 'site.an', '-o', 'site.exe']); await start()
let e = await run(['ai', 'log', 'site.an']); check('the log is good before', e.code === 0, e.text)
check('old days go, when all is sent', await until(() => !fs.existsSync(path.join(dir, old + '.jsonl')), 130000), fs.readdirSync(dir))
await wait(500)
e = await run(['ai', 'log', 'site.an']); check('the log knows that the program did it', e.code === 0 && e.text.includes('The program removed the files before it'), e.text)
const nowFile = path.join(dir, fs.readdirSync(dir).find(n => n.endsWith('.jsonl'))), all = fs.readFileSync(nowFile, 'utf8')
fs.writeFileSync(nowFile, all.split('\n').filter(l => !l.includes('"removed"')).join('\n')); e = await run(['ai', 'log', 'site.an']); check('without that line it is not good', e.code === 1, e.text)
fs.writeFileSync(nowFile, all.replace(/"files":\d+/, '"files":9')); e = await run(['ai', 'log', 'site.an']); check('and not with a changed one', e.code === 1, e.text)
fs.writeFileSync(nowFile, all)

// ---------- Export ----------
const here2 = path.basename(nowFile).slice(0, 10) // the files have the day of this PC, and the times in them are UTC
fs.appendFileSync(nowFile, '{"time":"x","kind":"=1+1","text":"a \\"b\\", c\\nd","more":{"a":[1,"}"]}}\n')
e = await run(['ai', 'export', 'site.an', 'log.csv']); const csv = e.code ? e.text : fs.readFileSync(path.join(place, 'log.csv'), 'utf8')
check('a table', csv.includes('"time","kind"') && csv.includes(`"'=1+1"`) && csv.includes('"a ""b"", c\nd"') && csv.includes('"{""a"":[1,""}""]}"'), csv.slice(-600))
check('never over a file', (await run(['ai', 'export', 'site.an', 'log.csv'])).code !== 0)
e = await run(['ai', 'export', 'site.an', 'log.jsonl', '--from', here2, '--to', here2]); check('lines for other programs', e.code === 0 && fs.readFileSync(path.join(place, 'log.jsonl'), 'utf8').includes('"kind":"rules"'), e.text)
e = await run(['ai', 'export', 'site.an', 'none.csv', '--from', '2020-01-01', '--to', '2020-01-02']); check('no lines', e.code === 1 && !fs.existsSync(path.join(place, 'none.csv')), e.text)

program.kill(); login.close(); logs.close(); login.closeAllConnections(); logs.closeAllConnections()
console.log(`${good} good, ${bad} bad`)
await wait(200)
try { fs.rmSync(place, { recursive: true, force: true, maxRetries: 20, retryDelay: 100 }) } catch { }
process.exit(bad ? 1 : 0)
