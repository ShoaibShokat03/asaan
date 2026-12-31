// The accounts are at Supabase, and `allow user` and `allow token` work with them. It runs the example of docs/guide/supabase.md. Supabase is a stand-in in this file.
// node tests/features/supabase-login.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
import path from 'node:path'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan'))
const folder = path.resolve('build/supabase-login'), port = 21000 + Math.floor(Math.random() * 8000), program = folder + (windows ? '/site.exe' : '/site')
let bad = 0, count = 0
const is = (name, got, want) => { count++; if (JSON.stringify(got) !== JSON.stringify(want)) { bad++; console.log(`FAIL supabase-login: ${name}\n  got  ${JSON.stringify(got)?.slice(0, 600)}\n  want ${JSON.stringify(want)?.slice(0, 600)}`) } }
const wait = ms => new Promise(r => setTimeout(r, ms))
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })
const example = fs.readFileSync('docs/guide/supabase.md', 'utf8').replaceAll('\r\n', '\n').split('```js website check\n')[1].split('\n```')[0]
fs.writeFileSync(folder + '/site.an', example + `
api DELETE "/ticket" () fails allow token { try await auth.endToken() }
api DELETE "/account" () fails allow token { try await db.delete<User>(user.id) }
`)
const made = spawnSync(compiler, ['build', folder + '/site.an', '-o', program], { encoding: 'utf8' })
if (made.status) { console.log('FAIL supabase-login: build', made.stdout + made.stderr); process.exit(1) }

const people = { 'ticket-ali': { id: 'a-1', email: 'ali@x.pk', email_confirmed_at: '2026-01-01T00:00:00Z' }, 'ticket-sara': { id: 's-2', email: 'sara@x.pk' } }
let asked = [], down = false
const supabase = http.createServer((q, a) => {
  let body = ''; q.on('data', x => body += x); q.on('end', async () => {
    asked.push(`${q.method} ${q.url} ${q.headers.authorization}`)
    const say = (status, what) => { a.writeHead(status, { 'content-type': 'application/json' }); a.end(JSON.stringify(what)) }
    if (down) return say(503, { message: 'away' })
    await wait(100)
    if (q.url === '/auth/v1/user') { const who = people[q.headers.authorization?.slice(7)]; return who ? say(200, who) : say(403, { msg: 'invalid JWT' }) }
    const { email, password } = JSON.parse(body || '{}'), found = Object.entries(people).find(([, p]) => p.email === email)
    if (q.url.startsWith('/auth/v1/token') && found && password === 'right') return say(200, { access_token: found[0], refresh_token: 'r', user: found[1] })
    say(400, { error_description: 'Invalid login credentials' })
  })
})
await new Promise(r => supabase.listen(0, '127.0.0.1', r))
let said = ''
const server = spawn(program, [], { cwd: folder, windowsHide: true, env: { ...process.env, PORT: port, CORES: 1, SUPABASE_URL: `http://127.0.0.1:${supabase.address().port}`, SUPABASE_KEY: 'public', ASAAN_CHECK_MEMORY: '1' } })
server.stdout.on('data', x => said += x); server.stderr.on('data', x => said += x)
for (let i = 0; i < 200 && !said.includes('Ctrl+C'); i++) await wait(50)
const ask = async (where, { ticket, method = 'GET', headers = {}, body } = {}) => {
  const a = await fetch(`http://localhost:${port}${where}`, { method, redirect: 'manual', headers: { ...(ticket ? { authorization: `Bearer ${ticket}` } : {}), ...headers }, body })
  const text = await a.text()
  return { status: a.status, text, json: (() => { try { return JSON.parse(text) } catch { } })(), headers: a.headers }
}

// Apps: allow token
let many = await Promise.all(Array.from({ length: 12 }, () => ask('/me', { ticket: 'ticket-ali' })))
is('many requests at once make one account', [...new Set(many.map(a => a.status + ' ' + a.json?.id + ' ' + a.json?.email))], ['200 1 ali@x.pk'])
is('and one question', asked, ['GET /auth/v1/user Bearer ticket-ali'])
is('another person', (await ask('/me', { ticket: 'ticket-sara' })).json?.email, 'sara@x.pk')
is('the first one again', (await ask('/me', { ticket: 'ticket-ali' })).json?.id, 1)
for (const [name, ticket] of [['a wrong ticket', 'wrong'], ['a long one', 'x'.repeat(3000)], ['nothing', undefined], ['one that looks like ours', 'an_' + 'A'.repeat(43)]]) {
  const a = await ask('/me', { ticket })
  is(name, [a.status, a.headers.get('www-authenticate')], [401, 'Bearer'])
}
is('another scheme', (await ask('/me', { headers: { authorization: 'Basic ticket-ali' } })).status, 401)
is('a page never takes a ticket', (await ask('/', { ticket: 'ticket-ali' })).status >= 300, true)
is('auth.endToken says that it cannot', (await ask('/ticket', { ticket: 'ticket-ali', method: 'DELETE' })).status, 500)
down = true
is('Supabase is away: known people still come in', (await ask('/me', { ticket: 'ticket-ali' })).status, 200)
is('Supabase is away: a new ticket is not called wrong', (await ask('/me', { ticket: 'ticket-new' })).status, 500)
down = false
is('delete the account', (await ask('/account', { ticket: 'ticket-sara', method: 'DELETE' })).status, 204)
is('it ends at once', (await ask('/me', { ticket: 'ticket-sara' })).status, 401)

// Pages: allow user
const form = (email, password) => ask('/sign-in', { method: 'POST', headers: { origin: `http://localhost:${port}`, 'content-type': 'application/x-www-form-urlencoded' }, body: new URLSearchParams({ email, password }).toString() })
const no = await form('ali@x.pk', 'wrong')
is('a wrong password', [no.headers.getSetCookie().some(c => /session/i.test(c)), (no.text + (no.headers.get('location') ?? '')).includes('Hello')], [false, false])
const yes = await form('ali@x.pk', 'right'), cookie = yes.headers.getSetCookie().map(c => c.split(';')[0]).join('; ')
is('a right password', [yes.status, yes.headers.get('location')], [303, '/'])
asked = []
const home = await ask('/', { headers: { cookie } })
is('allow user', [home.status, home.text.includes('Hello ali@x.pk'), asked.length], [200, true, 0])
is('a cookie is no ticket', (await ask('/me', { headers: { cookie } })).status, 401)
is('no mistakes in the log', said.split('\n').filter(l => /mistake in Asaan|not given back|AddressSanitizer/i.test(l)), [])
server.kill('SIGKILL'); supabase.close(); await wait(200)
for (let i = 0; i < 20; i++) try { fs.rmSync(folder, { recursive: true, force: true }); break } catch { await wait(100) }
console.log(`supabase-login: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
