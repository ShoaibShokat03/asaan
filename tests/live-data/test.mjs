// `live` values of a page, as a real website with two companies: node tests/live-data/test.mjs [compiler]
// More cores: CORES=2. Many open pages: MANY=1000
import fs from 'fs'; import path from 'path'; import http from 'http'; import { spawn, spawnSync } from 'child_process'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build/asaan.exe' : 'build/asaan')), many = +(process.env.MANY ?? 200)
const P = 21000 + Math.floor(Math.random() * 15000), run = path.resolve('build/live-test'), program = path.join(run, windows ? 'shop.exe' : 'shop')
fs.rmSync(run, { recursive: true, force: true }); fs.mkdirSync(run, { recursive: true })
const b = spawnSync(compiler, ['build', 'tests/live-data/shop.an', '-o', program], { encoding: 'utf8' }); if (b.status) { console.log('FAIL live: the website does not build\n' + b.stdout + b.stderr); process.exit(1) }
const log = fs.openSync(run + '/log', 'a'), cores = +(process.env.CORES ?? 1), wait = ms => new Promise(r => setTimeout(r, cores > 1 ? ms + 500 : ms)), at = `http://127.0.0.1:${P}`
const p = spawn(program, { cwd: run, stdio: ['ignore', log, log], env: { ...process.env, PORT: P, MAX_CONNECTIONS: '3000', ASAAN_NO_BROWSER: '1' } })
for (let i = 0; i < 100; i++) { await wait(100); if (await fetch(at + '/login').catch(() => null)) break }
let bad = 0, count = 0; const ok = (n, c, x) => { count++; if (!c) { bad++; console.log('FAIL live: ' + n, JSON.stringify(x)) } }
class V {
  jar = {}
  cookie() { return Object.entries(this.jar).map(([a, b]) => a + '=' + b).join('; ') }
  async call(where, d) {
    const r = await fetch(at + where, { method: d ? 'POST' : 'GET', redirect: 'manual', headers: { Origin: at, Cookie: this.cookie(), ...(d ? { 'Content-Type': 'application/x-www-form-urlencoded' } : {}) }, body: d ? new URLSearchParams(d) : undefined })
    for (const c of r.headers.getSetCookie()) { const [, a, b] = c.match(/^([^=]+)=([^;]*)/); this.jar[a] = b }
    return [r.status, await r.text()]
  }
  // Opens a page and follows it, as browser.js does.
  async open(where, states = {}, more = {}) {
    const page = (await this.call(where))[1], data = JSON.parse(/id="an-data">([^]*?)<\/script>/.exec(page)[1]), o = { data, seen: [], times: [], text: '', status: 0 }
    const ask = encodeURIComponent(JSON.stringify({ tag: data.live, home: data.home, states }))
    await new Promise((done, no) => {
      o.request = http.get(at + where, { agent: false, headers: { 'x-an-live': ask, cookie: this.cookie(), ...more } }, r => {
        let rest = ''
        o.status = r.statusCode
        r.setEncoding('utf8').on('data', s => {
          o.text += s
          const lines = (rest + s).split('\n'); rest = lines.pop()
          for (const line of o.status === 200 ? lines : []) if (line) {
            const m = JSON.parse(line)
            o.seen.push(m); o.times.push(Date.now())
            for (const [name, now] of Object.entries(m.values ?? {})) data.values[name] = now.rows ? now.rows.flatMap(r => Array.isArray(r) ? data.values[name].slice(r[0], r[0] + r[1]) : [r.row]) : now.all
          }
        }).on('end', () => o.over = true).on('error', () => o.over = true)
        done()
      }).on('error', no)
    })
    return o
  }
}
const texts = o => o.data.values.orders.map(x => x.text).join()
try {
  await new V().call('/start', {})
  const v = []
  for (let i = 1; i <= 4; i++) { const u = new V(); await u.call('/in', { id: i }); v.push(u) } // 1 and 2: company 1. 3 and 4: company 2
  const [a, a2, b1] = await Promise.all([v[0].open('/'), v[1].open('/'), v[2].open('/')])
  await wait(300)
  ok('nothing to say at first', !a.seen.length && a.status === 200, a.seen)
  let start = Date.now()
  await v[0].call('/order', { text: 'one', total: 5 }); await wait(300)
  ok('both of the company', texts(a) === 'one' && texts(a2) === 'one', [a.data, a2.data])
  ok('in under a second', a2.times[0] - start < 1000, a2.times[0] - start)
  ok('not the other company', texts(b1) === '' && !/one/.test(b1.text), b1.text)
  await v[2].call('/order', { text: 'theirs', total: 5 }); await wait(300)
  ok('the other company', texts(b1) === 'theirs' && !/theirs/.test(a.text + a2.text), b1.text)
  ok('no secret', !/SECRET|note/.test(a.text + b1.text), a.text)
  // Only what is new
  for (let i = 0; i < 30; i++) await v[0].call('/order', { text: 'many' + i, total: i })
  await wait(1500)
  ok('all rows', a.data.values.orders.length === 31, a.data.values.orders.length)
  ok('many changes are fewer messages', a.seen.length < 28, a.seen.length)
  let before = a.text.length; await v[0].call('/order', { text: 'last', total: 1 }); await wait(400)
  ok('only the new row', a.text.length - before < 160 && texts(a).endsWith('last'), a.text.slice(before))
  // A page that follows a `state`
  const f = await v[0].open('/', { least: '25' }); await wait(300)
  ok('state', f.data.values.orders.every(o => o.total >= 25) && f.data.values.orders.length === 5, f.data.values)
  // A bell of the package asaan/notify
  const bell = await v[1].open('/bell'), quiet = await v[2].open('/bell')
  await v[0].call('/tell', { to: 2 }); await wait(400)
  ok('live bell', bell.data.values.count === 1 && quiet.data.values.count === 0, [bell.data.values, quiet.data.values])
  await v[1].call('/looked', {}); await wait(400)
  ok('looked at', bell.data.values.count === 0, bell.data.values)
  // What is taken back is never shown
  before = a.text.length; await v[0].call('/undone', {}); await wait(700)
  ok('undone', !/UNDONE/.test(a.text) && a.text.length === before, a.text.slice(before))
  // Rows of one person
  const n1 = await v[0].open('/notes'), n2 = await v[1].open('/notes')
  await v[0].call('/note', { text: 'mine' }); await wait(400)
  ok('owner', /mine/.test(n1.text) && !/mine/.test(n2.text), [n1.text, n2.text])
  // A right that ends, and signing out
  const admin = await v[0].open('/admin'), as = v[0].cookie()
  await v[0].call('/order', { text: 'x', total: 1 }); await wait(400)
  ok('admin sees', admin.data.values.all === 33, admin.data.values)
  await v[1].call('/role', { id: 1, role: 'user' }); await v[1].call('/order', { text: 'after', total: 1 }); await wait(500)
  ok('not an admin any more', admin.data.values.all === 33 && admin.seen.at(-1).end && admin.over, admin.seen)
  ok('but still here', /after/.test(a.text), a.text.slice(-200))
  await v[0].call('/out', {}); before = a.text.length
  await v[1].call('/order', { text: 'later', total: 1 }); await wait(500)
  ok('signed out', !/later/.test(a.text) && a.seen.at(-1).end && a.over, a.text.slice(before))
  // Wrong questions
  const other = await v[1].open('/', {}, { origin: 'https://bad.example' }); ok('another website', other.status === 403, other.status)
  const state = await v[1].open('/', { least: [7] }); await wait(200); ok('a wrong state', state.seen[0]?.end, state.seen)
  const raw = await fetch(at + '/many', { headers: { 'x-an-live': '%7Bnot json' } }); ok('not JSON', (await raw.text()).includes('"old":true'))
  // Many visitors. All come from one address here, so each says another one
  const open = [], one = new V(); let refused = 0
  for (let i = 0; i < many; i += 50) open.push(...await Promise.all([...Array(50).keys()].map(k => one.open('/many', {}, {}).catch(() => null))))
  await wait(500)
  const good = open.filter(o => o?.status === 200); refused = open.length - good.length
  ok('at most 100 for one address', good.length <= 100 * cores && good.length >= 90, [good.length, refused])
  start = Date.now(); await one.call('/tick', {}); await wait(1500)
  ok('all have it', good.every(o => o.data.values.count === 1), good.filter(o => o.data.values.count !== 1).length)
  console.log('  the last of', good.length, 'pages after', Math.max(...good.map(o => o.times.at(-1) - start)), 'ms')
  for (const o of open) o?.request.destroy()
} finally { p.kill() }
await wait(300)
const said = fs.readFileSync(run + '/log', 'utf8'); ok('the log', !/Error [0-9]+|mistake|memory/.test(said.replace(/taken back/g, '').replace(/Error \d+: \n[^\n]*\n?/g, '')), said.slice(-900))
console.log(bad ? `live: ${bad} of ${count} failed` : `live: ${count} good`)
process.exit(bad ? 1 : 0)
