// Builds tests/live/site.an, and visits it as friends, strangers and attackers would. Needs only Node.js.
//   node tests/live/test.mjs
import { spawn, spawnSync } from 'child_process'; import fs from 'fs'; import net from 'net'; import path from 'path'; import crypto from 'crypto'
const root = path.resolve(import.meta.dirname, '..', '..'), work = path.join(root, 'build', process.argv[2] ?? 'live'), asaan = path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
fs.rmSync(work, { recursive: true, force: true }); fs.mkdirSync(work, { recursive: true })
let bad = 0, count = 0
const check = (name, ok, got) => { count++; if (!ok) { bad++; console.log(`FAIL live: ${name}\n   ${typeof got === 'string' ? got.slice(0, 400) : JSON.stringify(got)?.slice(0, 400)}`) } }
const wait = ms => new Promise(r => setTimeout(r, ms))
const until = async (f, ms = 8000) => { for (const end = Date.now() + ms; Date.now() < end; await wait(50)) if (await f()) return true; return false }
fs.copyFileSync(path.join(root, 'tests/live/site.an'), path.join(work, 'site.an'))
const built = spawnSync(asaan, ['build', 'site.an'], { cwd: work, encoding: 'utf8' })
if (built.status) { console.log(built.stdout + built.stderr); process.exit(1) }

// A mail server that keeps what it gets
const mails = []; let mailMode = 'good'
const mail = net.createServer(s => {
  let data = '', inBody = false; const talk = []
  s.on('error', () => {}); s.write('220 test\r\n')
  s.on('data', d => { data += d
    for (let i; (i = data.indexOf('\r\n')) >= 0;) { const line = data.slice(0, i); data = data.slice(i + 2); talk.push(line)
      if (inBody) { if (line === '.') { inBody = false; mails.push(talk.splice(0)); s.write('250 ok\r\n') } }
      else if (/^EHLO/i.test(line)) s.write('250-test\r\n250 SIZE 1000000\r\n')
      else if (/^DATA/i.test(line)) { inBody = true; s.write('354 go\r\n') }
      else if (/^RCPT/i.test(line) && mailMode === 'refuse') s.write('550 nobody here\r\n')
      else if (/^QUIT/i.test(line)) s.end('221 bye\r\n')
      else s.write('250 ok\r\n') } })
}).listen(0, '127.0.0.1'); await new Promise(r => mail.on('listening', r))

const port = 21000 + Math.floor(Math.random() * 15000), site = `http://localhost:${port}`
const standard = crypto.randomBytes(24)
const env = { ...process.env, PORT: `${port}`, ASAAN_CHECK_MEMORY: '1', DATABASE_URL: 'sqlite:site.db', PAYMENT_SECRET: 'pay-secret', STRIPE_SECRET: 'whsec_stripe', GITHUB_SECRET: 'git-secret',
  EMAIL_HOST: '127.0.0.1', EMAIL_PORT: `${mail.address().port}`, EMAIL_FROM: 'Shop <shop@example.com>' }
process.on('uncaughtException', e => { console.log('STOPPED after', count, 'checks:', e.cause?.code ?? e, e.stack?.split('\n').filter(l => l.includes('test.mjs')).slice(-1)[0], { ended, out: out.slice(-600), err: err.slice(-1500) }); server?.kill(); process.exit(1) })
let out = '', err = '', server, ended
const start = async (more = {}) => {
  out = err = ''; ended = false; server = spawn(path.join(work, process.platform === 'win32' ? 'site.exe' : 'site'), [], { cwd: work, env: { ...env, ...more } })
  server.stdout.on('data', d => out += d); server.stderr.on('data', d => err += d); server.on('exit', c => ended = [c])
  check('start', await until(() => /ready/.test(out) || ended, 15000) && !ended, out + err)
}
const stop = async name => { await fetch(`${site}/-stop`).catch(() => {}); const ok = await until(() => ended, 12000); if (!ok) server.kill(); check(`stop ${name}`, ok && ended[0] === 0, { ended, err }) }
const visit = async (method, where, body, headers = {}) => {
  const r = await fetch(site + where, { method, redirect: 'manual', headers: { ...(body !== undefined && typeof body !== 'string' ? { 'Content-Type': 'application/json' } : {}), ...headers }, body: body === undefined ? undefined : typeof body === 'string' ? body : JSON.stringify(body) })
  return { status: r.status, text: await r.text(), headers: r.headers }
}
const seen = async () => [...(await visit('GET', '/seen')).text.matchAll(/\[([^\]]*)\]/g)].map(m => m[1])
const times = async what => (await seen()).filter(s => s === what).length
await start()
check('a missing secret is said', /SECRET_THAT_IS_MISSING/.test(out + err), out + err)
err = ''

