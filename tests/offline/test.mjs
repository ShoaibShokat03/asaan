// `offline fn` in a real browser, with the connection cut: node tests/offline/test.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'node:fs'
import { spawn, spawnSync } from 'node:child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/offline', port = 23000 + Math.floor(Math.random() * 5000), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir, { recursive: true })
const made = spawnSync(win ? 'build\\asaan.exe' : 'build/asaan', ['build', 'tests/offline/site.an', '-o', dir + '/site.exe'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL offline: build', made.stdout, made.stderr); process.exit(1) }
let server
const start = async () => {
  server = spawn(dir + '/site.exe', [], { cwd: dir, env: { ...process.env, PORT: port }, stdio: ['ignore', fs.openSync(dir + '/log.txt', 'a'), fs.openSync(dir + '/log.txt', 'a')] })
  for (let i = 0; i < 100; i++) { if (await fetch(site + '/rows').then((a) => a.ok, () => false)) return; await sleep(100) }
}
const stop = (p) => win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
process.on('uncaughtException', (e) => { console.log('FAIL offline:', e); stop(server); process.exit(1) })
let good = 0, bad = 0
const equal = (name, got, want) => { if (JSON.stringify(got) === JSON.stringify(want)) return good++; bad++; console.log(`FAIL offline: ${name}\n  is:     ${JSON.stringify(got)}\n  wanted: ${JSON.stringify(want)}`) }
const rows = async () => (await (await fetch(site + '/rows')).json()).map((n) => `${n.id} ${n.text}`)
const api = (path, body) => fetch(site + path, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(body) }).then((a) => a.status)
const until = async (what, want) => { let got; for (let i = 0; i < 60; i++) { got = await what(); if (JSON.stringify(got) === JSON.stringify(want)) break; await sleep(100) } return got }

await start()

// ---------- What the server does, without a browser ----------
const page = await (await fetch(site + '/')).text(), home = page.match(/"home":"([^"]+)"/)[1]
const call = async (name, body, more) => {
  const a = await fetch(`${site}/_an/call/${name}`, { method: 'POST', headers: { 'content-type': 'application/json', 'x-an-home': home, ...more }, body: JSON.stringify(body) })
  return [a.status, JSON.parse(await a.text())]
}
const change = (n, was) => ({ 'an-offline': { id: String(n).padStart(32, '0'), who: '', was: was ?? null } })
equal('the first time', await call('addNote', { text: 'one', ...change(1) }), [200, { ok: null }])
equal('the same change again', await call('addNote', { text: 'one', ...change(1) }), [200, { ok: null }])
equal('it is there once', await rows(), ['1 one'])
const many = await Promise.all(Array.from({ length: 12 }, () => call('addNote', { text: 'many', ...change(2) })))
equal('twelve times at the same moment', [many.every(([s]) => s === 200), await rows()], [true, ['1 one', '2 many']])
equal('refused', (await call('addNote', { text: 'bad', ...change(3) }))[1].fail.message, 'This text is not allowed')
equal('a refused one can come again', await call('addNote', { text: 'three', ...change(3) }), [200, { ok: null }])
const note = { id: 1, text: 'one', done: false, price: '1.5' }, seen = (await (await fetch(site + '/rows')).json())[0]
const [okStatus, ok] = await call('saveNote', { note: { ...seen, text: ' first ' }, ...change(4, seen) })
equal('the row after it comes back', [okStatus, ok], [200, { ok: null, row: { ...seen, text: 'first' } }])
const [status, conflict] = await call('saveNote', { note: { ...seen, text: 'mine' }, ...change(5, seen) })
equal('somebody else changed it', [status, conflict.fail.kind, conflict.row.text, (await rows())[0]], [409, 'conflict', 'first', '1 first'])
equal('after the question', (await call('saveNote', { note: { ...seen, text: 'mine' }, ...change(5, conflict.row) }))[0], 200)
equal('the fields in another order', (await call('saveNote', { note: { ...seen, text: 'x' }, ...change(6, Object.fromEntries(Object.entries({ ...seen, text: 'mine' }).reverse())) }))[0], 200)
equal('a number that is no number', (await call('addNote', { text: 'x', 'an-offline': { id: 5 } }))[0], 400)
equal('for another person', (await call('saveMine', { mine: { id: 1, userId: 1, text: 'x' }, ...change(7) }))[0], 401)
equal('without a number, as an app does', (await call('addNote', { text: 'app' }))[0], 200)

