// `live` in a phone app follows its server: a new row comes at once, a `state` in the line counts, and the server is not asked all the time.
// node tests/window/live.mjs (the server uses port 8124)
import { spawn, execFileSync } from 'child_process'
import http from 'http'
import fs from 'fs'
import path from 'path'
import os from 'os'
const here = path.dirname(process.argv[1]), compiler = path.resolve(process.env.ASAAN_EXE ?? path.join(here, '../../build/asaan.exe'))
const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-live-'))
fs.copyFileSync(path.join(here, 'live.an'), path.join(folder, 'live.an'))
let bad = 0, all = ''
const check = (name, ok, more = '') => { console.log(ok ? 'good  ' : 'FAILED', name, ok ? '' : more); bad += !ok }
const wait = (ms) => new Promise((r) => setTimeout(r, ms))
const program = spawn(compiler, ['run', 'live.an'], { cwd: folder })
program.stdout.on('data', (d) => { all += d }), program.stderr.on('data', (d) => { all += d })
const until = async (test, ms) => { const start = Date.now(); while (!test() && Date.now() - start < ms) await wait(20); return test() ? Date.now() - start : Infinity }
const asked = () => all.split('server: asked').length - 1, sees = (names) => all.includes(`[${names}]`)
const call = (name, body, live) => new Promise((done) => {
  const r = http.request({ port: 8124, host: '127.0.0.1', path: '/_an/call/' + name + (live === undefined ? '' : '?live=' + live), method: 'POST', headers: { 'content-type': 'application/json', 'x-an-home': 'app' } }, (answer) => {
    let text = ''
    answer.on('data', (d) => { text += d }).on('end', () => done({ status: answer.statusCode, text }))
  })
  r.on('error', (e) => done({ status: 0, text: String(e) })).end(JSON.stringify(body))
})
check('the app and its server start', await until(() => asked() >= 2, 45000) < Infinity, all)
if (bad) { console.log('1 bad'); process.exit(1) }
await wait(1500)
const before = asked()
await wait(2500)
check('nothing new: the server is not asked again', asked() === before, `${before} and then ${asked()}\n${all}`)
let r = await call('addOrder', { text: 'tea', total: 5 })
let ms = await until(() => sees('tea'), 5000)
check('a new row is on the phone in less than a second', r.status === 200 && ms < 1000, `${ms} ms, ${r.text}\n${all}`)
await call('addOrder', { text: 'milk', total: 5 })
ms = await until(() => sees('milk,tea'), 5000)
check('and the next one', ms < 1000, `${ms} ms\n${all}`)
await call('addOrder', { text: 'more', total: 5 })
ms = await until(() => sees('more,tea'), 5000)
check('a state in the line has another value: it asks again', ms < 2000, `${ms} ms\n${all}`)
await call('addOrder', { text: 'salt', total: 5 })
await call('addOrder', { text: 'bread', total: 5 })
check('it follows with the new value', await until(() => sees('bread,more,tea'), 5000) < 1500, all)
check('an old answer is thrown away', !sees('bread,salt,more,milk,tea'), all)
r = await call('getOrders', { word: '' })
check('a normal call says nothing about tables', r.status === 200 && !r.text.includes('seen'), r.text)
r = await call('getOrders', { word: '' }, '')
const seen = /"seen":"([0-9a-f]+:[0-9,]+)"/.exec(r.text)?.[1]
check('the first one of a live line answers at once', r.status === 200 && seen, r.text)
let start = Date.now(), waiting = call('getOrders', { word: '' }, seen)
await wait(1200)
await call('dropOrders', {})
r = await waiting
check('the next one waits for a change', Date.now() - start >= 1200 && Date.now() - start < 2500 && r.text.startsWith('{"ok":'), `${Date.now() - start} ms ${r.text}`)
start = Date.now()
for (const wrong of ['x', '1:', 'ffffffffffffffffffff:999999999999999999,-5,3', ':,,,', '%00', 'a'.repeat(3000)]) {
  r = await call('getOrders', { word: '' }, wrong)
  check(`a wrong word: ${wrong.slice(0, 20)}`, r.status === 200, `${r.status} ${r.text}`)
}
check('wrong words do not wait', Date.now() - start < 3000)
if (bad) console.log(all)
try { execFileSync('taskkill', ['/T', '/F', '/PID', String(program.pid)], { stdio: 'ignore' }) } catch { /* it ended by itself */ }
await wait(500)
try { fs.rmSync(folder, { recursive: true, force: true }) } catch { /* Windows still holds a file */ }
console.log(`${bad} bad`)
process.exit(bad ? 1 : 0)