// ---- tokens ----
const ali = { email: 'ali@example.com', password: 'correct horse battery' }, sara = { email: 'sara@example.com', password: 'another long password' }
let r = await visit('POST', '/signup', ali, { Origin: site }); check('sign up', r.status < 400, r)
const cookie = r.headers.getSetCookie().map(c => c.split(';')[0]).join('; ')
r = await visit('POST', '/signup', { ...sara, role: 'admin' }, { Origin: site }); check('sign up 2', r.status < 400, r)
const adminCookie = r.headers.getSetCookie().map(c => c.split(';')[0]).join('; ')
const token = async who => { const t = await visit('POST', '/token', who); check('a token', t.status === 200 && t.text.length > 30, t); return t.text.replace(/^"|"$/g, '') }
const t1 = await token(ali), t2 = await token(sara), bearer = t => ({ Authorization: `Bearer ${t}` })
r = await visit('GET', '/me', undefined, bearer(t1)); check('who am i', r.status === 200 && /ali@/.test(r.text) && !/passwordHash/i.test(r.text), r)
for (const [name, h] of Object.entries({ none: {}, short: bearer(t1.slice(0, -1)), long: bearer(t1 + 'a'), changed: bearer(t1.slice(0, -3) + (t1.endsWith('AAA') ? 'BBB' : 'AAA')), empty: { Authorization: 'Bearer ' }, basic: { Authorization: `Basic ${t1}` }, cookie: { Cookie: cookie } }))
  check(`token refused: ${name}`, (r = await visit('GET', '/me', undefined, h)).status === 401, r)
r = await visit('POST', '/token', { ...ali, password: 'wrong password 1' }); check('a wrong password', r.status >= 400 && /Wrong email or password/.test(r.text), r)
const unknown = await visit('POST', '/token', { email: 'nobody@example.com', password: 'wrong password 1' }); check('an unknown email looks the same', unknown.text === r.text && unknown.status === r.status, unknown)

// ---- groups ----
check('group: stranger', (r = await visit('GET', '/admin/orders')).status === 303 || r.status === 302, r)
check('group: user', (r = await visit('GET', '/admin/orders', undefined, { Cookie: cookie })).status === 403, r)
check('group: admin', (r = await visit('GET', '/admin/orders', undefined, { Cookie: adminCookie })).status === 200 && /Orders of sara/.test(r.text), r)
check('group: api', (r = await visit('GET', '/admin/list')).status === 401, r)

// ---- own errors ----
check('own error is caught', (r = await visit('GET', '/caught/9')).text.includes('only 5'), r)
check('no error', (r = await visit('GET', '/caught/3')).text.includes('3'), r)
check('own error hides its text', (r = await visit('GET', '/take/9')).status === 500 && !/secret text/.test(r.text), r)
check('the owner sees it', await until(() => /secret text/.test(err)), err); err = ''

// ---- cache: ten visitors at once make one load ----
const same = await Promise.all(Array.from({ length: 10 }, () => visit('GET', '/cached')))
check('cache: one answer', same.every(a => a.status === 200 && a.text === same[0].text), same.map(a => a.text)); check('cache: one load', await times('loaded') === 1, await seen())
await visit('POST', '/forget', undefined, { Origin: site }); check('cache: forgotten', (await visit('GET', '/cached')).text !== same[0].text)

// ---- jobs ----
r = await visit('POST', '/job', { what: 'a', count: 20 }); check('add jobs', r.status < 400, r)
check('20 jobs ran once', await until(async () => (await seen()).filter(s => s.startsWith('job a')).length >= 20) && new Set((await seen()).filter(s => s.startsWith('job a'))).size === 20, await seen())
r = await visit('POST', '/undone'); await wait(1500); check('a job of a failed transaction never runs', !(await seen()).includes('job undone 1'), await seen())
await visit('POST', '/wrong'); check('a mistake in a job is said', await until(() => /place 7|list/.test(err)), err); check('and the site goes on', (await visit('GET', '/')).status === 200); err = ''

