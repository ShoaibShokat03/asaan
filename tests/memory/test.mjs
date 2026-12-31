// Clicks in a real browser: node tests/memory/test.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'fs'
import { spawn, spawnSync } from 'child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/memory', port = 23000 + Math.floor(Math.random() * 5000), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
if (!browser) { console.log('memory: not tested, there is no browser'); process.exit(0) }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir, { recursive: true })
const made = spawnSync(win ? 'build\\asaan.exe' : 'build/asaan', ['build', 'tests/memory/site.an', '-o', dir + '/site.exe'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL memory: build', made.stdout, made.stderr); process.exit(1) }
const server = spawn(dir + '/site.exe', [], { cwd: dir, env: { ...process.env, PORT: port, DATABASE_URL: 'sqlite:test.db' }, stdio: 'ignore' })
const edge = spawn(browser, ['--headless', '--disable-gpu', '--no-first-run', '--remote-debugging-port=' + (port + 1), '--user-data-dir=' + dir + '/browser', 'about:blank'], { stdio: 'ignore' })
let bad = 0, count = 0
try {
  let target
  for (let i = 0; i < 300 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port + 1}/json`).then((r) => r.json()).catch(() => [])).find((t) => t.type === 'page'); await sleep(100) }
  const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(); let id = 0
  await new Promise((r) => (ws.onopen = r))
  ws.onmessage = (m) => { m = JSON.parse(m.data); waiting.get(m.id)?.(m.result) }
  const send = (method, params = {}) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
  await send('Page.enable'); await send('Page.navigate', { url: site + '/' }); await sleep(1500)
  const work = async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = [], old = window.fetch, main = () => document.querySelector('#an')
    window.fetch = async (...a) => { await wait(300); return old(...a) } // a slow connection
    window.mark = 1
    const go = async (name) => {
      [...document.querySelectorAll('a')].find((a) => a.textContent === name).click(); await wait(60)
      const now = main().hasAttribute('aria-busy') ? 'waits' : main().textContent.trim(); await wait(600); out.push(name + ': ' + now + ' > ' + main().textContent.trim())
    }
    await go('Count'); await go('Home'); await go('Count')
    await old('/hit', { method: 'POST' }); await go('Home'); await go('Count') // somebody else changed something
    await go('Live'); main().querySelector('button').click(); await wait(600); await go('Count'); await go('Home')
    await go('Mine'); await old('/in', { method: 'POST' }); await go('Mine'); await go('Home'); await go('Mine')
    history.back(); await wait(700); out.push('back: ' + main().textContent.trim())
    out.push('one page ' + window.mark + ', script ' + window.runs)
    return out.join('\n')
  }
  const got = (await send('Runtime.evaluate', { expression: '(' + work + ')()', awaitPromise: true })).result.value?.split('\n') ?? []
  const want = ['Count: waits > Visits 0', 'Home: waits > Home', 'Count: Visits 0 > Visits 0', 'Home: Home > Home', 'Count: Visits 0 > Visits 1', 'Live: waits > More 0', 'Count: waits > Visits 2', 'Home: waits > Home',
    'Mine: waits > Please sign in', 'Mine: waits > Mail a@b.c', 'Home: Home > Home', 'Mine: waits > Mail a@b.c', 'back: Home', 'one page 1, script 1']
  for (const [i, w] of want.entries()) { count++; if (got[i] !== w) bad++, console.log('FAIL memory: wanted', w, '| got', got[i]) }
} catch (e) { bad++; console.log('FAIL memory:', e) }
for (const p of [server, edge]) win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
console.log(`memory: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
