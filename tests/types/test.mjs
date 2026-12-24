// Values of one of several types, and `yield`, in apis and in a page with JavaScript. Needs only Node.js.
//   node tests/types/test.mjs
import { spawn, spawnSync } from "node:child_process"
import fs from "node:fs"
import path from "node:path"
import { pathToFileURL } from "node:url"
import { Page } from "../screens/dom.mjs"

const root = path.resolve(import.meta.dirname, "../.."), work = path.join(root, "build", "types")
fs.rmSync(work, { recursive: true, force: true })
fs.mkdirSync(work, { recursive: true })
let bad = 0, count = 0
const check = (name, is, want) => { count++; if (is !== want) { bad++; console.log(`FAIL types: ${name}\n   is:     ${is}\n   wanted: ${want}`) } }
const wait = (ms) => new Promise((done) => setTimeout(done, ms))
const exe = process.platform === "win32" ? ".exe" : ""
const built = spawnSync(path.join(root, "build", `asaan${exe}`), ["build", "tests/types/site.an", "-o", `build/types/site${exe}`], { cwd: root, encoding: "utf8" })
if (built.status) { console.log("FAIL types: build\n" + built.stdout + built.stderr); process.exit(1) }

const port = 21000 + Math.floor(Math.random() * 15000), site = `http://localhost:${port}`
let out = "", err = "", ended
const server = spawn(path.join(work, `site${exe}`), [], { cwd: work, env: { ...process.env, PORT: `${port}`, ASAAN_CHECK_MEMORY: "1" } })
server.stdout.on("data", (d) => out += d)
server.stderr.on("data", (d) => err += d)
server.on("exit", (c) => ended = [c])
process.on("uncaughtException", (e) => { console.log("FAIL types:", e, out, err); server.kill(); process.exit(1) })
for (let i = 0; i < 200 && !/ready/.test(out) && !ended; i++) await wait(50)
const realFetch = globalThis.fetch
const get = async (where) => (await realFetch(site + where)).text()
const post = async (where, body) => { const r = await realFetch(site + where, { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify(body) }); return `${r.status} ${await r.text()}` }

const item = (value) => post("/item", { item: value })

check("a number", await get("/item/5"), '{"id":5,"note":null,"size":"big"}')
check("a text", await get("/item/abc"), '{"id":"abc","note":null,"size":"big"}')
check("an object", await item({ id: 5, note: "x", size: "small" }), '200 "number 6, string x, true"')
check("other types", await item({ id: "q", note: 7, size: 3 }), '200 "text Q, int 7, false"')
check("nothing", await item({ id: "q", note: null, size: 3 }), '200 "text Q, none, false"')
for (const id of [true, 1.5, [], {}, null]) check(`refused: ${JSON.stringify(id)}`, (await item({ id, note: null, size: 3 })).slice(0, 3), "400")
check("a wrong choice", (await item({ id: 1, note: null, size: "huge" })).slice(0, 3), "400")
check("an input with a number", await post("/id", { id: 5 }), "200 5")
check("an input with a text", await post("/id", { id: "5" }), '200 "5"')
check("an input with null", await post("/id", { id: null }), '200 "nothing"')
check("one by one", await get("/evens?to=9"), "[2,4,6,8]")
check("one by one, long", JSON.parse(await get("/evens?to=100000")).length, 1000)
check("with try", await get("/letters?text=ab"), '"a1b1"')
check("an error", (await realFetch(site + "/letters?text=a!")).status, 500)

// The page, on the small page of tests/screens
const html = await get("/"), href = html.match(/src="([^"]*app[^"]*\.js)"/)?.[1] ?? html.match(/type="module" src="([^"]+)"/)[1]
fs.writeFileSync(path.join(work, "package.json"), '{"type":"module"}')
fs.writeFileSync(path.join(work, "app.js"), await get(href))
const home = html.match(/"home":"([^"]+)"/)[1]
fs.writeFileSync(path.join(work, "browser.js"), (await get(home + "browser.js")).replaceAll("import.meta.url", JSON.stringify(site + home + "browser.js")))
fs.writeFileSync(path.join(work, "library.js"), fs.readFileSync(path.join(root, "runtime/library.js")))
const page = new Page(html), at = new URL(site)
const location = { href: at.href, pathname: "/", search: "", hash: "", origin: at.origin }
Object.assign(globalThis, { document: page, location, window: { scrollY: 0, scrollTo() {}, addEventListener() {} }, DOMParser: class { parseFromString(s) { return new Page(s) } },
  history: { state: null, pushState() {}, replaceState() {} } })
globalThis.fetch = (url, more) => realFetch(new URL(url, site), { ...more, headers: { ...more?.headers, Origin: site } })
await import(pathToFileURL(path.join(work, "app.js")).href)
await wait(50)
const main = page.getElementById("an"), texts = () => main.all.filter((e) => e.localName === "p").map((e) => e.textContent).join("|")
const press = async (name) => { main.all.find((e) => e.localName === "button" && e.textContent === name).click(); await wait(150) }
let names = ""
const line = (id, back, total, kind) => `id ${id}|back ${back}|total ${total}|given from the server|names ${names}|it is ${kind}`
check("the page", texts(), line("number 6", "start", 0, "a number"))
await press("more"); check("more", texts(), line("number 7", "start", 0, "a number"))
await press("swap"); check("swap a number", texts(), line("number 7", "was 6", 0, "a number"))
await press("text"); check("text", texts(), line("text ABC", "was 6", 0, "text"))
await press("more"); check("more does nothing", texts(), line("text ABC", "was 6", 0, "text"))
await press("swap"); check("swap a text", texts(), line("text ABC", "3", 0, "text"))
await press("number"); check("number", texts(), line("number 8", "3", 0, "a number"))
await press("sum"); check("sum", texts(), line("number 8", "3", 12 + 6 + 22, "a number"))
await press("tree"); names = "abcd1244"; check("functions of classes and enums", texts(), line("number 8", "3", 40, "a number"))
await press("letters"); check("letters", texts(), line("number 8", "3", 122, "a number"))

await realFetch(site + "/-stop").catch(() => {})
for (let i = 0; i < 200 && !ended; i++) await wait(50)
if (!ended) server.kill()
check("the end", ended?.[0], 0)
check("the log", /^[^]{0,40}no !\n[^\n]*GET \/letters\?text=a!\s*$/.test(err) || err, true)
console.log(bad ? `types: ${bad} of ${count} are wrong` : `types: ${count} checks, all good`)
process.exit(bad ? 1 : 0)