// ---- webhooks ----
const hex = (key, text) => crypto.createHmac('sha256', key).update(text).digest('hex'), b64 = (key, text) => crypto.createHmac('sha256', key).update(text).digest('base64')
const event = (id, more = {}) => JSON.stringify({ id, kind: 'order', extra: { a: [1] }, ...more })
const pay = (body, sign) => visit('POST', '/payment', body, { 'Content-Type': 'application/json', ...(sign ? { 'X-Signature': sign } : {}) })
check('webhook hex', (r = await pay(event(1), hex('pay-secret', event(1)))).status === 204, r); check('webhook ran', await times('paid 1 order') === 1, await seen())
check('webhook twice', (r = await pay(event(1), hex('pay-secret', event(1)))).status === 204 && await times('paid 1 order') === 1, r)
check('webhook base64', (r = await pay(event(2), 'sha256=' + b64('pay-secret', event(2)))).status === 204 && await times('paid 2 order') === 1, r)
const many = await Promise.all(Array.from({ length: 6 }, () => pay(event(3), hex('pay-secret', event(3))))); check('webhook at the same moment', await times('paid 3 order') === 1, many.map(m => m.status))
for (const [name, body, sign] of [['none', event(4), ''], ['wrong key', event(4), hex('other', event(4))], ['short', event(4), hex('pay-secret', event(4)).slice(0, 20)], ['changed', event(5), hex('pay-secret', event(4))], ['empty', event(4), ' ']])
  check(`webhook refused: ${name}`, (r = await pay(body, sign)).status === 401, r)
check('webhook refused: nothing ran', await times('paid 4 order') + await times('paid 5 order') === 0)
const minus = event(-1); r = await pay(minus, hex('pay-secret', minus)); const again = await pay(minus, hex('pay-secret', minus)); check('webhook: a failure is told, so the sender tries again', r.status >= 500 && again.status >= 500, [r, again]); err = ''
r = await pay('not json', hex('pay-secret', 'not json')); check('webhook: not json', r.status === 400, r)
r = await visit('POST', '/none', '{}', { 'X-Signature': hex('', '{}') }); check('webhook without a secret', r.status >= 400 && await times('never') === 0, r); err = ''
const now = Math.floor(Date.now() / 1000), stripe = (id, t, sign) => visit('POST', '/stripe', event(id), { 'Stripe-Signature': `t=${t},v1=${'0'.repeat(64)},v1=${sign ?? hex('whsec_stripe', `${t}.${event(id)}`)}` })
check('stripe', (r = await stripe(1, now)).status === 204 && await times('stripe 1') === 1, r); check('stripe: old', (r = await stripe(2, now - 4000)).status === 401, r); check('stripe: wrong', (r = await stripe(2, now, '1'.repeat(64))).status === 401, r)
check('github', (r = await visit('POST', '/github', 'hello', { 'X-Hub-Signature-256': 'sha256=' + hex('git-secret', 'hello') })).status === 204 && await times('github 5') === 1, r)
const std = (id, key) => visit('POST', '/payment', event(id), { 'Content-Type': 'application/json', 'webhook-id': `m${id}`, 'webhook-timestamp': `${now}`, 'webhook-signature': 'v1,' + b64(key, `m${id}.${now}.${event(id)}`) })
check('standard webhooks', (r = await std(8, 'pay-secret')).status === 204 && await times('paid 8 order') === 1, r); check('standard webhooks: wrong', (r = await std(9, 'x')).status === 401, r)

// ---- streams ----
r = await visit('GET', '/numbers'); check('stream', r.text === Array.from({ length: 5000 }, (_, i) => `${i + 1}\n`).join(''), r.text.length)
{ const began = Date.now(), res = await fetch(site + '/slow'), first = await res.body.getReader().read(); check('stream comes in pieces', Date.now() - began < 350 && new TextDecoder().decode(first.value).startsWith('1'), Date.now() - began) } // left in the middle

// ---- email ----
r = await visit('POST', '/mail', { to: 'ali@example.com', subject: 'Salam é' }); check('email', r.status < 400 && mails.length === 1, [r, err])
const text = (mails[0] ?? []).join('\n'); check('email: addresses', /MAIL FROM:<shop@example.com>/.test(text) && /RCPT TO:<ali@example.com>/.test(text), text)
{ const body = text.split('\n\n').slice(1).join('\n').replace(/\n\.$/, ''), plain = /base64/i.test(text) ? Buffer.from(body, 'base64').toString() : /quoted/i.test(text) ? body : body.replace(/^\.\./gm, '.'); check('email: text', /Line one\r?\n\.dot\r?\nSalam é/.test(plain), text) }
for (const [name, m] of [['subject', { to: 'ali@example.com', subject: 'x\r\nBcc: thief@example.com' }], ['address', { to: 'ali@example.com>\r\nRCPT TO:<thief@example.com', subject: 'x' }]]) { r = await visit('POST', '/mail', m); check(`email: line break in the ${name}`, r.status >= 400 && !mails.some(x => x.join('\n').includes('thief')), r) }
mailMode = 'refuse'; r = await visit('POST', '/mail', { to: 'gone@example.com', subject: 'x' }); check('email refused', r.status >= 400 && mails.length === 1, r); err = ''

