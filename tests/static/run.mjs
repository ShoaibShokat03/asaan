// Static pages, with a real website: node tests/static/run.mjs
process.chdir(import.meta.dirname + '/../../build')
import { spawn, execFileSync } from 'child_process'
const A = process.cwd() + '/asaan.exe', U = 'http://localhost:28533'
try { execFileSync(A, ['build', '../tests/static/site.an', '-o', 'fixed.exe'], { stdio: 'pipe' }) } catch (e) { console.log(String(e.stdout) + e.stderr); process.exit(1) }
const p = spawn('./fixed.exe', { env: { ...process.env, DATABASE: 'fixed.db' } }); let log = ''; p.stdout.on('data', (d) => log += d); p.stderr.on('data', (d) => log += d)
const ask = async (u, o) => { const r = await fetch(U + u, { headers: { 'accept-encoding': 'identity', ...o } }); return { s: r.status, t: await r.text(), h: Object.fromEntries(r.headers) } }
const ok = (n, v, x) => { if (!v) process.exitCode = 1; console.log(v ? 'good' : 'BAD ', n, v ? '' : x ?? '') }, body = (r) => r.t.replace(/nonce="[^"]*"/g, '')
await new Promise((r) => setTimeout(r, 2500))
try {
  const a = await ask('/prices'), n = +/Prices (\d+)/.exec(a.t)[1]; ok('page', a.s === 200)
  await ask('/add'); const b = await ask('/prices'); ok('new after the table changed', b.t.includes('Prices ' + (n + 1)), b.t.slice(-400))
  const c = await ask('/prices', { cookie: 'x=1' }); ok('same for a person with a cookie', body(c) === body(b)); ok('no cookie is given', !c.h['set-cookie'])
  if (b.h.etag) { const d = await ask('/prices', { 'if-none-match': b.h.etag }); ok('304', d.s === 304, d.s) }
  const ms = async () => /ms ([^<]+)/.exec((await ask('/clock')).t)[1], x = await ms(), y = await ms(); ok('clock is kept', x === y); await new Promise((r) => setTimeout(r, 2300)); ok('clock is new after 2 s', await ms() !== x)
  ok('input 1', (await ask('/plain')).t.includes('Page 1')); ok('input 7', (await ask('/plain?page=7')).t.includes('Page 7')); ok('input 1 again', (await ask('/plain?page=1')).t.includes('Page 1'))
  ok('remake', (await ask('/again')).s === 200 && (await ask('/plain')).s === 200)
  const zip = await fetch(U + '/prices', { headers: { 'accept-encoding': 'gzip' } }); ok('gzip gives the same', (await zip.text()).includes('Prices ' + (n + 1)))
  const t = Date.now(); let bad = 0; for (let i = 0; i < 40; i++) bad += (await Promise.all(Array.from({ length: 50 }, () => ask('/prices')))).filter((r) => r.s !== 200 || !r.t.includes('Prices')).length; ok('2000 visits, ' + (Date.now() - t) + ' ms', !bad, bad)
  await Promise.all(Array.from({ length: 30 }, (_, i) => i % 3 ? ask('/prices') : ask('/add'))); ok('right after many changes at once', (await ask('/prices')).t.includes('Prices ' + (n + 11)))
} catch (e) { process.exitCode = 1, console.log('BAD ', e.message) }
ok('still runs', p.exitCode === null); p.kill(); if (/error/i.test(log)) console.log(log.slice(-600))
