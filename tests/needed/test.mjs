// `asaan test` runs only the tests that a change can affect: node tests/needed/test.mjs
import fs from 'node:fs'
import path from 'node:path'
import { spawnSync } from 'node:child_process'
const root = path.resolve(import.meta.dirname, '../..'), win = process.platform === 'win32', asaan = path.join(root, 'build', win ? 'asaan.exe' : 'asaan'), dir = path.join(root, 'build', 'needed')
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.mkdirSync(dir + '/cache', { recursive: true })
const env = { ...process.env, XDG_CACHE_HOME: dir + '/cache' } // on Windows, a test has its place by its full path
delete env.ASAAN_CHECK_MEMORY; delete env.ASAAN_AGAIN
let good = 0, bad = 0
const write = (name, text) => fs.writeFileSync(path.join(dir, name), text)
const run = (...more) => { const p = spawnSync(asaan, ['test', 'shop.an', ...more], { cwd: dir, env, encoding: 'utf8' }), out = (p.stdout + p.stderr).replace(/\r/g, ''); return { code: p.status, ran: [...out.matchAll(/^(ok  |FAIL)  (.*?)(?:, with .*)?$/gm)].map((m) => m[2]).join(', '), left: Number(out.match(/^(\d+) tests? w/m)?.[1] ?? 0), out } }
const is = (name, r, ran, left, code = 0) => { if (r.ran === ran && r.left === left && r.code === code) return good++; bad++; console.log(`FAIL needed: ${name}\n  is:     ${r.ran} | ${r.left} | ${r.code}\n  wanted: ${ran} | ${left} | ${code}\n${r.out}`) }
const shop = { tax: 'fn tax(n: int): int { return n * 2 }', total: 'fn total(n: int): int { return tax(n) + 1 }', other: 'fn other(): string { return "a" }', cls: `class Animal {
  name: string
  fn sound(): string { return "?" }
}
class Dog extends Animal {
  override fn sound(): string { return "wuff" }
}
fn hear(a: Animal): string { return a.sound() }`, own: 'fn string.loud(): string { return this.upper() }', main: 'print("hello")', zone: '', test: 'test "other" { expect(other() == "a") }' }
const save = (more = {}) => write('shop.an', `import { price as cost } from "./price.an"
${Object.entries({ ...shop, ...more }).filter(([k]) => k !== 'test').map(([, v]) => v).join('\n\n')}

test "total" { expect(total(2) == 5) }
${more.test ?? shop.test}
test "animal" { expect(hear(Animal("x")) == "?") }
test "loud" { expect("a".loud() == "A") }
test "price" { expect("{cost()}" == "7") }
test "file" { expect(!(await file.exists("nothing.txt"))) }
test "day" { expect(time.now.year > 2000) }
test "any" (n: random int) { expect(n == n) }
`)
const always = 'file, day, any', price = 'export const start = 7\nexport fn price(): int { return start }\n'
write('shop.an', 'test "old" { expect(true) }\n'); run() // forgets what an older run of this file left
save(); write('price.an', price)
const all = 'total, other, animal, loud, price, ' + always
is('all at first', run(), all, 0)
is('nothing changed', run(), always, 5)
is('--all', run('--all'), all, 0)
save({ tax: 'fn tax(n: int): int { return n + n }' }); is('a function that another one uses', run(), 'total, ' + always, 4)
save({ main: 'print("hello you")' }); is('back again, and only the program changed', run(), 'total, ' + always, 4)
save({ cls: shop.cls.replace('wuff', 'wau') }); is('a class under the one that is used', run(), 'animal, ' + always, 4)
save({ own: shop.own.replace('this.upper()', 'this.trim().upper()') }); is('a function of a text', run(), 'animal, loud, ' + always, 3)
save({ zone: 'app.zone("+05:00")' }); is('a setting is for all', run(), all, 0)
write('price.an', price.replace('= 7', '= 8')); { const r = run(); is('another file, with another name', r, 'price, ' + always, 4, 1) }
{ const r = run(); is('a test that failed runs again', r, 'price, ' + always, 4, 1) }
write('price.an', price); is('repaired', run(), 'price, ' + always, 4)
save({ zone: 'app.zone("+05:00")', test: 'test "other" { expect(other().length == 1) }' }); is('the test itself', run(), 'other, ' + always, 4)
write('shop.an', 'fn a(): int { return 1 }\ntest "a" { expect(a() == 1) }\n'); is('a new program', run(), 'a', 0); is('nothing to run', run(), '', 1)
console.log(`needed: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
