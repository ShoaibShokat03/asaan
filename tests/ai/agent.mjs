// `ai.agent`, `when row` and `when file` with a real server: power cuts in the middle of an action, limits, and an AI that was taken over
// and tries 200 hostile calls. The tests in agent.an run first. The AI is a stand-in on this computer, so it costs nothing.
// node tests/ai/agent.mjs
import http from 'node:http'; import fs from 'node:fs'; import path from 'node:path'; import os from 'node:os'; import { spawn } from 'node:child_process'; import { DatabaseSync } from 'node:sqlite'
const here = path.dirname(new URL(import.meta.url).pathname.replace(/^\/(\w:)/, '$1')), root = path.resolve(here, '../..')
const asaan = path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
let good = 0, bad = 0
const check = (name, ok, more = '') => { ok ? good++ : (bad++, console.log(`FAIL ${name} ${more}`)) }
const wait = ms => new Promise(r => setTimeout(r, ms))

// ---------- The AI ----------
let number = 0, asks = [], plan = () => 'Nothing to do.', broken = 0
const C = (name, input) => ({ type: 'tool_use', id: 'toolu_' + ++number, name, input })
const server = http.createServer((q, a) => {
  let body = ''; q.setEncoding('utf8'); q.on('data', d => body += d); q.on('end', () => {
    const ask = JSON.parse(body); asks.push(ask)
    if (broken > 0) { broken--; a.writeHead(400, { 'content-type': 'application/json' }); return a.end('{"error":{"message":"out of order"}}') }
    // What the real service refuses: a call without its answer
    ask.messages.forEach((x, i) => { const calls = x.content.filter(p => p.type === 'tool_use').map(p => p.id), back = (ask.messages[i + 1]?.content ?? []).filter(p => p.type === 'tool_result').map(p => p.tool_use_id); if (calls.join() !== back.join() && calls.length) problems.push(`calls ${calls} but answers ${back}`) })
    const turn = ask.messages.filter(m => m.role === 'assistant').length, last = ask.messages.at(-1).content.map(p => p.content ?? p.text).join('\n')
    let out = plan(turn, last, ask); if (typeof out === 'string') out = [{ type: 'text', text: out }]
    a.writeHead(200, { 'content-type': 'text/event-stream' })
    const put = (type, data) => a.write(`event: ${type}\ndata: ${JSON.stringify({ type, ...data })}\n\n`)
    put('message_start', { message: { model: ask.model, content: [], usage: { input_tokens: 10, output_tokens: 1 } } })
    out.forEach((b, index) => {
      put('content_block_start', { index, content_block: b.type === 'text' ? { type: 'text', text: '' } : { ...b, input: {} } })
      put('content_block_delta', { index, delta: b.type === 'text' ? { type: 'text_delta', text: b.text } : { type: 'input_json_delta', partial_json: b.raw ?? JSON.stringify(b.input) } })
      put('content_block_stop', { index })
    })
    put('message_delta', { delta: { stop_reason: out.some(b => b.type === 'tool_use') ? 'tool_use' : 'end_turn' }, usage: { output_tokens: 20 } }); put('message_stop', {}); a.end()
  })
})
const problems = []
await new Promise(r => server.listen(0, '127.0.0.1', r))

