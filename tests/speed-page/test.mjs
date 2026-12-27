// asaan dev says how fast the open page is: node tests/speed-page/test.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'fs'
import { spawn, spawnSync } from 'child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/speed-page', port = 23000 + Math.floor(Math.random() * 5000), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
if (!browser) { console.log('speed-page: not tested, there is no browser'); process.exit(0) }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir, { recursive: true })
let text = ''
const server = spawn(win ? 'build\\asaan.exe' : 'build/asaan', ['dev', 'tests/speed-page/site.an'], { env: { ...process.env, PORT: port, ASAAN_NO_BROWSER: '1' } })
server.stdout.on('data', (d) => { text += d }); server.stderr.on('data', (d) => { text += d })
const edge = spawn(browser, ['--headless', '--disable-gpu', '--no-first-run', '--remote-debugging-port=' + (port + 1), '--user-data-dir=' + dir + '/browser', 'about:blank'], { stdio: 'ignore' })
let bad = 0, count = 0
const check = (name, ok, got) => { count++; if (!ok) bad++, console.log('FAIL speed-page:', name, '\n  ', got) }
try {
  for (let i = 0; i < 300 && !/ready/.test(text); i++) await sleep(100)
  let target
  for (let i = 0; i < 100 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port + 1}/json`).then((r) => r.json()).catch(() => [])).find((t) => t.type === 'page'); await sleep(100) }
  const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(); let id = 0
  await new Promise((r) => (ws.onopen = r))
  ws.onmessage = (m) => { m = JSON.parse(m.data); waiting.get(m.id)?.(m.result) }
  const send = (method, params = {}) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
  const run = async (code) => (await send('Runtime.evaluate', { expression: code, awaitPromise: true })).result.value
  await send('Page.enable'); await send('Page.navigate', { url: site + '/' })
  for (let i = 0; i < 80 && !/Jumps on/.test(text); i++) await sleep(100)
  const press = async (name) => {
    const [x, y] = JSON.parse(await run(`(async () => { const b = [...document.querySelectorAll('button')].find((b) => b.textContent === '${name}'); b.scrollIntoView({ block: 'center', behavior: 'instant' }); await new Promise((r) => setTimeout(r, 200)); const r = b.getBoundingClientRect(); return JSON.stringify([r.x + r.width / 2, r.y + r.height / 2]) })()`))
    for (const type of ['mousePressed', 'mouseReleased']) await send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 })
  }
  await press('Heavy')
  for (let i = 0; i < 80 && !/Slow click/.test(text); i++) await sleep(100)
  check('the biggest thing', /Speed of \/: the biggest thing is there after \d+\.\d s, good\./.test(text), text)
  check('what jumps', /Jumps on \/: 0\.\d\d, (not good|bad)\. The most: <\w+>/.test(text), text)
  check('a slow click', /Slow click on \/: \d{3,} ms, <button> "Heavy"\. Good is 200 ms or less\./.test(text), text)
  await press('Open'); await sleep(200)
  const forms = JSON.parse(await run(`JSON.stringify([...document.querySelectorAll('form')].map((f) => f.getAttribute('toolname') + '|' + f.getAttribute('tooldescription')))`))
  check('forms for AI assistants', forms.join(', ') === 'shop_order|Orders "bread", form|Counts, later|Later', forms)
  const before = text
  await fetch(site + '/-asaan/speed?text=from+outside'); await sleep(200)
  check('nobody else can write there', text === before, text)
  if (process.argv[2]) console.log(text)
} catch (e) { bad++; console.log('FAIL speed-page:', e, text) }
for (const p of [server, edge]) win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
console.log(`speed-page: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
