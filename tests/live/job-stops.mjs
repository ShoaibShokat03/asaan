// Stops the website many times while jobs wait and run. After the last start, every job must run soon.
//   node tests/live/test.mjs, and then: node tests/live/job-stops.mjs [site.exe]
import { spawn } from 'child_process'; import path from 'path'; import { rmSync } from 'fs'
const work = path.resolve(import.meta.dirname, '..', '..', 'build', 'live'), exe = process.argv[2] ? path.resolve(process.argv[2]) : path.join(work, process.platform === 'win32' ? 'site.exe' : 'site')
const port = 21000 + Math.floor(Math.random() * 8000), site = `http://localhost:${port}`, wait = ms => new Promise(r => setTimeout(r, ms)), db = `stops${port}.db`
let server
const start = async () => { server = spawn(exe, [], { cwd: work, env: { ...process.env, PORT: `${port}`, DATABASE_URL: `sqlite:${db}`, ASAAN_CHECK_MEMORY: '1' } }); server.ended = new Promise(r => server.on('exit', r)); for (let i = 0; i < 100; i++) { try { await fetch(site + '/seen'); return } catch { await wait(50) } } throw new Error('it did not start') }
const stop = async () => { await fetch(site + '/-stop').catch(() => { }); await server.ended }
const seen = async () => [...(await (await fetch(site + '/seen')).text()).matchAll(/\[([^\]]*)\]/g)].map(m => m[1]), rounds = 12, each = 60
await start()
for (let i = 0; i < rounds; i++) { await fetch(site + '/job', { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify({ what: `r${i}x`, count: each }) }); await wait(Math.random() * 60); await stop(); await start() }
let ran = new Set(), last = 0, still = 0
while (ran.size < rounds * each && still < 60) { await wait(200); ran = new Set((await seen()).filter(s => /job r\d+x/.test(s))); still = ran.size === last ? still + 1 : 0; last = ran.size }
await stop(); for (const end of ['', '-wal', '-shm']) rmSync(path.join(work, db + end), { force: true })
const ok = ran.size === rounds * each; console.log(`${ok ? 'ok  ' : 'FAIL'} ${ran.size} of ${rounds * each} jobs ran after ${rounds} stops`); process.exit(ok ? 0 : 1)
