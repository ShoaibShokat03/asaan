// The same websites in a real browser: node browser.mjs debug-port app counter notes styled layout shop website pasted
const [port, APP, COUNTER, NOTES, STYLED, LAYOUT, SHOP, WEBSITE, PASTED] = process.argv.slice(2), sleep = (ms) => new Promise((done) => setTimeout(done, ms))
let target
for (let i = 0; i < 100 && !target; i++) { target = (await fetch(`http://127.0.0.1:${port}/json`).then((r) => r.json()).catch(() => [])).find((t) => t.type === "page"); await sleep(100) }
if (!target) { console.log("FAIL browser: it did not start"); process.exit(1) }
const ws = new WebSocket(target.webSocketDebuggerUrl), waiting = new Map(), problems = []
let id = 0, bad = 0
await new Promise((done) => { ws.onopen = done })
ws.onmessage = (m) => {
  m = JSON.parse(m.data)
  // The test page shows pictures at addresses that do not exist, and Chrome asks for an icon.
  if (m.method === "Log.entryAdded" && m.params.entry.level === "error" && !/404 .*\/(favicon\.ico|Milk|[^/.]*)$/.test(m.params.entry.text.match(/404/) + " " + m.params.entry.url)) problems.push(m.params.entry.text + " " + m.params.entry.url)
  if (m.method === "Runtime.exceptionThrown") problems.push(JSON.stringify(m.params.exceptionDetails))
  if (m.method === "Runtime.consoleAPICalled" && ["warning", "error"].includes(m.params.type)) problems.push(m.params.args.map((a) => a.value ?? a.description).join(" ")) // such as: drawn again
  waiting.get(m.id)?.(m.result)
}
const send = (method, params = {}) => new Promise((done) => { waiting.set(++id, done); ws.send(JSON.stringify({ id, method, params })) })
const page = async (expression) => (await send("Runtime.evaluate", { expression }))?.result?.value
const check = async (name, expression, want) => {
  let got
  for (let i = 0; i < 50; i++) { got = await page(expression); if (got === want) return console.log(`ok   browser: ${name}`); await sleep(100) }
  bad++
  console.log(`FAIL browser: ${name}\nwant ${want}\ngot  ${got}\n${(await page("document.body.outerHTML"))?.slice(0, 1500)}`)
}
const open = async (url) => { await send("Page.navigate", { url }); await check(`open ${url.replace(/.*:\d+/, "")}`, "document.readyState + location.href", "complete" + url); await sleep(300) }
const at = (find) => `[...document.querySelectorAll("${find.split("|")[0]}")].find((e) => e.textContent.includes("${find.split("|")[1] ?? ""}"))`
const click = async (find) => {
  const place = await page(`(() => { const e = ${at(find)}; e.scrollIntoView({ block: "center", behavior: "instant" }); const r = e.getBoundingClientRect(); return JSON.stringify({ x: r.x + r.width / 2, y: r.y + r.height / 2 }) })()`)
  for (const type of ["mousePressed", "mouseReleased"]) await send("Input.dispatchMouseEvent", { type, ...JSON.parse(place), button: "left", clickCount: 1 })
}
const write = async (find, text) => { await page(`${at(find)}.focus()`); await send("Input.insertText", { text }) }
const key = async (k, code) => { for (const type of ["keyDown", "keyUp"]) await send("Input.dispatchKeyEvent", { type, key: k, code: k, windowsVirtualKeyCode: code, ...(k === "Enter" && type === "keyDown" ? { text: "\r" } : {}) }) }
const text = "document.getElementById('an').innerText.replace(/\\s+/g, ' ').trim()"
for (const part of ["Page", "Runtime", "Log"]) await send(part + ".enable")

await open(COUNTER + "/")
for (let i = 0; i < 11; i++) await click("button|Add")
await check("eleven clicks", text, "Count: 11 Double: 22 Add Reset That is a lot!")
await click("button|Reset")
await check("reset", text, "Count: 0 Double: 0 Add Reset")

await open(APP + "/parts")
await click("button|More")
await check("every part after a change", "document.querySelector('textarea').value + document.querySelector('select').value + document.querySelectorAll('input[type=radio]:checked:not(.an-tab)').length", "MilkMilk1")
await open(APP + "/todo")
await write("input", "milk")
await key("Enter", 13)
await check("Enter sends the form", "document.querySelector('input').value + document.title", "To do (1)")
await click("input[type=checkbox]")
await check("a tick", "document.title", "To do (0)")
await open(APP + "/notes")
await click("a|Values")
await check("a link without loading again", "location.pathname + location.search + document.title", "/values?n=2Values")
await page("history.back()")
await check("back", "location.pathname + document.title", "/notesNotes")

await open(LAYOUT + "/one")
await page("window.same = true")
await click("a|Two")
await check("a layout", "document.title + document.querySelector('header').innerText + window.same", "Two - ShopYou are at /two Twotrue")

await open(STYLED + "/")
await write("input", "milk")
await click("button|Add")
await check("css of the page", "getComputedStyle(document.querySelector('.note')).fontStyle", "italic")
await check("one left", "document.getElementById('an').innerText.includes('1 left')", true)

await send("Page.navigate", { url: NOTES + "/" })
await check("signed out", "document.readyState + location.pathname", "complete/login")
await sleep(300)
await write("input[type=email]", `b${Date.now()}@example.com`)
await write("input[type=password]", "correct horse 9 battery")
await click("button|Create account")
await check("signed in", "location.pathname + document.getElementById('an').innerText.includes('Notes for b')", "/true")
await write("input", "my <b>note</b>")
await click("button|Save")
await check("a note", "document.getElementById('an').innerText.includes('my <b>note</b>') + document.querySelector('input').value", "true")
await click("button|Delete")
await check("deleted", "document.getElementById('an').innerText.includes('my <b>')", false)
await click("button|Sign out")
await check("signed out again", "location.pathname", "/login")

await open(SHOP + "/")
await check("the shop has its look", "getComputedStyle(document.querySelector('.an-button.an-main')).backgroundColor !== getComputedStyle(document.body).backgroundColor && document.documentElement.scrollWidth <= innerWidth", true)
await open(WEBSITE + "/")
await click(".card button|Buy")
await check("own HTML, CSS and JavaScript", "/1 of \\d+ kinds/.test(document.querySelector('.card button').textContent)", true)
await open(PASTED + "/about")
for (let i = 0; i < 3; i++) await click("button|Add")
await check("a pasted counter", "document.getElementById('n').textContent", "Count: 3")

await sleep(300)
if (problems.length) bad++, console.log("FAIL browser: problems in the console\n" + problems.join("\n"))
process.exit(bad ? 1 : 0)
