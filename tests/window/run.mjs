// Tests of Windows apps: node tests/window/run.mjs [name ...]
// Each app is built and used on a hidden desktop, with the steps of its .txt file, see driver.c. Files in errors/ must
// give the error of their first line. Two programs at most run at the same time.
import { execFile } from "child_process"
import fs from "fs"
import path from "path"
import { testSetup } from "./setup.mjs"
import { testPhone } from "./phone_command.mjs"
import { testUpdate } from "./update.mjs"
import { testBackup } from "./backup.mjs"
const here = "tests/window", work = path.resolve(process.env.ASAAN_WORK ?? "build/window-test"), asaan = path.resolve(process.env.ASAAN_EXE ?? "build/asaan.exe")
const only = process.argv.slice(2)
fs.rmSync(work, { recursive: true, force: true })
fs.mkdirSync(work, { recursive: true })
const run = (file, args, input, cwd) => new Promise(done => {
  const p = execFile(file, args, { cwd, timeout: 60000, encoding: "utf8" }, (e, out, err) => done({ code: e ? e.code ?? -1 : 0, text: out + err }))
  if (input !== undefined) p.stdin.end(input)
})
let bad = 0, good = 0
const say = (name, ok, text) => { ok ? good++ : (bad++, console.log(`FAILED ${name}\n${text}`)) }

const driver = path.join(work, "driver.exe")
const made = await run("gcc", ["-O1", "-w", "-o", driver, `${here}/driver.c`, "-luser32", "-lgdi32"])
if (made.code) { console.log(made.text); process.exit(1) }

const jobs = []
if (!only.length || only.includes("phone-command")) jobs.push(() => testPhone({ run, asaan, here, work, say }))
if (!only.length || only.includes("setup")) jobs.push(async () => say("setup", ...await testSetup({ run, asaan, driver, here, work })))
for (const file of fs.readdirSync(here).filter(f => f.endsWith(".txt"))) {
  const name = file.slice(0, -4)
  if (only.length && !only.includes(name)) continue
  jobs.push(async () => {
    const exe = path.join(work, `${name}.exe`), folder = path.join(work, name)
    fs.mkdirSync(folder)
    const built = await run(asaan, ["build", `${here}/${name}.an`, "-o", exe])
    if (built.code) return say(name, false, built.text)
    if (name === "shop") {
      fs.copyFileSync(`${here}/green.jpg`, `${folder}/copy.jpg`) // read while the app runs
      fs.writeFileSync(`${folder}/given.txt`, "hello")
    }
    if (name === "pad") fs.writeFileSync(`${folder}/given.txt`, "x\r\ny")
    const used = await run(driver, [exe], fs.readFileSync(`${here}/${file}`, "utf8"), folder) // its database goes into this folder
    say(name, !used.code, used.text)
    if (name !== "tasks" && name !== "stops") return
    const quick = await run(driver, [asaan, "run", path.resolve(`${here}/${name}.an`)], fs.readFileSync(`${here}/${file}`, "utf8"), folder)
    say(`${name} with asaan run`, !quick.code, quick.text)
  })
}
// A phone app with its own server, with the screen Login and with app.login(...). They use the same port, so one after the other.
if (!only.length || only.includes("update")) jobs.push(() => testUpdate({ run, asaan, driver, work, say }))
if (!only.length || only.includes("backup")) jobs.push(() => testBackup({ run, asaan, driver, work, say }))
if (!only.length || only.includes("live")) jobs.push(async () => {
  const used = await run(process.execPath, [`${here}/live.mjs`])
  say("live with a server", !used.code, used.text)
})
if (!only.length || only.includes("calls")) jobs.push(async () => {
  for (const word of ["Login", "login"]) {
    const used = await run(process.execPath, [`${here}/calls.mjs`, word])
    say(word === "login" ? "calls with app.login" : "calls", !used.code, used.text)
  }
})
// One file with a website and screens: both run, the phone ends alone, and the phone has no code or words of the server.
if (!only.length || only.includes("sides")) jobs.push(async () => {
  const file = path.resolve(`${here}/sides.an`), folder = path.join(work, "sides")
  fs.mkdirSync(folder)
  const p = execFile(driver, [asaan, "run", file], { cwd: folder, timeout: 60000, env: { ...process.env, PORT: "8193" } })
  let text = "", web = ""
  const ended = new Promise(done => p.on("exit", done))
  p.stdout.on("data", t => text += t)
  p.stdin.write(fs.readFileSync(`${here}/sides.steps`, "utf8"))
  await new Promise(done => { p.stdin.write("picture done.bmp\n"); const t = setInterval(() => { if (p.exitCode !== null || fs.existsSync(path.join(folder, "done.bmp"))) clearInterval(t), done() }, 100) })
  for (let i = 0; i < 50 && !web && p.exitCode === null; i++) web = await fetch("http://localhost:8193/").then(r => r.text()).catch(() => new Promise(done => setTimeout(done, 200)).then(() => ""))
  p.stdin.end()
  await ended
  say("sides: the phone", !/failed/.test(text), text)
  say("sides: the website still runs", web.includes("HELLO!"), web || text)
  const files = fs.readdirSync(folder)
  say("sides: two databases", files.includes("app.db") && files.includes("phone.db"), files.join(" "))
  const code = side => new Promise(done => execFile(asaan, ["show-c", file], { env: { ...process.env, ...side }, maxBuffer: 1 << 26 }, (e, out) => done(e ? "" : out)))
  const [server, phone] = [await code({}), await code({ ASAAN_ONLY_SCREENS: "1" })]
  for (const word of ["SecretOfTheServer", "OnlyOnTheServer", "/posts", "login"]) say(`sides: ${word}`, server.includes(word) && phone && !phone.includes(word), "It must be only in the server")
  say("sides: the screens", phone.includes("OnlyOnThePhone") && server && !server.includes("OnlyOnThePhone"), "They must be only in the phone")
})
for (const file of fs.readdirSync(`${here}/errors`)) {
  if (only.length && !only.includes("errors")) break
  jobs.push(async () => {
    const wanted = fs.readFileSync(`${here}/errors/${file}`, "utf8").split(/\r?\n/)[0].replace("// expect: ", "")
    const got = await run(asaan, ["show-c", `${here}/errors/${file}`])
    say(file, got.code === 1 && got.text.includes(`Error: ${wanted}`), `wanted: ${wanted}\n${got.text}`)
  })
}
await Promise.all([1, 2].map(async () => { for (let j; (j = jobs.shift());) await j() }))
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
