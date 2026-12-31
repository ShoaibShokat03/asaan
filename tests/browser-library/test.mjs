// A JavaScript library with an Asaan view around it: node tests/browser-library/test.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'node:fs'
import { spawn, spawnSync } from 'node:child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/browser-library', port = 40000 + Math.floor(Math.random() * 3000), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
if (!browser) { console.log('browser-library: not tested, there is no browser'); process.exit(0) }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir + '/public', { recursive: true })
for (const f of ['site.an', 'board.an', 'board.js']) fs.copyFileSync('tests/browser-library/' + f, dir + '/' + f)
const made = spawnSync(win ? 'build\\asaan.exe' : 'build/asaan', ['build', dir + '/site.an', '-o', dir + '/site.exe'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL browser-library: build', made.stdout, made.stderr); process.exit(1) }
const log = fs.openSync(dir + '/log.txt', 'a'), server = spawn(dir + '/site.exe', [], { cwd: dir, env: { ...process.env, PORT: port }, stdio: ['ignore', log, log] })
for (let i = 0; i < 100; i++) { if (await fetch(site).then((a) => a.ok, () => false)) break; await sleep(100) }
const stop = (p) => win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
let good = 0, bad = 0
const equal = (name, got, want) => { if (JSON.stringify(got) === JSON.stringify(want)) return good++; bad++; console.log(`FAIL browser-library: ${name}\n  is:     ${JSON.stringify(got)}\n  wanted: ${JSON.stringify(want)}`) }
const edge = spawn(browser, ['--headless', '--use-fake-device-for-media-stream', '--use-fake-ui-for-media-stream', '--disable-gpu', '--no-first-run', '--remote-debugging-port=' + (port + 3000), '--user-data-dir=' + dir + '/browser', '--window-size=900,900', 'about:blank'], { stdio: 'ignore' })
try {
  let target
  for (let i = 0; i < 300 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port + 3000}/json`).then((r) => r.json()).catch(() => [])).find((t) => t.type === 'page'); await sleep(100) }
  const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(), problems = []
  let id = 0
  await new Promise((r) => (ws.onopen = r))
  ws.onmessage = (m) => { m = JSON.parse(m.data); if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description); waiting.get(m.id)?.(m.result) }
  const send = (method, params = {}) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
  const run = async (work, ...inputs) => { const all = (await send('Runtime.evaluate', { expression: `(${work})(...${JSON.stringify(inputs)})`, awaitPromise: true, userGesture: true, returnByValue: true })); if (all.exceptionDetails) throw new Error(all.exceptionDetails.exception?.description); return all.result.value }
  await send('Page.enable'); await send('Runtime.enable')
  const click = async (name, wait = 150) => { await run((n) => [...document.querySelectorAll('button')].find((b) => b.textContent === n).click(), name); await sleep(wait) }
  const texts = () => run(() => [...document.querySelectorAll('#an p')].map((p) => p.textContent))
  await send('Page.navigate', { url: site }); await sleep(1200)
  equal('it draws', await run(() => [...document.querySelectorAll('.word')].map((b) => b.textContent)), ['tea', 'bread'])
  await click('bread'); equal('it calls back', await texts(), ['last: bread of 2', 'picked: bread of 2'])
  await click('Count'); equal('a number from it', (await texts())[0], 'last: 2 words')
  await click('Longest'); equal('waiting for it', (await texts())[0], 'last: bread')
  await click('Wrong'); equal('a wrong type', [(await texts())[0], await run(() => document.querySelector('.an-problem')?.textContent)], ['last: bread', 'Something went wrong'])
  const home = await fetch(site).then((r) => r.text()), folder = home.match(/\/_an\/\w+\//)[0]
  equal('its file', (await fetch(site + folder + 'js1.js').then((r) => r.text())).includes('export function makeBoard'), true)
  equal('no mistakes in the page', problems, [])
} catch (e) { bad++; console.log('FAIL browser-library:', e) }
stop(edge); stop(server)
console.log(`browser-library: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
