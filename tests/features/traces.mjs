// app.traces(): one request through two servers, with its commands to the database. The service that collects them is a stand-in in this file.
// node tests/features/traces.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
import path from 'node:path'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan'))
const folder = path.resolve('build/traces'), base = 21000 + Math.floor(Math.random() * 8000), program = folder + (windows ? '/site.exe' : '/site')
let bad = 0, count = 0
const is = (name, got, want) => { count++; if (JSON.stringify(got) !== JSON.stringify(want)) { bad++; console.log(`FAIL traces: ${name}\n  got  ${JSON.stringify(got)?.slice(0, 900)}\n  want ${JSON.stringify(want)?.slice(0, 900)}`) } }
const wait = ms => new Promise(r => setTimeout(r, ms))
const until = async (what, ms = 12000) => { for (const end = Date.now() + ms; Date.now() < end; await wait(50)) if (await what()) return true; return false }
fs.rmSync(folder, { recursive: true, force: true })
for (const k of [1, 2, 3, 4]) fs.mkdirSync(`${folder}/${k}`, { recursive: true })
// Only a server whose name stands in the code can be called from a visit, so its port is written into it
fs.writeFileSync(folder + '/site.an', fs.readFileSync('tests/features/traces.an', 'utf8').replaceAll('{other()}', `http://localhost:${base + 2}`))
const made = spawnSync(compiler, ['build', folder + '/site.an', '-o', program], { encoding: 'utf8' })
if (made.status) { console.log('FAIL traces: build', made.stdout + made.stderr); process.exit(1) }

const spans = [], seen = []; let answer = 200, raw = ''
const plain = list => Object.fromEntries(list.map(a => [a.key, a.value.stringValue ?? Number(a.value.intValue)]))
const collector = http.createServer((q, a) => {
  let text = ''; q.setEncoding('utf8'); q.on('data', x => text += x); q.on('end', () => {
    seen.push({ url: q.url, method: q.method, type: q.headers['content-type'], key: q.headers['x-key'], trace: q.headers.traceparent ?? '' })
    if (answer === 200) {
      raw += text
      for (const r of JSON.parse(text).resourceSpans) for (const s of r.scopeSpans[0].spans) spans.push({ ...s, service: plain(r.resource.attributes)['service.name'], at: plain(s.attributes) })
    }
    a.writeHead(answer, { 'content-type': 'application/json' }).end('{}')
  })
})
await new Promise(r => collector.listen(0, '127.0.0.1', r))
const servers = []
async function start(k, more = {}) {
  const env = { ...process.env, PORT: base + k, CORES: 1, OTHER: k === 1 ? `http://localhost:${base + 2}` : '', DATABASE_URL: 'sqlite:shop.db', OTEL_EXPORTER_OTLP_ENDPOINT: `http://127.0.0.1:${collector.address().port}/`, OTEL_EXPORTER_OTLP_HEADERS: 'x-key=a%20b,other=1', ASAAN_CHECK_MEMORY: '1', ...more }
  const s = servers[k] = { said: '', p: spawn(program, [], { cwd: `${folder}/${k}`, env, windowsHide: true }) }
  s.ended = new Promise(r => s.p.on('exit', c => r(s.code = c)))
  s.p.stdout.on('data', x => s.said += x); s.p.stderr.on('data', x => s.said += x)
  await until(() => s.said.includes('Ctrl+C') || s.code !== undefined)
}
const get = async (k, where, headers = {}) => { const a = await fetch(`http://localhost:${base + k}${where}`, { headers }); return `${a.status} ${await a.text()}` }
await Promise.all([start(1), start(2, { OTEL_SERVICE_NAME: 'Stock "1"' }), start(3, { OTEL_TRACES_SAMPLER_ARG: '0', OTEL_SERVICE_NAME: 'Quiet' }), start(4, { OTEL_EXPORTER_OTLP_ENDPOINT: '' })])

const T = '4bf92f3577b34da6a3ce929d0e0e4736', P = '00f067aa0ba902b7'
is('the answers', [await get(1, '/orders/7?secret=mysecret', { traceparent: `00-${T}-${P}-01` }), await get(1, '/two')], ['200 true true', '200 200 404'])
const echo = await get(1, '/echo'), own = await get(1, '/own'), third = await get(3, '/orders/1').catch(e => '' + e), fourth = await get(4, '/echo')
is('a header that the program sets itself stays', [echo, own, fourth], ['200 none', '200 own', '200 none'])
is('an error', [(await get(1, '/bad')).slice(0, 3), (await get(1, '/fails')).slice(0, 3)], ['500', '500'])
await get(1, '/job')
for (const wrong of ['00-' + '0'.repeat(32) + `-${P}-01`, `00-${T}-${P}`, 'x'.repeat(55), `ff-${T}-${P}-01`, `00-${T.toUpperCase()}-${P}-01`]) await get(2, '/echo', { traceparent: wrong })
await get(2, '/echo', { traceparent: `00-${T.replace('4b', '5b')}-${P}-00` })
is('they arrive', await until(() => spans.some(s => s.name === 'job later') && spans.some(s => s.name === 'GET /bad') && spans.filter(s => s.name === 'GET /echo' && s.service !== 'Shop').length >= 6 && spans.some(s => s.name.startsWith('every'))), true)

