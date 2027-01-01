// The cache, `every` and `asaan pause` on several servers with one Redis. It needs redis-server, valkey-server or Memurai on this
// computer, starts it only for this test, and says so when there is none.
// node tests/features/many-servers.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
import path from 'node:path'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan'))
const programs = [process.env.ASAAN_TEST_REDIS, 'redis-server', 'valkey-server', 'C:/Program Files/Memurai/memurai.exe'].filter(Boolean)
const redis = programs.find(p => spawnSync(p, ['--version'], { windowsHide: true }).status === 0)
if (!redis) { console.log('many-servers: not run, because there is no redis-server here'); process.exit(0) }
const folder = path.resolve('build/many-servers'), base = 21000 + Math.floor(Math.random() * 8000), redisPort = base + 9
let bad = 0, count = 0
const check = (name, ok, more) => { count++; if (!ok) { bad++; console.log(`FAIL many-servers: ${name}`, more ?? '') } }
const wait = ms => new Promise(r => setTimeout(r, ms))
const until = async (what, ms = 8000) => { for (const end = Date.now() + ms; Date.now() < end; await wait(50)) if (await what()) return true; return false }
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })
fs.copyFileSync('tests/features/many-servers.an', folder + '/site.an')
const first = folder + (windows ? '/site.exe' : '/site'), second = first.replace(/site(\.exe)?$/, 'second$1')
let made = spawnSync(compiler, ['build', folder + '/site.an', '-o', first], { encoding: 'utf8' })
fs.appendFileSync(folder + '/site.an', '\n// a new version of the program\n')
if (!made.status) made = spawnSync(compiler, ['build', folder + '/site.an', '-o', second], { encoding: 'utf8' })
if (made.status) { console.log('FAIL many-servers: build', made.stdout + made.stderr); process.exit(1) }

let store
const startRedis = () => { store = spawn(redis, ['--port', redisPort, '--bind', '127.0.0.1', '--save', '', '--appendonly', 'no'], { cwd: folder, stdio: 'ignore', windowsHide: true }) }
const stopRedis = () => new Promise(r => { store.on('exit', r); store.kill('SIGKILL') })
const servers = []
function start(k, cores = 1, program = first) {
  const cwd = `${folder}/${k}`; fs.mkdirSync(cwd, { recursive: true }); fs.copyFileSync(folder + '/site.an', cwd + '/site.an')
  const env = { ...process.env, PORT: base + k, CORES: cores, SECRET_KEY: 'a long text only for this test 0123456789', SHARED_REDIS: `redis://127.0.0.1:${redisPort}`, ASAAN_CHECK_MEMORY: '1' }
  const s = servers[k] = { k, cwd, said: '', at: [], p: spawn(program, [], { cwd, env, windowsHide: true }) }
  s.ended = new Promise(r => s.p.on('exit', c => r(s.code = c)))
  const hear = x => { s.said += x; s.at.push([Date.now(), '' + x]) }
  s.p.stdout.on('data', hear); s.p.stderr.on('data', hear)
  return until(() => s.said.includes('Ctrl+C'))
}
const get = (k, where) => new Promise(done => {
  const r = http.get(`http://localhost:${base + k}${where}`, { agent: false }, a => { let text = ''; a.on('data', x => text += x); a.on('end', () => done(`${a.statusCode} ${text}`)) })
  r.on('error', e => done('0 ' + e)); r.setTimeout(20000, () => r.destroy(new Error('too slow')))
})
const all = () => servers.map(s => s.said).join(''), times = word => all().replaceAll('\r', '').split(word + '\n').length - 1
const cli = (k, ...args) => { const r = spawnSync(compiler, args, { encoding: 'utf8', cwd: servers[k].cwd }); return r.stdout + r.stderr }
const states = async () => (await Promise.all([0, 1, 2].map(k => get(k, '/')))).map(t => t.slice(0, 3)).join(' ')

