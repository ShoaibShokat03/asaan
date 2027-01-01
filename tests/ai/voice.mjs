// `ai.config(voice: ...)` in a real browser, with a stand-in for the microphone and the loudspeaker: node tests/ai/voice.mjs
// (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import http from 'node:http'; import fs from 'node:fs'; import path from 'node:path'; import os from 'node:os'; import { execFile, spawn, spawnSync } from 'node:child_process'
const here = path.dirname(new URL(import.meta.url).pathname.replace(/^\/(\w:)/, '$1')), root = path.resolve(here, '../..'), win = process.platform === 'win32'
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find(p => p && fs.existsSync(p))
const place = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-voice-')), exe = path.join(place, 'voice.exe'), port = 28160 + Math.floor(Math.random() * 10), site = `http://localhost:${port}`
const wait = ms => new Promise(r => setTimeout(r, ms))
const second = path.join(place, 'told.an'), exe2 = path.join(place, 'told.exe') // the same program with a model, because without one the practice AI answers
fs.writeFileSync(second, 'ai.models(smart: claude("claude-opus-5-6"))\n' + fs.readFileSync(path.join(here, 'voice-server.an'), 'utf8'))
const run = (...args) => new Promise(done => execFile(path.join(root, 'build', win ? 'asaan.exe' : 'asaan'), args, { maxBuffer: 1e8 }, (e, out, err) => done({ status: e ? 1 : 0, text: out + err })))
const own = await run('test', path.join(here, 'first-user.an'))
const [made, made2, tests] = await Promise.all([run('build', path.join(here, 'voice-server.an'), '-o', exe), run('build', second, '-o', exe2), run('test', path.join(here, 'first.an'))])
if (made.status || made2.status) { console.log('FAIL build', made.text, made2.text); process.exit(1) }
const env = { ...process.env, PORT: port, ASAAN_NO_BROWSER: '1' }; delete env.ANTHROPIC_API_KEY
const server = spawn(exe, [], { cwd: place, env, stdio: 'ignore' })
for (let i = 0; i < 100; i++) { if (await fetch(site).then(a => a.ok, () => false)) break; await wait(100) }
const edge = browser && spawn(browser, ['--headless', '--disable-gpu', '--no-first-run', '--lang=en-US', '--remote-debugging-port=' + (port + 20), '--user-data-dir=' + place + '/browser', '--window-size=900,900', 'about:blank'], { stdio: 'ignore' })
const stop = p => win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
let good = 0, bad = 0
const check = (name, ok, more = '') => { ok ? good++ : (bad++, console.log(`FAIL ${name} ${JSON.stringify(more)}`)) }

check('tests in first-user.an', own.status === 0 && own.text.includes(' 0 failed'), own.text)
check('tests in first.an', tests.status === 0 && tests.text.includes(' 0 failed'), tests.text)

// ---------- What the AI is told. A stand-in for the service takes the rules and answers nothing ----------
const told = {}
const service = http.createServer((q, a) => { let all = ''; q.on('data', d => all += d); q.on('end', () => { try { const ask = JSON.parse(all); told[JSON.stringify(ask.messages).match(/name: (\w+)/)?.[1]] = JSON.stringify(ask.system) } catch { } a.writeHead(401, { 'content-type': 'application/json' }); a.end('{"error":{"message":"no"}}') }) })
await new Promise(r => service.listen(0, '127.0.0.1', r))
const asks = spawn(exe2, [], { cwd: fs.mkdtempSync(path.join(place, 'asks')), env: { ...env, PORT: port + 10, ANTHROPIC_BASE_URL: `http://127.0.0.1:${service.address().port}`, ANTHROPIC_API_KEY: 'test-key' }, stdio: 'ignore' })
for (let i = 0; i < 100; i++) { if (await fetch(`http://localhost:${port + 10}`).then(a => a.ok, () => false)) break; await wait(100) }
for (const name of ['shop', 'urdu', 'quiet', 'kind']) await fetch(`http://localhost:${port + 10}/ai/${name}`, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify({ say: 'name: ' + name }) }).then(r => r.text()).catch(() => { })
stop(asks), service.close(), service.closeAllConnections()
check('the AI knows that it is heard', !!told.shop?.includes('You sell tea.') && told.shop.includes('read aloud') && told.urdu?.includes('calm, slow and patient'), told)
check('mood, only where it is asked for', !!told.kind?.includes('sound angry') && !told.kind.includes('read aloud') && !!told.quiet && !told.quiet.includes('sound angry') && !told.quiet.includes('read aloud') && !told.shop?.includes('sound angry'), told)

if (!browser) {
  stop(server)
  console.log(`${good} good, ${bad} bad. The part with a browser: not tested, there is no browser`)
  process.exit(bad ? 1 : 0)
}