const mine = spans.filter(s => s.traceId === T), one = name => mine.find(s => s.name === name)
const first = one('GET /orders/{id}'), call = one('GET'), second = one('GET /stock/{id}'), commands = mine.filter(s => s.at['db.system.name'])
is('one line through both servers', [first?.parentSpanId, first?.service, call?.parentSpanId === first?.spanId, second?.parentSpanId === call?.spanId, second?.service, mine.length], [P, 'Shop', true, true, 'Stock "1"', 6])
is('the kinds', [first?.kind, call?.kind, second?.kind, commands.map(s => s.kind)], [2, 3, 2, [3, 3, 3]])
is('what they say', [first?.at, call?.at], [{ 'http.request.method': 'GET', 'http.route': '/orders/{id}', 'http.response.status_code': 200 }, { 'http.request.method': 'GET', 'server.address': 'localhost', 'http.response.status_code': 200 }])
const shop = commands.filter(s => s.service === 'Shop')
is('the database', [shop.map(s => s.name), shop.every(s => s.parentSpanId === first?.spanId), shop[1]?.at['db.query.text'], shop[1]?.at['db.system.name']], [['insert orders', 'select'], true, 'select * from orders where name = ?', 'sqlite'])
is('nothing private goes out', ['mysecret', 'hidden-in-address', 'secret='].filter(w => raw.includes(w)), [])
is('the times fit', mine.every(s => { const a = BigInt(s.startTimeUnixNano), b = BigInt(s.endTimeUnixNano); return b >= a && b - a < 20000000000n && Math.abs(Number(a / 1000000n) - Date.now()) < 60000 }) && BigInt(call.startTimeUnixNano) >= BigInt(first.startTimeUnixNano) && BigInt(call.endTimeUnixNano) <= BigInt(first.endTimeUnixNano), true)
is('every id only once', new Set(spans.map(s => s.spanId)).size, spans.length)
const two = spans.find(s => s.name === 'GET /two'), both = spans.filter(s => s.parentSpanId === two?.spanId)
is('two calls at once', [both.length, both.map(s => s.at['http.response.status_code']).sort(), both.filter(s => s.status.code === 2).length], [2, [200, 404], 1])
const wrong = spans.find(s => s.name === 'GET /bad'), number = servers[1].said.match(/Error (\d+): /)?.[1]
is('a mistake', [wrong?.status.code, wrong?.at['http.response.status_code'], String(wrong?.at['asaan.problem']) === number], [2, 500, true])
const work = spans.find(s => s.name === 'job later'), timed = spans.find(s => s.name === 'every 1 second')
is('work in the background', [work?.kind, spans.some(s => s.parentSpanId === work?.spanId && s.at['db.system.name']), timed?.kind, timed?.status], [1, true, 1, {}])
is('wrong headers begin a new one', spans.filter(s => s.name === 'GET /echo' && s.service !== 'Shop').map(s => [s.traceId === T, s.parentSpanId === undefined]).filter(x => x[0] || !x[1]).length, 0)
is('what others do not want is not sent', spans.filter(s => s.traceId.startsWith('5bf9')).length, 0)
is('share 0', [third, spans.filter(s => s.service === 'Quiet').length], ['200 true true', 0])
is('how it is sent', [new Set(seen.map(s => `${s.method} ${s.url} ${s.type} ${s.key} ${s.trace}`)).size, seen[0].url, seen[0].key], [1, '/v1/traces', 'a b'])

// The service is away, and comes back
answer = 503; const before = spans.length
await get(2, '/stock/99')
is('it says so once', await until(() => servers[2].said.includes('status 503')), true)
answer = 200
is('later they arrive', await until(() => spans.slice(before).some(s => s.name === 'GET /stock/{id}'), 20000), true)
is('and it says that', await until(() => servers[2].said.includes('Traces are sent again. 0 were left out')), true)
// The last ones are sent when the website ends
await get(2, '/stock/100'); const last = spans.length
await fetch(`http://localhost:${base + 2}/-stop`).catch(() => {})
is('at the end', [await Promise.race([servers[2].ended, wait(8000)]), spans.slice(last).some(s => s.name === 'GET /stock/{id}')], [0, true])
await start(2, { OTEL_EXPORTER_OTLP_ENDPOINT: 'otlp.example.com' })
is('a wrong address', servers[2].said.includes('OTEL_EXPORTER_OTLP_ENDPOINT is not correct'), true)
await Promise.race([servers[2].ended, wait(3000)])
await start(2, { OTEL_EXPORTER_OTLP_HEADERS: 'abc' })
is('a wrong header', servers[2].said.includes('OTEL_EXPORTER_OTLP_HEADERS is not correct'), true)
is('no mistakes in the log', servers.map(s => s.said).join('\n').split('\n').filter(l => /mistake in Asaan|not given back|AddressSanitizer/i.test(l)), [])
for (const s of servers.filter(Boolean)) s.p.kill('SIGKILL')
collector.close(); collector.closeAllConnections(); await wait(200)
for (let i = 0; i < 20; i++) try { fs.rmSync(folder, { recursive: true, force: true }); break } catch { await wait(100) }
console.log(`traces: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
