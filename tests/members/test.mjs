// Many companies in one website: members, invitations, limits, own databases, and the company of an address.
// node tests/members/test.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
const windows = process.platform === 'win32', compiler = process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan')
const folder = process.cwd() + '/build/members-test', port = 21000 + Math.floor(Math.random() * 8000)
let bad = 0, count = 0
const check = (name, ok, more) => { count++; if (!ok) { bad++; console.log(`FAIL members: ${name}`, more ?? '') } }
const env = { ...process.env, ASAAN_CHECK_MEMORY: '1' }
const start = (...args) => new Promise(done => { let text = ''; const p = spawn(compiler, args, { env }); p.stdout.on('data', x => text += x); p.stderr.on('data', x => text += x); p.on('exit', code => done({ code, text: text.replaceAll('\r', '') })) })
const run = (...args) => { const r = spawnSync(compiler, args, { encoding: 'utf8', env }); return { code: r.status, text: (r.stdout + r.stderr).replaceAll('\r', '') } }
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })

// The same, with a database for each company
const own = folder + '/own.an'
fs.writeFileSync(own, 'app.companyDatabases()\n' + fs.readFileSync('tests/members/members.an', 'utf8').replace(/ {2}try await db.delete<Invoice>.*\r?\n/, ''))
const [members, apart] = await Promise.all([start('test', 'tests/members/members.an'), start('test', own)])
check('members', members.code === 0 && members.text.includes('5 passed, 0 failed'), members.text)
check('members with own databases', apart.code === 0 && apart.text.includes('5 passed, 0 failed'), apart.text)

const program = folder + (windows ? '/site.exe' : '/site')
const made = run('build', 'tests/members/address.an', '-o', program)
if (made.code) { console.log('FAIL members: build', made.text); process.exit(1) }
const visit = (host, path, cookie, method = 'GET') => new Promise(done => {
  const r = http.request({ port, path, host: 'localhost', agent: false, method, headers: { host, ...(cookie && { cookie }) } }, a => {
    let all = ''; a.setEncoding('utf8'); a.on('data', x => all += x)
    a.on('end', () => done({ status: a.statusCode, text: all, cookie: (a.headers['set-cookie'] ?? []).map(c => c.split(';')[0]).join('; ') })) })
  r.on('error', e => done({ status: 0, text: '' + e, cookie: '' })); r.setTimeout(5000, () => r.destroy(new Error('too slow'))); r.end()
})
let said = ''
const site = spawn(program, [], { cwd: folder, env: { ...env, PORT: port } })
const ended = new Promise(r => site.on('exit', r))
site.stdout.on('data', x => said += x); site.stderr.on('data', x => said += x)
for (let i = 0; i < 100 && !said.includes('Ctrl+C'); i++) await new Promise(r => setTimeout(r, 100))
try {
  await visit('myapp.com', '/fill', '', 'POST')
  for (const [host, name] of [['myapp.com', 'nobody'], ['www.myapp.com', 'nobody'], ['ali.myapp.com', 'Ali'], ['ALI.MyApp.com:8080', 'Ali'], ['ali.localhost:' + port, 'Ali'], ['shop.com', 'Shop'],
    ['127.0.0.1', 'nobody'], ['localhost', 'nobody'], ['nothing.myapp.com', 'nobody'], ['a.ali.myapp.com', 'nobody'], ['evilmyapp.com', 'nobody'], ['other.com', 'nobody'], ["x'or'1.myapp.com", 'nobody']]) {
    const page = await visit(host, '/')
    check(`the company at ${host}`, page.text.includes(`at ${name}`) || (page.status === 400 && name === 'nobody'), page.status + page.text.slice(-300))
  }
  const { cookie } = await visit('myapp.com', '/in', '', 'POST')
  const number = async (host, path = '/me') => (await visit(host, path, cookie)).text
  const a = await number('myapp.com')
  check('at the own address, the chosen company', +a > 0, a)
  check('at the address of Ali', await number('ali.myapp.com') === a, await number('ali.myapp.com'))
  check('at the address of another company', +await number('shop.com') > +a, await number('shop.com'))
  check('not a member there', await number('other.myapp.com') === '0', await number('other.myapp.com'))
  check('closed for others', (await visit('other.myapp.com', '/member', cookie)).status === 403)
  check('no company has this address', await number('nothing.myapp.com') === '0', await number('nothing.myapp.com'))
  check('the choice did not change', await number('myapp.com') === a)
} finally { site.kill('SIGINT') }
await ended
console.log(bad ? `members: ${bad} of ${count} failed` : `members: ${count} good`)
if (bad) { console.log(said.slice(-1500)); process.exit(1) }
