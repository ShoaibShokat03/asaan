// Visitors of tests/sockets/site.an: node tests/sockets/test.mjs
import { spawn, spawnSync } from 'child_process'
import fs from 'fs'
fs.mkdirSync('build/sockets', { recursive: true })
if (!process.argv[2]) {
  // Builds the website once, and tests it on one core and on three
  const make = spawnSync(process.platform === 'win32' ? 'build\\asaan.exe' : 'build/asaan', ['build', 'tests/sockets/site.an', '-o', 'build/sockets/site.exe'], { encoding: 'utf8' })
  if (make.status) { console.log(make.stdout, make.stderr); process.exit(1) }
  const runs = ['1', '3'].map((n) => new Promise((r) => { const p = spawn(process.execPath, ['--no-warnings', 'tests/sockets/test.mjs', n]); let t = ''; p.stdout.on('data', (x) => (t += x)); p.stderr.on('data', (x) => (t += x)); p.on('close', (code) => { console.log(t.split('\n').filter((l) => l.startsWith('BAD') || l.includes('rror')).join('\n') + n + ' cores: ' + t.trim().split('\n').pop()); r(code) }) }))
  const codes = await Promise.all(runs)
  process.exit(codes.some(Boolean) ? 1 : 0)
}
const cores = process.argv[2] ?? '1', port = 8123 + Number(cores)
const db = `build/sockets/t${cores}.db`
for (const e of ['', '-wal', '-shm']) fs.rmSync(db + e, { force: true })
const child = spawn('build/sockets/site.exe', [], { env: { ...process.env, PORT: port, CORES: cores, DATABASE_URL: 'sqlite:' + db, LOG_REQUESTS: 'false' }, stdio: ['ignore', 'inherit', 'inherit'] })
const wait = (ms) => new Promise((r) => setTimeout(r, ms)), base = `http://localhost:${port}`
let bad = 0
const is = (name, a, b) => { const ok = JSON.stringify(a) === JSON.stringify(b); if (!ok) bad++; console.log(ok ? 'ok  ' : 'BAD ', name, ok ? '' : JSON.stringify(a) + ' wanted ' + JSON.stringify(b)) }
setTimeout(() => { console.log("too slow"); child.kill(); process.exit(1) }, 45000)
try {
  for (let i = 0; i < 50; i++) { try { await fetch(base + '/'); break } catch { await wait(200) } }
  await wait(Number(cores) > 1 ? 2500 : 0)
  const signIn = async (n) => { const r = await fetch(`${base}/in/${n}`, { method: 'POST', headers: { origin: base } }); if (r.status !== 200) console.log(r.status, await r.text()); return r.headers.getSetCookie().map((c) => c.split(';')[0]).join('; ') }
  const ali = await signIn('ali'), sara = await signIn('sara')
  const line = (path, cookie, protocols) => { const s = new WebSocket(`ws://localhost:${port}${path}`, { headers: { cookie: cookie ?? '', origin: base }, protocols }); s.got = []; s.onmessage = (e) => s.got.push(e.data); s.onerror = () => { s.failed = true }; s.done = new Promise((r) => { s.onclose = (e) => { s.code = e.code; r(e.code) } }); s.ready = new Promise((r) => { s.onopen = r; s.addEventListener('close', r); s.addEventListener('error', r) }); /* Node 22 says only error, and no close */ return s }
  const none = line('/chat', ali); await none.ready; is('no room: refused', none.failed, true)
  const out = line('/chat?room=sales'); await out.ready; is('not signed in: refused', out.failed, true)
  const a = line('/chat?room=sales', ali), b = line('/chat?room=sales', sara), c = line('/chat?room=other', sara)
  await Promise.all([a.ready, b.ready, c.ready]); await wait(300)
  const rest = (s) => s.got.splice(0)
  is('welcome other', rest(c), ['welcome sara to other'])
  rest(a); rest(b)
  a.send('hi'); await wait(200)
  is('a gets', rest(a), ['ali: hi']); is('b gets', rest(b), ['ali: hi']); is('c not', rest(c), [])
  b.send('who'); await wait(200); const who = rest(b)[0]; is('online', who === 'online [1, 2] 2' || who === 'online [2, 1] 2' ? 1 : who, 1)
  is('tell', await (await fetch(`${base}/tell?id=2&text=x`)).json(), 'true 2 0'); await wait(200)
  is('user 2 in room', rest(b), ['x', 'all: x']); is('user 2 other', rest(c), ['x']); is('user 1', rest(a), ['all: x'])
  for (let i = 0; i < 40; i++) (i % 2 ? a : b).send('n' + i)
  await wait(500); const x = rest(a), y = rest(b); is('all 40', x.length, 40); is('same order', x, y)
  // connect(...): the protocol of a page
  const p = line('/chat?room=sales', ali, ['asaan-1']); await p.ready; await wait(200)
  const hello = p.got[0]; is('hello', p.got.map((m) => m[0]).join(''), 'hmd'); is('the visitor itself gets no "came"', p.got[1], 'm0\nwelcome ali to sales')
  rest(p); b.send('one'); await wait(200); const one = rest(p)[0], number = one.slice(1, one.indexOf('\n'))
  p.close(); await wait(200); b.send('two'); b.send('three'); await wait(200)
  const q = line('/chat?room=sales', ali, ['asaan-1', `asaan-after-${hello.slice(1)}-${number}`]); await q.ready; await wait(300)
  is('gets what it missed, and no welcome', q.got.slice(1).map((m) => m.slice(m.indexOf('\n') + 1)), ['ali left', 'sara: two', 'sara: three', 'd'])
  const w = line('/chat?room=sales', ali, ['asaan-1', `asaan-after-123-4`]); await w.ready; await wait(200); is('another start: missed', w.got.map((m) => m[0]).join(''), 'hxmd'); w.close(); q.close()
  await wait(200); rest(a); b.send('crash'); is('closeUser', await b.done, 1008); await wait(200)
  is('left', rest(a), ['sara left']); is('c closed too', c.readyState, 3)
  is('tell after', await (await fetch(`${base}/tell?id=2&text=x`)).json(), 'false 1 0')
  const g = line('/prices?start=7'), h = line('/prices'); await Promise.all([g.ready, h.ready]); await wait(200)
  is('default input', [rest(g), rest(h)], [['{"name":"start","price":"7"}'], ['{"name":"start","price":"5"}']])
  g.send('{"name":"gold","price":9.5}'); await wait(200); is('object', rest(h), ['{"name":"gold","price":"9.5"}'])
  g.send('{"name":"gold"}'); is('wrong object', await g.done, 1008)
  const bad2 = line('/prices?start=x'); await bad2.ready; is('wrong input: refused', bad2.failed, true)
  a.close(); h.close(); await wait(300)
  is('nobody', await (await fetch(`${base}/tell?id=1&text=x`)).json(), 'false 0 0')
  const t = Date.now(); let opened = 0
  for (let i = 0; i < 10; i++) { const all = Array.from({ length: 40 }, () => line('/prices')); await Promise.all(all.map((s) => s.ready)); opened += all.filter((s) => s.readyState === 1).length; all.forEach((s) => s.close()); await Promise.all(all.map((s) => s.done)); await wait(50) }
  is('400 times open and close', opened, 400); console.log(Date.now() - t, 'ms')
  is('nobody after it', await (await fetch(`${base}/tell?id=1&text=x`)).json(), 'false 0 0')
} finally { child.kill(); await wait(500) }
console.log(bad, 'bad'); process.exit(bad ? 1 : 0)
