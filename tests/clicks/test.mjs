// A click must not wait for a long list: node tests/clicks/test.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'fs'
import { spawn, spawnSync } from 'child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/clicks', port = 23000 + Math.floor(Math.random() * 5000), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
if (!browser) { console.log('clicks: not tested, there is no browser'); process.exit(0) }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir, { recursive: true })
const made = spawnSync(win ? 'build\\asaan.exe' : 'build/asaan', ['build', 'tests/clicks/site.an', '-o', dir + '/site.exe'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL clicks: build', made.stdout, made.stderr); process.exit(1) }
const server = spawn(dir + '/site.exe', [], { cwd: dir, env: { ...process.env, PORT: port }, stdio: 'ignore' })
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
    const out = [], wait = (ms) => new Promise((r) => setTimeout(r, ms)), main = document.querySelector('#an')
    const press = async (name) => { // how long until the next picture on the screen
      const b = [...main.querySelectorAll(':scope > button')].find((x) => x.textContent.startsWith(name)), start = performance.now()
      b.click()
      await new Promise((r) => requestAnimationFrame(() => setTimeout(r)))
      return Math.round(performance.now() - start)
    }
    const titles = () => [...main.querySelectorAll('h3')].map((h) => +h.textContent.slice(8))
    const done = async (n) => { const start = performance.now(); while (titles().length !== n && performance.now() - start < 20000) await wait(20); await wait(100) }
    const right = (want) => { const t = titles(); return t.length === want.length && t.every((n, i) => n === want[i]) && main.lastElementChild.textContent === 'The end' }
    const up = (n) => Array.from({ length: n }, (_, i) => i + 1)
    const add = (name, time, ok) => out.push({ name, time, ok })
    let t = await press('Show'), start = performance.now()
    const first = titles().length
    add('the first rows are there', 0, first > 0)
    t = Math.max(t, await press('Count')); await done(5000)
    add('5000 new rows', t, right(up(5000)) && main.textContent.includes('Count 1'))
    out.push({ name: 'all of them after', took: Math.round(performance.now() - start), ok: true })
    t = await press('More'); await done(5300); add('300 more', t, right(up(5300)))
    t = await press('Turn'); await wait(1500); add('turned around', t, right(up(5300).reverse()))
    main.querySelector('article button').click(); await wait(50); add('a row works', 0, main.textContent.includes('Count 5301'))
    t = await press('Few'); await done(3); add('only 3 left', t, right([1, 2, 3]))
    await press('Show'); t = await press('Few'); await wait(1500); add('changed before it was ready', t, right([1, 2, 3]))
    return JSON.stringify(out)
  }
  const got = JSON.parse((await send('Runtime.evaluate', { expression: '(' + work + ')()', awaitPromise: true })).result.value)
  for (const g of got) { count++; if (!g.ok) bad++, console.log('FAIL clicks:', g.name); console.log(`  ${g.name}: ${g.took ?? g.time} ms`) }
} catch (e) { bad++; console.log('FAIL clicks:', e) }
for (const p of [server, edge]) win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
console.log(`clicks: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
