// Random conditions: the database must give the same rows as `filter` in normal code.
// node tests/store/where-fuzz.mjs [seed] [programs]. DATABASE_URL can name a real server with an empty database.
import fs from 'fs'
import { spawnSync } from 'child_process'
let seed = +(process.argv[2] ?? 1)
const programs = +(process.argv[3] ?? 4), dir = 'build/store-fuzz'
const rnd = n => (seed = (seed * 1103515245 + 12345) % 2147483648, Math.floor(seed / 65536) % n), pick = a => a[rnd(a.length)]
const texts = ['', 'a', 'Ab', 'ab', 'A%', '_b', "it's", 'äÖ', 'ÄÖ', 'йЖ', 'a\\b', '100%', 'abab', 'b', 'é', '😀a', '?', '$1', '--', 'a b'], str = t => JSON.stringify(t)
const numbers = [-3, 0, 1, 2, 5, 9], decimals = ['0', '1.5', '10', '9.99', '-2.25', '100', '0.000000000001'], floats = ['0.0', '1.5', '-2.5', '0.1', '1000000.0']
const kinds = ['Kind.big', 'Kind.small', 'Kind.odd'], times = ['time.of(2024, 1, 2)', 'time.of(2025, 6, 7)', 'time.of(1960, 1, 1)']
const values = { int: () => pick([...numbers, 'n', 'n + 1', 'ids.length']), text: () => pick([...texts.map(str), 'word', 'word', 'word.lower()']), dec: () => pick([...decimals, 'price']), float: () => pick([...floats, 'size']), kind: () => pick([...kinds, 'kind']), time: () => pick([...times, 'day']), bool: () => pick(['true', 'false', 'flag']) }
const fields = { int: ['id', 'count'], text: ['name', 'code'], dec: ['price', 'cost'], float: ['size'], kind: ['kind'], time: ['at'], bool: ['done', 'open'] }
const maybe = { int: 'stock', text: 'note', dec: 'low', float: 'high', kind: 'other', time: 'until', bool: 'sure' }, optional = { int: 'mi', text: 'mt', dec: 'md' }
const compare = ['<', '>', '<=', '>=', '==', '!='], has = ['contains', 'startsWith', 'endsWith']
const flip = (a, op, b) => rnd(4) ? `${a} ${op} ${b}` : `${b} ${op} ${a}`
function leaf() {
  const t = pick(Object.keys(fields)), f = 'p.' + pick(fields[t]), m = 'p.' + maybe[t], v = values[t](), op = ['int', 'dec', 'float', 'time'].includes(t) ? pick(compare) : pick(['==', '!='])
  switch (rnd(17)) {
    case 0: case 1: case 2: return flip(f, op, v)
    case 3: return `(${m} ${pick(['==', '!='])} null)`
    case 4: return flip(m, pick(['==', '!=']), v)
    case 5: return `(${m} != null && ${flip(m, op, v)})`
    case 6: return `(${m} == null || ${flip(m, op, v)})`
    case 7: return flip(`(${m} ?? ${v})`, op, values[t]())
    case 8: return fields[t][1] ? `p.${fields[t][0]} ${op} p.${fields[t][1]}` : `${f} == ${v}`
    case 9: return `${f} ${pick(['==', '!='])} ${m}`
    case 10: { const o = pick(Object.keys(optional)); return `p.${pick([maybe[o], ...fields[o]])} ${pick(['==', '!='])} ${optional[o]}` }
    case 11: return pick(['ids.contains(p.count)', 'words.contains(p.name)', 'none.contains(p.id)', '[1, 2, n].contains(p.id)', `(p.stock != null && ids.contains(p.stock))`, '[Kind.big, kind].contains(p.kind)'])
    case 12: { const x = pick(['', '', '.lower()', '.upper()']); return `p.name${x}.${pick(has)}(${values.text()})` }
    case 13: return pick([`p.name.${pick(has)}(p.code)`, `${values.text()}.${pick(has)}(p.name)`, `(p.note ?? word).${pick(has)}(${values.text()})`, `p.name.lower() == ${values.text()}`, `p.name.length ${pick(compare)} ${values.int()}`])
    case 14: return pick(['p.done', '(p.sure ?? flag)', 'p.sure == true', 'flag', 'word == ""', 'mi == null'])
    case 15: return pick([`(mi != null && p.count ${op.length ? pick(compare) : ''} mi)`, `(mi == null || p.count == mi)`, `(none.length > 0 && p.id == none[0])`, `(ids.length < 9 || p.id == none[5])`, `(mt != null && p.name.contains(mt))`, `((mi != null && p.done) && p.id == mi + 1)`, `(!(mt == null || p.open) && p.name == mt.upper())`])
    default: return flip(f, op, v)
  }
}
const cond = d => { const k = rnd(d ? 7 : 1); return k < 2 ? leaf() : k === 6 ? `!(${cond(d - 1)})` : `(${cond(d - 1)} ${pick(['&&', '||'])} ${cond(d - 1)})` }
let wrong = 0, done = 0
fs.mkdirSync(dir, { recursive: true })
for (let program = 0; program < programs; program++) {
  const first = seed, opt = v => rnd(3) ? v : 'null', rows = []
  for (let i = 0; i < 30; i++) rows.push(`  try await db.insert<Row>(count: ${pick(numbers)}, stock: ${opt(pick(numbers))}, name: ${str(pick(texts))}, code: ${str(pick(texts))}, note: ${opt(str(pick(texts)))}, price: ${pick(decimals)}, cost: ${pick(decimals)}, low: ${opt(pick(decimals))}, size: ${pick(floats)}, high: ${opt(pick(floats))}, kind: ${pick(kinds)}, other: ${opt(pick(kinds))}, at: ${pick(times)}, until: ${opt(pick(times))}, done: ${pick(['true', 'false'])}, open: ${pick(['true', 'false'])}, sure: ${opt(pick(['true', 'false']))})`)
  const list = Array.from({ length: 80 }, () => cond(3))
  const local = c => c.replace(/p\.(stock|note|low|high|other|until|sure)\b(?! \?\?)/g, 'x_$1')
  const src = `enum Kind {\n  big\n  small\n  odd\n}
class Row {
  id: int\n  count: int\n  stock: int?\n  name: string\n  code: string\n  note: string?\n  price: decimal\n  cost: decimal\n  low: decimal?\n  size: float\n  high: float?
  kind: Kind\n  other: Kind?\n  at: time\n  until: time?\n  done: bool\n  open: bool\n  sure: bool?
}
table fuzz_rows of Row { }
class Result { var wrong: int }
fn show(result: Result, number: int, found: [Row], right: [Row], count: int, exists: bool) {
  let a = found.map((p) => "{p.id}").join(" ")
  let b = right.map((p) => "{p.id}").join(" ")
  if a != b || count != right.length || exists != (count > 0) {
    print("condition {number}: the database gave [{a}] {count} {exists}, but the program [{b}]")
    result.wrong += 1
  }
}
async fn check(all: [Row], result: Result, n: int, mi: int?, word: string, mt: string?, price: decimal, md: decimal?, size: float, kind: Kind, day: time, flag: bool, ids: [int], words: [string], none: [int]) fails {
${list.map((c, i) => { const l = local(c), lets = [...new Set(l.match(/x_\w+/g) ?? [])].map(x => `    let ${x} = p.${x.slice(2)}\n`).join(''); const w = `(p) => ${c}`; return `  show(result, ${i}, try await db.all<Row>(${w}), all.filter((p) => {\n${lets}    let _p = p\n    return ${l}\n  }), try await db.count<Row>(${w}), try await db.exists<Row>(${w}))` }).join('\n')}
}
async fn run() fails {
${rows.join('\n')}
  let all = try await db.all<Row>()
  let result = Result(0)
  for i in 1..3 {
    try await check(all, result, i, if i == 2 { null } else { i + 1 }, if i == 1 { "" } else if i == 2 { "a" } else { "ÄÖ" }, if i == 3 { null } else { "b" }, if i == 1 { 1.5 } else { 10 }, if i == 2 { null } else { 9.99 }, 1.5, if i == 1 { Kind.big } else { Kind.odd }, time.of(2025, 6, 7), i != 2, [1, 5, i], ["a", "ab", "100%"], [])
  }
  try await db.run(sql"delete from fuzz_rows where 1 = 1")
  print("{result.wrong} wrong")
}
try await run()
`.replace(/ class Result \{ var wrong: int \}/, '')
  fs.writeFileSync(`${dir}/${first}.an`, src)
  const r = spawnSync('build\\asaan.exe', ['run', `${dir}/${first}.an`], { encoding: 'utf8', env: { ...process.env, DATABASE_URL: process.env.DATABASE_URL ?? 'sqlite::memory:', ASAAN_CHECK_MEMORY: '1' } })
  const text = r.stdout + r.stderr
  done += 240
  if (r.status || !/^0 wrong/m.test(r.stdout)) {
    wrong++
    console.log(`FAIL ${dir}/${first}.an exit ${r.status}\n${text.replace(/Warning:[\s\S]*?Help:.*\n+/g, '').slice(0, 1800)}`)
    for (const m of text.matchAll(/^condition (\d+)/gm)) console.log(`  ${m[1]}: ${list[+m[1]]}`)
  }
}
console.log(`where-fuzz: ${done} conditions in ${programs} programs, ${wrong} programs wrong`)
if (wrong) process.exit(1)