// ---------- The stand-in ----------
const standIn = () => {
  window.spoken = []; window.ears = []; window.cancelled = 0; window.installed = 0
  window.SpeechSynthesisUtterance = class { constructor(text) { this.text = text } }
  const voices = [{ lang: 'en-US', name: 'Near', localService: true }, { lang: 'ur-PK', name: 'Far', localService: false }]
  Object.defineProperty(window, 'speechSynthesis', { value: { speak: u => spoken.push({ text: u.text, lang: u.lang, rate: u.rate, voice: u.voice?.name }), cancel: () => cancelled++, getVoices: () => voices } })
  class Ear {
    constructor() { ears.push(this) }
    start() { this.started = true; if (window.earFails) setTimeout(() => { this.onerror({ error: earFails }); this.onend() }, 20) }
    stop() { setTimeout(() => this.onend(), 20) }
    hear(...texts) { this.onresult({ results: texts.map(t => [{ transcript: t }]) }) }
  }
  if (location.search.includes('new')) {
    Object.defineProperty(Ear.prototype, 'processLocally', { value: false, writable: true })
    Ear.available = async () => new URLSearchParams(location.search).get('new')
    Ear.install = async () => { installed++; return true }
  }
  window.SpeechRecognition = window.webkitSpeechRecognition = location.search.includes('deaf') ? undefined : Ear
}
try {
  let target
  for (let i = 0; i < 300 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port + 20}/json`).then(r => r.json()).catch(() => [])).find(t => t.type === 'page'); await wait(100) }
  const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(), problems = []
  let id = 0
  await new Promise(r => ws.onopen = r)
  ws.onmessage = m => { m = JSON.parse(m.data); if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description ?? m.params.exceptionDetails.text); waiting.get(m.id)?.(m.result) }
  const send = (method, params = {}) => new Promise(r => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
  const run = async (work, ...inputs) => { const all = await send('Runtime.evaluate', { expression: `(${work})(...${JSON.stringify(inputs)})`, awaitPromise: true, returnByValue: true }); if (all.exceptionDetails) throw Error(all.exceptionDetails.exception?.description); return all.result.value }
  const until = async (work, ...inputs) => { for (let i = 0; i < 60; i++) { if (await run(work, ...inputs)) return true; await wait(100) } return false }
  const open = async address => { await send('Page.navigate', { url: site + address }); await wait(200); await until(() => document.readyState === 'complete' && !!document.querySelector('.an-chat')?.ready) }
  const spot = which => run(w => { const b = document.querySelector(w).getBoundingClientRect(); return [b.x + b.width / 2, b.y + b.height / 2] }, which)
  const mouse = async (type, which) => { const [x, y] = await spot(which); await send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 }) }
  const click = async which => { await mouse('mousePressed', which); await mouse('mouseReleased', which) }
  const hold = async (words, ms = 600) => { await mouse('mousePressed', '.an-chat-hold'); await wait(100); if (words) await run(w => ears.at(-1).hear(...w), words); await wait(ms - 100); await mouse('mouseReleased', '.an-chat-hold') }
  const answers = () => run(() => document.querySelectorAll('.an-chat-ai').length)
  const spoken = () => run(() => window.spoken)
  await send('Page.enable'); await send('Runtime.enable'); await send('Page.addScriptToEvaluateOnNewDocument', { source: `(${standIn})()` })

  await open('/quiet')
  check('without voice there is no button and no code for it', await run(async () => !document.querySelector('.an-chat-hold') && !document.querySelector('.an-chat').dataset.voice))
  await open('/')
  check('the buttons are there', await run(() => !document.querySelector('.an-chat-hold').hidden && !document.querySelector('.an-chat-aloud').hidden))

  // Written: silent. Spoken: read aloud
  await run(() => { document.querySelector('textarea').value = 'hello'; document.querySelector('form').requestSubmit() })
  await until(() => document.querySelectorAll('.an-chat-ai').length === 2); await wait(200)
  check('a written question gets a silent answer', (await spoken()).length === 0, await spoken())
  await hold(['hello ', 'there'])
  check('what was spoken is sent', await until(() => [...document.querySelectorAll('.an-chat-me')].some(x => x.textContent === 'hello there')), await run(() => document.querySelector('.an-chat-list').innerText))
  await until(() => window.spoken.length > 1); await wait(300)
  let s = await spoken(), last = await run(() => [...document.querySelectorAll('.an-chat-ai')].at(-1).textContent)
  check('the answer is read aloud, sentence by sentence', s.length > 1 && s.map(x => x.text).join(' ') === last.replace(/\s+/g, ' ').trim(), [s, last])
  check('with a voice of its language', s.every(x => x.lang.startsWith('en') && x.voice === 'Near' && x.rate === 1), s)

  // Interrupt: speaking again makes it silent at once
  const before = await run(() => cancelled)
  await mouse('mousePressed', '.an-chat-hold'); await wait(50)
  check('it is silent when the person speaks', await run(() => cancelled) > before)
  check('the button shows that it listens', await run(() => document.querySelector('.an-chat-hold').getAttribute('aria-pressed') === 'true'))
  await wait(500); await mouse('mouseReleased', '.an-chat-hold'); await wait(300)
  check('nothing was heard: nothing is sent', await run(() => document.querySelectorAll('.an-chat-me').length === 2 && document.querySelector('.an-chat-hold').getAttribute('aria-pressed') === 'false'))

  // Press once, press again
  const n = await run(() => ears.length)
  await click('.an-chat-hold'); await wait(200)
  check('one short press goes on listening', await run(k => ears.length === k + 1 && document.querySelector('.an-chat-hold').getAttribute('aria-pressed') === 'true', n))
  await run(() => { ears.at(-1).hear('order two teas') }); await click('.an-chat-hold')
  check('an action asks', await until(() => !!document.querySelector('.an-chat-ask button')), await run(() => document.querySelector('.an-chat-list').innerText))
  await wait(200)
  check('the question is read aloud', (await spoken()).some(x => x.text === 'Order 2 teas?'), await spoken())
  check('a spoken yes does not press the button', await (async () => { await hold(['yes']); await wait(700); return run(() => !document.querySelector('.an-chat-list').innerText.includes('Done')) })())

  // The keyboard
  await until(() => !document.querySelector('.an-chat-form button:not([type])').disabled)
  await run(() => document.querySelector('.an-chat-hold').focus())
  const me = await run(() => document.querySelectorAll('.an-chat-me').length)
  await send('Input.dispatchKeyEvent', { type: 'keyDown', key: ' ', code: 'Space', windowsVirtualKeyCode: 32 }); await wait(100); await run(() => ears.at(-1).hear('by key')); await wait(500)
  await send('Input.dispatchKeyEvent', { type: 'keyUp', key: ' ', code: 'Space', windowsVirtualKeyCode: 32 })
  check('it works with the keyboard', await until(k => document.querySelectorAll('.an-chat-me').length === k + 1, me))

  // Read aloud, also what was written; and it stays so
  await wait(300); await until(() => !document.querySelector('.an-chat-form button:not([type])').disabled); await wait(300)
  await click('.an-chat-aloud'); await wait(300)
  check('"Read aloud" keeps the talk', await run(k => document.querySelectorAll('.an-chat-me').length === k + 1, me))
  await run(() => { window.spoken.length = 0; document.querySelector('textarea').value = 'again'; document.querySelector('form').requestSubmit() })
  check('read aloud, also for a written question', await until(() => window.spoken.length > 0), await run(() => [document.querySelector('.an-chat-list').innerText.slice(-500), document.querySelector('.an-chat-aloud').getAttribute('aria-pressed'), document.querySelector('.an-chat-form button:not([type])').disabled, document.querySelector('textarea').value, String(document.activeElement.className)]))
  await wait(500); await open('/')
  check('old words are not read again, and the choice is kept', await run(() => window.spoken.length === 0 && document.querySelector('.an-chat-aloud').getAttribute('aria-pressed') === 'true'))
  await click('.an-chat-new:not([aria-pressed])')
  check('"New talk" begins a new one', await until(() => document.querySelectorAll('.an-chat-me').length === 0))
  await run(() => { window.earFails = 'not-allowed' }); await hold(null)
  check('no permission for the microphone', await until(() => document.querySelector('.an-chat-problem')?.textContent.includes('not allowed')))

  // Only on this device
  await open('/urdu')
  check('the texts of the buttons', await run(() => document.querySelector('.an-chat-hold').textContent === 'بولیں' && document.querySelector('.an-chat-aloud').getAttribute('aria-pressed') === 'true'))
  await hold(null)
  check('onlyHere: an old browser does not listen at all', await until(() => document.querySelector('.an-chat-problem')?.textContent.includes('without sending')) && await run(() => !ears.some(e => e.started)))
  await open('/urdu?new=downloadable'); await hold(null)
  check('onlyHere: the language is loaded first', await until(() => document.querySelector('.an-chat-problem')?.textContent.includes('loads the language')) && await run(() => installed === 1 && !ears.some(e => e.started)))
  await open('/urdu?new=available'); await hold(['سلام'])
  check('onlyHere: it listens on the device', await until(() => ears.some(e => e.started && e.processLocally === true && e.lang === 'ur-PK')) && await until(() => document.querySelectorAll('.an-chat-ai').length === 2))
  await wait(400); s = await spoken()
  check('onlyHere: no voice from outside', s.every(x => x.voice === 'Near'), s)
  check('the speed', s.length > 0 && s.every(x => x.rate === 1.2), s)
  await open('/?deaf')
  check('a browser that cannot listen has no button for it', await run(() => document.querySelector('.an-chat-hold').hidden && !document.querySelector('.an-chat-aloud').hidden))
  check('no mistakes in the browser', !problems.length, problems)
  ws.close()
} catch (e) { bad++; console.log('FAIL', e.stack) } finally { stop(edge); stop(server) }
await wait(500)
try { fs.rmSync(place, { recursive: true, force: true, maxRetries: 5 }) } catch { }
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
