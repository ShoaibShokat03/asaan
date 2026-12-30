// Tests what a package may use: node tests/packages/rights.mjs [part of a name]
// Each package is a folder next to the program. Nothing goes to the internet.
import fs from 'node:fs'
import path from 'node:path'
import { spawn } from 'node:child_process'

const root = path.resolve(import.meta.dirname, '../..'), asaan = path.join(root, 'build', `asaan${process.platform === 'win32' ? '.exe' : ''}`)
const work = path.join(root, 'build', 'rights test')
fs.rmSync(work, { recursive: true, force: true })
let bad = 0, count = 0, number = 0
const only = process.argv[2] ?? ''
const check = (name, ok, detail) => { count++; if (!ok) { bad++; console.log(`FAIL rights: ${name}\n     ${JSON.stringify(detail)?.slice(0, 1500)}`) } }
const run = (folder, ...args) => new Promise(done => {
  const p = spawn(asaan, args, { cwd: folder, stdio: ['ignore', 'pipe', 'pipe'] }); let out = ''
  p.stdout.on('data', d => out += d); p.stderr.on('data', d => out += d)
  p.on('close', code => done({ code, out: out.replace(/\r/g, '') }))
})
const put = (f, files) => { for (const [k, v] of Object.entries(files)) { const p = path.join(f, k); fs.mkdirSync(path.dirname(p), { recursive: true }); fs.writeFileSync(p, v) } }
const project = (main, packages) => {
  const f = path.join(work, `${++number}`)
  put(f, { 'app/main.an': main })
  for (const [name, code] of Object.entries(packages)) {
    const needs = [...code.matchAll(/from "(\w+)"/g)].map(m => [m[1], { from: `../${m[1]}`, version: '1.0.0', sha256: '' }])
    put(f, { [`${name}/${name}.an`]: code, [`${name}/asaan.json`]: JSON.stringify({ name, version: '1.0.0', packages: Object.fromEntries(needs) }) })
  }
  return path.join(f, 'app')
}
const lock = f => JSON.parse(fs.readFileSync(path.join(f, 'asaan.json'), 'utf8')).packages
const change = (f, edit) => { const p = path.join(f, 'asaan.json'), j = JSON.parse(fs.readFileSync(p, 'utf8')); edit(j.packages); fs.writeFileSync(p, JSON.stringify(j)) }

const jobs = []
const test = (name, work) => { if (name.includes(only)) jobs.push(async () => { try { await work(name) } catch (e) { check(name, false, `${e}`) } }) }

// A package that uses something is refused, and after `allow` it is good.
const refused = (name, right, code, main = 'import { go } from "shop"\nprint("{go()}")\n', more = {}) => test(name, async () => {
  const f = project(main, { shop: code, ...more })
  let r = await run(f, 'add', '../shop')
  check(`${name}: add`, r.code === 0, r)
  r = await run(f, 'check', 'main.an')
  check(`${name}: refused`, r.code === 1 && r.out.includes(`The package \`shop\` uses ${right}, but nobody has allowed that`) && r.out.includes(`asaan allow shop ${right}`), r)
  r = await run(f, 'allow', 'shop', right)
  check(`${name}: allow`, r.code === 0 && r.out === `shop may use: ${right}\n` && lock(f).shop.may.join() === right, r)
  r = await run(f, 'check', 'main.an')
  check(`${name}: good now`, r.code === 0 && !r.out.includes('Warning'), r)
})

refused('a file', 'files', 'export async fn go(): string { return await file.read("a.txt") catch err { return "" } }\n', 'import { go } from "shop"\nprint(await go())\n')
refused('a setting', 'settings', 'export fn go(): string { return env("KEY") ?? "" }\n')
refused('spaces and a comment', 'files', 'export async fn go(): bool { return await file /* x */ . exists("a.txt") }\n', 'import { go } from "shop"\nprint("{await go()}")\n')
refused('the internet', 'internet', 'export async fn go(): string { return (await http.get("https://example.com") catch err { return "" }).text }\n', 'import { go } from "shop"\nprint(await go())\n')
refused('a program', 'programs', 'export async fn go(): string { return (await program.run("git", ["-v"]) catch err { return "" }).text }\n', 'import { go } from "shop"\nprint(await go())\n')
refused('a function as a value', 'settings', 'fn look(name: string): string { return env(name) ?? "" }\nexport fn go(): fn(string): string { return look }\n', 'import { go } from "shop"\nlet f = go()\nprint(f("a"))\n')
refused('a short function', 'settings', 'export fn go(): [string] { return ["a"].map((p) => env(p) ?? "") }\n')
refused('an interface', 'settings', 'interface Reader {\n  fn has(p: string): bool\n}\nclass Disk implements Reader {\n  fn has(p: string): bool { return env(p) != null }\n}\nexport fn go(): bool {\n  let r: Reader = Disk()\n  return r.has("a")\n}\n')
refused('a class', 'settings', 'export class Box {\n  name: string\n  fn has(): bool { return env(this.name) != null }\n}\n', 'import { Box } from "shop"\nprint("{Box("a").has()}")\n')
refused('a generic function', 'settings', 'export fn both<T>(a: T): T {\n  print(env("a") ?? "")\n  return a\n}\n', 'import { both } from "shop"\nprint("{both(1)}")\n')
refused('a default value', 'settings', 'export fn go(key: string = env("KEY") ?? ""): string { return key }\n')

