// asaan dev: a save changes the open page without loading it, and what was typed stays.
//   node tests/live/hot.mjs            The real browser is the one in ASAAN_TEST_BROWSER. Without it, only a part is tested.
import { spawn } from 'child_process'; import fs from 'fs'; import path from 'path'
const root = path.resolve(import.meta.dirname, '..', '..'), work = path.join(root, 'build', 'hot-test'), file = path.join(work, 'main.an'), sleep = ms => new Promise(r => setTimeout(r, ms))
fs.rmSync(work, { recursive: true, force: true }); fs.mkdirSync(path.join(work, 'public'), { recursive: true })
let bad = 0, count = 0
const check = (name, ok, got) => { count++; if (!ok) { bad++; console.log(`FAIL hot: ${name}\n   ${JSON.stringify(got)?.slice(0, 900)}`); if (bad > 2) end() } }
let code = `class Note {
  id: int
  text: string
}
state clicks = 0
fn many(): [Note] { return [Note(1, "milk"), Note(2, "bread")] }
view Row(note: Note) {
  state opened = false
  box {
    text(opened ? "{note.text} is opened" : note.text)
    button("Open {note.text}", onClick: () => { opened = true })
  }
}
page "/" () allow public {
  state name = "Ali"
  state notes = many()
  state open = false
  title("Hot")
  heading("Hello {name}")
  input("Name", bind: name)
  if open { text("It is open") }
  button("Add {clicks}", onClick: () => { clicks = clicks + 1
    open = true })
  button("More", onClick: () => { notes = [...notes, Note(3, "tea")] })
  for note in notes { Row(note) }
  link("Plain", to: "/plain")
  link("Second", to: "/second")
}
page "/second" () allow public {
  state n = 5
  title("Second")
  text("Second {n} {clicks}")
}
page "/plain" () allow public {
  title("Plain")
  stylesheet("/own.css")
  heading("Plain page")
  form(to: "/plain") {
    input("City", name: "city")
    textarea("Text", name: "words")
    checkbox(label: "Agree", name: "agree")
  }
  for i in 1..60 { text("Line {i}") }
}
page "/script" () allow public {
  title("Script")
  heading("With a script")
  script("/own.js")
}
`
const save = (...changes) => { for (let i = 0; i < changes.length; i += 2) { if (!code.includes(changes[i])) throw new Error('not in the code: ' + changes[i]); code = code.replaceAll(changes[i], changes[i + 1]) } fs.writeFileSync(file, code) }
save(); fs.writeFileSync(path.join(work, 'public', 'own.js'), 'window.own = 1\n'); fs.writeFileSync(path.join(work, 'public', 'own.css'), 'body { opacity: 0.9 }\n')
const port = 21000 + Math.floor(Math.random() * 15000), site = `http://localhost:${port}`
const dev = spawn(path.join(root, 'build', 'asaan.exe'), ['dev', 'main.an'], { cwd: work, env: { ...process.env, PORT: port } })
let out = ''; dev.stdout.on('data', d => { out += d }); dev.stderr.on('data', d => { out += d })
let browser, ws
const end = () => { try { ws?.close() } catch { } ; browser?.kill(); dev.kill(); console.log(`hot: ${count} checks, ${bad} failed`); process.exit(bad ? 1 : 0) }
for (let i = 0; i < 600 && !/ready/.test(out); i++) { if (dev.exitCode !== null) break; await sleep(100) }
if (!/ready/.test(out)) { check('dev starts', false, out); end() }