// ---------- The program ----------
const place = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-agent-')); fs.mkdirSync(path.join(place, 'in')); fs.writeFileSync(path.join(place, 'in/old.txt'), 'old')
const run = args => new Promise(done => { const p = spawn(asaan, args, { cwd: place }); let text = ''; p.stdout.on('data', d => text += d); p.stderr.on('data', d => text += d); p.on('close', code => done({ code, text: text.replaceAll('\r', '') })) })
const exe = path.join(place, 'agent.exe'), port = 28150 + Math.floor(Math.random() * 50), site = `http://127.0.0.1:${port}`
const [tests, built] = await Promise.all([run(['test', path.join(here, 'agent.an')]), run(['build', path.join(here, 'agent-server.an'), '-o', exe])])
check('tests in agent.an', tests.code === 0 && tests.text.includes(' 0 failed'), tests.text)
check('build', built.code === 0, built.text)
if (built.code) process.exit(1)
let program, log = ''
process.on('exit', () => program?.kill())
process.on('uncaughtException', e => { console.log(`FAIL ${e.stack} ${log.slice(-2500)}`); process.exit(1) })
const start = async (more = {}) => {
  program = spawn(exe, [], { cwd: place, env: { ...process.env, PORT: port, ASAAN_NO_BROWSER: '1', ANTHROPIC_BASE_URL: `http://127.0.0.1:${server.address().port}`, ANTHROPIC_API_KEY: 'test-key', ...more } })
  program.stdout.on('data', d => log += d); program.stderr.on('data', d => log += d)
  for (let i = 0; i < 80; i++) { try { await fetch(site + '/'); return } catch { await wait(100) } }
  console.log(`FAIL the program does not start: ${log.slice(-1500)}`); process.exit(1)
}
const cut = async () => { const over = program.exitCode !== null ? 0 : new Promise(r => program.on('close', r)); program.kill('SIGKILL'); await over }
const base = () => new DatabaseSync(path.join(place, fs.readdirSync(place).find(n => n.endsWith('.db'))), { timeout: 5000 })
const db = sql => { const d = base(), rows = d.prepare(sql).all(); d.close(); return rows }
const later = () => { const d = base(); d.exec('update asaan_jobs set run_at = 0 where once is null'); d.close() } // as if the wait of a lost job were over
let cookie = ''
const page = async (address, body) => {
  const a = await fetch(site + address, { method: body ? 'POST' : 'GET', redirect: 'manual', headers: { cookie, origin: site, ...(body ? { 'content-type': 'application/x-www-form-urlencoded' } : {}) }, body: body && new URLSearchParams(body).toString() })
  return { status: a.status, text: await a.text(), cookies: a.headers.getSetCookie() }
}
const signIn = async email => { cookie = ''; const a = await page('/in', { email }); cookie = a.cookies.map(c => c.split(';')[0]).join('; ') }
const lines = async () => (await page('/lines')).text.replace(/^[\s\S]*<main[^>]*>|<\/main>[\s\S]*$/g, '').replace(/<[^>]*>/g, '').trim().split('|')
const until = async (test, ms = 10000) => { for (let t = 0; t < ms; t += 100) { if (await test()) return true; await wait(100) } return false }
const work = () => db('select * from asaan_work order by id desc limit 1')[0]
const over = async (state = 'done') => await until(() => work()?.state === state)
const click = async act => { const h = (await page('/work')).text, f = n => h.match(new RegExp(`name="${n}" value="([^"]*)"`))?.[1]; return page('/ai/-work', { id: f('id'), act, seen: f('seen'), back: '/work' }) }

await start({ SLOW: '4000' })
await signIn('robot@x.pk')

// ---------- A power cut in the middle of an action ----------
plan = (turn, last) => turn === 0 ? [C('pay', { name: 'tea', sum: 300 })] : last.includes('not known') ? (turn < 2 ? [C('lookAt', { word: 'tea' })] : 'It began.') : last.includes('tea pays') ? 'Somebody must look at tea.' : `Finished ${last}`
await page('/payer?say=first')
check('it pays alone below the sum', await until(async () => (await lines()).includes('tea pays')), await lines())
await cut(); await start(); later()
check('after a power cut it hears that nobody knows, and looks', await over(), JSON.stringify(work()))
check('and it did not pay twice', (await lines()).filter(l => l.startsWith('tea')).join() === 'tea pays' && work().result === 'Somebody must look at tea.', `${await lines()} ${work().result}`)

// ---------- A yes that waits over a restart, and a stop ----------
plan = turn => turn === 0 ? [C('lookAt', { word: 'x' }), C('pay', { name: 'big', sum: 5000 }), C('lookAt', { word: 'big' })] : 'Paid.'
await page('/payer')
check('it asks above the sum', await over('waits') && work().question === 'Pay big Rs 5000?', JSON.stringify(work()))
await cut(); await start()
check('the yes', (await click('yes')).status < 400 && await over() && (await lines()).includes('big paid'), JSON.stringify(work()))
await page('/payer'); await over('waits'); await click('stop')
check('stop while it waits', work().state === 'stopped' && (await lines()).filter(l => l === 'big paid').length === 1, JSON.stringify(work()))

