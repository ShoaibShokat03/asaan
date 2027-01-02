// Every event of a part in a real browser: node tests/events/test.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'node:fs'
import zlib from 'node:zlib'
import { spawn, spawnSync } from 'node:child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/events', port = 28000 + Math.floor(Math.random() * 3000), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
if (!browser) { console.log('events: not tested, there is no browser'); process.exit(0) }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir + '/public', { recursive: true })
fs.copyFileSync('tests/events/site.an', dir + '/site.an')
const chunk = (name, data) => { const b = Buffer.alloc(12 + data.length); b.writeUInt32BE(data.length); b.write(name, 4); data.copy(b, 8); b.writeUInt32BE(zlib.crc32(b.subarray(4, 8 + data.length)), 8 + data.length); return b }
const head = Buffer.from([0, 0, 0, 1, 0, 0, 0, 1, 8, 2, 0, 0, 0])
fs.writeFileSync(dir + '/public/small.png', Buffer.concat([Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]), chunk('IHDR', head), chunk('IDAT', zlib.deflateSync(Buffer.from([0, 9, 99, 9]))), chunk('IEND', Buffer.alloc(0))]))
fs.copyFileSync(dir + '/public/small.png', dir + '/public/gone.png') // the browser is told to block it
const made = spawnSync(win ? 'build\\asaan.exe' : 'build/asaan', ['build', dir + '/site.an', '-o', dir + '/site.exe'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL events: build', made.stdout, made.stderr); process.exit(1) }
const log = fs.openSync(dir + '/log.txt', 'a'), server = spawn(dir + '/site.exe', [], { cwd: dir, env: { ...process.env, PORT: port }, stdio: ['ignore', log, log] })
for (let i = 0; i < 100; i++) { if (await fetch(site).then((a) => a.ok, () => false)) break; await sleep(100) }
const stop = (p) => win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
let good = 0, bad = 0
const equal = (name, got, want) => { if (JSON.stringify(got) === JSON.stringify(want)) return good++; bad++; console.log(`FAIL events: ${name}\n  is:     ${JSON.stringify(got)}\n  wanted: ${JSON.stringify(want)}`) }
const edge = spawn(browser, ['--headless', '--disable-gpu', '--no-first-run', '--remote-debugging-port=' + (port + 3000), '--user-data-dir=' + dir + '/browser', '--window-size=900,900', 'about:blank'], { stdio: 'ignore' })
try {
  let target
  for (let i = 0; i < 300 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port + 3000}/json`).then((r) => r.json()).catch(() => [])).find((t) => t.type === 'page'); await sleep(100) }
  const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(), problems = []
  let id = 0
  await new Promise((r) => (ws.onopen = r))
  ws.onmessage = (m) => { m = JSON.parse(m.data); if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description); waiting.get(m.id)?.(m.result) }
  const send = (method, params = {}) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
  const run = async (work, ...inputs) => { const all = (await send('Runtime.evaluate', { expression: `(${work})(...${JSON.stringify(inputs)})`, awaitPromise: true, returnByValue: true })); if (all.exceptionDetails) throw new Error(all.exceptionDetails.exception?.description); return all.result.value }
  let seen = ''
  const said = async (wait = 120) => { await sleep(wait); const all = await run(() => document.querySelector('#an p').textContent.slice(5)), now = all.slice(seen.length); seen = all; return now }
  const place = (which) => run((w) => { const el = w.startsWith('.') ? [...document.querySelectorAll('label')].find((l) => l.textContent.includes(w.slice(1))).querySelector('input') ?? document.querySelector('input[type=checkbox]') : document.querySelector(`[data-id=${w}]`); el.scrollIntoView({ block: 'center', behavior: 'instant' }); const r = el.getBoundingClientRect(); return [Math.round(r.left), Math.round(r.top)] }, which)
  const mouse = (type, x, y, more = {}) => send('Input.dispatchMouseEvent', { type, x, y, button: 'none', ...more })
  const press = async (x, y, more = {}) => { await mouse('mouseMoved', x, y); await mouse('mousePressed', x, y, { button: 'left', clickCount: 1, ...more }); await mouse('mouseReleased', x, y, { button: 'left', clickCount: 1, ...more }) }
  const touch = (type, x, y) => send('Input.dispatchTouchEvent', { type, touchPoints: x === undefined ? [] : [{ x, y }] })
  const key = async (key, modifiers = 0, code = 'Key' + key.toUpperCase(), text) => { const vk = key.length === 1 ? key.toUpperCase().charCodeAt(0) : { Enter: 13, Escape: 27, ArrowDown: 40, ArrowUp: 38 }[key]; await send('Input.dispatchKeyEvent', { type: text ? 'keyDown' : 'rawKeyDown', key, code, modifiers, text, windowsVirtualKeyCode: vk }); await send('Input.dispatchKeyEvent', { type: 'keyUp', key, code, modifiers, windowsVirtualKeyCode: vk }) }
  await send('Network.enable'); await send('Network.setBlockedURLs', { urls: ['*gone*'] })
  await send('Page.enable'); await send('Runtime.enable')
  await send('Page.navigate', { url: site }); await sleep(1200)
  equal('pictures', (await said()).split(';').sort(), ['', 'gone', 'loaded'])

  let [x, y] = await place('mouse')
  await press(x + 100, y + 80)
  equal('mouse comes, and a click', await said(), 'hover;click 100 80 ;')
  await press(x + 10, y + 90, { modifiers: 2 | 8 })
  equal('with keys', await said(), 'click 10 90 Ctrl+Shift;')
  await press(x + 100, y + 80, { clickCount: 1 }); await press(x + 100, y + 80, { clickCount: 2 })
  equal('double', await said(), 'click 100 80 ;click 100 80 ;double;')
  await press(x + 50, y + 80, { button: 'right' })
  equal('right', await said(), 'right 50;')
  const inside = await run(() => { const r = [...document.querySelectorAll('button')].find((b) => b.textContent === 'Inside').getBoundingClientRect(); return [r.left + 5, r.top + 5] })
  await press(...inside)
  equal('`only`: the box does not hear it', await said(), 'inside;')
  await mouse('mouseMoved', 850, 5)
  equal('leave', await said(), 'leave;')
  await run(() => document.querySelector('[data-id=mouse]').focus()); await key('Enter')
  equal('with the keyboard', await said(), 'click 100 50 ;')

  ;[x, y] = await place('draw')
  await mouse('mouseMoved', x + 20, y + 20); await said()
  await mouse('mousePressed', x + 20, y + 20, { button: 'left', clickCount: 1 })
  for (let i = 0; i < 30; i++) mouse('mouseMoved', x + 20 + i, y + 20, { button: 'left', buttons: 1 })
  await mouse('mouseMoved', x + 260, y + 40, { button: 'left', buttons: 1 }); await sleep(100)
  await mouse('mouseReleased', x + 260, y + 40, { button: 'left', clickCount: 1 })
  const drawn = (await said()).split(';').filter(Boolean), moves = drawn.filter((s) => s.startsWith('move'))
  equal('press, move, and release outside', [drawn[0], moves.at(-1), drawn.at(-1), moves.length < 30], ['press 20 20', 'move 260 40', 'release 260 40', true])

  ;[x, y] = await place('swipe')
  await send('Emulation.setTouchEmulationEnabled', { enabled: true })
  await touch('touchStart', x + 150, y + 50); await touch('touchMove', x + 100, y + 52); await touch('touchMove', x + 40, y + 52); await touch('touchEnd')
  equal('swipe', await said(), 'swipe left;')
  await touch('touchStart', x + 50, y + 50); await sleep(700); await touch('touchEnd')
  equal('long, and no click after it', await said(), 'long;')
  await touch('touchStart', x + 50, y + 50); await touch('touchEnd')
  equal('short', await said(400), 'short;')
  await send('Emulation.setTouchEmulationEnabled', { enabled: false })

  const find = (text) => run((t) => { const el = [...document.querySelectorAll('input')].find((i) => (i.labels[0]?.textContent ?? '').includes(t)); el.focus(); el.scrollIntoView({ block: 'center', behavior: 'instant' }) }, text)
  await find('Search')
  equal('focus', await said(), 'focus;')
  for (const c of 'tea') await key(c, 0, undefined, c)
  equal('it waits while somebody types', [await said(50), await said(1300)], ['', 'change tea;'])
  await run(() => { const d = new DataTransfer(); d.setData('text/plain', 'cake'); document.activeElement.dispatchEvent(new ClipboardEvent('paste', { clipboardData: d, bubbles: true })) })
  equal('paste', await said(), 'paste cake;')
  await key('?', 8, 'Slash', '?')
  equal('a sign that is written is no shortcut', await said(1300), 'change tea?;')
  await key('s', 2)
  equal('but Ctrl+S is one', await said(), 'save;')
  await find('Keys')
  equal('blur', await said(), 'blur;')
  await key('Enter', 2)
  equal('key', await said(), 'key Enter Ctrl;')
  await key('Escape')
  equal('both hear it', (await said()).split(';').sort(), ['', 'escape', 'key Escape '])
  await run(() => document.querySelector('input[type=checkbox]').click())
  equal('a box is ticked', await said(300), 'agree true;')
  await run(() => document.activeElement.blur()); await key('?', 8, 'Slash')
  equal('a sign', await said(), 'help;')

  await run(() => { document.querySelector('[data-id=scroll]').scrollTop = 120 })
  equal('scroll', await said(), 'scroll 120;')

  const list = () => run(() => [...document.querySelector('[data-id=list]').children].map((c) => c.textContent.trim()).join(' '))
  const item = (i) => run((i) => { const r = document.querySelector('[data-id=list]').children[i].getBoundingClientRect(); return [r.left + 5, r.top + r.height / 2] }, i)
  await place('list')
  let a = await item(0), b = await item(2)
  await mouse('mouseMoved', ...a); await mouse('mousePressed', ...a, { button: 'left', clickCount: 1 })
  await mouse('mouseMoved', a[0] + 3, a[1] + 12, { button: 'left', buttons: 1 }); await mouse('mouseMoved', ...b, { button: 'left', buttons: 1 }); await mouse('mouseReleased', ...b, { button: 'left', clickCount: 1 })
  await sleep(150)
  equal('a new order with the mouse', await list(), 'two three one four')
  await run(() => document.querySelector('[data-id=list]').children[3].focus()); await key('ArrowUp', 1, 'ArrowUp'); await sleep(150); await key('ArrowUp', 1, 'ArrowUp'); await sleep(150)
  equal('and with the keyboard', await list(), 'two four three one')
  await send('Emulation.setTouchEmulationEnabled', { enabled: true })
  a = await item(1); b = await item(0)
  await touch('touchStart', ...a); await sleep(400); await touch('touchMove', a[0], a[1] - 8); await touch('touchMove', ...b); await touch('touchEnd'); await sleep(200)
  equal('and with a finger', await list(), 'four two three one')
  await send('Emulation.setTouchEmulationEnabled', { enabled: false })

  await said()
  await run(() => document.querySelector('[data-id=seen]').scrollIntoView({ behavior: 'instant' }))
  equal('seen', await said(300), 'seen;')

  // ---------- Parts with a name ----------
  await send('Page.navigate', { url: site + '/parts' }); await sleep(1000)
  const click = async (name, wait = 150) => { await run((n) => [...document.querySelectorAll('button')].find((b) => b.textContent === n).click(), name); await sleep(wait) }
  const active = () => run(() => { const el = document.activeElement; return [el.labels?.[0]?.textContent.trim() ?? el.textContent, el.selectionStart ?? null, el.selectionEnd ?? null] })
  const text = () => run(() => document.querySelector('#an p').textContent), box = () => run(() => document.querySelector('.an-problem')?.textContent ?? '')
  await click('Focus'); equal('focus()', (await active())[0], 'Search')
  await click('Select'); equal('select()', await active(), ['Search', 0, 3])
  await click('Missing'); equal('not on the page', [await box(), problems.length], ['Something went wrong', 0])
  await click('Later'); equal('a part that comes in this moment', [(await active())[0], await box()], ['Extra', ''])
  await click('Size'); equal('size', await text(), 'log: 200 100')
  await click('End', 900); equal('toEnd()', await text(), 'log: at 300')
  await click('Go b'); equal('each view has its own', (await active())[0], 'Row b')
  await click('Open'); equal('open()', await run(() => document.querySelector('dialog').matches(':popover-open')), true)
  const inDialog = () => run(() => document.querySelector('dialog').contains(document.activeElement)), tabs = []
  for (let i = 0; i < 5; i++) { await send('Input.dispatchKeyEvent', { type: 'rawKeyDown', key: 'Tab', code: 'Tab', windowsVirtualKeyCode: 9 }); tabs.push(await inDialog()) }
  equal('Tab stays inside', tabs, [true, true, true, true, true])
  await click('Close it'); equal('close()', await run(() => document.querySelector('dialog').matches(':popover-open')), false)
  await click('Film'); equal('film', await text(), 'log: false 0')
  await click('Down', 1500); equal('scrollTo()', await run(() => { const r = [...document.querySelectorAll('.an-box')].at(-1).getBoundingClientRect(); return r.top < innerHeight }), true)
  equal('no mistakes in the page', problems, [])
} catch (e) { bad++; console.log('FAIL events:', e) }
stop(edge); stop(server)
console.log(`events: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
