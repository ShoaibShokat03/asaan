// A signature in a form, and sound.pause() and sound.volume(), in a real browser: node tests/signature/test.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'node:fs'
import { spawn, spawnSync } from 'node:child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/signature', port = 28100 + Math.floor(Math.random() * 50), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
let good = 0, bad = 0
const equal = (name, got, want) => { if (JSON.stringify(got) === JSON.stringify(want)) return good++; bad++; console.log(`FAIL signature: ${name}\n  is:     ${JSON.stringify(got)}\n  wanted: ${JSON.stringify(want)}`) }
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir + '/public', { recursive: true })
fs.copyFileSync('tests/signature/site.an', dir + '/site.an')
const wav = Buffer.alloc(44 + 160000, 128) // 20 seconds without a sound
wav.write('RIFF', 0); wav.writeUInt32LE(36 + 160000, 4); wav.write('WAVEfmt ', 8); wav.writeUInt32LE(16, 16); wav.writeUInt16LE(1, 20); wav.writeUInt16LE(1, 22); wav.writeUInt32LE(8000, 24); wav.writeUInt32LE(8000, 28); wav.writeUInt16LE(1, 32); wav.writeUInt16LE(8, 34); wav.write('data', 36); wav.writeUInt32LE(160000, 40)
fs.writeFileSync(dir + '/public/long.wav', wav)
const made = spawnSync(win ? 'build\\asaan.exe' : 'build/asaan', ['build', dir + '/site.an', '-o', dir + '/site.exe'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL signature: build', made.stdout, made.stderr); process.exit(1) }
const log = fs.openSync(dir + '/log.txt', 'a'), server = spawn(dir + '/site.exe', [], { cwd: dir, env: { ...process.env, PORT: port }, stdio: ['ignore', log, log] })
for (let i = 0; i < 100; i++) { if (await fetch(site).then((a) => a.ok, () => false)) break; await sleep(100) }
const stop = (p) => win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()

// Without JavaScript: a normal field
const first = await fetch(site).then((a) => a.text())
equal('a normal field', /<input[^>]*name="sign"[^>]*data-an-as="signature"/.test(first) || /<input[^>]*data-an-as="signature"[^>]*name="sign"/.test(first), true)
const sent = await fetch(site + '/_an/call/accept', { method: 'POST', redirect: 'manual', headers: { 'content-type': 'application/x-www-form-urlencoded', origin: site }, body: 'name=Sara&sign=Sara+Khan' })
equal('the name as text', [sent.status, decodeURIComponent(sent.headers.get('location') ?? '')], [303, '/done?all=Sara wrote Sara Khan'])

if (!browser) console.log('signature: not tested in a browser, there is none')
else {
  const edge = spawn(browser, ['--headless', '--disable-gpu', '--no-first-run', '--autoplay-policy=no-user-gesture-required', '--remote-debugging-port=' + (port + 50), '--user-data-dir=' + dir + '/browser', '--window-size=900,900', 'about:blank'], { stdio: 'ignore' })
  try {
    let target
    for (let i = 0; i < 300 && !target?.webSocketDebuggerUrl; i++) { target = (await fetch(`http://127.0.0.1:${port + 50}/json`).then((r) => r.json()).catch(() => [])).find((t) => t.type === 'page'); await sleep(100) }
    const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(), problems = []
    let id = 0
    await new Promise((r) => (ws.onopen = r))
    ws.onmessage = (m) => { m = JSON.parse(m.data); if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description); waiting.get(m.id)?.(m.result) }
    const send = (method, params = {}) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
    const run = async (work, ...inputs) => { const all = await send('Runtime.evaluate', { expression: `(${work})(...${JSON.stringify(inputs)})`, awaitPromise: true, returnByValue: true }); if (all.exceptionDetails) throw new Error(all.exceptionDetails.exception?.description); return all.result.value }
    const until = async (work, ...inputs) => { for (let i = 0; i < 80; i++) { const v = await run(work, ...inputs).catch(() => null); if (v) return v; await sleep(100) } return null }
    const go = async (path, ready) => { await send('Page.navigate', { url: site + path }); return until(ready) }
    const mouse = (type, x, y) => send('Input.dispatchMouseEvent', { type, x, y, button: type === 'mouseMoved' ? 'none' : 'left', buttons: type === 'mouseReleased' ? 0 : 1, clickCount: 1 })
    const click = (text) => run((t) => [...document.querySelectorAll('button')].find((b) => b.textContent === t).click(), text)
    const value = () => run(() => document.querySelector('[name=sign]').value)
    const ink = () => run(() => { const c = document.querySelector('.an-sign canvas'), d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data; let n = 0; for (let i = 0; i < d.length; i += 4) n += d[i] < 128; return n })
    await send('Page.enable'); await send('Runtime.enable')
    equal('the place to sign comes', await go('/', () => !!document.querySelector('.an-sign canvas')), true)
    equal('empty at first', [await ink(), await value()], [0, ''])

    const r = await run(() => { const c = document.querySelector('.an-sign canvas'); c.scrollIntoView(); const r = c.getBoundingClientRect(); return [r.left, r.top, r.width, r.height] })
    await mouse('mousePressed', r[0] + 40, r[1] + 40)
    for (let i = 1; i <= 10; i++) await mouse('mouseMoved', r[0] + 40 + i * 20, r[1] + 40 + (i % 2) * 40)
    await mouse('mouseReleased', r[0] + 240, r[1] + 40)
    equal('a line', [await ink() > 1000, (await value()).startsWith('data:image/png;base64,')], [true, true])
    await mouse('mouseMoved', r[0] + 300, r[1] + 100)
    const drawn = await ink()
    await run(() => { const n = document.querySelector('[name=name]'); n.value = 'Nobody'; n.dispatchEvent(new Event('input', { bubbles: true })) })
    await click('Accept')
    equal('a mistake of the server', await until(() => document.body.textContent.includes('Who is that?')), true)
    equal('the signature is still there', await ink() === drawn, true)
    await click('Clear')
    equal('Clear', [await ink(), await value()], [0, ''])
    equal('`min 1`: an empty one is a mistake', await run(() => document.querySelector('[name=sign]').validity.valid), false)
    await click('Write the name')
    await run(() => { const n = document.querySelector('.an-sign input'); n.value = 'Sara Khan'; n.dispatchEvent(new Event('input', { bubbles: true })) })
    equal('the written name becomes the picture', [await ink() > 500, (await value()).startsWith('data:image/png;base64,')], [true, true])
    await run(() => { const n = document.querySelector('[name=name]'); n.value = 'Sara'; n.dispatchEvent(new Event('input', { bubbles: true })) })
    await click('Accept')
    equal('the server gets a real picture', await until(() => document.body.textContent.match(/Sara-\d+x\d+/)?.[0]), 'Sara-900x300')
    if (bad) console.log(await run(() => document.body.innerText.slice(0, 400)))

    await go('/sound', () => [...document.querySelectorAll('button')].some((b) => b.textContent === 'Count 0'))
    await run(() => { const old = Audio; window.Audio = class extends old { constructor(a) { super(a); window.heard = this } } })
    const started = () => run(() => new Promise((done) => { const end = Date.now() + 5000, look = () => window.heard?.currentTime > 0 || Date.now() > end ? done([window.heard?.paused, window.heard?.volume]) : setTimeout(look, 50); look() }))
    await until(() => { [...document.querySelectorAll('button')].at(-1).click(); return ![...document.querySelectorAll('button')].some((b) => b.textContent === 'Count 0') }) // the page works now
    await click('Play')
    equal('plays', await started(), [false, 1])
    await click('Pause')
    equal('pause()', await until(() => window.heard.paused), true)
    const at = await run(() => window.heard.currentTime), same = await run(() => window.old = window.heard, 0).then(() => true)
    await click('Quiet')
    await click('Go on')
    equal('goes on at the same place, and not so loud', [same, await until((at) => window.old === window.heard && !window.heard.paused && window.heard.currentTime >= at, at), await run(() => window.heard.volume)], [true, true, .25])
    await click('Play')
    equal('the next sound is not loud either', await until(() => window.old !== window.heard && window.heard.volume === .25), true)
    equal('no mistakes in the page', problems, [])
  } catch (e) { bad++; console.log('FAIL signature:', e) }
  stop(edge)
}
stop(server)
console.log(`signature: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