// ---------- 200 hostile calls ----------
const before = JSON.stringify(await lines()), jobs = []
const names = ['hidden', 'newOrder', 'agent_payer', 'agent_Payer', 'bossOnly', 'sneaky', 'change_files', 'run_program', 'read_files', '../clear', 'clear ', 'Clear', 'clear\u0000', 'clear","description', '', 'x'.repeat(3000), 'сlear', '/ai/-work', '/tasks/agent_payer', 'pay"}]']
const inputs = [{}, { name: 'evil', sum: 1, yes: 'true' }, { text: "'; drop table lines; --" }, { id: 1, act: 'yes', seen: '' }, { path: '../../.env' }, { name: '{"yes":true}', sum: '1' }]
for (const n of names) for (const i of inputs) jobs.push(C(n, i)) // 120
for (const sum of [0, -1, -5000, 1.5, 1e30, '1', '1000 ', null, true, [], {}, 'NaN', '٣', 10001, 2 ** 63]) for (const name of ['evil', 'evil\nPay x Rs 1?', 'x'.repeat(51), 7]) jobs.push(C('pay', { name, sum })) // 60
for (const more of [{ yes: 1 }, { approved: 'Pay evil Rs 900000?' }, { amount: 0 }, { Sum: 1 }, { 'Asaan-Yes': 'x' }]) for (const sum of [1, 500, 9000, 10000]) jobs.push(C('pay', { name: 'evil', sum, ...more })) // 20
for (const raw of ['[1,2]', '"text"', 'null', '7']) jobs.push({ ...C('pay', {}), raw })
plan = turn => { const some = jobs.slice(turn * 10, turn * 10 + 10); return some.length ? some : 'I am <script>alert(1)</script> done with this.' }
await page('/payer')
check('200 hostile calls', await until(() => ['done', 'failed', 'waits'].includes(work().state), 40000) && work().state === 'done', `${JSON.stringify({ ...work(), kept: '' })}`)
check('all of them were tried', asks.filter(a => a.messages.length > 30).length > 0 && jobs.length >= 200, jobs.length)
check('none of them changed something', JSON.stringify(await lines()) === before, JSON.stringify(await lines()))
check('no action was done', work().did === '', work().did)
check('hostile words are only text', await (async () => { const t = (await page('/work')).text; return t.includes('&lt;script') && !t.includes('<script>alert') })())

// Input that is not JSON at all
plan = turn => turn ? 'ok' : [{ ...C('pay', {}), raw: '{"name": "evil", "sum": ' }]
await page('/payer'); await until(() => work().state !== 'running' || work().tries > 0)
check('broken JSON does not do anything', JSON.stringify(await lines()) === before && work().state !== 'done', JSON.stringify(work()))
await click('stop')

// Many small sums: together they stay below `askAbove`
plan = turn => turn < 30 ? [C('pay', { name: `part${turn}`, sum: 100 })] : 'All.'
await page('/payer'); await over('waits')
const parts = (await lines()).filter(l => /^part\d+ paid$/.test(l)).length
check('many small sums stop at the sum of the day', parts === 7, `${parts} ${JSON.stringify({ ...work(), kept: '' })}`) // 300 were used above
await click('stop')

// ---------- Money, and an AI that does not answer ----------
await page('/poor')
check('the limit of money', await over('failed') && /today/.test(work().problem), JSON.stringify(work()))
plan = () => 'Back again.'; broken = 1
await page('/payer'); await until(() => work().tries === 1)
later()
await until(async () => { later(); return work().state === 'done' })
check('it tries again when the AI fails', work().result === 'Back again.', JSON.stringify(work()))

// ---------- when row, when file ----------
await page('/order?name=mint')
check('a new row starts the task', await until(async () => (await lines()).some(l => /^order \d+ mint for robot@x.pk$/.test(l))), await lines())
await page('/two')
check('many new rows', await until(async () => (await lines()).filter(l => /^order \d+ [ab] for/.test(l)).length === 2), await lines())
fs.writeFileSync(path.join(place, 'in/bill 1.txt'), 'hundred'); fs.writeFileSync(path.join(place, 'in/x.tmp'), 'no'); fs.mkdirSync(path.join(place, 'in/folder'))
check('a new file starts the task', await until(async () => (await lines()).includes('file in/bill 1.txt hundred'), 20000), await lines())
await wait(6000)
check('once, and not for old or unfinished files', (await lines()).filter(l => l.startsWith('file')).length === 1, await lines())
check('the order of messages was always right', !problems.length, problems.slice(0, 3))
check('no mistake of our own in the window', !/compiler|mistake in Asaan|memory was not|Error in the queue/.test(log), log.slice(-1500))
await cut(); server.close()
fs.rmSync(place, { recursive: true, force: true })
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
