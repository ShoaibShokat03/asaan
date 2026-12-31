// Tests browser.js in node, with the fake page of dom.mjs. run.ps1 starts it:
//   node test.mjs <file with results of the C side> <address of app.an> <address of samples/08-counter.an>
//   <address of samples/10-notes-app.an> <samples/09> <layout.an>
import { readFileSync, mkdtempSync, writeFileSync, rmSync } from "node:fs"
import { tmpdir } from "node:os"
import { join } from "node:path"
import { pathToFileURL } from "node:url"
import { Page, log, write } from "./dom.mjs"

const here = new URL("./", import.meta.url)
const source = readFileSync(new URL("../../runtime/browser.js", here), "utf8")
const library = readFileSync(new URL("../../runtime/library.js", here), "utf8")
const [, , resultFile, SERVER, COUNTER, NOTES, STYLED, LAYOUT] = process.argv, realFetch = globalThis.fetch
const HOME = "/_an/test/", SITE = "http://127.0.0.1"
const work = mkdtempSync(join(tmpdir(), "asaan-screens-"))
let checks = 0, failed = 0, tests = 0, shown = 0
const check = (ok, what) => { checks++; if (!ok) { failed++; if (shown++ < 5) console.log("FAIL", what) } }
const brief = (x) => (typeof x === "object" ? String(x) : JSON.stringify(x))?.slice(0, 600)
const equal = (a, b, what) => check(Object.is(a, b), Object.is(a, b) || `${what}\n   is:     ${brief(a)}\n   wanted: ${brief(b)}`)
const wait = (ms = 0) => new Promise((done) => setTimeout(done, ms))

// ---------- Opening a page ----------

let copies = 0
const quiet = { warnings: [], errors: [] }
console.warn = (...a) => quiet.warnings.push(a.join(" "))
console.error = (...a) => quiet.errors.push(a.map(String).join(" "))

// The files as visitors get them: only what the program uses. {} for an app of this test.
const served = new Map()
async function servedFiles(home, app) {
  if (!served.has(home)) {
    const files = {}
    for (const server of [SERVER, COUNTER, NOTES, STYLED, LAYOUT]) {
      const get = async (name) => { const answer = await realFetch(server + home + name).catch(() => null); if (answer?.ok) files[name] = await answer.text() }
      await get("app.js")
      if (!files["app.js"]) continue
      await get("browser.js")
      await get("library.js")
      for (const n of /an\.apart\((.*)\)/.exec(files["app.js"])?.[1].split(", ") ?? []) await get(`page-${n}.js`)
      break
    }
    served.set(home, files)
  }
  const files = served.get(home)
  return files["app.js"] === app ? files : {}
}

async function open(html, app, path = "/", before) {
  const dir = join(work, String(++copies))
  const { mkdirSync } = await import("node:fs")
  mkdirSync(dir)
  const home = /"home":"([^"]+)"/.exec(html)?.[1] ?? HOME, own = home === HOME ? {} : await servedFiles(home, app)
  const code = (own["browser.js"] ?? source).replaceAll("import.meta.url", JSON.stringify(SITE + home + "browser.js")).replace("import(new URL(`page-${id}.js`, home).href)", "import(`./page-${id}.js`)")
  for (const [name, text] of Object.entries(own)) writeFileSync(join(dir, name), text)
  writeFileSync(join(dir, "browser.js"), code)
  if (!own["library.js"]) writeFileSync(join(dir, "library.js"), library)
  writeFileSync(join(dir, "app.js"), app)
  writeFileSync(join(dir, "package.json"), '{"type":"module"}')
  const page = new Page(html), events = {}
  const at = (href) => { const u = new URL(href, SITE); Object.assign(location, { href: u.href, pathname: u.pathname, search: u.search, hash: u.hash, origin: u.origin }) }
  const location = { assigned: null, reloaded: false, assign(href) { this.assigned = href }, reload() { this.reloaded = true } }
  at(path)
  const entries = [{ state: null, href: location.href }]
  let entry = 0
  const history = {
    get state() { return entries[entry].state },
    pushState(state, _, href) { entries.length = ++entry; entries.push({ state, href }); at(href) },
    replaceState(state, _, href) { entries[entry] = { state, href: href ?? entries[entry].href }; at(entries[entry].href) },
    go(n) { entry += n; at(entries[entry].href); events.popstate?.() },
    entries,
  }
  const window = { scrollY: 0, scrollTo(to) { this.scrollY = to.top }, addEventListener(name, f) { events[name] = f } }
  Object.assign(globalThis, { document: page, location, history, window, DOMParser: class { parseFromString(s) { return new Page(s) } } })
  before?.(page)
  log.changes = 0
  quiet.warnings.length = quiet.errors.length = 0
  await import(pathToFileURL(join(dir, "app.js")).href)
  const an = await import(pathToFileURL(join(dir, "browser.js")).href)
  const changed = log.changes, own_page = `./page-${JSON.parse(/id="an-data">([^]*?)<\/script>/.exec(html)?.[1] ?? "{}").page}.js`.slice(2)
  if (own[own_page]) await import(pathToFileURL(join(dir, own_page)).href) // a slow file is no mistake of the page
  await wait()
  return { page, root: page.getElementById("an"), an, location, history, window, changed }
}

const pageOf = (data, inside = "", title = "t") =>
  `<!DOCTYPE html><html><head><title>${title}</title><link rel="stylesheet" href="${HOME}style.css"></head><body><main id="an" tabindex="-1">${inside}</main>` +
  `<script type="application/json" id="an-data">${JSON.stringify({ page: 1, home: HOME, values: {}, ...data })}</script></body></html>`
const emptied = (html) => html.replace(/(<main id="an" tabindex="-1")[^]*<\/main>(?=\s*<script type="application\/json")/, "$1></main>")
const app = (name) => readFileSync(new URL(name, here), "utf8")
const inline = (body) => `import * as an from "./browser.js"\n${body}`

const test = async (name, run) => {
  tests++
  const before = failed
  shown = 0
  try { await run() } catch (e) { check(false, `${name}: ${e.stack}`) }
  console.log(failed === before ? "ok  " : "FAIL", name)
}

const lines = readFileSync(resultFile, "utf8").trim().split("\n").map((l) => JSON.parse(l))
const counts = {}
for (const [name] of lines) counts[name] = (counts[name] ?? 0) + 1

// ---------- The same results as the server ----------

const plain = (await open("<html><head><title></title></head><body></body></html>", inline(""))).an

await test("numbers are the same as on the server", () => {
  const BIG = BigInt(Number.MAX_SAFE_INTEGER)
  const attempt = (f) => { try { return f() } catch (e) { if (!(e instanceof plain.Stop)) throw e; return null } }
  const d = plain.parseDec
  const results = {
    int: (n) => (n === null || (BigInt(n) <= BIG && BigInt(n) >= -BIG) ? n : null), // the browser stops earlier
    same: (n) => n,
  }
  for (const [name, a, b, wanted] of lines) {
    let is, want = wanted
    if (/^(add|sub|mul|rest)Int$|^div$/.test(name)) { is = attempt(() => plain.show(plain[name](Number(a), Number(b)))); want = results.int(wanted) }
    else if (name === "intToDec") is = plain.show(plain.intToDec(Number(a)))
    else if (/^(add|sub|mul|divide)Float$/.test(name)) is = attempt(() => plain.show(plain[name](Number(a), Number(b))))
    else if (name === "floatToInt") { is = attempt(() => plain.show(plain.floatToInt(Number(a)))); want = results.int(wanted) }
    else if (name === "floatToDec") is = attempt(() => plain.show(plain.floatToDec(Number(a))))
    else if (/^(add|sub|mul|divide)Dec$/.test(name)) is = attempt(() => plain.show(plain[name](d(a), d(b))))
    else if (name === "decToInt") { is = attempt(() => plain.show(plain.decToInt(d(a)))); want = results.int(wanted) }
    else if (name === "decToFloat") is = plain.show(plain.decToFloat(d(a)))
    else if (name === "compareDec") is = String(plain.compare(d(a), d(b)))
    else continue
    equal(is, want, `${name}(${a}, ${b})`)
  }
})

