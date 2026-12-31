// The window, the address, and what a browser can do: node tests/window/test.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'node:fs'
import { spawn, spawnSync } from 'node:child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/window', port = 32000 + Math.floor(Math.random() * 3000), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
if (!browser) { console.log('window: not tested, there is no browser'); process.exit(0) }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir + '/public', { recursive: true })
fs.copyFileSync('tests/window/site.an', dir + '/site.an')
const made = spawnSync(win ? 'build\\asaan.exe' : 'build/asaan', ['build', dir + '/site.an', '-o', dir + '/site.exe'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL window: build', made.stdout, made.stderr); process.exit(1) }
const log = fs.openSync(dir + '/log.txt', 'a'), server = spawn(dir + '/site.exe', [], { cwd: dir, env: { ...process.env, PORT: port }, stdio: ['ignore', log, log] })
for (let i = 0; i < 100; i++) { if (await fetch(site).then((a) => a.ok, () => false)) break; await sleep(100) }
const stop = (p) => win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
let good = 0, bad = 0
const equal = (name, got, want) => { if (JSON.stringify(got) === JSON.stringify(want)) return good++; bad++; console.log(`FAIL window: ${name}\n  is:     ${JSON.stringify(got)}\n  wanted: ${JSON.stringify(want)}`) }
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
  const texts = () => run(() => [...document.querySelectorAll('#an p')].map((p) => p.textContent)), query = () => run(() => location.search)
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `window.did = []; window.print = () => did.push('print ' + document.title); navigator.vibrate = (n) => did.push('buzz'); const old = URL.createObjectURL; URL.createObjectURL = (b) => { b.text().then((t) => did.push(t)); return old.call(URL, b) }; Object.defineProperty(navigator, 'share', { value: undefined }); if (navigator.clipboard) navigator.clipboard.writeText = async (t) => { did.push('copy ' + t) }; Audio.prototype.play = async function () { did.push('play ' + new URL(this.src).pathname) }; speechSynthesis.speak = (s) => did.push('say ' + s.text)` })
  const did = () => run(() => window.did.splice(0))
  const page = await fetch(site + '/?tab=red&count=5').then((a) => a.text())
  equal('the first HTML', [page.includes('tab red 5 false 0'), page.includes('1024 false true true en')], [true, true])
  await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: 'light' }] })
  await send('Page.navigate', { url: site }); await sleep(1200)
  const [width, language] = await run(() => [innerWidth, navigator.language])
  equal('the window', (await texts())[1], `${width} false true true ${language}`)
  await send('Emulation.setEmulatedMedia', { features: [{ name: 'prefers-color-scheme', value: 'dark' }] })
  await send('Emulation.setDeviceMetricsOverride', { width: 500, height: 700, deviceScaleFactor: 1, mobile: false }); await sleep(300)
  equal('the window changes', (await texts())[1], `500 true true true ${language}`)
  await click('New'); await click('Other')
  equal('in the address', [await query(), (await texts())[2]], ['?tab=new', 'tab new 1 false 1'])
  await sleep(1000); await click('Two'); await click('Big')
  equal('more in the address', await query(), '?tab=new&count=2&big=true')
  await run(() => history.back()); await sleep(200)
  equal('back, and the other state stays', [await query(), (await texts())[2]], ['?tab=new', 'tab new 1 false 1'])
  await run(() => history.back()); await sleep(200)
  equal('back to the first', [await query(), (await texts())[2]], ['', 'tab all 1 false 1'])
  await run(() => history.forward()); await sleep(200)
  equal('forward', (await texts())[2], 'tab new 1 false 1')
  await click('All'); equal('the first value is not in the address', await query(), '')
  await click('Copy'); equal('copy', await did(), ['copy one & two'])
  await click('Share'); equal('share', [await did(), await run(() => document.querySelector('.an-toast').textContent)], [['copy a link'], 'Copied'])
  await click('Print'); equal('print', [await did(), await run(() => document.title)], [['print Bill 12'], 'Window'])
  await click('Save'); equal('download', await did(), ['a,b\nسلام,2'])
  await click('Speak'); await click('Sound'); await click('Quiet'); await click('Buzz'); equal('sound', await did(), ['say Tea', 'play /done.mp3', 'buzz'])
  await send('Browser.setPermission', { permission: { name: 'notifications' }, setting: 'denied', origin: site })
  await click('Notify'); equal('notify without a yes', await run(() => [...document.querySelectorAll('.an-toast')].at(-1).textContent), 'Tea: ready')
  await send('Browser.setPermission', { permission: { name: 'geolocation' }, setting: 'granted', origin: site })
  await send('Emulation.setGeolocationOverride', { latitude: 31.5, longitude: 74.25, accuracy: 12 })
  await click('Place', 400); equal('place', (await texts())[0], 'log: 31.5 12')
  await send('Browser.setPermission', { permission: { name: 'geolocation' }, setting: 'denied', origin: site })
  await click('Place', 400); equal('no place', (await texts())[0], 'log: no place')
  await click('Record', 1200); await click('Stop recording', 500); equal('record', (await texts())[0], 'log: data:audio/webm')
  await click('Tab', 600)
  const tabs = (await fetch(`http://127.0.0.1:${port + 3000}/json`).then((r) => r.json())).filter((t) => t.url.includes('/next'))
  equal('a new tab', [tabs.length, tabs[0]?.url.slice(site.length)], [1, '/next?tab=x'])
  await click('Go', 700)
  equal('another page', [await query(), await texts()], ['?tab=red', ['next red 500']])
  equal('it said that the page is left', fs.readFileSync(dir + '/log.txt', 'utf8').match(/left \w+/g), ['left all'])
  equal('pictures in the text', await run(() => [...document.querySelectorAll('img')].map((i) => i.getAttribute('src').slice(0, 14))), ['data:image/png', '#'])
  await click('Back', 700); equal('goBack()', await run(() => location.pathname + location.search), '/')
  await click('New'); await send('Page.navigate', { url: 'about:blank' }); await sleep(500)
  equal('also when the tab closes', fs.readFileSync(dir + '/log.txt', 'utf8').match(/left \w+/g), ['left all', 'left new'])
  equal('no mistakes in the page', problems, [])
} catch (e) { bad++; console.log('FAIL window:', e) }
stop(edge); stop(server)
console.log(`window: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
