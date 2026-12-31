// asaan/editor and asaan/qr in a real browser: node tests/ready-libraries/browser.mjs [compiler]   (needs Edge or Chrome, or ASAAN_TEST_BROWSER)
import fs from 'node:fs'
import path from 'node:path'
import { spawn, spawnSync } from 'node:child_process'
import { maker, bytesOf } from './make-qr.mjs'
const win = process.platform === 'win32', dir = process.cwd() + '/build/ready-libraries', port = 40000 + Math.floor(Math.random() * 3000), site = `http://localhost:${port}`
const compiler = path.resolve(process.argv[2] ?? (win ? 'build/asaan.exe' : 'build/asaan'))
const browser = [process.env.ASAAN_TEST_BROWSER, 'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe', 'C:/Program Files/Google/Chrome/Application/chrome.exe', '/usr/bin/google-chrome'].find((p) => p && fs.existsSync(p))
if (!browser) { console.log('ready-libraries: not tested, there is no browser'); process.exit(0) }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir, { recursive: true })
fs.copyFileSync('tests/ready-libraries/site.an', dir + '/site.an')
const made = spawnSync(compiler, ['build', dir + '/site.an', '-o', dir + '/site.exe'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL ready-libraries: build', made.stdout, made.stderr); process.exit(1) }
{ // the film of the camera: first nothing, then a code
  const w = 640, h = 480, code = maker(bytesOf('https://asaan.dev/table/5', 3), 3, 'M', 2), size = 9, left = Math.floor((w - code.length * size) / 2), top = Math.floor((h - code.length * size) / 2)
  const light = Buffer.alloc(w * h, 200), dark = Buffer.from(light), color = Buffer.alloc(w * h / 2, 128)
  code.forEach((row, y) => row.forEach((d, x) => { if (d) for (let k = 0; k < size; k++) dark.fill(40, (top + y * size + k) * w + left + x * size, (top + y * size + k) * w + left + x * size + size) }))
  fs.writeFileSync(dir + '/camera.y4m', Buffer.concat([Buffer.from(`YUV4MPEG2 W${w} H${h} F10:1 Ip A1:1 C420\n`), ...[light, light, light, dark, dark, dark, dark, dark].flatMap(f => [Buffer.from('FRAME\n'), f, color])]))
}
const log = fs.openSync(dir + '/log.txt', 'a'), server = spawn(dir + '/site.exe', [], { cwd: dir, env: { ...process.env, PORT: port }, stdio: ['ignore', log, log] })
for (let i = 0; i < 100; i++) { if (await fetch(site).then((a) => a.ok, () => false)) break; await sleep(100) }
const stop = (p) => win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]) : p.kill()
let good = 0, bad = 0
const equal = (name, got, want) => { if (JSON.stringify(got) === JSON.stringify(want)) return good++; bad++; console.log(`FAIL ready-libraries: ${name}\n  is:     ${JSON.stringify(got)}\n  wanted: ${JSON.stringify(want)}`) }
const edge = spawn(browser, ['--headless', '--use-fake-device-for-media-stream', '--use-fake-ui-for-media-stream', '--use-file-for-fake-video-capture=' + dir + '/camera.y4m', '--disable-gpu', '--no-first-run', '--remote-debugging-port=' + (port + 3000), '--user-data-dir=' + dir + '/profile', 'about:blank'], { stdio: 'ignore' })
try {
  let target
  for (let i = 0; i < 300 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port + 3000}/json`).then((r) => r.json()).catch(() => [])).find((t) => t.type === 'page'); await sleep(100) }
  const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(), problems = []
  let id = 0
  await new Promise((r) => (ws.onopen = r))
  ws.onmessage = (m) => { m = JSON.parse(m.data); if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description); if (m.method === 'Log.entryAdded' && /Content Security/.test(m.params.entry.text)) problems.push(m.params.entry.text); waiting.get(m.id)?.(m.result) }
  const send = (method, params = {}) => new Promise((r) => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
  const run = async (work, ...inputs) => { const all = (await send('Runtime.evaluate', { expression: `(${work})(...${JSON.stringify(inputs)})`, awaitPromise: true, userGesture: true, returnByValue: true })); if (all.exceptionDetails) throw new Error(all.exceptionDetails.exception?.description); return all.result.value }
  const until = async (work, ms = 6000) => { for (const end = Date.now() + ms; Date.now() < end; await sleep(80)) if (await run(work).catch(() => false)) return true; return false }
  await send('Page.enable'); await send('Runtime.enable'); await send('Log.enable')
  const key = async (key, code, modifiers = 0) => { for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key, code: key.length > 1 ? key : 'Key' + key.toUpperCase(), windowsVirtualKeyCode: code, modifiers, ...(key === 'Enter' && type === 'keyDown' ? { text: '\r' } : {}) }) }
  const type = (text) => send('Input.insertText', { text })
  const press = (name) => run((n) => { const b = document.querySelector(`[aria-label="${n}"]`); b.dispatchEvent(new MouseEvent('mousedown', { bubbles: true, cancelable: true })); b.click() }, name)
  const markdown = () => run(() => document.querySelector('textarea').value)
  const pick = (text) => run((t) => { const page = document.querySelector('[role=textbox]'), walk = document.createTreeWalker(page, 4); for (let n; (n = walk.nextNode());) { const i = n.data.indexOf(t); if (i >= 0) { page.focus(); getSelection().setBaseAndExtent(n, i, n, i + t.length); return true } } return false }, text)
  const end = () => run(() => { const page = document.querySelector('[role=textbox]'); page.focus(); getSelection().selectAllChildren(page); getSelection().collapseToEnd() })

  // Without JavaScript there is a normal field
  const plain = await fetch(site).then((r) => r.text())
  equal('without JavaScript', /<textarea[^>]*name="body"[^>]*>\s*Hello \*\*you\*\*<\/textarea>/.test(plain), true)

  await send('Page.navigate', { url: site }); equal('it starts', await until(() => document.querySelector('[role=textbox] b')), true)
  equal('what it shows', await run(() => [document.querySelector('[role=textbox]').innerHTML, getComputedStyle(document.querySelector('textarea')).display, document.querySelectorAll('[role=toolbar] button').length]), ['<p>Hello <b>you</b></p>', 'none', 10])

  // There and back: the text stays the same
  const file = await run(() => performance.getEntriesByType('resource').map((r) => r.name).find((n) => /js1\.js/.test(n))), same = [
    'Hello **you** and *me*, ~~old~~ `a*b`', '# One\n\n## Two\n\nText', '- one\n- two\n  - inside\n  - more\n- three', '3. three\n4. four\n   - x', '1. a\n   1. b\n      - c\n2. d', '> said\n>\n> again', '```js\nlet a = "<b>"\n\n  b\n```', '---', 'a [link](https://asaan.dev/x_y?a=1&b=2) b',
    'first\\\nsecond', '| a | b |\n|---|---|\n| 1 | **2** |', '![A cat](/cat.png)', '- [x] done\n- [ ] not', 'snake_case_name 2 \\* 3 \\_x\\_ 100%', '\\# no heading', '1\\. no list', '\\- no list', '\\> no quote', '**bold *both* bold**', '*it **both** it*', 'سلام **دنیا** 🙂', '`` a`b ``', '<script>alert(1)</script> & <b>x</b>', 'C:\\\\temp \\[a\\](b)', '- a\n- **b** c\n\ntext\n\n1. x\n2. y'
  ]
  equal('there and back', await run(async (file, all) => { const m = await import(file), out = []; for (const t of all) { const d = document.createElement('div'); m.toElements(d, t); const back = m.toMarkdown(d); if (back !== t) out.push([t, back, d.innerHTML]) } return out }, file, same), [])
  // What the editor shows is what markdown.toHtml makes of it
  const strip = (h) => h.replace(/<(\/?)strong>/g, '<$1b>').replace(/<(\/?)em>/g, '<$1i>').replace(/<(\/?)del>/g, '<$1s>').replace(/ (id|class|rel|target)="[^"]*"/g, '').replace(/\s*\n\s*/g, '').replace(/<a[^>]*href="([^"]*)"[^>]*>/g, '<a href="$1">').replace(/<br ?\/?>/g, '<br>').replace(/^<div[^>]*>(.*)<\/div>$/, '$1')
  const other = []
  for (const t of same.filter((t) => !/^(\||!|```|- \[)/.test(t))) { const a = strip(await fetch(`${site}/html?text=${encodeURIComponent(t)}`).then((r) => r.text()).then((h) => h.match(/<main[^>]*>([\s\S]*)<\/main>/)[1])), b = strip(await run(async (file, t) => { const m = await import(file), d = document.createElement('div'); m.toElements(d, t); return d.innerHTML }, file, t)); if (a !== b) other.push([t, a, b]) }
  equal('the same as markdown.toHtml', other, [])
  const pasted = '<html><body><!--StartFragment--><h2 onclick="alert(1)">Head</h2><p style="color:red">A <span style="font-weight:700">bold </span>word<img src=x onerror="window.hacked=1"><script>window.hacked=1</script> <a href="javascript:alert(1)">bad</a> <a href="https://a.b/c d">good</a></p><ul><li><p>x</p></li><li>y<ol><li>z</li></ol></li></ul><table><tr><td>1</td><td>2</td></tr></table><svg onload="window.hacked=1"></svg><!--EndFragment--></body></html>'
  await end()
  await run((h) => { const d = new DataTransfer(); d.setData('text/html', h); d.setData('text/plain', 'no'); document.querySelector('[role=textbox]').dispatchEvent(new ClipboardEvent('paste', { clipboardData: d, bubbles: true, cancelable: true })) }, pasted)
  await sleep(200)
  const after = await markdown()
  equal('pasted', [after.includes('Hello **you**'), after.includes('**bold** word'), after.includes('[good](https://a.b/c%20d)'), after.includes('- x\n- y\n  1. z'), after.includes('1 – 2'), /javascript|hacked|onerror/.test(after), await run(() => [window.hacked ?? 0, document.querySelectorAll('[role=textbox] img, [role=textbox] script, [role=textbox] svg, [role=textbox] [onclick]').length])], [true, true, true, true, true, false, [0, 0]])

  // Typing and the buttons
  await send('Page.navigate', { url: site }); await until(() => document.querySelector('[role=textbox] b'))
  await end(); await type(' and tea'); equal('typing', await markdown(), 'Hello **you and tea**')
  await key('Enter', 13); await press('Bold'); await type('second line'); equal('a new line', await markdown(), 'Hello **you and tea**\n\nsecond line')
  await pick('second'); await press('Italic'); equal('italic', await markdown(), 'Hello **you and tea**\n\n*second* line')
  await press('Italic'); await press('Heading'); equal('a heading', await markdown(), 'Hello **you and tea**\n\n## second line')
  equal('the button shows it', await run(() => document.querySelector('[aria-label=Heading]').getAttribute('aria-pressed')), 'true')
  await press('Heading'); await press('List'); equal('a list', await markdown(), 'Hello **you and tea**\n\n- second line')
  await end(); await key('Enter', 13); await type('third'); equal('the next one', await markdown(), 'Hello **you and tea**\n\n- second line\n- third')
  await pick('third'); await press('Link'); await sleep(50); await type('asaan.dev'); await key('Enter', 13); equal('a link', await markdown(), 'Hello **you and tea**\n\n- second line\n- [third](https://asaan.dev)')
  await pick('Hello'); await press('Link'); await sleep(50); await type('javascript:alert(1)'); await key('Enter', 13); equal('no bad link', (await markdown()).startsWith('Hello **'), true)
  await pick('line'); await press('Code'); equal('code', (await markdown()).includes('- second `line`'), true)
  await key('z', 90, 2); await sleep(50); equal('back with Ctrl+Z', (await markdown()).includes('- second line'), true)
  await pick('Hello'); await press('Quote'); equal('a quote', (await markdown()).startsWith('> Hello **you and tea**'), true)
  await press('Quote'); equal('no quote', (await markdown()).startsWith('Hello **you and tea**'), true)
  await run(() => { document.querySelector('[name=title]').value = 'T'; [...document.querySelectorAll('button')].find((b) => b.textContent === 'Save').click() }); await sleep(500)
  equal('the form', fs.readFileSync(dir + '/log.txt', 'utf8').replace(/\r/g, '').includes('SAVED T: Hello **you and tea**\n\n- second line\n- [third](https://asaan.dev)'), true)
  const sent = () => fs.readFileSync(dir + '/log.txt', 'utf8').split('SAVED').length
  await send('Page.navigate', { url: site }); await until(() => document.querySelector('[role=textbox] b')); const before = sent()
  await run(() => { const p = document.querySelector('[role=textbox]'); p.focus(); getSelection().selectAllChildren(p) }); await key('Delete', 46)
  await run(() => { document.querySelector('[name=title]').value = 'T'; [...document.querySelectorAll('button')].find((b) => b.textContent === 'Save').click() }); await sleep(300)
  equal('it is needed', [await markdown(), sent() === before, await run(() => document.activeElement.getAttribute('role'))], ['', true, 'textbox'])

  // With a state
  await send('Page.navigate', { url: site + '/state' }); await until(() => document.querySelector('[role=textbox] p'))
  await end(); await type('bc'); await type('d'); await sleep(200)
  const texts = () => run(() => [...document.querySelectorAll('#an p')].map((p) => p.textContent).filter((t) => /^(now|got):/.test(t))[0])
  equal('a state', [await texts(), await run(() => [document.querySelector('[role=textbox]').textContent, getSelection().anchorOffset, getComputedStyle(document.querySelector('textarea')).display])], ['now: abcd', ['abcd', 4, 'none']])
  await run(() => [...document.querySelectorAll('button')].find((b) => b.textContent === 'Other').click()); await sleep(200)
  equal('a new text from the program', await run(() => document.querySelector('[role=textbox]').innerHTML), '<h2>New</h2>')

  // The camera
  await send('Page.navigate', { url: site + '/scan' })
  equal('the camera reads', [await until(() => [...document.querySelectorAll('#an p')].some((p) => p.textContent === 'got: https://asaan.dev/table/5'), 12000), await run(() => !!document.querySelector('video').srcObject)], [true, true])
  await run(() => { window.track = document.querySelector('video').srcObject.getTracks()[0]; [...document.querySelectorAll('a')].find((a) => a.textContent === 'Away').click() })
  equal('the camera goes off', await until(() => !document.querySelector('video') && window.track.readyState === 'ended'), true)
  await send('Page.addScriptToEvaluateOnNewDocument', { source: 'navigator.mediaDevices.getUserMedia = async () => { throw new Error("no") }' })
  await send('Page.navigate', { url: site + '/scan' })
  equal('without a camera', await until(() => [...document.querySelectorAll('#an p')].some((p) => p.textContent.startsWith('The camera cannot be used'))), true)
  await run((code) => { const c = document.createElement('canvas'), k = 8; c.width = c.height = (code.length + 8) * k; const d = c.getContext('2d'); d.fillStyle = '#fff'; d.fillRect(0, 0, c.width, c.height); d.fillStyle = '#000'; code.forEach((r, y) => r.forEach((v, x) => { if (v) d.fillRect((x + 4) * k, (y + 4) * k, k, k) }))
    return new Promise((done) => c.toBlob((b) => { const t = new DataTransfer(); t.items.add(new File([b], 'a.png', { type: 'image/png' })); const f = document.querySelector('input[type=file]'); f.files = t.files; f.dispatchEvent(new Event('change')); done() })) }, maker(bytesOf('from a photo', 2), 2, 'M', 5))
  equal('from a photo', await until(() => [...document.querySelectorAll('#an p')].some((p) => p.textContent === 'got: from a photo')), true)
  equal('no mistakes in the page', problems, [])
} catch (e) { bad++; console.log('FAIL ready-libraries:', e) }
stop(edge); stop(server); fs.closeSync(log); await sleep(300)
if (!bad) try { fs.rmSync(dir, { recursive: true, force: true, maxRetries: 10, retryDelay: 200 }) } catch {}
console.log(`ready-libraries: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