await test("texts are the same as on the server", () => {
  for (const [name, ...l] of lines) {
    if (name === "text") {
      const [a, b, c, length, trim, upper, lower, replaced, split, contains, starts, ends, compared] = l, what = JSON.stringify([a, b, c])
      equal(plain.length(a), length, `length ${what}`)
      equal(plain.trim(a), trim, `trim ${what}`)
      equal(plain.upper(a), upper, `upper ${what}`)
      equal(plain.lower(a), lower, `lower ${what}`)
      equal(plain.replace(a, b, c), replaced, `replace ${what}`)
      equal(plain.show(plain.splitText(a, b)), split, `split ${what}`)
      equal(a.includes(b), contains, `contains ${what}`)
      equal(a.startsWith(b), starts, `startsWith ${what}`)
      equal(a.endsWith(b), ends, `endsWith ${what}`)
      equal(Math.sign(plain.compare(a, b)), Math.sign(compared), `compare ${what}`)
    }
    if (/^parse/.test(name)) {
      const [s, ok, result] = l
      let is, fine = true
      try { is = plain.show(plain[name](s)) } catch (e) { fine = false; is = plain.caught(e).message }
      const small = name !== "parseInt" || !ok || Number.isSafeInteger(Number(result))
      equal(fine, ok && small, `${name} ${JSON.stringify(s)}`)
      if (small) equal(is, result, `${name} ${JSON.stringify(s)}`)
    }
  }
})

await test("style values and safe texts are the same as on the server", async () => {
  const { page, an } = await open(pageOf({}), inline("an.page(1, (p) => { p.show((at) => { globalThis.testAt = at }) })"))
  void an
  for (const [name, ...l] of lines) {
    if (name === "styleNumber" || name === "styleText") {
      const [word, value, css] = l
      globalThis.testAt.found = false
      globalThis.testAt.box({ css: { [word]: name === "styleNumber" ? Number(value) : value } })
      const el = globalThis.testAt.parent.children.at(-1)
      equal(el.getAttribute("style") ?? "", css, `${word}: ${value}`)
    }
    if (name === "safe") {
      const [s, safe] = l
      equal(plain.escape(s), safe, `safe ${s}`)
    }
  }
})

// ---------- The same HTML ----------

async function get(path, from = SERVER) {
  const answer = await realFetch(from + path)
  const html = await answer.text(), file = /src="([^"]*app\.js)"/.exec(html)?.[1]
  return { html, status: answer.status, policy: answer.headers.get("content-security-policy"), app: file && (await (await realFetch(from + file)).text()) }
}

