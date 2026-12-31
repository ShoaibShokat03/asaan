// The ready parts and forms with JavaScript off: node tests/without-js/test.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'node:fs'
import { spawn, spawnSync } from 'node:child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/without-js', port = 36000 + Math.floor(Math.random() * 3000), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
if (!browser) { console.log('without-js: not tested, there is no browser'); process.exit(0) }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir + '/public', { recursive: true })
fs.copyFileSync('tests/without-js/site.an', dir + '/site.an')
const made = spawnSync(win ? 'build\\asaan.exe' : 'build/asaan', ['build', dir + '/site.an', '-o', dir + '/site.exe'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL without-js: build', made.stdout, made.stderr); process.exit(1) }
const log = fs.openSync(dir + '/log.txt', 'a'), server = spawn(dir + '/site.exe', [], { cwd: dir, env: { ...process.env, PORT: port }, stdio: ['ignore', log, log] })
for (let i = 0; i < 100; i++) { if (await fetch(site).then((a) => a.ok, () => false)) break; await sleep(100) }
const stop = (p) => win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
let good = 0, bad = 0
const equal = (name, got, want) => { if (JSON.stringify(got) === JSON.stringify(want)) return good++; bad++; console.log(`FAIL without-js: ${name}\n  is:     ${JSON.stringify(got)}\n  wanted: ${JSON.stringify(want)}`) }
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
  await send('Page.enable'); await send('DOM.enable'); await send('Emulation.setScriptExecutionDisabled', { value: true })
  // Only what a person can do: a click with the mouse, and typing.
  const find = async (css, n = 0) => { const { root } = await send('DOM.getDocument', { depth: 0 }), { nodeIds } = await send('DOM.querySelectorAll', { nodeId: root.nodeId, selector: css }); return nodeIds.at(n) }
  const seen = async (css, n) => { const nodeId = await find(css, n); return !!(nodeId && (await send('DOM.getBoxModel', { nodeId }))?.model?.height) }
  const click = async (css, n) => { const nodeId = await find(css, n); await send('DOM.scrollIntoViewIfNeeded', { nodeId }); const { model: { content: c } } = await send('DOM.getBoxModel', { nodeId }), at = { x: (c[0] + c[2]) / 2, y: (c[1] + c[5]) / 2, button: 'left', clickCount: 1 }; await send('Input.dispatchMouseEvent', { type: 'mousePressed', ...at }); await send('Input.dispatchMouseEvent', { type: 'mouseReleased', ...at }); await sleep(400) }
  const html = async () => (await send('DOM.getOuterHTML', { nodeId: await find('body') })).outerHTML
  const type = async (css, text) => { await click(css); await send('Input.insertText', { text }) }
  await send('Page.navigate', { url: site }); await sleep(1200)
  equal('the first tab', [await seen('.an-panel p', 0), await seen('.an-panel p', 1)], [true, false])
  await click('label[for]', 1); equal('the second tab', [await seen('.an-panel p', 0), await seen('.an-panel p', 1)], [false, true])
  const high = async () => (await send('DOM.getBoxModel', { nodeId: await find('details') })).model.height, closed = await high()
  await click('summary'); equal('accordion opens', await high() > closed + 10, true)
  await click('button[popovertarget]:not(.an-menu-button)', 0); equal('dialog is open', await seen('dialog p'), true)
  await click('dialog .an-close'); equal('dialog is closed', await seen('dialog p'), false)
  await click('.an-dropdown button'); equal('dropdown', await seen('.an-drop a'), true)
  await type('input[name=name]', 'Nobody'); await type('input[name=count]', '2'); await click('form button:last-of-type')
  equal('the message of the server, and the values stay', [(await html()).includes('We do not know this name'), (await html()).includes('value="Nobody"')], [true, true])
  await send('Page.navigate', { url: site }); await sleep(600)
  await type('input[name=name]', 'Sara'); await type('input[name=count]', '3'); await click('form button:last-of-type')
  equal('sent, and the next page', [(await html()).includes('Thanks, Sara'), fs.readFileSync(dir + '/log.txt', 'utf8').includes('order Sara 3')], [true, true])
  equal('no mistakes in the page', problems, [])
} catch (e) { bad++; console.log('FAIL without-js:', e) }
stop(edge); stop(server)
console.log(`without-js: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