try {
  startRedis(); await wait(700)
  await Promise.all([start(0), start(1), start(2, 2)]); await wait(1500)

  const rex = name => `200 "Rex ${name} small 4 [Tom 30.5 -,Bo small 1 [] 0] 1"`
  let got = await Promise.all(Array.from({ length: 12 }, (_, i) => get(i % 3, '/get/a')))
  check('one server makes the value, the others take it', got.every(t => t === rex('a')) && times('made a') === 1, [got, times('made a')])
  await get(0, '/remove/a'); await wait(300)
  got = await Promise.all([1, 2, 2, 2, 0].map(k => get(k, '/get/a')))
  check('removed everywhere', got.every(t => t === rex('a')) && times('made a') === 2, [got, times('made a')])
  const slow = get(0, '/get/b?ms=1500'); await wait(500); await get(1, '/remove/b'); await slow; await wait(200)
  got = await Promise.all([0, 1, 2].map(k => get(k, '/get/b')))
  check('a value that was removed while it was made is not kept', got.every(t => t === rex('b')) && times('made b') === 2, [got, times('made b')])
  got = await Promise.all([get(0, '/count/n'), get(1, '/count/n')]); await get(1, '/clear'); await wait(300); await get(0, '/count/n'); await get(2, '/count/n'); await get(1, '/get/a')
  check('cache.clear', got.join() === '200 7,200 7' && times('made count') === 2 && times('made a') === 3, [got, times('made count'), times('made a')])
  got = await Promise.all([get(0, '/get/bad?ms=100'), get(1, '/get/bad?ms=100')])
  check('nothing is kept when it fails', got.every(t => t.startsWith('500') || t.startsWith('400')) && times('made bad') === 2, [got, times('made bad')])
  got = [await get(0, '/big'), await get(1, '/big'), await get(1, '/big')]
  check('a very big value stays on its server', got.every(t => t === '200 3000000') && times('made big') === 2, [got, times('made big')])
  got = await get(1, '/count/a')
  check('another type under the same name', got.startsWith('500') && await until(() => /already has this key for a value of another type/.test(servers[1].said)), got)
  const gone = get(0, '/get/c?ms=20000'); await until(() => times('made c') === 1); servers[0].p.kill('SIGKILL'); await gone
  const from = Date.now(); got = await get(1, '/get/c?ms=100')
  check('another server goes on when the one that makes it is gone', got === rex('c') && Date.now() - from < 10500, [got, Date.now() - from])
  await start(0); await wait(1500); got = [await get(0, '/get/c'), servers[0].said] // its output starts again too
  check('a new start finds the values again', got[0] === rex('c') && !got[1].includes('made c'), got)

  await get(1, '/get/v'); await start(3, 1, second); await wait(1200); got = [await get(3, '/get/v'), times('made v')]
  check('a new version of the program makes its own values', got[0] === rex('v') && got[1] === 2, got)
  await get(3, '/-stop'); check('the new version ends clean', await servers[3].ended === 0, servers[3].said); servers.pop()

  const count0 = times('tick'), t0 = Date.now(); await wait(9000)
  const ticks = times('tick') - count0
  check('every runs once for all servers', ticks >= 3 && ticks <= 5, `${ticks} in ${Date.now() - t0} ms`)
  const runs = [] // from, to. The lines of two servers can arrive a little late, so 300 ms do not count
  for (const s of servers) for (const [at, text] of s.at.filter(a => a[0] > t0)) for (const word of text.match(/long (begins|ends)/g) ?? []) {
    if (word === 'long begins') runs.push({ k: s.k, from: at, to: Infinity })
    else { const own = runs.findLast(r => r.k === s.k && r.to === Infinity); if (own) own.to = at }
  }
  check('a long one runs, and never twice at the same time', runs.length >= 2 && !runs.some(a => runs.some(b => b !== a && b.from >= a.from && b.from < a.to - 300)), runs.map(r => [r.k, r.from - t0, r.to - t0]))

  // A server stops while it does the long one: that ends too, and the next server goes on at once. A server that is killed: when its time in Redis is over.
  const last = (s, word) => s.at.filter(a => a[1].includes(word)).at(-1)?.[0] ?? 0
  for (const how of ['stops', 'is killed']) {
  let busy; await until(() => busy = servers.slice(0, 2).find(s => last(s, 'long begins') > Math.max(last(s, 'long ends'), Date.now() - 500)), 20000)
  if (busy) {
    const clean = how === 'stops'
    if (clean) await get(busy.k, '/-stop'); else busy.p.kill('SIGKILL')
    await busy.ended
    const ended = Date.now(), others = servers.filter(s => s !== busy)
    const begun = () => Math.min(...others.flatMap(s => s.at.filter(a => a[0] > ended - 300 && a[1].includes('long begins')).map(a => a[0])))
    await until(() => begun() < Infinity, 15000)
    const next = begun()
    check(`after a server that ${how}, another one goes on`, ended && next > ended - 300 && next < ended + (clean ? 2500 : 12000), next - ended)
    await start(busy.k)
  } else check('the long one runs on the first two servers too', false)
  }

  let text = cli(1, 'pause', 'site.an', "Back at 9 o'clock")
  const secret = /\/-look\/([0-9a-f]{64})/.exec(text)?.[1]
  check('asaan pause on one server', await until(async () => await states() === '503 503 503', 6000) && (await get(0, '/')).includes('Back at 9'), await states())
  check('the secret address works on another server', await until(async () => (await get(2, '/-look/' + secret)).startsWith('303'), 3000)) // each of its copies looks once a second
  await wait(1200); const paused = times('tick'); await wait(3000)
  check('every waits on all of them', times('tick') === paused)
  text = cli(1, 'pause', 'site.an', 'A new text')
  check('another text', await until(async () => (await get(0, '/')).includes('A new text') && (await get(2, '/')).includes('A new text'), 6000))
  text = cli(0, 'resume', 'site.an')
  check('asaan resume on another server', /on all servers/.test(text) && await until(async () => await states() === '200 200 200', 6000), [text, await states()])
  await wait(2500); check('it stays open', await states() === '200 200 200' && !fs.readdirSync(servers[0].cwd).concat(fs.readdirSync(servers[1].cwd)).some(f => /pause|resume/.test(f)), await states())

  // A server that is off in the meantime.
  await get(0, '/-stop'); await servers[0].ended
  cli(1, 'pause', 'site.an', 'Without the first'); await until(async () => (await get(2, '/')).startsWith('503'))
  await start(0); check('a server that starts later is paused too', await until(async () => (await get(0, '/')).startsWith('503'), 5000))
  await until(() => /\n[0-9a-f]{16}\n/.test(fs.readFileSync(servers[0].cwd + '/app.pause', 'utf8')))
  await get(0, '/-stop'); await servers[0].ended; cli(0, 'resume', 'site.an'); await start(0)
  check('asaan resume while that server is off', await until(async () => await states() === '200 200 200', 6000), await states())

  // Redis goes away, and comes back without its memory.
  cli(2, 'pause', 'site.an', 'Long work'); await until(async () => await states() === '503 503 503'); await wait(1500)
  await stopRedis()
  check('each server says that it is alone', await until(() => servers.every(s => s.said.split('goes on alone').length > 1), 8000))
  check('still paused without Redis', await states() === '503 503 503')
  cli(0, 'resume', 'site.an'); await until(async () => (await get(0, '/')).startsWith('200'))
  got = [await states(), await get(0, '/get/alone')]
  check('without Redis each server is opened alone', got[0] === '200 503 503' && got[1] === rex('alone'), got)
  const before = times('tick'); check('every runs alone too', await until(() => times('tick') > before, 6000))
  await get(0, '/remove/a'); startRedis()
  check('it is back, and the resume reaches all', await until(async () => servers.every(s => s.said.includes('The shared Redis is back')) && await states() === '200 200 200', 12000), await states())
  const madeAgain = times('made a'); await get(0, '/get/a'); await get(1, '/get/a'); await get(2, '/get/a')
  check('the cache is shared again, without old values', times('made a') === madeAgain + 1, times('made a') - madeAgain)
  for (const s of servers) { await get(s.k, '/-stop'); if (await Promise.race([s.ended, wait(12000)]) !== 0) check(`server ${s.k} ends clean`, false, s.said.slice(-500)) }
  check('no lost memory', !/Memory:/.test(all()), all().match(/Memory:.*/g))
} catch (e) { check('the test itself', false, e.stack) } finally { for (const s of servers) if (s.code === undefined) s.p.kill('SIGKILL'); store.kill('SIGKILL') }
if (bad) for (const s of servers) console.log(`--- server ${s.k}\n${s.said.replace(/^(tick|long \w+)\r?\n/gm, '').slice(-1500)}`)
await wait(300)
if (!bad) fs.rmSync(folder, { recursive: true, force: true })
console.log(`many-servers: ${count - bad} passed, ${bad} failed`)
process.exit(bad ? 1 : 0)