const attacks = lines.filter((l) => l[0] === "safe").map((l) => l[1])
function onlySafe(page, what) {
  const scripts = page.all.filter((e) => e.localName === "script")
  check(scripts.every((e) => /^\/_an\/\w+\/(app|look)\.js$/.test(e.getAttribute("src") ?? "") || e.id === "an-data"), `${what}: another script is there`)
  for (const el of page.all) for (const { name, value } of el.attributes) {
    check(!/^on/.test(name) && !/["'<>=]/.test(name), `${what}: the attribute ${name} is there`)
    if (["href", "src", "action"].includes(name)) check(!/^[\s\0-\x1f]*(javascript|data|vbscript):/i.test(value), `${what}: ${name}="${value}"`)
    if (name === "style") for (const [property, v] of el.style.list()) check(/^[-a-z0-9]+$/.test(property) && /^[-a-z0-9#%.,() ]+$/i.test(v) && !/url/i.test(v), `${what}: style ${property}:${v}`)
  }
}

// The page as text. Not important: new lines between parts, the order of attributes, and the numbers in ids.
function seen(root) {
  const ids = new Map()
  const show = (n) => {
    if (n.nodeType === 3) return n.data.trim() || n.parentNode.localName === "textarea" ? n.data : ""
    if (n.nodeType === 8) return `<!--${n.data}-->`
    // Only the server says which picture is the first one of the page.
    const all = [...n.attributes].map((a) => a.name === "fetchpriority" ? { name: "loading", value: "lazy" } : a).map(({ name, value }) => [name, name === "style" ? n.style.list().map((d) => d.join(":")).sort().join(";") : value.replace(/^an(-b)?\d+(?=$|-title$)/, (id) => ids.get(id) ?? (ids.set(id, `id${ids.size}`), ids.get(id)))])
    return `\n<${n.localName}${all.filter(([name, value]) => name !== "style" || value).sort().map(([k, v]) => ` ${k}="${v}"`).join("")}>${n.childNodes.map(show).join("")}</>`
  }
  return show(root)
}
const same = (a, b, what) => {
  const x = a.split("\n"), y = b.split("\n"), i = x.findIndex((l, k) => l !== y[k])
  check(a === b, `${what}\n   is:     ${x[i]}\n   wanted: ${y[i]}`)
}

const partsAt = (s, n, flag) => `/parts?s=${encodeURIComponent(s)}&n=${n}&flag=${flag}`
await test("the browser makes the same HTML as the server, and connecting changes nothing", async () => {
  const all = ["/todo", "/notes", "/values", "/several", "/values?n=3&name=%3Cb%3E", "/values?n=2", ...attacks.map((s, i) => partsAt(s, i % 5, i % 2 === 1))]
  for (const path of all) {
    const { html, app, policy, status } = await get(path)
    equal(status, 200, path)
    onlySafe(new Page(html), path)
    check(/script-src 'self';/.test(policy) && !/unsafe-eval|script-src[^;]*unsafe/.test(policy) && /style-src-attr/.test(policy) === / style="/.test(html), `${path}: policy ${policy}`)
    const server = seen(new Page(html).getElementById("an"))
    const connected = await open(html, app, path)
    equal(quiet.warnings.length + quiet.errors.length, 0, `${path}: ${quiet.warnings} ${quiet.errors}`)
    if (!/%0[AD9]/i.test(path)) check(connected.changed <= (path.startsWith("/parts") ? 4 + (/^%20|^%E2%80%A8/.test(path.split("s=")[1]) ? 3 : 0) : 0), `${path}: ${connected.changed} changes while connecting`) // a password is not in the HTML, and a select without this option. A browser gives a title without the spaces around it, so that is set again
    same(seen(connected.root), server, `${path}: after connecting`)
    const made = await open(emptied(html), app, path)
    equal(quiet.warnings.length, 1, `${path}: drawn again`)
    same(seen(made.root), server, `${path}: made by the browser`)
    equal(made.page.title, connected.page.title, `${path}: title`)
    onlySafe(made.page, path + " in the browser")
  }
})

await test("after a change, the page is what the server makes from the new values", async () => {
  for (const [i, s] of attacks.entries()) {
    const n = i % 5, flag = i % 2 === 1, path = partsAt(s, n, flag)
    const { html, app } = await get(path)
    for (const start of [html, emptied(html)]) {
      const { root } = await open(start, app, path)
      root.all.find((e) => e.localName === "button" && e.textContent === "More").click()
      await wait()
      same(seen(root), seen(new Page((await get(partsAt("Milk", n + 1, !flag))).html).getElementById("an")), `${path} after a change`)
      equal(root.find("select").value + root.find("textarea").value + root.querySelectorAll("input")[2]?.value, "MilkMilkMilk", `${path}: the inputs`)
      equal(quiet.errors.length, 0, quiet.errors.join())
    }
  }
})

await test("a page without state has no JavaScript", async () => {
  const { html } = await get("/plain?n=3")
  check(!/<script(?! src="[^"]*\/look\.js")|<!--|an-data/.test(html) && html.includes("More"), html)
})

await test("many visitors at the same time do not mix", async () => {
  const numbers = Array.from({ length: 50 }, (_, i) => i + 1)
  await Promise.all(numbers.map(async (n) => {
    const slow = await (await realFetch(`${SERVER}/slow?n=${n}`)).text(), live = await (await realFetch(`${SERVER}/slow-live?n=${n}`)).text()
    const p = new Page(slow), all = p.getElementById("an").textContent, colors = [...slow.matchAll(/#(1\d{5})/g)].map((m) => m[1])
    equal([...all.matchAll(/n(\d+) i/g)].filter((m) => m[1] === String(n)).length, 20, `visitor ${n}: every text`)
    equal([...all.matchAll(/n(\d+) i|L(\d+)|Visitor (\d+)/g)].every((m) => (m[1] ?? m[2] ?? m[3]) === String(n)), true, `visitor ${n}: only its own`)
    check(colors.length === 20 && colors.every((c) => c === String(100000 + n)), `visitor ${n}: colors ${colors}`)
    check(live.includes(`n${n} `) && live.includes(`"first":${n}`) !== live.includes(`"count":${n}`), `visitor ${n}: ${live}`)
  }))
})

await test("nothing of the server reaches the browser", async () => {
  for (const path of ["/todo", "/notes", "/values", "/parts"]) {
    const { html, app } = await get(path)
    check(!/never-in-the-browser|SECRET|password: |private|stored|"saving"|sql/.test((html + app).replaceAll('type="password"', "").replaceAll('"password"', "")), `${path}: something of the server is there`)
  }
})

// ---------- Programs ----------

const button = (root, text) => root.all.find((e) => e.localName === "button" && e.textContent === text)
const texts = (root) => root.all.filter((e) => e.className === "an-text").map((e) => e.textContent).join("|")

await test("sample 8: counting", async () => {
  const { html, app } = await get("/", COUNTER)
  const { root } = await open(html, app)
  const heading = root.find("h1"), plus = button(root, "Add"), reset = button(root, "Reset"), start = seen(root)
  check(reset.disabled, "reset starts disabled")
  plus.click()
  equal(heading.textContent, "Count: 0", "the screen is updated after the event, not in the middle")
  await wait()
  equal(heading.textContent, "Count: 1", "count")
  equal(root.find("p").textContent, "Double: 2", "computed")
  check(!reset.disabled, "reset can be used")
  for (let i = 0; i < 10; i++) plus.click()
  await wait()
  equal(root.find("p", 1)?.textContent, "That is a lot!", "if")
  equal(root.find("h1"), heading, "the heading is still the same element")
  reset.click()
  await wait()
  equal(root.find("p", 1), undefined, "if is gone")
  same(seen(root), start, "as at the start")
  console.log(`     app.js of sample 8: ${app.length} bytes`)
})

await test("sample 9: styles, a view, and plain HTML and CSS", async () => {
  const { html, app } = await get("/", STYLED), page = new Page(html)
  const { root } = await open(html, app)
  equal(quiet.warnings.length, 0, quiet.warnings.join())
  root.find("input").type_("milk")
  button(root, "Add").click()
  await wait()
  check(root.textContent.includes("milk") && root.textContent.includes("1 left") && root.textContent.includes("plain HTML"), root.textContent)
  const files = [...page.querySelectorAll("link").map((e) => e.getAttribute("href")), ...page.querySelectorAll("script[src]").map((e) => e.getAttribute("src"))]
  const all = await Promise.all(files.map(async (f) => (await realFetch(STYLED + f)).text()))
  check(all.some((t) => t.includes(".note { font-style: italic; }")), "the css is a file")
})

await test("a layout around pages that change", async () => {
  const one = await get("/one", LAYOUT)
  check(/<header>[^]*<main><div id="an" tabindex="-1">/.test(one.html), one.html)
  const { root, page } = await open(one.html, one.app, "/one")
  equal(quiet.warnings.length, 0, quiet.warnings.join())
  button(root, "Add").click()
  await wait()
  equal(texts(root), "1", "it works inside a layout")
  equal(page.title, "One - Shop", "the title of the layout stays")
  globalThis.fetch = (url) => realFetch(LAYOUT + new URL(url).pathname)
  page.find("a").click()
  await wait(300)
  check(page.textContent.includes("You are at /two") && page.title === "Two - Shop", page.textContent)
  equal(texts(page.getElementById("an")), "7", "the next page")
})

await test("a to-do list with bind, view and form", async () => {
  const { html, app } = await get("/todo")
  const { root, page } = await open(html, app, "/todo")
  const input = root.find("an-input"), add = button(root, "Add")
  const put = async (s) => { input.type_(s); add.click(); await wait() }
  await put("  milk ")
  equal(input.value, "", "the input is empty again")
  await put("bread <b>")
  await put("   ")
  const rows = () => root.all.filter((e) => e.className === "an-check").map((e) => e.textContent).join("|")
  equal(rows(), "milk|bread <b>", "two items")
  equal(texts(root) + page.title, "milk|bread <b>|2 leftTo do (2)", "left, and the title")
  equal(root.find("an-plain")?.textContent, "Remove", "the second one is small")
  root.find("an-checkbox", 0).tick()
  await wait()
  equal(texts(root), "done: milk|bread <b>|1 left", "after a tick")
  const second = root.find("an-box", 1)
  button(root.find("an-box", 0), "Remove").click()
  await wait()
  equal(rows(), "bread <b>", "removed")
  equal(root.find("an-box", 0), second, "the other one is the same element")
  check(root.find("an-danger"), "and it is not small any more")
  equal(quiet.errors.length, 0, quiet.errors.join())
})

await test("values, functions, loops, match and catch", async () => {
  const { html, app } = await get("/values")
  const { root } = await open(html, app, "/values")
  equal(texts(root), "1 0.15 0.5 2 2 -1|cash|card 4242 of 2030|1=one|[[1, 2], [3, 4]]||nothing|no name|Sara is 30|Ali <b> is 0|10: 1.5|2: 0.1|Pay with cash|Few", "start")
  const click = async (text) => { button(root, text).click(); await wait() }
  await click("Add")
  await click("Work")
  equal(texts(root), "2 0.25 1 4 2 -2|cash|card 4242 of 2030|1=one,2=n2|[[1, 2], [6, 4]]|now 2 | 2 is fine|nothing|no name|Sara is 30|Ali <b> is 0|10: 3|2: 0.2|Pay with cash", "after work")
  await click("Add"); await click("Add")
  await click("Work")
  await click("Card")
  equal(texts(root), "4 0.45 2 8 2 -4|card 10203 of 2031|card 4242 of 2030|1=one,2=n2,4=n4|[[1, 2], [13, 4]]|now 2 | 2 is fine | now 3 | now 4 | Error: 4 is too much|BIG|no name|Sara is 30|Ali <b> is 0|10: 6|2: 0.4|Pay with 123, 2031", "after more")
  equal(root.all.filter((e) => /an-badge/.test(e.className)).map((e) => e.textContent).join(), "1,2,3,4", "a range")
  equal(quiet.errors.length, 0, quiet.errors.join())
})

await test("several values", async () => {
  const { html, app } = await get("/several")
  const { root } = await open(html, app, "/several")
  const click = async (text) => { button(root, text).click(); await wait(50) }
  equal(texts(root), "5 7 5 6|none|8 0|twice 10|1: 1 5|2: 2 5|ends 3 5 0", "start")
  await click("Work")
  equal(texts(root), "5 7 5 6|5 is odd|8 0|twice 10|1: 1 5|2: 2 5|ends 3 5 0", "an error")
  await click("Add"); await click("Extra")
  await click("Work")
  equal(texts(root), "5 7 6 6|13 a-6 3 half of 6 106 pq 0 4|9 0|twice 12|1: 1 6|2: 2 6|ends 3 6 1", "after a change")
  await click("Add")
  equal(texts(root).slice(0, 8), "5 7 6 7|", "the high one follows")
  equal(quiet.errors.length, 0, quiet.errors.join())
})

await test("own functions on ready types, and classes with signs", async () => {
  const { html, app } = await get("/own-signs")
  const { root } = await open(html, app, "/own-signs")
  equal(texts(root), "1 3 -1 3 103|false true true false true false|true true 1 2 true|none A!! n11 x11 C 0", "start")
  const click = async (text) => { button(root, text).click(); await wait() }
  await click("Same")
  equal(texts(root), "1 3 -1 3 103|false true true false true false|true true 1 2 true|none A!! n11 x11 C 1", "another object is a change")
  await click("Add"); await click("Add")
  equal(texts(root), "3 5 -3 3 105|true false false false true true|true false 1 3 true|none A!! n11 x11 C 3", "after +=")
  await click("Inside")
  equal(texts(root), "4 6 -4 3 106|false true false true false true|true false 1 3 true|none A!! n11 x11 C 3", "a field inside changes what == says")
  await click("First")
  equal(texts(root), "4 6 -4 8 106|false true false true false true|true false 1 4 false|none A!! n11 x11 C 3", "a place in a list")
  await click("Order")
  equal(texts(root).split("|")[3], "AB>CD! A!! n11 x11 C 3", "the left side first")
  equal(quiet.errors.length, 0, quiet.errors.join())
})

await test("a server fn, with values of every kind", async () => {
  const { html, app } = await get("/notes")
  const { root } = await open(html, app, "/notes")
  const sent = []
  globalThis.fetch = (url, options) => { sent.push(options); return realFetch(SERVER + new URL(url).pathname, options) }
  equal(texts(root), '1: first </script> 9.99 ["10", "2"]|2: second 9.99 ["10", "2"]|', "load")
  button(root, "Send").click()
  equal(button(root, "Send").getAttribute("aria-busy"), "true", "busy")
  await wait(300)
  equal(texts(root), '1: first </script> 9.99 ["10", "2"]|2: second 9.99 ["10", "2"]|second x2 9.99 {"10": 1, "2": 2} card("42", 2030) [0.1, 5]', "result")
  equal(sent.length, 2, "two calls")
  button(root, "Nothing").click()
  await wait(200)
  equal(root.find("an-alert"), undefined, "a function that gives nothing")
  equal(quiet.errors.length, 0, quiet.errors.join())
})

await test("a server fn is only for our own pages, and checks everything", async () => {
  const { html } = await get("/notes"), home = /"home":"([^"]+)"/.exec(html)[1]
  const note = { id: 1, text: "a", price: "1.5", tags: [["10", 1], ["2", 2]], way: { card: { number: "42", year: 1 } } }
  const call = async (body, headers = {}, name = "save") => {
    const all = { "content-type": "application/json", "x-an-home": home, ...headers }
    for (const k of Object.keys(all)) if (all[k] === null) delete all[k]
    const r = await realFetch(`${SERVER}/_an/call/${name}`, { method: "POST", headers: all, body: typeof body === "string" ? body : JSON.stringify(body) })
    return { status: r.status, text: await r.text() }
  }
  const good = { note, times: 2, more: null }
  equal((await call(good)).text, '{"ok":"a x2 1.5 {\\"10\\": 1, \\"2\\": 2} card(\\"42\\", 1) []"}', "good")
  for (const [headers, status, what] of [[{ "x-an-home": null }, 403, "no header"], [{ "x-an-home": "/_an/old/" }, 409, "an old page"], [{ origin: "https://evil.example" }, 403, "another website"], [{ "sec-fetch-site": "cross-site" }, 403, "another website"],
    [{ "content-type": "text/plain" }, 415, "not JSON"], [{ "content-type": "application/x-www-form-urlencoded" }, 400, "a form"]]) {
    const r = await call(good, headers)
    check(r.status >= 400 && r.status < 500 && /"kind":"(badInput|notAllowed|oldPage)"/.test(r.text) && !r.text.includes("ok"), `${what} (${status}): ${r.status} ${r.text}`)
  }
  for (const bad of ["", "{", "[]", "null", {}, { note }, { ...good, times: "2" }, { ...good, times: 1.5 }, { ...good, more: [1, "x"] }, { ...good, note: null }, { ...good, note: { ...note, price: "1e5" } }, { ...good, note: { ...note, tags: { a: 1 } } }, { ...good, note: { ...note, tags: [["a"]] } },
    { ...good, note: { ...note, tags: [["a", "b"]] } }, { ...good, note: { ...note, way: "card" } }, { ...good, note: { ...note, way: { card: { number: 5, year: 1 } } } }, { ...good, note: { ...note, way: { cash: {} } } }, { ...good, note: { ...note, id: undefined } }]) {
    const r = await call(bad)
    check(r.status === 400 && r.text === '{"fail":{"kind":"badInput","message":"The server did not accept this"}}', `${JSON.stringify(bad)} gives ${r.status} ${r.text}`)
  }
  equal((await call({ ...good, note: { ...note, text: " " } })).text, '{"fail":{"kind":"public","message":"Write something first"}}', "PublicError")
  for (const text of ["break", "stop"]) equal((await call({ ...good, note: { ...note, text } })).text, '{"fail":{"kind":"server","message":"Something went wrong"}}', "the reason stays on the server")
  check(!(await call({ ...good, note: { ...note, owner: "me" } })).text.includes("never"), "private")
  equal((await call({}, {}, "getNotes")).text.includes("never-in-the-browser"), false, "a private field is not sent")
  equal((await call({}, {}, "nothing")).text, '{"ok":null}', "nothing")
  equal((await call({}, {}, "stored")).status, 404, "a normal fn cannot be called")
  equal((await realFetch(`${SERVER}/_an/call/save`)).status, 405, "GET")
  for (const [path, status] of [[home + "app.js", 200], [home + "browser.js", 200], ["/_an/0/app.js", 404], [home, 404], [home + "x", 404]]) equal((await realFetch(SERVER + path)).status, status, path)
})

// ---------- Logins ----------

// A browser with its own cookies, on the real server of sample 10.
function visitor() {
  const cookies = new Map()
  const ask = async (url, options = {}) => {
    const { pathname, search } = new URL(url, NOTES)
    const headers = { ...options.headers, cookie: [...cookies].map(([k, v]) => `${k}=${v}`).join("; "), ...(options.method === "POST" ? { origin: NOTES } : {}) }
    const r = await realFetch(NOTES + pathname + search, { ...options, headers, redirect: "manual" })
    for (const c of r.headers.getSetCookie()) {
      const [, name, value] = /^([^=]+)=([^;]*)/.exec(c)
      if (value && !/max-age=0/i.test(c)) cookies.set(name, value)
      else cookies.delete(name)
    }
    const to = r.headers.get("location")
    if (r.status < 300 || r.status > 399 || !to) return r
    const next = await ask(to)
    return { ok: next.ok, status: next.status, redirected: true, headers: next.headers, url: next.url || SITE + to, text: () => next.text(), json: () => next.json() }
  }
  const load = async (path) => {
    const r = await ask(path), html = await r.text(), file = /src="([^"]*app\.js)"/.exec(html)?.[1]
    const app = file && (await (await ask(file)).text())
    return { r, html, app }
  }
  return { ask, load, cookies }
}

await test("sample 10: accounts, load, and notes that belong to one user", async () => {
  const people = {}
  for (const name of ["sara", "ali"]) {
    const who = (people[name] = visitor())
    const first = await who.load("/")
    check(first.r.redirected && first.html.includes("Welcome"), "signed out: the login page")
    check(!/passwordHash|password_hash|insert|select |sqlite/i.test(first.app), "app.js has nothing of the server")
    const { root } = await open(first.html, first.app, "/login")
    globalThis.fetch = who.ask
    const [email, password] = root.querySelectorAll("input")
    email.type_(`${name}@example.com`)
    password.type_("short")
    button(root, "Create account").click()
    await wait(500)
    check(root.textContent.includes("Use at least 12 characters"), `a PublicError: ${root.textContent}`)
    password.type_("correct horse 9 battery")
    button(root, "Create account").click()
    await wait(3000)
    check([...who.cookies.keys()].some((k) => k.includes("session")), `${name} has a session`)
    const { html, app } = await who.load("/")
    check(html.includes(`Notes for ${name}@example.com`), html)
    check(!/passwordHash|\$|scrypt|argon|"role"/.test(html.replace(/[\s\S]*id="an-data">/, "")), `no secret in the data: ${html}`)
    const notes = (await open(html, app, "/")).root
    globalThis.fetch = who.ask
    equal(quiet.warnings.length, 0, quiet.warnings.join())
    notes.find("input").type_(`note of ${name}`)
    button(notes, "Save").click()
    await wait(700)
    equal(texts(notes), `note of ${name}`, "saved, and only the own note")
    people[name].notes = notes
  }
  const { html } = await people.sara.load("/")
  const id = Number(/"id":(\d+),"userId"/.exec(html)?.[1])
  check(id > 0, `the id of a note: ${html}`)
  const home = /"home":"([^"]+)"/.exec(html)[1]
  const call = (who, name, body) => who.ask(`/_an/call/${name}`, { method: "POST", headers: { "content-type": "application/json", "x-an-home": home }, body: JSON.stringify(body) })
  await call(people.ali, "removeNote", { id })
  check((await people.sara.load("/")).html.includes("note of sara"), "ali cannot delete the note of sara")
  for (const [name, body] of [["getNotes", {}], ["addNote", { text: "x" }], ["removeNote", { id }], ["signOut", {}]]) {
    const r = await call(visitor(), name, body)
    equal(r.status, 401, `${name} signed out`)
    equal(await r.text(), '{"fail":{"kind":"signedOut","message":"Please sign in first"}}', name)
  }
  await call(people.sara, "removeNote", { id })
  check(!(await people.sara.load("/")).html.includes("note of sara"), "sara can")
  const out = (await people.ali.load("/")), { root } = await open(out.html, out.app, "/")
  globalThis.fetch = people.ali.ask
  button(root, "Sign out").click()
  await wait(700)
  check((await people.ali.load("/")).r.redirected, "signed out again")
})

function fakeServer(routes) {
  const calls = []
  globalThis.fetch = async (url, options = {}) => {
    const path = new URL(url).pathname + new URL(url).search
    calls.push({ path, ...options, sent: options.body && JSON.parse(options.body) })
    const answer = await routes[path](options.body && JSON.parse(options.body))
    if (answer instanceof Error) throw answer
    const { status = 200, body, headers = {}, url: real } = answer
    return { status, ok: status >= 200 && status < 300, url: real ?? url, headers: { get: (n) => headers[n] ?? null }, text: async () => (typeof body === "string" ? body : JSON.stringify(body)) }
  }
  return calls
}

await test("sample 10: sign in, notes, sign out, back and forward", async () => {
  let notes = []
  const withNotes = () => pageOf({ page: 2, values: { user: { email: "ali@example.com" }, notes } }, "", "Notes")
  const calls = fakeServer({
    ["/_an/call/signIn"]: ({ password }) => (password === "right" ? { body: { ok: null } } : { status: 422, body: { fail: { kind: "public", message: "Wrong email or password" } } }),
    ["/_an/call/addNote"]: ({ text }) => { notes = [{ id: notes.length + 1, userId: 7, text }, ...notes]; return { body: { ok: null } } },
    ["/_an/call/removeNote"]: ({ id }) => { notes = notes.filter((n) => n.id !== id); return { body: { ok: null } } },
    ["/_an/call/getNotes"]: () => ({ body: { ok: notes } }),
    ["/_an/call/signOut"]: () => ({ body: { ok: null } }),
    "/": () => ({ body: withNotes() }),
    "/login": () => ({ body: pageOf({}, "", "Welcome") }),
  })
  const { page, root, history, location } = await open(pageOf({}), app("notes.js"), "/login")
  root.find("an-input", 0).type_("ali@example.com")
  root.find("an-input", 1).type_("wrong")
  root.find("button").click()
  root.find("button").click() // a double click
  await wait(5)
  equal(calls.length, 1, "a double click sends one call")
  equal(JSON.stringify(calls[0].sent), '{"email":"ali@example.com","password":"wrong"}', "what is sent")
  equal(calls[0].headers["x-an-home"], HOME, "the page says which program it belongs to")
  equal(calls[0].method + calls[0].redirect + calls[0].credentials, "POSTerrorsame-origin", "how it is sent")
  equal(root.find("p")?.textContent, "Wrong email or password", "problem")
  root.find("an-input", 1).type_("right")
  root.find("button").click()
  await wait(20)
  let now = page.getElementById("an")
  equal(location.pathname, "/", "the address")
  equal(page.title, "Notes", "title")
  equal(now.find("h1").textContent, "Notes for ali@example.com", "the other page")
  equal(page.activeElement, now, "the focus is on the new page")
  now.find("an-input").type_("first </script>")
  now.find("button", 1).click()
  await wait(20)
  now.find("an-input").type_("second")
  now.find("button", 1).click()
  await wait(20)
  const texts = () => page.getElementById("an").all.filter((e) => e.className === "an-text").map((e) => e.textContent).join("|")
  equal(texts(), "second|first </script>", "notes")
  now.all.filter((e) => e.textContent === "Delete" && e.localName === "button")[1].click()
  await wait(20)
  equal(texts(), "second", "removed")
  now.find("button", 0).click()
  await wait(20)
  equal(location.pathname, "/login", "signed out")
  history.go(-1)
  await wait(20)
  equal(location.pathname + page.getElementById("an").find("h1").textContent, "/Notes for ali@example.com", "back")
  history.go(1)
  await wait(20)
  equal(location.pathname + page.getElementById("an").find("h1").textContent, "/loginWelcome", "forward")
  equal(history.entries.length, 3, "history")
  equal(quiet.errors.length, 0, quiet.errors.join())
})

// ---------- Reactive values ----------

await test("state, computed and watch", async () => {
  const { root } = await open(pageOf({}), inline(`
    let runs = 0
    globalThis.testRuns = () => runs
    an.page(1, (p) => {
      const a = an.state(1), b = an.state(1), log = an.state([])
      const sum = an.computed(() => { runs++; return an.addInt(a.v, b.v) })
      const even = an.computed(() => sum.v % 2 === 0)
      an.watch(() => even.v, () => { log.v = an.add(log.v, even.v ? "even" : "odd") })
      globalThis.testStates = { a, b, log, sum }
      p.show((at) => {
        at.text({ text: () => an.show(sum.v) })
        at.text({ text: () => log.v.join(",") })
      })
    })`))
  const { a, b, sum } = globalThis.testStates
  equal(root.find("p").textContent, "2", "start")
  const first = globalThis.testRuns()
  equal(sum.v, 2, "sum")
  equal(globalThis.testRuns(), first, "not worked out again without a reason")
  a.v = 2
  b.v = 2
  equal(sum.v, 4, "a computed is never old")
  await wait()
  equal(root.find("p", 1).textContent, "", "watch only runs for a new value")
  a.v = 3
  await wait()
  equal(root.find("p").textContent + root.find("p", 1).textContent, "5odd", "watch")
  const runs = globalThis.testRuns()
  a.v = 3
  await wait()
  equal(globalThis.testRuns(), runs, "the same value changes nothing")
})

await test("a watch that never ends is stopped, and a value that uses itself too", async () => {
  await open(pageOf({}), inline(`
    an.page(1, (p) => {
      const n = an.state(0)
      const self = an.computed(() => self.v + 1)
      an.watch(() => n.v, () => { n.v = n.v + 1 })
      globalThis.testStates = { n, self }
      p.show((at) => { at.text({ text: () => an.show(n.v) }) })
    })`))
  globalThis.testStates.n.v = 1
  await wait(5)
  check(/never ends/.test(quiet.errors[0]), quiet.errors[0])
  equal(document.find("an-problem").getAttribute("role"), "alert", "the visitor sees a message")
  let message = ""
  try { globalThis.testStates.self.v } catch (e) { message = e.message }
  check(/uses itself/.test(message), message)
})

await test("an `if` goes away before the parts inside it read a missing value", async () => {
  const { root } = await open(pageOf({}), inline(`
    an.page(1, (p) => {
      const user = an.state({ name: "Ali" })
      globalThis.testStates = { user }
      p.show((at) => {
        at.if(() => user.v !== null, (at) => {
          const loud = an.computed(() => an.upper(user.v.name))
          at.text({ text: () => user.v.name })
          at.text({ text: () => loud.v })
          at.if(() => user.v.name === "Ali", (at) => { at.text({ text: () => user.v.name }) })
        }, (at) => { at.text({ text: "Nobody" }) })
      })
    })`))
  const { user } = globalThis.testStates
  for (const [value, want] of [[null, "Nobody"], [{ name: "Sara" }, "SaraSARA"], [null, "Nobody"], [{ name: "Ali" }, "AliALIAli"]]) {
    user.v = value
    await wait()
    equal(root.textContent, want, "text")
  }
  equal(quiet.errors.length, 0, quiet.errors.join())
  equal(user.users.size, 5, "nothing old still follows the value") // if, loud, two texts, the inner if and its text share 5
})

await test("a mistake in an event stops only that event", async () => {
  const { root, page } = await open(pageOf({}), inline(`
    an.page(1, (p) => {
      const n = an.state(9007199254740991)
      p.show((at) => {
        at.button({ text: "Add", onClick: () => { n.v = an.addInt(n.v, 1) } })
        at.button({ text: "Down", onClick: () => { n.v = an.subInt(n.v, 1) } })
        at.button({ text: "Late", onClick: async () => { await null; an.at([], 0) } })
        at.text({ text: () => an.show(n.v) })
      })
    })`))
  root.find("button", 0).click()
  await wait()
  equal(page.find("an-problem")?.textContent, "Something went wrong", "message")
  check(/too big for `int`/.test(quiet.errors[0]), "reason in the console")
  root.find("button", 1).click()
  await wait()
  equal(root.find("p").textContent, "9007199254740990", "the page still works")
  equal(page.find("an-problem"), undefined, "the message is gone")
  root.find("button", 2).click()
  await wait(5)
  equal(root.find("button", 2).hasAttribute("aria-busy"), false, "not busy any more")
  check(/it is empty/.test(quiet.errors[1]), quiet.errors[1])
})

await test("a second click is ignored while the first one is still working", async () => {
  const { root } = await open(pageOf({}), inline(`
    an.page(1, (p) => {
      let n = 0
      globalThis.testCount = () => n
      p.show((at) => {
        at.button({ text: "Slow", onClick: async () => { n++; await new Promise((done) => { globalThis.testDone = done }) } })
        at.button({ text: "Other", onClick: () => { n += 100 } })
      })
    })`))
  const slow = root.find("button", 0)
  slow.click(); slow.click()
  equal(globalThis.testCount(), 1, "one")
  equal(slow.getAttribute("aria-busy"), "true", "busy")
  root.find("button", 1).click()
  equal(globalThis.testCount(), 101, "another button works")
  globalThis.testDone()
  await wait()
  slow.click()
  equal(globalThis.testCount(), 102, "again after it is done")
})

// ---------- Lists ----------

const listApp = app("list.js")

await test("lists keep elements, focus and typed text", async () => {
  const { root, page } = await open(pageOf({}), listApp)
  const { items } = globalThis.testStates, Item = globalThis.testItem
  const inputs = () => root.all.filter((e) => e.localName === "input")
  const [a, b, c] = inputs()
  b.focus()
  b.type_("bx")
  b.setSelectionRange(1, 1)
  await wait()
  equal(root.find("p").textContent, "abxc", "bind changes the object")
  items.v = [items.v[2], items.v[1], items.v[0], new Item(4, "d")]
  await wait()
  equal(inputs().map((x) => x.value).join(), "c,bx,a,d", "order")
  check(inputs()[0] === c && inputs()[1] === b && inputs()[2] === a, "the same elements")
  equal(page.activeElement, b, "focus")
  equal(b.selectionStart + "," + b.selectionEnd, "1,1", "selection")
  equal(root.all.filter((e) => e.className === "an-label").map((e) => e.textContent).join(), "0,1,2,3", "positions")
  items.v = items.v.filter((x) => x.id !== 3)
  await wait()
  equal(page.activeElement, b, "focus after another one is removed")
  items.v[0].name = "b"
  await wait()
  equal(root.find("p").textContent + b.value, "beeb", "an inner if, and a change from outside")
  items.v = []
  await wait()
  equal(write(root), '<main id="an" tabindex="-1"><!--[--><!--]--><p class="an-text"></p></main>', "empty")
})

await test("lists in 300 random orders are right, and leave nothing behind", async () => {
  const { root } = await open(pageOf({}), listApp)
  const { items } = globalThis.testStates, Item = globalThis.testItem
  let seed = 7
  const pick = (n) => (seed = (seed * 48271) % 2147483647) % n
  const all = Array.from({ length: 12 }, (_, i) => new Item(i, i % 3 ? `n${i}` : "b"))
  for (let i = 0; i < 300; i++) {
    const list = all.filter(() => pick(3)).sort(() => pick(3) - 1)
    if (!pick(10) && list.length) list.push(new Item(list[0].id, "twin")) // the same key twice
    items.v = list
    await null
    await null
    equal(root.all.filter((e) => e.localName === "input").map((e) => e.value).join(), list.map((x) => x.name).join(), "order")
    equal((write(root).match(/<!--\[-->/g) ?? []).length, 1 + 2 * list.length, "marks")
  }
  items.v = []
  await wait()
  check(all.every((x) => x.name$.users.size === 0), "removed items are not followed any more")
  equal(quiet.errors.length, 0, quiet.errors.join())
})

// ---------- Connecting to HTML ----------

await test("text that was typed before the scripts were ready is kept", async () => {
  const { html, app } = await get("/todo")
  const { root } = await open(html, app, "/todo", (page) => {
    page.find("an-input", 0).typed = "early"
    page.find("an-input", 0).focus()
  })
  equal(document.activeElement, root.find("an-input", 0), "focus")
  button(root, "Add").click()
  await wait()
  equal(texts(root), "early|1 left", "the typed text is in the state")
  for (const [name, change, want] of [["select", (e) => { e.typed = "Milk" }, "Milk"], ["an-checkbox", (e) => { for (const r of e.ownerPage.querySelectorAll('input[type="radio"].an-checkbox')) r.marked = r === e }, "Milk"]]) {
    const parts = await get(partsAt("Tea", 1, false))
    const { root } = await open(parts.html, parts.app, "/parts", (page) => change(name === "select" ? page.find(name) : page.querySelectorAll('input[type="radio"].an-checkbox')[1]))
    equal(root.find("textarea").value, want, `${name} that was changed early`)
  }
})

await test("checkboxes are a list", async () => {
  const page = (first) => [pageOf({}), inline(`
    an.page(1, (p) => {
      const x = an.state(${JSON.stringify(first)}), o = an.state(["Tea", "Milk", "Salt"])
      p.show((at) => {
        at.checkboxes({ label: "x", options: () => o.v, bind: [() => x.v, (y) => { x.v = y }] })
        at.text({ text: () => an.show(x.v) })
        at.button({ text: "None", onClick: () => { x.v = [] } })
        at.button({ text: "Less", onClick: () => { o.v = ["Milk", "Rice"] } })
      })
    })`)]
  const { root } = await open(...page(["Milk"]))
  const boxes = () => root.querySelectorAll('input[type="checkbox"].an-checkbox'), now = () => boxes().map((b) => (b.checked ? 1 : 0)).join("")
  equal(now(), "010", "at the start")
  boxes()[0].tick()
  await wait()
  equal(now() + texts(root), '110["Tea", "Milk"]', "one more")
  boxes()[1].tick()
  await wait()
  equal(texts(root), '["Tea"]', "one less")
  button(root, "None").click()
  await wait()
  equal(now(), "000", "the state shows")
  boxes()[1].tick()
  await wait()
  button(root, "Less").click()
  await wait()
  equal(now() + texts(root), '10["Milk"]', "other options")
  boxes()[1].tick()
  await wait()
  equal(now() + texts(root), '11["Milk", "Rice"]', "after other options")
})

await test("an input follows a state that is set back at once", async () => {
  const { root } = await open(pageOf({}), inline(`
    an.page(1, (p) => {
      const x = an.state("")
      an.watch(() => x.v, () => { if (an.length(x.v) > 3) x.v = "" })
      p.show((at) => { at.input({ label: "x", bind: [() => x.v, (y) => { x.v = y }] }) })
    })`))
  const input = root.find("input")
  for (const s of ["abcd", "abcde", "abc"]) {
    input.type_(s)
    await wait()
    equal(input.value, s === "abc" ? "abc" : "", s)
  }
})

await test("a first value that an input changes itself does not change the state", async () => {
  const s = "a\nb", { html, app } = await get(partsAt(s, 1, false))
  const { root } = await open(html, app, "/parts")
  equal(root.find("textarea").value, s, "state")
})

await test("HTML that was changed on its way is drawn again", async () => {
  for (const [from, to] of [["<h1", "<h2"], ["<!--[-->", ""], ["<!--]-->", "<!--x-->"], ['<div class="an-row c2">', '<span></span><div class="an-row c2">']]) {
    const { html, app } = await get("/", COUNTER)
    check(html.includes(from), `the page has ${from}`)
    const { root } = await open(html.replace(from, to), app)
    equal(quiet.warnings.length, 1, "a warning")
    same(seen(root), seen(new Page(html).getElementById("an")), "the right page")
    root.find("button").click()
    await wait()
    equal(root.find("h1").textContent, "Count: 1", "it works")
  }
})

// ---------- Calling the server ----------

await test("every kind of server error, and nothing is sent twice", async () => {
  const { an } = await open(pageOf({}), inline("an.page(1, (p) => { p.show(() => {}) })"))
  const f = an.server("f", [["n", an.int], ["price", an.decimal]], an.list(an.decimal))
  const cases = [
    [{ body: { ok: ["1.5", "-0.000000000001"] } }, "1500000000000,-1"],
    [{ status: 422, body: { fail: { kind: "public", message: "<b>No</b>" } } }, "PublicError: <b>No</b>"],
    [{ status: 400, body: { fail: { kind: "badInput", message: "Bad" } } }, "badInput: Bad"],
    [{ status: 401, body: { fail: { kind: "signedOut", message: "Sign in" } } }, "signedOut: Sign in"],
    [{ status: 403, body: { fail: { kind: "notAllowed", message: "Not you" } } }, "notAllowed: Not you"],
    [{ status: 500, body: { fail: { kind: "server", message: "Something went wrong" } } }, "Error: Something went wrong"],
    [{ status: 413, body: "too big" }, "badInput: This could not be sent"],
    [{ status: 404, body: "This file does not exist" }, "badInput: This could not be sent"],
    [new TypeError("Failed to fetch"), "network"],
    [{ status: 502, body: "<html>Bad gateway</html>" }, "network"],
    [{ status: 408, body: "too slow" }, "network"],
    [{ status: 200, body: "<html>Wi-Fi login</html>" }, "network"],
    [{ status: 200, body: "null" }, "network"],
    [{ status: 500, body: { ok: ["1"] } }, "network"],
    [{ status: 422, body: { fail: { kind: "constructor", message: "x" } } }, "badInput: This could not be sent"],
    [{ status: 422, body: { fail: null } }, "badInput: This could not be sent"],
    [{ body: { ok: [1.5] } }, "Error: Something went wrong"],
    [{ body: { ok: "text" } }, "Error: Something went wrong"],
  ]
  for (const [answer, want] of cases) {
    const calls = fakeServer({ ["/_an/call/f"]: () => answer })
    let is
    try { is = String(await f(5, 2500000000000n)) } catch (e) { is = `${an.caught(e).kind}: ${e.message}` }
    check(want === "network" ? is.startsWith("network: There was no answer") : is === want, `${JSON.stringify(answer)} gives ${is}`)
    equal(calls.length, 1, "one call")
    equal(calls[0].body, '{"n":5,"price":"2.5"}', "body")
  }
})

await test("types: only the expected JSON is read, and it comes back the same", async () => {
  const an = plain
  class P { constructor(id, then) { this.id = id; this.then$ = then } }
  const PType = an.object(() => P, () => [["id", an.int], ["then", an.maybe(an.string)]])
  const Pay = an.choices(["cash"], ["card", () => [["number", an.string]]], ["both", () => [["a", Pay], ["b", Pay]]])
  const good = [[an.int, 5], [an.int, -9007199254740991], [an.float, 1.5], [an.bool, false], [an.string, "\u2028"], [an.decimal, "0.1"], [an.maybe(an.int), null], [an.map(an.string, an.int), [["10", 1], ["2", 2], ["__proto__", 3]]],
    [PType, { id: 1, then: null }], [Pay, "cash"], [Pay, { card: { number: "4242" } }], [Pay, { both: { a: "cash", b: { card: { number: "1" } } } }], [an.list(an.list(an.int)), [[1], []]]]
  for (const [t, j] of good) equal(JSON.stringify(t.write(t.read(j))), JSON.stringify(j), "round trip")
  const bad = [[an.int, "5"], [an.int, 1.5], [an.int, 9007199254740992], [an.int, null], [an.float, "1"], [an.bool, 0], [an.string, 5], [an.decimal, 5], [an.decimal, "1e5"], [an.decimal, ""], [an.decimal, "+1"], [an.decimal, "0.0000000000001"],
    [an.decimal, "170141183460469231731687303.715884105728"], [an.list(an.int), {}], [an.list(an.int), [1, null]], [an.map(an.int, an.int), { 1: 2 }], [an.map(an.int, an.int), [[1]]], [PType, { id: 1 }], [PType, null], [PType, []], [PType, Object.create({ id: 1, then: null })],
    [Pay, "card"], [Pay, ["card"]], [Pay, { card: {} }], [Pay, { card: null }], [Pay, { cash: {} }], [Pay, {}], [Pay, "constructor"], [Pay, { constructor: {} }], [Pay, null]]
  for (const [t, j] of bad) {
    let refused = false
    try { t.read(j) } catch (e) { refused = e instanceof TypeError }
    check(refused, `${JSON.stringify(j)} must be refused`)
  }
  equal(Pay.read("cash"), Pay.make.cash, "a choice without values is always the same one")
  check(an.same(Pay.make.card("1"), Pay.make.card("1")) && !an.same(Pay.make.card("1"), Pay.make.card("2")) && !an.same(new P(1, null), new P(1, null)), "same")
  check(an.same(an.map(an.string, an.int).read([["a", 1], ["b", 2]]), an.map(an.string, an.int).read([["b", 2], ["a", 1]])), "maps are the same in any order")
  equal(an.show([Pay.make.card('4"2'), null, 5n, new Map([["a", [true]]])]), '[card("4\\"2"), null, 0.000000000005, {"a": [true]}]', "show")
})

await test("lists and maps never change", () => {
  const an = plain, list = Object.freeze([1, 2, 3]), map = new Map([["a", 1]])
  equal(an.add(list, 4).join() + an.put(list, 1, 9).join() + an.remove(list, 0).join(), "1,2,3,41,9,32,3", "list")
  equal([...an.put(map, "b", 2).keys()].join() + an.remove(map, "a").size + map.size, "a,b01", "map")
  for (const work of [() => an.at(list, 3), () => an.at(list, -1), () => an.put(list, 3, 1), () => an.remove([], 0)]) {
    let stopped = false
    try { work() } catch (e) { stopped = e instanceof an.Stop }
    check(stopped, "a wrong position stops")
  }
  equal(an.get(list, 7) ?? an.get(map, "x"), null, "get gives null")
  equal(an.range(1, 3).join() + an.range(3, 1).length, "1,2,30", "range")
})

// ---------- Going to another page ----------

await test("goTo and links only follow safe addresses", async () => {
  const code = inline(`
    an.page(1, (p) => {
      p.show((at) => {
        at.link({ text: "in", to: "/two" })
        at.link({ text: "out", to: "https://example.com/" })
        at.link({ text: "bad", to: "javascript:alert(1)" })
      })
    })
    an.page(2, (p) => { p.show((at) => { at.text({ text: "two" }) }) })`)
  const { root, an, location, page, window } = await open(pageOf({}), code)
  for (const to of ["//evil.example", "/\\evil.example", "/\t/evil.example", "https://evil.example", "javascript:alert(1)", "", "two", "#x"]) {
    let stopped = false
    try { an.goTo(to) } catch (e) { stopped = e instanceof an.Stop }
    check(stopped, `goTo(${JSON.stringify(to)}) must stop`)
  }
  equal(root.find("a", 2).getAttribute("href"), "#", "a bad link goes nowhere")
  equal(root.find("a", 1).click().defaultPrevented, false, "a link to another site is left to the browser")
  equal(root.find("a", 0).click({ ctrlKey: true }).defaultPrevented, false, "ctrl and click opens a new tab")
  let calls = fakeServer({ "/two": () => ({ body: pageOf({ page: 2 }, "", "Two").replace("</title>", '</title><link rel="stylesheet" href="/_an/test/page-2.css">') }) })
  window.scrollY = 300
  equal(root.find("a", 0).click().defaultPrevented, true, "our own link")
  await wait(20)
  equal(page.getElementById("an").textContent + page.title + location.pathname + window.scrollY, "twoTwo/two0", "the page")
  equal(page.querySelectorAll('link').map((l) => l.getAttribute("href")).join(), "/_an/test/style.css,/_an/test/page-2.css", "styles")
  equal(calls.length, 1, "one request")
})

await test("back finds the place again, also after a link with #", async () => {
  const code = inline("an.page(1, (p) => { p.show((at) => { at.text({ text: 'page' }) }) })")
  const { history, an, window, location } = await open(pageOf({}), code, "/one")
  fakeServer({ "/one": () => ({ body: pageOf({}) }), "/two": () => ({ body: pageOf({}) }) })
  history.pushState(null, "", "/one#far") // as the browser does it
  history.go(0)
  history.go(-1)
  window.scrollY = 900
  an.goTo("/two")
  await wait(20)
  equal(location.pathname + window.scrollY, "/two0", "a new page starts at the top")
  window.scrollY = 50
  history.go(-1)
  await wait(20)
  equal(location.pathname + window.scrollY, "/one900", "back")
  history.go(1)
  await wait(20)
  equal(location.pathname + window.scrollY, "/two50", "forward")
})

await test("goTo lets the browser open what it cannot show", async () => {
  const code = inline("an.page(1, (p) => { p.show((at) => { at.text({ text: 'one' }) }) })")
  for (const answer of [new TypeError("no internet"), { body: "<html><body>Error</body></html>" }, { body: pageOf({ home: "/_an/new/" }) }, { body: pageOf({ page: 9 }) }, { body: "%PDF" }]) {
    const { an, location, root } = await open(pageOf({}), code)
    fakeServer({ "/x": () => answer })
    an.goTo("/x")
    await wait(10)
    equal(location.assigned, SITE + "/x", "opened by the browser")
    equal(root.textContent, "one", "the old page stays")
  }
})

await test("only the last goTo counts, and a page that is gone cannot move the visitor", async () => {
  const code = inline(`
    an.page(1, (p) => {
      globalThis.testPage = p
      p.show((at) => { at.text({ text: () => p.get("name", an.string) }) })
    })`)
  const { an, page, location } = await open(pageOf({ values: { name: "start" } }), code)
  const first = globalThis.testPage
  let free
  fakeServer({
    "/slow": async () => { await new Promise((done) => { free = done }); return { body: pageOf({ values: { name: "slow" } }) } },
    "/fast": () => ({ body: pageOf({ values: { name: "fast" } }), url: SITE + "/fast?x=1" }),
  })
  an.goTo("/slow")
  an.goTo("/fast")
  await wait(10)
  free()
  await wait(10)
  equal(page.getElementById("an").textContent + location.pathname + location.search, "fast/fast?x=1", "the last one, with the address after a redirect")
  first.goTo("/slow")
  await wait(10)
  equal(page.getElementById("an").textContent, "fast", "the old page cannot go anywhere")
})

// ---------- Colors that can be read ----------

await test("the normal look has enough contrast, in light and in dark", () => {
  const css = readFileSync(new URL("../../runtime/style.css", here), "utf8")
  const lin = (c) => (c <= 0.04045 ? c / 12.92 : ((c + 0.055) / 1.055) ** 2.4)
  const lum = (h) => [1, 3, 5].map((i) => lin(parseInt(h.slice(i, i + 2), 16) / 255)).reduce((s, c, i) => s + c * [0.2126, 0.7152, 0.0722][i], 0)
  const contrast = (a, b) => { const [x, y] = [lum(a), lum(b)].sort((p, q) => q - p); return (x + 0.05) / (y + 0.05) }
  const color = (name, dark) => {
    const value = new RegExp(`--t-${name}: ([^;]*);`).exec(css)[1], both = /var\(--an-d,(#\w+)\) var\(--an-l,(#\w+)\)/.exec(value)
    return both ? both[dark ? 2 : 1] : value
  }
  for (const dark of [false, true]) {
    for (const behind of ["background-behind", "surface-behind"]) {
      for (const ink of ["text", "muted", "primary", "danger"]) check(contrast(color(ink, dark), color(behind, dark)) >= 4.5, `${ink} on ${behind}, dark ${dark}: ${contrast(color(ink, dark), color(behind, dark))}`)
      check(contrast(color("muted-edge", dark), color(behind, dark)) >= 3, `the edge of an input on ${behind}, dark ${dark}`)
    }
    for (const fill of ["primary", "danger", "text", "surface", "muted", "background", "border"]) check(contrast(color(fill + "-fill"), color(fill + "-on")) >= 4.5, `letters on ${fill}`)
  }
  check(contrast("#b42318", "#ffffff") >= 4.5, "the problem message")
  // Colors that a program picks.
  let worst = 21, letters = 21
  for (const [name, word, value, text] of lines) {
    if (name !== "styleText" || !value.startsWith("#") || !text) continue
    if (word === "color") {
      const dark = /--an-l,(#\w+)/.exec(text)?.[1] ?? /:(#\w+)/.exec(text)[1]
      worst = Math.min(worst, contrast(dark, "#0e1014"), contrast(dark, "#1f1f1f"))
    }
    if (word === "fill") letters = Math.min(letters, contrast(...text.match(/#\w{6}/g).filter((_, i) => i !== 1)))
  }
  check(worst >= 4.5, `letters in dark mode: ${worst}`)
  check(letters >= 4.5, `letters on a button: ${letters}`)
})

rmSync(work, { recursive: true, force: true })
console.log(`\n${tests} tests, ${checks} checks, ${failed} failed. Compared with the server: ${lines.length} lines`)
process.exit(failed ? 1 : 0)