const home = (await (await fetch(site)).text()).match(/\/_an\/[0-9a-f]+\//)[0], get = async f => (await fetch(site + home + f)).text()
check('dev has the design', (await get('style.css')).length > 1000); check('dev has the script of the pages', (await get('browser.js')).length > 10000)
if (!process.env.ASAAN_TEST_BROWSER) { console.log('skip  hot reload in a browser: ASAAN_TEST_BROWSER is not set'); end() }

const debug = port + 1
browser = spawn(process.env.ASAAN_TEST_BROWSER, ['--headless', '--disable-gpu', '--no-first-run', `--remote-debugging-port=${debug}`, `--user-data-dir=${path.join(work, 'browser')}`, site + '/'])
let target
for (let i = 0; i < 200 && !target; i++) { target = (await fetch(`http://127.0.0.1:${debug}/json`).then(r => r.json()).catch(() => [])).find(t => t.type === 'page' && t.url.includes('localhost')); await sleep(100) }
if (!target) { check('the browser starts', false); end() }
ws = new WebSocket(target.webSocketDebuggerUrl); await new Promise(r => { ws.onopen = r })
const waiting = new Map(), problems = []; let id = 0
ws.onmessage = m => { m = JSON.parse(m.data); if (m.method === 'Runtime.exceptionThrown') problems.push(m.params.exceptionDetails.exception?.description); if (m.method === 'Runtime.consoleAPICalled' && m.params.type === 'warning') problems.push(m.params.args.map(a => a.value ?? a.description).join(' ')); waiting.get(m.id)?.(m.result) }
const send = (method, params = {}) => new Promise(r => { waiting.set(++id, r); ws.send(JSON.stringify({ id, method, params })) })
const page = async expression => (await send('Runtime.evaluate', { expression, awaitPromise: true, returnByValue: true }))?.result?.value
const until = async (name, expression, want = true) => { let got; for (let i = 0; i < 120; i++) { got = await page(expression); if (JSON.stringify(got) === JSON.stringify(want)) return check(name, true); await sleep(50) } check(name, false, { want, got, dev: out.slice(-300) }) }
const press = text => page(`[...document.querySelectorAll("button,a")].find(e => e.textContent.trim().startsWith(${JSON.stringify(text)})).click()`)
const write = async text => { await page('(() => { const i = document.querySelector("input"); i.focus(); i.select() })()'); await send('Input.insertText', { text }) }
const all = '(document.getElementById("an") ?? document.body).innerText.replace(/\\s+/g, " ").trim()'
await send('Runtime.enable')

await until('the first page', all, 'Hello Ali Name Add 0 More milk Open milk bread Open bread Plain Second')
await until('its script', '!!window.asaanPage'); await sleep(200)
await press('Add'); await press('More'); await until('three rows', 'document.querySelectorAll("button").length', 5)
await press('Open bread'); await write('Sara Khan')
await page('window.stays = 1; document.querySelector("input").setSelectionRange(4, 4)')
save('It is open', 'It is OPEN')
await until('a live page changes, and its state stays', all, 'Hello Sara Khan Name It is OPEN Add 1 More milk Open milk bread is opened Open bread tea Open tea Plain Second')
await until('the typed text, the focus and the place in the text stay', '(() => { const i = document.querySelector("input"); return [window.stays, i.value, document.activeElement === i, i.selectionStart] })()', [1, 'Sara Khan', true, 4])
await send('Input.insertText', { text: 'h' })
await until('it still works', all + '.slice(0, 16)', 'Hello Sarah Khan')
save('heading("Hello {name}")', 'heading("Welcome {name}")')
await until('a second save', `[window.stays, ${all}.slice(0, 48)]`, [1, 'Welcome Sarah Khan Name It is OPEN Add 1 More mi'])
await press('Add'); await until('one click counts once', all + '.includes("Add 2 ")')
save('state clicks = 0', 'state clicks = 50')
await until('another first value starts again, the others stay', `[window.stays, ${all}.slice(0, 43)]`, [1, 'Welcome Sarah Khan Name It is OPEN Add 50 M'])
save('state open = false', 'state open = 0', 'open = true })', 'open = 7 })', 'if open {', 'if open > 5 {')
await until('another type starts again', `[window.stays, ${all}.slice(0, 33)]`, [1, 'Welcome Sarah Khan Name Add 50 Mo'])
save('Note(1, "milk")', 'Note(1, "cream")')
await until('new data of the server', `[window.stays, ${all}.includes("cream"), ${all}.includes("tea")]`, [1, true, false])

await press('Second'); await until('a link after a save does not load the page', `[location.pathname, window.stays, history.length, ${all}]`, ['/second', 1, 2, 'Second 5 50'])
await page('history.back()'); await until('back', `[location.pathname, ${all}.slice(0, 7)]`, ['/', 'Welcome'])
await press('Plain'); await until('the plain page', 'location.pathname + document.title', '/plainPlain')
await send('Page.enable'); await send('Page.reload'); await sleep(500)
await page('window.stays = 2; document.querySelector("[name=city]").value = "Multan"; document.querySelector("textarea").value = "long text"; document.querySelector("[name=agree]").click(); document.querySelector("textarea").focus(); document.querySelector("textarea").setSelectionRange(3, 3); window.scrollTo(0, 500)')
const plain = '(() => { const f = n => document.querySelector(`[name=${n}]`); return [window.stays, document.querySelector("h1").innerText, f("city").value, f("words").value, f("agree").checked, document.activeElement.name, document.activeElement.selectionStart, window.scrollY] })()'
save('heading("Plain page")', 'heading("Plain page 2")\n  text("A new line")', 'Line {i}', 'Row {i}')
await until('a page without state', plain, [2, 'Plain page 2', 'Multan', 'long text', true, 'words', 3, 500])
const see = 'getComputedStyle(document.body).opacity'
await until('a style of the folder public', see, '0.9')
fs.writeFileSync(path.join(work, 'public', 'own.css'), 'body { opacity: 0.5 }\n')
await until('its new version', `[window.stays, ${see}]`, [2, '0.5'])
save('heading("Plain page 2")', 'heading("Plain page 2"')
await until('a mistake is shown', '/no matching/.test(document.getElementById("asaan-mistake")?.textContent)')
save('heading("Plain page 2"', 'heading("Plain page 3")')
await until('and goes away', '[!!document.getElementById("asaan-mistake")].concat(' + plain + ')', [false, 2, 'Plain page 3', 'Multan', 'long text', true, 'words', 3, 500])
await send('Page.navigate', { url: site + '/script' }); await until('a page with a script', 'document.title + window.own', 'Script1')
await page('window.stays = 3'); save('With a script', 'With its script')
await until('it loads again', '[document.querySelector("h1")?.innerText, window.stays ?? 0, window.own]', ['With its script', 0, 1])
check('no problems in the browser', !problems.length, problems)
end()
