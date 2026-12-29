// asaan pause and asaan resume, with one copy of the website and with three.
// node tests/features/pause.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
import path from 'node:path'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan'))
const folder = process.cwd() + '/build/pause-test', port = 21000 + Math.floor(Math.random() * 8000), site = `http://localhost:${port}`, file = folder + '/pause.an'
let bad = 0, count = 0
const check = (name, ok, more) => { count++; if (!ok) { bad++; console.log(`FAIL pause: ${name}`, more ?? '') } }
const wait = ms => new Promise(r => setTimeout(r, ms))
const run = (...args) => { const r = spawnSync(compiler, args, { encoding: 'utf8', cwd: folder }); return { code: r.status, text: (r.stdout + r.stderr).replaceAll('\r', '') } }
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder + '/public', { recursive: true })
fs.copyFileSync('tests/features/pause.an', file)
fs.writeFileSync(folder + '/public/logo.txt', 'logo'); fs.writeFileSync(folder + '/public/old.html', '<p>old page')
const program = folder + (windows ? '/site.exe' : '/site'), made = run('build', file, '-o', program)
if (made.code) { console.log('FAIL pause: build', made.text); process.exit(1) }
const visit = (where, headers = {}, method = 'GET') => new Promise(done => {
  const r = http.request(site + where, { agent: false, method, headers }, a => { let text = ''; a.setEncoding('utf8'); a.on('data', x => text += x); a.on('end', () => done({ status: a.statusCode, text, headers: a.headers })) })
  r.on('error', e => done({ status: 0, text: '' + e, headers: {} })); r.setTimeout(15000, () => r.destroy(new Error('too slow'))); r.end()
})

for (const cores of ['1', '3']) {
  const name = text => `${text} (${cores} cores)`
  let said = '', code
  const s = spawn(program, [], { cwd: folder, env: { ...process.env, PORT: port, CORES: cores, ASAAN_CHECK_MEMORY: '1' } }), ended = new Promise(r => s.on('exit', c => r(code = c)))
  s.stdout.on('data', x => said += x); s.stderr.on('data', x => said += x)
  for (let i = 0; i < 100 && !said.includes('Ctrl+C') && code === undefined; i++) await wait(100)
  check(name('open'), (await visit('/')).text.includes('Home'), said)
  const live = visit('/live')
  const chat = new WebSocket(site.replace('http', 'ws') + '/chat'), closed = new Promise(r => chat.onclose = e => r(e.code))
  await new Promise(r => chat.onopen = chat.onerror = r)

  const paused = run('pause', file, "Back at 9 o'clock <b>"), secret = /\/-look\/([0-9a-f]{64})\n/.exec(paused.text)?.[1]
  check(name('asaan pause'), paused.code === 0 && secret, paused.text)
  await wait(1300)
  let good = 0
  for (let i = 0; i < 12; i++) { const p = await visit('/'); good += p.status === 503 && p.text.includes('Closed for a moment') && p.text.includes('9 o&#39;clock &lt;b&gt;') && p.headers['retry-after'] === '120' }
  check(name('every copy shows the page'), good === 12, good)
  const n = await visit('/n'), missing = await visit('/old.html'), wrong = await visit('/-look/' + '0'.repeat(64))
  check(name('programs'), n.status === 503 && JSON.parse(n.text).error.startsWith('Back at 9'), n.text)
  check(name('files, but not pages of the folder public'), (await visit('/logo.txt')).text === 'logo' && missing.status === 503, missing.text)
  check(name('AI programs'), (await visit('/mcp', {}, 'POST')).status === 503)
  check(name('another secret'), wrong.status === 503 && !wrong.headers['set-cookie'] && (await visit('/', { cookie: 'asaan_look=' + '0'.repeat(64) })).status === 503)
  const look = await visit('/-look/' + secret), cookie = look.headers['set-cookie']?.[0].split(';')[0]
  check(name('the owner'), look.status === 303 && look.headers.location === '/' && /HttpOnly/.test(look.headers['set-cookie'][0]) && (await visit('/', { cookie })).text.includes('Home'), look)
  check(name('open connections end'), (await Promise.race([live, wait(5000)]))?.status === 200 && await Promise.race([closed, wait(5000)]) === 1012)
  await visit('/add', { cookie })
  const ticks = () => said.split('tick').length
  await wait(1500); const before = ticks(); await wait(2500)
  check(name('jobs wait'), ticks() === before && !said.includes('job 5'), said)
  check(name('a new text, the same secret'), run('pause', file).text.includes(secret))
  const open = run('resume', file); await wait(3500)
  check(name('asaan resume'), open.code === 0 && !fs.existsSync(folder + '/app.pause') && (await visit('/')).text.includes('Home'), open.text)
  check(name('jobs go on'), ticks() > before && said.includes('job 5'), said)
  check(name('not paused'), run('resume', file).text.includes('is not paused'))
  await visit('/-stop')
  check(name('ends clean'), await Promise.race([ended, wait(12000)]) === 0, said.slice(-600))
  if (code === undefined) s.kill()
}
check('no such file', run('pause', folder + '/none.an').code !== 0)
check('one line', run('pause', file, 'a\nb').code !== 0 && !fs.existsSync(folder + '/app.pause'))
fs.rmSync(folder, { recursive: true, force: true })
console.log(`pause: ${count - bad} passed, ${bad} failed`)
process.exit(bad ? 1 : 0)
