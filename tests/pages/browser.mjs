// Clicks in a real browser: node browser.mjs debug-port site
const [port, site] = process.argv.slice(2), sleep = ms => new Promise(done => setTimeout(done, ms))
let target
for (let i = 0; i < 100 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port}/json`).then(r => r.json()).catch(() => [])).find(t => t.type === 'page'); await sleep(100) }
if (!target) { console.log('FAIL browser: it did not start'); process.exit(1) }
const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(), problems = []
let id = 0, bad = 0
await new Promise(done => { ws.onopen = done })
ws.onmessage = m => {
  m = JSON.parse(m.data)
  if (m.method === 'Log.entryAdded' && m.params.entry.level === 'error' && !m.params.entry.url?.endsWith('favicon.ico')) problems.push(m.params.entry.text)
  if (m.method === 'Runtime.exceptionThrown') problems.push(JSON.stringify(m.params.exceptionDetails))
  waiting.get(m.id)?.(m.result)
}
const send = (method, params = {}) => new Promise(done => { waiting.set(++id, done); ws.send(JSON.stringify({ id, method, params })) })
const page = async expression => (await send('Runtime.evaluate', { expression }))?.result?.value
const check = async (name, expression, want) => {
  let got
  for (let i = 0; i < 50; i++) { got = await page(expression); if (got === want) return console.log(`ok   browser: ${name}`); await sleep(100) }
  bad++; console.log(`FAIL browser: ${name}\nwant ${want}\ngot  ${got}\n${await page('document.documentElement.outerHTML')}`)
}
const open = async path => { await send('Page.navigate', { url: site + path }); await check(`open ${path}`, 'document.readyState + location.pathname', 'complete' + path.split('?')[0]) }
for (const part of ['Page', 'Runtime', 'Log']) await send(part + '.enable')

await open('/about')
const at = await page('(() => { const r = document.getElementById("add").getBoundingClientRect(); return JSON.stringify({ x: r.x + r.width / 2, y: r.y + r.height / 2 }) })()')
for (let i = 0; i < 3; i++) for (const type of ['mousePressed', 'mouseReleased']) await send('Input.dispatchMouseEvent', { type, ...JSON.parse(at), button: 'left', clickCount: 1 })
await check('three clicks', 'document.getElementById("n").textContent', 'Count: 3')

await open('/all')
await check('a value in js', 'document.body.dataset.name', `"</script>'`)
await check('a value in css', 'getComputedStyle(document.querySelector("h1")).color', 'rgb(1, 2, 3)')
await check('<style>', 'getComputedStyle(document.getElementById("a")).color', 'rgb(9, 8, 7)')
await check('style="..."', '(s => s.color + s.fontFamily)(getComputedStyle(document.getElementById("b")))', 'rgb(4, 5, 6)Arial')
await check('\\{ in a script', 'document.body.dataset.old', 'yes')
await check('<script type="module">', 'document.body.dataset.module', '2,4')
await open('/all?color=red;}body{display:none&name=<img src=x onerror=alert(1)>')
await check('hostile js value', 'document.body.dataset.name', '<img src=x onerror=alert(1)>')
await check('hostile css value', 'getComputedStyle(document.body).display', 'block')
await sleep(300)
if (problems.length) bad++, console.log('FAIL browser: problems in the console\n' + problems.join('\n'))
process.exit(bad ? 1 : 0)
