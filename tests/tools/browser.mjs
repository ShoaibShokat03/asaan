// A page in a real browser reloads by itself and shows mistakes: node browser.mjs debug-port main.an
import fs from 'node:fs'
const [port, file] = process.argv.slice(2), sleep = ms => new Promise(done => setTimeout(done, ms))
let target
for (let i = 0; i < 100 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port}/json`).then(r => r.json()).catch(() => [])).find(t => t.type === 'page' && t.url.includes('localhost')); await sleep(100) }
if (!target) { console.log('FAIL browser: it did not start'); process.exit(1) }
const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map()
let id = 0, bad = 0
await new Promise(done => { ws.onopen = done })
ws.onmessage = m => { m = JSON.parse(m.data); waiting.get(m.id)?.(m.result?.result?.value) }
const page = expression => new Promise(done => { waiting.set(++id, done); ws.send(JSON.stringify({ id, method: 'Runtime.evaluate', params: { expression } })) })
const wait = async (name, expression) => {
  for (let i = 0; i < 300; i++) { if (await page(expression)) return console.log(`ok   browser: ${name}`); await sleep(100) }
  bad++; console.log(`FAIL browser: ${name}\n${await page('document.documentElement.outerHTML')}`)
}
const text = fs.readFileSync(file, 'utf8')
await wait('the page', 'document.querySelector("h1")?.textContent === "Two second yes"')
fs.writeFileSync(file, text.replace('Two', 'Three'))
await wait('reloads after a save', 'document.querySelector("h1")?.textContent === "Three second yes"')
fs.writeFileSync(file, text.replace('word()}', '<b>}'))
await wait('shows the mistake', '/line 2[^]*<b>/.test(document.getElementById("asaan-mistake")?.textContent)')
await page('window.stays = 1')
fs.writeFileSync(file, text)
await wait('comes back when it is fixed', '!document.getElementById("asaan-mistake") && document.querySelector("h1")?.textContent === "Two second yes"')
await sleep(1500)
await page('window.stays = 2')
await sleep(1500)
await wait('does not reload without a change', 'window.stays === 2')
process.exit(bad ? 1 : 0)