// ---- languages and offline ----
check('translate', (r = await visit('GET', '/', undefined, { 'Accept-Language': 'ur' })).text.includes('خوش آمدید') && /lang="ur"/.test(r.text), r.text); check('translate: others', (await visit('GET', '/', undefined, { 'Accept-Language': 'de' })).text.includes('Welcome'))
check('language("ur") in a page', /خوش آمدید/.test((await visit('GET', '/ur', undefined, { 'Accept-Language': 'en' })).text))
check('the choice of the visitor comes first', /Welcome/.test((await visit('GET', '/ur', undefined, { Cookie: 'an-lang=en' })).text))
check('offline', /serviceWorker|offline/i.test((await visit('GET', '/help')).text))

// ---- sockets ----
class Line { // by hand, to send wrong things too
  constructor(where, headers = {}) { this.got = []; this.closed = null; this.data = Buffer.alloc(0); this.head = ''
    this.s = net.connect(port, 'localhost', () => this.s.write(`GET ${where} HTTP/1.1\r\nHost: localhost:${port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n${Object.entries(headers).map(([k, v]) => `${k}: ${v}\r\n`).join('')}\r\n`))
    this.s.on('error', () => {}); this.s.on('close', () => { this.closed ??= 0; this.gone = true })
    this.s.on('data', d => { this.data = Buffer.concat([this.data, d]); if (!this.head) { const i = this.data.indexOf('\r\n\r\n'); if (i < 0) return; this.head = this.data.subarray(0, i).toString(); this.data = this.data.subarray(i + 4) }
      while (this.head.includes(' 101 ') && this.data.length >= 2) { let len = this.data[1] & 127, at = 2; if (len === 126) { len = this.data.readUInt16BE(2); at = 4 } else if (len === 127) { len = Number(this.data.readBigUInt64BE(2)); at = 10 } if (this.data.length < at + len) break
        const op = this.data[0] & 15, body = this.data.subarray(at, at + len); this.data = this.data.subarray(at + len); if (op === 8) this.closed = body.length >= 2 ? body.readUInt16BE(0) : 1005; else if (op === 10) this.pong = body.toString(); else this.got.push(body.toString()) } }) }
  frame(op, body, { fin = true, mask = true, more = 0 } = {}) { body = Buffer.from(body); const key = crypto.randomBytes(4), len = body.length, h = len < 126 ? Buffer.from([len]) : len < 65536 ? Buffer.from([126, len >> 8, len & 255]) : Buffer.concat([Buffer.from([127, 0, 0, 0, 0]), Buffer.from([len >>> 24, len >> 16 & 255, len >> 8 & 255, len & 255])])
    if (mask) h[0] |= 128; this.s.write(Buffer.concat([Buffer.from([(fin ? 128 : 0) | more | op]), h, ...(mask ? [key, body.map((b, i) => b ^ key[i & 3])] : [body])])) }
  say(t) { this.frame(1, t) }
  has(t) { return until(() => this.got.includes(t), 4000) }
  ends(code) { return until(() => code === undefined ? this.closed !== null : this.closed === code, 7000) }
}
const a = new Line('/chat', bearer(t1)), b = new Line('/chat', bearer(t2))
check('socket opens', await a.has('Welcome ali@example.com') && await b.has('Welcome sara@example.com'), [a.head, a.got, b.head]); check('socket: the right key', a.head.includes('s3pPLMBiTxaQ9kYGzzhZRbK+xOo='), a.head)
a.say('hi'); check('socket: to everybody', await b.has('ali@example.com: hi') && await a.has('ali@example.com: hi'), b.got)
a.frame(1, 'in ', { fin: false }); a.frame(9, 'you there'); a.frame(0, 'parts é'); check('socket: parts and ping', await b.has('ali@example.com: in parts é') && a.pong === 'you there', [b.got, a.pong])
a.say('x'.repeat(101)); await wait(400); check('socket: too long for its rule', !b.got.some(g => g.includes('xxxx')), b.got)
for (const [name, h, want] of [['no token', {}, ' 401 '], ['wrong token', bearer('x'), ' 401 '], ['cookie', { Cookie: cookie }, ' 401 ']]) { const l = new Line('/chat', h); await until(() => l.head || l.gone); check(`socket refused: ${name}`, l.head.includes(want), l.head); l.s.destroy() }
{ const l = new Line('/echo', { Origin: 'https://thief.example.com' }); await until(() => l.head || l.gone); check('socket refused: another website', l.head.includes(' 403 '), l.head); l.s.destroy() }
for (const [name, from, want] of [['another website with the login of a visitor', 'https://thief.example.com', false], ['its own page', site, true]]) { const l = new Line('/mine', { Cookie: cookie, Origin: from }); await until(() => l.head || l.gone); check(`socket from ${name}`, l.head.includes(want ? ' 101 ' : ' 403 '), l.head); l.s.destroy() }
{ const l = new Line('/echo', { Origin: site }); await until(() => l.head); l.say('[1,2]'); check('socket: json', await l.has('[1,2]'), [l.head, l.got]); l.say('{"a":'); await wait(300); l.say('[1,2,3]'); check('socket: a mistake ends only this one', await l.ends(), l.closed); check('socket: the others go on', !b.closed, b.closed); err = '' }
for (const [name, f] of Object.entries({ 'no mask': l => l.frame(1, 'x', { mask: false }), 'not utf-8': l => l.frame(1, [0xff, 0xfe]), 'unknown kind': l => l.frame(3, 'x'), 'extra bits': l => l.frame(1, 'x', { more: 64 }), 'part without start': l => l.frame(0, 'x'), 'ping in parts': l => l.frame(9, 'x', { fin: false }), 'long ping': l => l.frame(9, 'x'.repeat(200)), 'too big': l => l.frame(1, 'x'.repeat(70000)) })) { const l = new Line('/echo'); await until(() => l.head); f(l); check(`socket ends: ${name}`, await l.ends() && l.closed !== 1000, l.closed); l.s.destroy() }
{ const l = new Line('/echo'); await until(() => l.head); for (let i = 0; i < 2000; i++) l.say('[1]'); await wait(1500); check('socket: too many messages are slowed down', l.got.length >= 200 && l.got.length < 400, l.got.length); l.s.destroy() }
{ const left = await times('left'); b.frame(8, [3, 232]); check('socket: goodbye', await b.ends(1000), b.closed); check('socket: close runs', await until(async () => await times('left') === left + 1), await seen()) }
{ const l = new Line('/chat', bearer(t2)); await l.has('Welcome sara@example.com'); const left = await times('left'); l.s.destroy(); check('socket: close runs after a cut', await until(async () => await times('left') === left + 1)) }
{ const all = []; for (let i = 0; i < 45; i++) all.push(new Line('/echo')); await until(() => all.every(l => l.head)); for (const l of all) l.say('[5]'); check('45 sockets at once', (await Promise.all(all.map(l => l.has('[5]')))).every(Boolean)); all.forEach(l => l.s.destroy()) }

