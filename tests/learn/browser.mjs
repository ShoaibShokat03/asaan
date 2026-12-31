// The website of `asaan learn` in a real browser: "Try it" and the search. node tests/learn/browser.mjs   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'fs'
import { spawn, spawnSync } from 'child_process'
const win = process.platform === 'win32', dir = process.cwd() + '/build/learn-browser', port = 23000 + Math.floor(Math.random() * 5000), site = `http://localhost:${port}`
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
if (!browser) { console.log('learn-browser: not tested, there is no browser'); process.exit(0) }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir, { recursive: true })
let text = ''
const server = spawn(win ? 'build\\asaan.exe' : 'build/asaan', ['learn', '--port', String(port)], { env: { ...process.env, ASAAN_NO_BROWSER: '1' } })
server.stdout.on('data', (d) => { text += d }); server.stderr.on('data', (d) => { text += d })
const edge = spawn(browser, ['--headless', '--host-resolver-rules=MAP asaan.test 127.0.0.1', '--disable-gpu', '--no-first-run', '--window-size=1280,900', '--remote-debugging-port=' + (port + 1), '--user-data-dir=' + dir + '/browser', 'about:blank'], { stdio: 'ignore' })
let bad = 0, count = 0
const check = (name, ok, got) => { count++; if (!ok) bad++, console.log('FAIL learn-browser:', name, '\n  ', got) }
try {
  for (let i = 0; i < 600 && !/Ctrl/.test(text); i++) await sleep(100)
  let target
  for (let i = 0; i < 300 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port + 1}/json`).then((r) => r.json()).catch(() => [])).find((t) => t.type === 'page'); await sleep(100) }
  const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(); let id = 0
  await new Promise((r) => (ws.onopen = r))
  ws.onmessage = (m) => { m = JSON.parse(m.data); waiting.get(m.id)?.(m.result) }
  const send = (method, params = {}) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
  const run = async (code) => (await send('Runtime.evaluate', { expression: `(async () => { ${code} })()`, awaitPromise: true })).result.value
  const until = async (code, most = 60000) => { for (const end = Date.now() + most; Date.now() < end; await sleep(100)) if (await run(`return !!(${code})`)) return true; return false }
  const open = async (to) => { await send('Page.navigate', { url: to }); await sleep(300); await until('document.readyState === "complete" && document.querySelector("#an")'); await sleep(300) }
  await send('Page.enable')

  await open(site + '/try')
  check('without the key, it says so', await run('return document.querySelector(".try .off") !== null'), text)
  await open(text.match(/http:\S+/)[0])
  check('the box of the first page is as high as its code', await run('const c = document.querySelector(".pane.site .code"); return c.scrollHeight <= c.clientHeight + 1'), await run('const c = document.querySelector(".pane.site .code"); return c.scrollHeight + " in " + c.clientHeight'))
  await run('[...document.querySelectorAll("nav.menu a")].find((a) => a.textContent === "Try it").click()')
  await until('document.querySelector(".try textarea")'); await sleep(300)
  const program = async (code, button = 'run') => {
    await run(`const a = document.querySelector('.try textarea'); a.value = ${JSON.stringify(code)}; a.dispatchEvent(new Event('input', { bubbles: true })); await new Promise((r) => setTimeout(r, 100));
      ${button === 'run' ? `document.querySelector('.try .run').click()` : `[...document.querySelectorAll('.try button')].find((b) => b.textContent === 'Format').click()`}`)
    await sleep(200); await until('document.querySelector(".try .run").textContent === "Run"')
    return JSON.parse(await run('return JSON.stringify([document.querySelector(".try .answer pre").textContent, document.querySelector(".try .answer pre").className, document.querySelector(".try textarea").value])'))
  }
  let r = await program('print("Hello {1 + 1}")\nprint("سلام \\"x\\"")')
  check('a program', r[0] === 'Hello 2\nسلام "x"\n' && r[1] === '', r)
  r = await program('let a: int = "x"')
  check('a mistake', /^Error: [^]*in main\.an, line 1/.test(r[0]) && r[1] === 'bad', r)
  let start = Date.now(); r = await program('var a = 0\nwhile true { a = (a + 1) % 10 }\nprint(a)')
  check('a loop that never ends', r[0].includes('It was stopped after 10 seconds') && r[1] === 'bad' && Date.now() - start < 20000, r)
  r = await program('while true { print("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa") }')
  check('too much text', r[0].includes('because it wrote too much') && r[0].length < 21000, r[0].slice(-200))
  r = await program('for name in ["TRY_ASAAN", "ASAAN_LEARN", "PORT", "HOST"] { print(env("TRY_ASAAN") ?? "none") }')
  check('the program does not get the key', r[0] === 'none\n'.repeat(4), r)
  r = await program('let   a=1\nprint( a )', 'format')
  check('format', r[2] === 'let a = 1\nprint(a)\n', r)

  await open(site + '/guide/loops')
  // The field at the top: type, and press Enter.
  const press = async (key, code, text) => { for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key, windowsVirtualKeyCode: code, ...(type === 'keyDown' && text ? { text } : {}) }) }
  await press('/', 191, '/'); await sleep(100)
  check('the key / goes to the field at the top', await run('return document.activeElement.matches(".seek input") && document.activeElement.value === ""'), await run('return document.activeElement.outerHTML.slice(0, 200)'))
  await send('Input.insertText', { text: 'maps' }); await press('Enter', 13, '\r')
  await until('document.querySelector(".hit a")', 8000); await sleep(300)
  const both = () => run('return location.search + " " + document.querySelector(".look input")?.value + " " + document.querySelector(".seek input").value')
  check('Enter at the top finds', await both() === '?q=maps maps maps', await both())
  await run('const t = document.querySelector(".seek input"); t.focus(); t.select()'); await send('Input.insertText', { text: 'sets' }); await sleep(900)
  check('typing at the top changes the page', await both() === '?q=sets sets sets' && await run('return document.activeElement.matches(".seek input")'), await both())
  await run('history.back()'); await until('location.pathname === "/guide/loops"', 5000); await sleep(600)
  check('the field is empty on other pages', await run('return document.querySelector(".seek input").value') === '', '')
  await run('document.querySelector(".find").click()'); await until('document.querySelector(".look input")'); await sleep(400)
  check('the search has the focus', await run('return document.activeElement === document.querySelector(".look input")'), await run('return document.activeElement?.outerHTML.slice(0, 100)'))
  await send('Input.insertText', { text: 'loops' })
  await until('document.querySelector(".hit a")')
  check('the word is in the address', await run('return location.pathname + location.search') === '/search?q=loops', await run('return location.href'))
  await run('document.querySelector(".hit a").click()'); await until('location.pathname !== "/search"'); await sleep(400)
  await run('history.back()'); await until('document.querySelector(".look input")', 5000); await sleep(800)
  check('Back finds the word again', await run('return document.querySelector(".look input")?.value + " " + (document.querySelectorAll(".hit a").length > 0)') === 'loops true', await run('return location.href + " " + document.querySelector(".look input")?.value'))
  const back = async () => { await run('history.back()'); await sleep(900) }
  await back()
  check('and Back again leaves the search', await run('return location.pathname') === '/guide/loops', await run('return location.href'))

  // Copy, also on http with an address that is not localhost: there the browser gives no navigator.clipboard.
  for (const [address, has] of [[site, true], [`http://asaan.test:${port}`, false]]) {
    await open(address + '/guide/loops')
    check('the clipboard on ' + address, await run('return !!navigator.clipboard') === has)
    await run(`window.wrong = []; addEventListener('unhandledrejection', (e) => wrong.push(String(e.reason))); document.addEventListener('copy', () => { window.copied = document.activeElement.value })
      if (navigator.clipboard) navigator.clipboard.writeText = async (t) => { window.copied = t }`)
    const [x, y] = JSON.parse(await run('const b = document.querySelector("article .copy"); b.scrollIntoView({ block: "center", behavior: "instant" }); await new Promise((r) => setTimeout(r, 200)); const r = b.getBoundingClientRect(); return JSON.stringify([r.x + r.width / 2, r.y + r.height / 2])'))
    for (const type of ['mousePressed', 'mouseReleased']) await send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 })
    await sleep(300)
    const r = JSON.parse(await run('const b = document.querySelector("article .copy"); return JSON.stringify([b.textContent, window.copied === b.closest(".box").querySelector("pre").textContent, wrong, document.querySelectorAll(".copying").length])'))
    check('Copy on ' + address, JSON.stringify(r) === '["Copied",true,[],0]', r)
  }
} catch (e) { bad++; console.log('FAIL learn-browser:', e, text) }
for (const p of [server, edge]) win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
console.log(`learn-browser: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
