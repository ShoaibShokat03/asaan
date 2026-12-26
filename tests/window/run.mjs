// Tests of Windows apps: node tests/window/run.mjs [name ...]
// Each app is built and used on a hidden desktop, with the steps of its .txt file, see driver.c. Files in errors/ must
// give the error of their first line. Two programs at most run at the same time.
import { execFile } from "child_process"
import fs from "fs"
import path from "path"
import { testSetup } from "./setup.mjs"
const here = "tests/window", work = path.resolve("build/window-test"), asaan = path.resolve("build/asaan.exe")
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
