// Which `live` pages have one run for all visitors? A wrong yes would show the rows of one person to others. node tests/live-data/shared.mjs [compiler]
import fs from 'fs'; import http from 'http'; import path from 'path'; import { spawn, spawnSync } from 'child_process'
const compiler = process.argv[2] ?? (process.platform === 'win32' ? 'build\\asaan.exe' : 'build/asaan'), text = fs.readFileSync('tests/live-data/shared.an', 'utf8'), dir = 'build/live-shared'
fs.mkdirSync(dir, { recursive: true })
let bad = 0, count = 0
function look(name, program, never) {
  fs.writeFileSync(dir + '/' + name + '.an', program)
  const made = spawnSync(compiler, ['show-c', dir + '/' + name + '.an'], { encoding: 'utf8', maxBuffer: 1 << 28 })
  const pages = [...program.matchAll(/page "(\/(yes|no)\/[^"]*)"/g)], parts = made.stdout.split(/an_live_start\(\d+\);/).slice(1)
  if (made.status || parts.length !== pages.length) { bad++, console.log('FAIL shared: ' + name, pages.length, parts.length, made.stderr.slice(0, 800)); return }
  pages.forEach(([, address, want], i) => {
    const got = /^\s*an_live_same\(\);/.test(parts[i]) ? 'yes' : 'no'
    count++
    if (got !== (never ? 'no' : want)) bad++, console.log(`FAIL shared: ${name} ${address}: ${got}`)
  })
}
look('pages', text)
look('before', text + '\nbefore "/*" (request) { request.give("shop", request.header("x-shop") ?? "") }\n', true)
look('company', text.replace('class User {', 'class Company {\n  id: int\n  name: string\n}\ntable companies of Company { id: auto }\n\nclass User {\n  companyId: int').replace('table users of User { id: auto }', 'table users of User {\n  id: auto\n  companyId: company\n}'), true)

// The groups at work: other inputs, another `state` and another language get their own rows, and visitors come and go
const program = path.resolve(dir, process.platform === 'win32' ? 'ticks.exe' : 'ticks'), P = 21000 + Math.floor(Math.random() * 15000), wait = ms => new Promise(r => setTimeout(r, ms))
fs.writeFileSync(dir + '/ticks.an', `class Tick {
  id: int
  text: string
}
table ticks of Tick { id: auto }
page "/" (from: int = 0) allow public {
  state word = ""
  live ticks = try await db.all<Tick>((t) => t.id > from && t.text.contains(word), sort: "-id", take: 30)
  input(label: "Word", bind: word)
  for t in ticks by t.id { text(t.text) }
}
api POST "/tick" (text: string) fails allow public { try await db.insert<Tick>(text: text) }
api POST "/gone" (id: int) fails allow public { try await db.delete<Tick>(id) }
`)
const made = spawnSync(compiler, ['build', dir + '/ticks.an', '-o', program], { encoding: 'utf8' }); if (made.status) console.log(made.stderr)
for (const file of fs.readdirSync(dir)) if (/\.db/.test(file)) fs.rmSync(dir + '/' + file)
const log = fs.openSync(dir + '/log', 'w'), at = `http://127.0.0.1:${P}`, p = spawn(program, { cwd: dir, stdio: ['ignore', log, log], env: { ...process.env, PORT: P, ASAAN_NO_BROWSER: '1' } })
const ok = (n, c, x) => { count++; if (!c) bad++, console.log('FAIL shared: ' + n, JSON.stringify(x)?.slice(0, 600)) }
const post = (where, d) => fetch(at + where, { method: 'POST', headers: { Origin: at }, body: new URLSearchParams(d) }).then(r => r.status)
async function open(from, word) {
  const where = '/?from=' + from, data = JSON.parse(/id="an-data">([^]*?)<\/script>/.exec(await (await fetch(at + where)).text())[1]), o = { from, word, rows: data.values.ticks }
  await new Promise((done, no) => o.request = http.get(at + where, { agent: false, headers: { 'x-an-live': encodeURIComponent(JSON.stringify({ tag: data.live, home: data.home, states: { word } })) } }, r => {
    let rest = ''
    r.setEncoding('utf8').on('data', s => {
      const lines = (rest + s).split('\n'); rest = lines.pop()
      for (const m of lines.filter(Boolean).map(l => JSON.parse(l))) { const now = m.values.ticks; o.rows = now.rows ? now.rows.flatMap(r => Array.isArray(r) ? o.rows.slice(r[0], r[0] + r[1]) : [r.row]) : now.all }
    }).on('error', () => {})
    done()
  }).on('error', e => { if (!o.left) no(e) }))
  return o
}
try {
  for (let i = 0; i < 100; i++) { await wait(100); if (await fetch(at + '/').catch(() => null)) break }
  const all = [], kinds = [[0, ''], [5, ''], [0, 'a'], [0, 'b']]
  let rows = [], id = 0
  const right = o => JSON.stringify(o.rows.map(r => r.id)) === JSON.stringify(rows.filter(r => r.id > o.from && r.text.includes(o.word)).sort((a, b) => b.id - a.id).slice(0, 30).map(r => r.id))
  for (let i = 0; i < 60; i++) all.push(await open(...kinds[i % 4]))
  for (let i = 0; i < 120; i++) {
    const text = 'ab'[i % 2] + i
    await post('/tick', { text }); rows.push({ id: ++id, text })
    if (i % 7 === 3) { const old = rows.splice(Math.floor(rows.length / 2), 1)[0]; await post('/gone', { id: old.id }) }
    if (i % 3 === 0) { const o = all.splice(i % all.length, 1)[0]; o.left = true; o.request.destroy() }
    if (i % 3 === 1) all.push(await open(...kinds[i % 4]))
    if (i % 40 === 20) await wait(300)
  }
  await wait(1200)
  const wrong = all.filter(o => !right(o))
  ok('all have the right rows', !wrong.length, [wrong.length, all.length, wrong[0] && [wrong[0].from, wrong[0].word, wrong[0].rows.map(r => r.id), rows.map(r => r.id)]])
  for (const o of all) o.left = true, o.request.destroy()
  await wait(300)
  const last = await open(0, ''); await post('/tick', { text: 'z' }); rows.push({ id: ++id, text: 'z' }); await wait(400)
  ok('after all have left', right(last), last.rows)
  last.left = true, last.request.destroy()
} finally { p.kill() }
await wait(200)
const said = fs.readFileSync(dir + '/log', 'utf8'); ok('the log', !/Error|mistake|memory/.test(said), said.slice(0, 600))
console.log(bad ? `shared: ${bad} wrong` : `shared: ${count} good`)
process.exit(bad ? 1 : 0)
