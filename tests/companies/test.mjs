// app.companyDatabases() as a real website with six companies: node tests/companies/test.mjs [compiler]
// Another database: DATABASE_URL and DATABASE_PASSWORD. More cores: CORES=2
import fs from 'fs'; import path from 'path'; import { spawn, spawnSync } from 'child_process'; import { DatabaseSync } from 'node:sqlite';
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build/asaan.exe' : 'build/asaan')), url = process.env.DATABASE_URL, sqlite = !url
const P = 21000 + Math.floor(Math.random() * 15000), run = path.resolve('build/companies-test'), program = path.join(run, windows ? 'site.exe' : 'site')
fs.rmSync(run, { recursive: true, force: true }); fs.mkdirSync(run, { recursive: true })
const b = spawnSync(compiler, ['build', 'tests/companies/site.an', '-o', program], { encoding: 'utf8' }); if (b.status) { console.log('FAIL companies: the website does not build\n' + b.stdout + b.stderr); process.exit(1) }
const log = fs.openSync(run + '/log', 'a')
const wait = ms => new Promise(r => setTimeout(r, ms))
let p
const start = async () => { p = spawn(program, { cwd: run, stdio: ['ignore', log, log], env: { ...process.env, PORT: P, ASAAN_NO_BROWSER: '1' } }); for (let i = 0; i < 100; i++) { await wait(100); if (await fetch(`http://127.0.0.1:${P}/login`).catch(() => null)) return } }
class V { jar = {}; async call(where, d) {
  const r = await fetch(`http://127.0.0.1:${P}${where}`, { method: d ? 'POST' : 'GET', redirect: 'manual', signal: AbortSignal.timeout(20000), headers: { Origin: `http://127.0.0.1:${P}`, Cookie: Object.entries(this.jar).map(([a, b]) => a + '=' + b).join('; '), ...(d ? { 'Content-Type': 'application/x-www-form-urlencoded' } : {}) }, body: d ? new URLSearchParams(d) : undefined })
  for (const c of r.headers.getSetCookie()) { const [, a, b] = c.match(/^([^=]+)=([^;]*)/); this.jar[a] = b }
  return [r.status, await r.text()] } }
let bad = 0, count = 0; const ok = (n, c, x) => { count++; if (!c) { bad++; console.log('FAIL companies: ' + n, JSON.stringify(x)) } }
await start()
try {
  const v = []
  for (let i = 0; i < 6; i++) { const u = new V(), a = await u.call('/join', { company: 'C' + i, email: `u${i}@x.com`, password: 'blue horse 4 lamp' }), b = await u.call('/in', { email: `u${i}@x.com`, password: 'blue horse 4 lamp' }); v.push(u); if (a[0] !== 204 || b[1] !== 'true') ok('join', false, [a, b]) }
  let r = await Promise.all([...Array(24).keys()].map(k => v[k % 6].call('/add', { text: `${k % 6}-${div(k, 6)}` })))
  ok('first use at once', r.every(x => x[0] === 204), r)
  for (let i = 0; i < 6; i++) { const x = JSON.parse((await v[i].call('/all'))[1]).split(','); ok('only own rows ' + i, x.length === 4 && x.every(y => y.split(':')[1].startsWith(i + '-')), x) }
  if (sqlite) {
    ok('files', fs.readdirSync(run + '/companies').filter(f => f.endsWith('.db')).sort().join() === '1.db,2.db,3.db,4.db,5.db,6.db', fs.readdirSync(run))
    const names = f => { const s = new DatabaseSync(run + f, { readOnly: true }), n = s.prepare("select name from sqlite_master where type='table'").all().map(x => x.name); s.close(); return n }
    let n = names('/app.db'); ok('main has no invoices', !n.includes('invoices') && n.includes('users'), n); n = names('/companies/1.db'); ok('company has no users', n.includes('invoices') && !n.includes('users'), n)
  }
  r = await v[0].call('/add', { text: 'bad' }); ok('failed transaction', r[0] === 500 && (await v[0].call('/lines'))[1] === '4', [r, await v[0].call('/lines')])
  await v[0].call('/change', { id: 1, text: 'new' }); ok('change only in A', (await v[0].call('/one?id=1'))[1] === '"new"' && (await v[1].call('/one?id=1'))[1] !== '"new"')
  await v[0].call('/remove', { id: 1 }); r = [await v[0].call('/trash'), await v[1].call('/trash'), await v[0].call('/one?id=1'), await v[0].call('/lines')]; ok('trash', r.map(x => x[1]).join() === '1,0,"none",3', r)
  await v[0].call('/back', { id: 1 }); r = [await v[0].call('/one?id=1'), await v[0].call('/lines'), await v[0].call('/trash')]; ok('restore', r.map(x => x[1]).join() === '"new",4,0', r)
  r = [await v[0].call('/history?id=1'), await v[1].call('/history?id=1')]; ok('history', +r[0][1] >= 4 && r[1][1] === '1', r)
  r = [await v[0].call('/steal?id=1'), await v[0].call('/steal?id=2'), await v[0].call('/both')]; ok('the number of another company gives nothing', r.map(x => x[1]).join() === '4,0,24', r)
  r = await v[3].call('/table'); ok('a data table', r[0] === 200 && r[1].includes('>4 ') && r[1].includes('3-0') && !/[012456789]-[0-3]</.test(r[1]), r)
  r = await v[3].call('/table?search=3-2'); ok('its search', r[1].includes('>1 ') && r[1].includes('<bdi>3-2</bdi>') && !r[1].includes('<bdi>3-1</bdi>'), r)
  r = await v[3].call('/table?text=4-1'); ok('its filter', r[1].includes('>0 ') && !r[1].includes('<bdi>4-1</bdi>'), r)
  r = await v[4].call('/table?save=csv'); ok('its file', r[1].trim().split('\n').length === 5 && r[1].includes('4-3') && !r[1].includes('3-3'), r)
  const gone = new Promise(r => p.on('exit', r)); p.kill(); await gone; await start(); r = await v[2].call('/all'); ok('after a restart', r[1].split(':').length === 5, r)
  r = await Promise.all([...Array(120).keys()].map(k => v[k % 6].call('/all'))); ok('many visits', r.every(x => x[0] === 200), r.find(x => x[0] !== 200))
} finally { p.kill() }
function div(a, b) { return Math.floor(a / b) }
console.log(`companies: ${count} checks, ${bad} failed`); if (bad) console.log(fs.readFileSync(run + '/log', 'utf8').slice(-900)); process.exit(bad ? 1 : 0)