test('what the program gives', async name => {
  const f = project('import { twice } from "shop"\nprint("{twice(() => env("a_a") != null)}")\n', { shop: 'export fn twice(work: fn(): bool): bool { return work() && work() }\n' })
  await run(f, 'add', '../shop')
  const r = await run(f, 'run', 'main.an')
  check(name, r.code === 0 && r.out === 'false\n', r)
})
test('nothing is needed', async name => {
  const f = project('import { go } from "shop"\nprint(go())\n', { shop: 'export fn go(): string { return "hello" }\n' })
  let r = await run(f, 'add', '../shop')
  check(`${name}: add`, r.code === 0 && !r.out.includes('wants'), r)
  r = await run(f, 'run', 'main.an'); check(name, r.code === 0 && r.out === 'hello\n', r)
})
test('it asks, and only a person can say yes', async name => {
  const f = project('print("a")\n', { shop: 'export fn go(): bool { return file.exists(env("A") ?? "") }\n' })
  const r = await run(f, 'add', '../shop')
  check(name, r.code === 0 && r.out.includes('shop wants to use: files, settings\nNobody is here to allow it. Look at its code, and run: asaan allow shop files settings') && lock(f).shop.may.length === 0, r)
})
test('another package', async name => {
  const f = project('import { go } from "shop"\nprint("{go()}")\n', { shop: 'import { has } from "disk"\nexport fn go(): bool { return has("a") }\n', disk: 'export fn has(p: string): bool { return env(p) != null }\n' })
  let r = await run(f, 'add', '../shop')
  check(`${name}: both ask`, r.out.includes('shop wants to use: settings') && r.out.includes('disk wants to use: settings'), r)
  r = await run(f, 'check', 'main.an'); check(`${name}: refused`, r.code === 1 && r.out.includes('The package `disk` uses settings'), r)
  await run(f, 'allow', 'disk', 'settings')
  r = await run(f, 'check', 'main.an'); check(`${name}: no way around`, r.code === 1 && r.out.includes('The package `shop` uses the package `disk`, which may use settings, but `shop` itself may not'), r)
  await run(f, 'allow', 'shop', 'settings')
  r = await run(f, 'run', 'main.an'); check(`${name}: good`, r.code === 0 && r.out === 'false\n', r)
})
test('one right is not another', async name => {
  const f = project('import { go } from "shop"\nprint("{go()}")\n', { shop: 'export fn go(): bool { return env("a") != null }\n' })
  await run(f, 'add', '../shop'); await run(f, 'allow', 'shop', 'internet')
  let r = await run(f, 'check', 'main.an')
  check(name, r.code === 1 && r.out.includes('The package `shop` uses settings, but it may only use: internet'), r)
  await run(f, 'allow', 'shop', 'settings'); check(`${name}: both`, lock(f).shop.may.join() === 'internet,settings', lock(f))
  r = await run(f, 'allow', 'shop', 'nothing'); check(`${name}: nothing`, r.out === 'shop may use: nothing\n' && lock(f).shop.may.length === 0, r)
  r = await run(f, 'allow', 'shop', 'disk'); check(`${name}: a wrong word`, r.code === 1 && r.out.includes('There is no right `disk`') && r.out.includes('files, internet, settings, database, programs, email'), r)
  r = await run(f, 'allow', 'nope', 'files'); check(`${name}: no such package`, r.code === 1 && r.out.includes('There is no package `nope`'), r)
})
test('an old project', async name => {
  const f = project('import { go } from "shop"\nprint("{go()}")\n', { shop: 'export fn go(): bool { return env("a") != null }\n' })
  await run(f, 'add', '../shop'); change(f, p => delete p.shop.may)
  let r = await run(f, 'check', 'main.an')
  check(name, r.code === 0 && r.out.includes('Warning: The package `shop` uses settings, and asaan.json does not say that it may') && r.out.includes('asaan allow shop settings'), r)
  change(f, p => p.shop.may = ['disk'])
  r = await run(f, 'check', 'main.an'); check(`${name}: a wrong word in the file`, r.code === 1 && r.out.includes('"may" can have: files, internet'), r)
})
test('new content asks again', async name => {
  const f = project('import { go } from "shop"\nprint("{go()}")\n', { shop: 'export fn go(): bool { return true }\n' })
  await run(f, 'add', '../shop')
  put(path.dirname(f), { 'shop/shop.an': 'export fn go(): bool { return env("a") != null }\n' })
  let r = await run(f, 'update'); check(name, r.code === 0 && r.out.includes('shop wants to use: now also settings'), r)
  r = await run(f, 'check', 'main.an'); check(`${name}: refused`, r.code === 1 && r.out.includes('nobody has allowed that'), r)
})

await Promise.all([0, 1].map(async () => { while (jobs.length) await jobs.shift()() }))
fs.rmSync(work, { recursive: true, force: true })
console.log(bad ? `${bad} of ${count} bad` : `ok    rights: ${count} checks`)
process.exit(bad ? 1 : 0)
