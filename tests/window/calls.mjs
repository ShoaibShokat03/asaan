// Starts a phone app together with its server, reads what both print, and then asks the server like a stranger would.
// node tests/window/calls.mjs (the server uses port 8123). With the word "login": the same with app.login(...) in place of the screen Login
import { spawn, execFileSync } from 'child_process'
import http from 'http'
import fs from 'fs'
import path from 'path'
import os from 'os'
const here = path.dirname(process.argv[1]), compiler = path.resolve(here, '../../build/asaan.exe')
const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-calls-'))
let source = fs.readFileSync(path.join(here, 'calls.an'), 'utf8')
if (process.argv[2] === 'login') source = source.replace('screen Login() {', 'app.login(Enter("a long password", signUp))\n\nscreen Enter(secretWord: string, work: async fn(string, string) fails) {').replace('try await signUp("sara@example.com", "a long password")', 'try await work("sara@example.com", secretWord)')
fs.writeFileSync(path.join(folder, 'calls.an'), source)
let bad = 0, all = ''
const check = (name, ok, more = '') => { console.log(ok ? 'good  ' : 'FAILED', name, ok ? '' : more); bad += !ok }
const program = spawn(compiler, ['run', 'calls.an'], { cwd: folder })
program.stdout.on('data', (d) => { all += d }), program.stderr.on('data', (d) => { all += d })
for (let i = 0; i < 450 && !/^END/m.test(all); i++) await new Promise((r) => setTimeout(r, 100))
const wanted = ['the Login screen is open', 'signed in as sara@example.com', '1 Sara 2 17 / Ali 5 17', '2 3 Tea "x" اردو 12.5 large 2 none true', 'server: nothing',
  '3 public: Not today', '4 server: Something went wrong', '5 notAllowed: You are not allowed to do this', '6 signedOut: Please sign in first', 'END']
for (const line of wanted) check(line, all.split(/\r?\n/).includes(line))
check('the server starts nothing for a wrong role', !all.includes('server: boss'))

const ask = (name, body, headers) => new Promise((done) => {
  const r = http.request({ port: 8123, host: '127.0.0.1', path: '/_an/call/' + name, method: 'POST', headers: { 'content-type': 'application/json', ...headers } }, (answer) => {
    let text = ''
    answer.on('data', (d) => { text += d }).on('end', () => done({ status: answer.statusCode, text, cookie: (answer.headers['set-cookie'] ?? []).map((c) => c.split(';')[0]).join('; ') }))
  })
  r.on('error', (e) => done({ status: 0, text: String(e) })).end(JSON.stringify(body))
})
const app = { 'x-an-home': 'app' }, say = { name: 'A', times: 1 }
const is = async (name, want, ...call) => { const a = await ask(...call); check(name, a.status === want, `${a.status} ${a.text}`); return a }
await is('an app gets an answer', 200, 'hello', say, app)
await is('without the header: refused', 403, 'hello', say, {})
await is('an old page: refused', 409, 'hello', say, { 'x-an-home': '/_an/1234/' })
await is('"app" from a page of another website: refused', 403, 'hello', say, { ...app, origin: 'https://evil.example' })
await is('"app" from a page of this website: refused, a page has its own word', 409, 'hello', say, { ...app, origin: 'http://127.0.0.1:8123' })
await is('"app" from any browser: refused', 403, 'hello', say, { ...app, 'sec-fetch-site': 'cross-site' })
await is('nobody is signed in', 401, 'me', {}, app)
const login = await is('a new account', 200, 'signUp', { email: 'ali@example.com', password: 'another password' }, app)
await is('the login counts', 200, 'me', {}, { ...app, cookie: login.cookie })
await is('the login does not count from another website', 403, 'me', {}, { ...app, cookie: login.cookie, origin: 'https://evil.example' })
await is('a wrong login', 401, 'me', {}, { ...app, cookie: login.cookie.replace(/=.{6}/, '=AAAAAA') })
await is('something is missing', 400, 'hello', {}, app)
if (bad) console.log(all)
execFileSync('taskkill', ['/T', '/F', '/PID', String(program.pid)], { stdio: 'ignore' })
await new Promise((r) => setTimeout(r, 500))
try { fs.rmSync(folder, { recursive: true, force: true }) } catch { /* Windows still holds a file */ }
console.log(`${bad} bad`)
process.exit(bad ? 1 : 0)