// ---------- In a browser ----------
if (!browser) console.log('offline: the part in a browser is not tested, there is no browser')
else {
  const edge = spawn(browser, ['--headless', '--disable-gpu', '--no-first-run', '--remote-debugging-port=' + (port + 1), '--user-data-dir=' + dir + '/browser', 'about:blank'], { stdio: 'ignore' })
  try {
    let target
    for (let i = 0; i < 100 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port + 1}/json`).then((r) => r.json()).catch(() => [])).find((t) => t.type === 'page'); await sleep(100) }
    const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(), problems = []
    let id = 0
    await new Promise((r) => (ws.onopen = r))
    ws.onmessage = (m) => { m = JSON.parse(m.data); if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description); waiting.get(m.id)?.(m.result) }
    const send = (method, params = {}) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
    const run = async (work, ...inputs) => (await send('Runtime.evaluate', { expression: `(${work})(...${JSON.stringify(inputs)})`, awaitPromise: true })).result.value
    const cut = (offline) => send('Network.emulateNetworkConditions', { offline, latency: 0, downloadThroughput: -1, uploadThroughput: -1 })
    const open = async (path = '/') => { await send('Page.navigate', { url: site + path }); await sleep(800) }
    const write = (text) => run((t) => { const i = document.querySelector('#an input'); i.value = t; i.dispatchEvent(new Event('input', { bubbles: true })) }, text)
    const press = async (name, wait = 300) => { await run((n) => [...document.querySelectorAll('button')].find((b) => b.textContent === n).click(), name); await sleep(wait) }
    const box = () => run(() => document.querySelector('.an-unsent')?.innerText.replace(/\s+/g, ' ') ?? '')
    const said = () => run(() => document.querySelector('#an').innerText.match(/said:(.*)/)[1].trim())
    await send('Page.enable'); await send('Runtime.enable'); await send('Network.enable')
    await open()

    await write('online'); await press('Add')
    equal('with internet', [(await rows()).at(-1), await box(), await said()], ['5 online', '', ''])
    await write('bad'); await press('Add')
    equal('the page gets the mistake', [await said(), await box()], ['This text is not allowed', ''])

    await cut(true)
    await write('train'); await press('Add')
    await write('tunnel'); await press('Add')
    equal('two are waiting', [await box(), (await rows()).length], ['2 changes are not sent yet', 5])
    await cut(false)
    equal('sent, in their order', await until(async () => (await rows()).slice(5), ['6 train', '7 tunnel']), ['6 train', '7 tunnel'])
    equal('the box is gone', await until(box, ''), '')

    // The page is closed while there is no internet
    await cut(true); await write('closed'); await press('Add'); await cut(false)
    await send('Page.navigate', { url: 'about:blank' }); await sleep(200)
    const before = (await rows()).filter((r) => /closed/.test(r)).length
    await open('/other')
    equal('sent from another page after it was closed', [before <= 1, await until(async () => (await rows()).filter((r) => /closed/.test(r)).length, 1)], [true, 1])

    // The same row twice without internet: nobody else changed it, so nobody is asked
    await open()
    await cut(true); await write('a'); await press('Save 2'); await write('b '); await press('Save 2'); await cut(false)
    equal('two changes of one row', await until(async () => (await rows())[1], '2 b'), '2 b')
    equal('no question', await until(box, ''), '')
    await write('c'); await press('Save 2')
    equal('and a third one with internet', [(await rows())[1], await box()], ['2 c', ''])

    // Somebody else changed the row in the meantime
    await cut(true); await write('mine'); await press('Save 2'); await api('/set', { id: 2, text: 'theirs' }); await cut(false)
    const question = '1 change is not sent yet Save note: mine Somebody else changed this too Yours Now Text mine theirs Keep mineKeep the other'
    equal('the person is asked', (await until(async () => (await box()).replace(/Keep mine ?Keep/, 'Keep mineKeep'), question)), question)
    equal('nothing is lost', (await rows())[1], '2 theirs')
    await open()
    equal('the question is there after loading', (await until(async () => (await box()).includes('Keep mine'), true)), true)
    await press('Keep mine')
    equal('mine', [await until(async () => (await rows())[1], '2 mine'), await until(box, '')], ['2 mine', ''])
    await open()
    await api('/set', { id: 2, text: 'again' }); await write('lost'); await press('Save 2')
    equal('asked with internet too', (await box()).includes('Somebody else changed this too'), true)
    await press('Keep the other')
    equal('the other one', [(await rows())[1], await box()], ['2 again', ''])
    await write('later'); await press('Save 2')
    equal('the old page asks again', [(await rows())[1], (await box()).includes('Somebody else')], ['2 again', true])
    await press('Keep the other')
    await open(); await cut(true); await write('gone'); await press('Save 3'); await api('/remove', { id: 3 }); await cut(false)
    equal('somebody removed it', await until(async () => (await box()).includes('Somebody else removed this'), true), true)
    await press('Remove')
    equal('the box is gone after it', await box(), '')

    // Refused later: the person sees why
    await cut(true); await write('bad'); await press('Add'); await cut(false)
    equal('refused later', (await until(async () => (await box()).includes('This text is not allowed'), true)), true)
    await press('Send again')
    equal('still refused', await until(async () => (await box()).includes('This text is not allowed'), true), true)
    await press('Remove')
    equal('forgotten', [await box(), await run(() => localStorage.length)], ['', 0])

    // Two people at one computer
    const go = (path, body) => run((p, b) => fetch(p, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify(b) }).then((a) => a.status), path, body)
    const mine = async () => (await (await fetch(site + '/all-mine')).json()).sort()
    await go('/in', { email: 'ali' }); await open('/mine')
    await write('ali online'); await press('Save it')
    equal('a signed in person', [await mine(), await said(), await box()], [['ali online'], '', ''])
    await cut(true); await write('ali offline'); await press('Save it'); 
    equal('it waits', await box(), '1 change is not sent yet')
    await run(() => navigator.locks.request('an-unsent', () => new Promise((r) => setTimeout(r, 1)))) // the last try is over
    await cut(false)
    await until(box, '')
    equal('sent for ali', await mine(), ['ali offline'])
    await cut(true); await write('ali later'); await press('Save it')
    await send('Page.navigate', { url: 'about:blank' }); await sleep(100); await cut(false)
    await send('Network.clearBrowserCookies')
    await open('/other'); await sleep(500)
    equal('nobody is signed in: it stays, and nobody sees it', [await mine(), await box(), await run(() => localStorage.length)], [['ali offline'], '', 1])
    await go('/in', { email: 'sara' }); await open('/mine'); await sleep(500)
    equal('another person', [await mine(), await box(), await run(() => localStorage.length)], [['ali offline', 'of sara'], '', 1])
    await go('/in', { email: 'ali' }); await open('/other')
    equal('ali is back', [await until(mine, ['ali later', 'of sara']), await until(() => run(() => localStorage.length), 0)], [['ali later', 'of sara'], 0])
    await open()

    // The server is away, and comes back with the same database
    stop(server); await sleep(300)
    await write('restart'); await press('Add', 3000)
    equal('the server is away', await until(box, '1 change is not sent yet'), '1 change is not sent yet')
    await start()
    for (let i = 0; i < 100 && await box(); i++) await sleep(200)
    equal('after the restart', (await rows()).filter((r) => /restart/.test(r)).length, 1)

    // The server does it, but its answer does not come through, such as when the page closes at that moment
    for (const status of [200, 409]) {
      await run((status) => { const real = window.fetch; window.fetch = async (...all) => { await real(...all); window.fetch = real; return { status, ok: status === 200, text: () => Promise.reject(new TypeError('cut off')) } } }, status)
      await write('half ' + status); await press('Add')
      equal('the answer is cut off, ' + status, await until(box, '1 change is not sent yet'), '1 change is not sent yet')
      await run(() => window.dispatchEvent(new Event('online')))
      equal('and asked again, ' + status, [await until(box, ''), (await rows()).filter((r) => r.endsWith('half ' + status)).length], ['', 1])
    }
    equal('no mistakes in the page', problems, [])
  } catch (e) { bad++; console.log('FAIL offline:', e) }
  stop(edge)
}
stop(server)
console.log(`offline: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