// ---- sign out ----
r = await visit('DELETE', '/token', undefined, bearer(t1)); check('end a token', r.status < 400, r); check('it works no more', (await visit('GET', '/me', undefined, bearer(t1))).status === 401); check('the other still works', (await visit('GET', '/me', undefined, bearer(t2))).status === 200)
{ const codes = []; for (let i = 0; i < 30; i++) codes.push((await visit('POST', '/token', { ...ali, password: `guess number ${i}` })).status); check('guessing is slowed down', codes.includes(429) || /later|many|wait/i.test((await visit('POST', '/token', { ...ali, password: 'x' })).text), codes) }

// ---- stop with jobs left, and start again ----
await visit('POST', '/job', { what: 'late', count: 60 }); err = ''; await stop('with sockets and jobs'); check('sockets hear the stop', a.gone || a.closed !== null, a.closed); const cut = /Error in the job `work`: The program was stopped while this job ran\s+It is tried again when the program starts\s*/g, repeats = (err.match(cut) ?? []).length; check('nothing in the log, but jobs that were cut off', !err.replace(cut, '').trim(), err)
await start(); check('jobs go on after a start', await until(async () => new Set((await seen()).filter(s => s.startsWith('job late'))).size === 60, 15000) && (await seen()).filter(s => s.startsWith('job late')).length <= 60 + repeats, (await seen()).filter(s => s.startsWith('job late')).length)
await stop('again'); mail.close()
console.log(`${count - bad} of ${count} live tests passed`); process.exit(bad ? 1 : 0)
