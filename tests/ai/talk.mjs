// ai.config(...) and ai.chat() with a stand-in for the service, which streams its answers and plays tricks. No key, no cost.
// node tests/ai/talk.mjs
import http from 'node:http'; import fs from 'node:fs'; import path from 'node:path'; import os from 'node:os'; import { spawn } from 'node:child_process'
const here = path.dirname(new URL(import.meta.url).pathname.replace(/^\/(\w:)/, '$1')), root = path.resolve(here, '../..')
const asaan = path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
let good = 0, bad = 0
const check = (name, ok, more = '') => { ok ? good++ : (bad++, console.log(`FAIL ${name} ${typeof more === 'string' ? more : JSON.stringify(more)}`)) }
const wait = ms => new Promise(r => setTimeout(r, ms))
const place = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-talk-'))

// ---------- The stand-in ----------
const seen = [], talks = new Map(); let turn = 0, number = 0, closed = 0
const T = text => ({ type: 'text', text }), THINK = { type: 'thinking', thinking: '' }
const C = (name, input) => ({ type: 'tool_use', id: 'toolu_' + ++number, name, input })
const answers = (text, last) => { // what the "AI" does
  if (Array.isArray(last) && last[0].type === 'tool_result' && !last.some(p => p.type === 'text')) return last.some(p => p.content.includes('again')) || text.includes('forever') ? [THINK, C('findTeas', { word: 'mint' })] : [THINK, T('Finished: ' + last.map(p => p.content.slice(0, 40)).join(' & '))]
  if (text.includes('two things')) return [THINK, T('Let me see. '), C('order', { id: 1, count: 2 }), C('findTeas', { word: 'mint' })]
  if (text.includes('order')) return [THINK, C('order', { id: 1, count: 2 })]
  if (text.includes('nothing right')) return [C('order', { id: 1, count: 0 }), C('dropAll', {}), C('findTeas', { word: 'x'.repeat(60) }), C('order', { id: 99, count: 1 })]
  if (text.includes('all teas')) return [C('findTeas', { word: 'tea' })]
  if (text.includes('forever')) return [C('findTeas', { word: 'mint' })]
  if (text.includes('mint')) return [THINK, C('findTeas', { word: 'mint' })]
  if (text.includes('switch')) return [THINK, T('First. '), C('findTeas', { word: 'gone' }), { type: 'fallback', from: { model: 'claude-opus-5-6' }, to: { model: 'claude-opus-4-8' } }, T('Second.')]
  return [THINK, T('سلام! How are "you"?\nFine <b>1</b>')]
}
const problems = []
const look = ask => { // what the real service refuses
  const m = ask.messages
  m.forEach((x, i) => { if (x.role !== (i % 2 ? 'assistant' : 'user')) problems.push('order of roles'); if (!x.content.length) problems.push('empty message') })
  m.forEach((x, i) => { const calls = x.content.filter(p => p.type === 'tool_use').map(p => p.id); if (!calls.length) return; const back = (m[i + 1]?.content ?? []); const ids = back.filter(p => p.type === 'tool_result').map(p => p.tool_use_id); if (calls.join() !== ids.join() || back.findIndex(p => p.type === 'text') === 0) problems.push(`calls ${calls} but results ${ids}`) })
  if (m.some(x => x.content.some(p => p.type === 'text' && !p.text))) problems.push('empty text')
  m.forEach((x, i) => x.content.forEach(p => { // a thought belongs to everything that was before it
    if (p.type !== 'thinking') return
    if (!talks.has(p.signature)) problems.push('a signature is broken')
    else if (talks.get(p.signature) !== JSON.stringify([ask.system, ask.tools, m.slice(0, i)])) problems.push(`something before the thought in message ${i} changed`)
  }))
}
const server = http.createServer((q, a) => {
  let body = ''; q.setEncoding('utf8'); q.on('data', d => body += d); q.on('end', async () => {
    const ask = JSON.parse(body); seen.push({ headers: q.headers, ask }); look(ask)
    const last = ask.messages.at(-1).content, text = [...ask.messages].reverse().find(m => m.role === 'user' && m.content.some(p => p.type === 'text')).content.at(-1).text
    a.on('close', () => { if (!a.writableEnded) closed++ })
    const send = (status, value, more = {}) => { a.writeHead(status, { 'content-type': 'application/json', ...more }); a.end(JSON.stringify(value)) }
    if (text.includes('busy') && ++turn < 3) return send(429, { error: { message: 'slow down' } }, { 'retry-after': '0' })
    if (text.includes('wrong key')) return send(401, { error: { message: 'secret words of the service' } })
    a.writeHead(200, { 'content-type': 'text/event-stream' })
    const put = (type, data) => { const all = Buffer.from(`event: ${type}\ndata: ${JSON.stringify({ type, ...data })}\n\n`); for (let i = 0; i < all.length; i += 37) a.write(all.subarray(i, i + 37)) } // letters are cut in the middle too
    const usage = { input_tokens: 100, output_tokens: 1, cache_creation_input_tokens: 400, cache_read_input_tokens: 2000 }
    put('message_start', { message: { model: ask.model, content: [], usage } }); put('ping', {})
    const blocks = answers(text, last).map(b => b === THINK ? { ...b, signature: `sig+/=${++number}${'x'.repeat(50)}` } : b)
    for (const b of blocks) if (b.signature) talks.set(b.signature, JSON.stringify([ask.system, ask.tools, ask.messages]))
    for (const [index, b] of blocks.entries()) {
      if (text.includes('break') && index) return a.destroy()
      if (text.includes('error in')) return put('error', { error: { type: 'overloaded_error', message: 'Overloaded' } }), a.end()
      put('content_block_start', { index, content_block: b.type === 'text' ? { type: 'text', text: '' } : b.type === 'tool_use' ? { ...b, input: {} } : b.type === 'thinking' ? { ...b, signature: '' } : b })
      const words = b.type === 'text' ? b.text.match(/\S*\s*/g).filter(Boolean) : b.type === 'tool_use' ? JSON.stringify(b.input).match(/.{1,5}/g) : []
      for (const w of words) { put('content_block_delta', { index, delta: b.type === 'text' ? { type: 'text_delta', text: w } : { type: 'input_json_delta', partial_json: w } }); if (text.includes('slowly')) await wait(150) }
      if (b.type === 'thinking') put('content_block_delta', { index, delta: { type: 'signature_delta', signature: b.signature } })
      put('content_block_stop', { index })
    }
    const at = blocks.findIndex(b => b.type === 'fallback')
    put('message_delta', { delta: { stop_reason: text.includes('refuse') ? 'refusal' : text.includes('cut off') ? 'max_tokens' : blocks.slice(at + 1).some(b => b.type === 'tool_use') ? 'tool_use' : 'end_turn' }, usage: { output_tokens: text.includes('expensive') ? 7500 : 50 } })
    put('message_stop', {}); a.end()
  })
})
await new Promise(r => server.listen(0, '127.0.0.1', r))

// ---------- The program ----------
const exe = path.join(place, 'shop.exe'), env = { ...process.env, ANTHROPIC_BASE_URL: `http://127.0.0.1:${server.address().port}`, ANTHROPIC_API_KEY: 'test-key', ASAAN_NO_BROWSER: '1' }
const run = (file, args, more = {}, input) => new Promise(done => { const p = spawn(file, args, { cwd: place, env: { ...env, ...more } }); let text = ''; p.stdout.on('data', d => text += d); p.stderr.on('data', d => text += d); p.on('close', code => done({ code, text: text.replaceAll('\r', '') })); if (input !== undefined) p.stdin.end(input) })
const built = await run(asaan, ['build', path.join(here, 'talk.an'), '-o', exe])
check('build', built.code === 0, built.text)
if (built.code) process.exit(1)
process.on('exit', () => program?.kill())
let program, port = 18000 + Math.floor(Math.random() * 2000), log = ''
const start = async (more = {}) => { program = spawn(exe, [], { cwd: place, env: { ...env, PORT: port, ...more } }); program.stdout.on('data', d => log += d); program.stderr.on('data', d => log += d); for (let i = 0; i < 80; i++) { try { await fetch(site + '/orders'); return } catch { await wait(100) } } }
const stop = async () => { const over = new Promise(r => program.on('close', r)); program.kill(); await over }
const site = `http://127.0.0.1:${port}`
const talk = async (body, { cookie = '', app = 'tea-shop', times, signal, headers = {} } = {}) => {
  const a = await fetch(`${site}/ai/${app}`, { method: 'POST', headers: { 'content-type': 'application/json', origin: site, cookie, ...headers }, body: JSON.stringify(body), signal })
  let text = ''; const words = new TextDecoder()
  for await (const part of a.body ?? []) { times?.push(performance.now()); text += words.decode(part, { stream: true }) }
  const r = { status: a.status, text, cookies: a.headers.getSetCookie().map(c => c.split(';')[0]).join('; '), all: [] }
  if (a.headers.get('content-type')?.includes('ndjson')) r.all = text.split('\n').filter(Boolean).map(l => JSON.parse(l))
  for (const name of ['talk', 'ask', 'id', 'problem', 'login', 'done', 'gone']) r[name] = r.all.findLast(e => name in e)?.[name]
  r.say = r.all.filter(e => 'say' in e).map(e => e.say).join('')
  return r
}
const login = async (id, cookie = '') => (await fetch(site + '/login', { method: 'POST', redirect: 'manual', headers: { 'content-type': 'application/json', origin: site, cookie }, body: JSON.stringify({ id }) })).headers.getSetCookie().map(c => c.split(';')[0]).join('; ')
const orders = async () => Number(await (await fetch(site + '/orders')).text())
const state = () => fs.readFileSync(path.join(place, 'ai-log/state'))
const spent = () => Number(state().readBigInt64LE(48))
await start()
const ali = await login(1), sara = await login(2), boss = await login(3)

const times = []
let r = await talk({ say: 'hello slowly' }, { times })
check('words', r.say === 'سلام! How are "you"?\nFine <b>1</b>' && r.done === '', r.text)
check('word by word', r.all.filter(e => 'say' in e).length > 4 && times.at(-1) - times[1] > 500, times.map(Math.round))
let s = seen.at(-1)
check('headers', s.headers['x-api-key'] === 'test-key' && s.headers['anthropic-version'] === '2026-10-21' && s.headers['anthropic-beta'] === 'server-side-fallback-2026-07-01')
check('the question', s.ask.stream === true && s.ask.fallbacks === 'default' && s.ask.cache_control.type === 'ephemeral' && !('temperature' in s.ask) && !('thinking' in s.ask) && !('tool_choice' in s.ask) && s.ask.system.startsWith('You help customers of a tea shop.') && s.ask.max_tokens > 1000 && s.ask.max_tokens <= 8000, s.ask)
check('tools', s.ask.tools.map(t => t.name).join() === 'findTeas,order' && s.ask.tools[1].input_schema.required.join() === 'id,count' && !JSON.stringify(s.ask).includes('approve'), s.ask.tools)
const cost = 100 * 4 + 400 * 5 + 2000 * 0.4 + 50 * 20
check('the cost is counted', Math.abs(spent() - cost) <= 2 || Math.abs(spent() - (100 * 4 + 400 * 5 + 2000 * 0.2 + 50 * 20)) <= 2, spent())

r = await talk({ say: 'find mint', talk: r.talk })
check('a tool with cards', r.all.some(e => e.show?.includes('Mint tea') && e.show.includes('Rs 95')) && r.say.startsWith('Finished: [{'), r.text)
const id = r.talk
r = await talk({ say: 'all teas', talk: id })
check('10 rows for the AI, all for the person', seen.at(-1).ask.messages.at(-1).content[0].content.startsWith('The first 10 of 13 rows') && r.all.find(e => e.show).show.split('an-chat-card').length === 14)
check('names from the database are only text', !r.all.find(e => e.show).show.includes('<b>'))
r = await talk({ say: 'please order', talk: id })
check('login first', r.login === true && await orders() === 0, r.text)
r = await talk({ act: 'login:/office?x=1', talk: id })
check('the way back', r.cookies !== '' && !r.text, r)
r = await talk({ act: 'open', talk: id }, { cookie: ali })
check('after the login it goes on', r.ask === 'Order 2 Mint tea, Rs 190?' && r.all.filter(e => 'me' in e).length === 4 && await orders() === 0, r.text)
const first = r.id
check('another person cannot open it', (await talk({ act: 'open', talk: id }, { cookie: sara })).gone === '' && (await talk({ act: 'yes:' + first, talk: id }, { cookie: sara })).gone === '' && (await talk({ act: 'open', talk: id })).gone === '' && await orders() === 0)
await fetch(site + '/price', { method: 'POST', headers: { 'content-type': 'application/json', origin: site }, body: '{"id":1,"price":500}' })
r = await talk({ act: 'yes:' + first, talk: id }, { cookie: ali })
check('a new price needs a new yes', r.ask === 'Order 2 Mint tea, Rs 1000?' && await orders() === 0, r.text)
r = await talk({ act: 'yes:other', talk: id }, { cookie: ali })
check('a wrong yes', r.problem?.includes('over') && await orders() === 0, r.text)
const both = await Promise.all([talk({ act: 'yes:' + first, talk: id }, { cookie: ali }), talk({ act: 'yes:' + first, talk: id }, { cookie: ali })])
check('two clicks are one order', await orders() === 1 && both.filter(x => x.done === '').length === 1, both.map(x => x.text))
r = await talk({ say: 'two things', talk: id }, { cookie: ali })
check('text before a question', r.say === 'Let me see. ' && r.ask, r.text)
r = await talk({ act: 'yes:' + r.id, talk: id }, { cookie: ali })
check('two calls, one yes', await orders() === 2 && r.say.includes('Finished: Done & [{'), r.text)
r = await talk({ say: 'order', talk: id }, { cookie: ali }); r = await talk({ act: 'no:' + r.id, talk: id }, { cookie: ali })
check('no', await orders() === 2 && r.say.includes('The person said no'), r.text)
r = await talk({ say: 'order', talk: id }, { cookie: ali }); r = await talk({ say: 'hello', talk: id }, { cookie: ali })
check('other words are not a yes', await orders() === 2 && r.done === '', r.text)
r = await talk({ say: 'nothing right', talk: id }, { cookie: ali })
const results = seen.at(-1).ask.messages.at(-1).content
check('wrong calls', results.length === 4 && results.every(p => p.is_error) && results[1].content.includes('no such tool') && results[3].content.includes('no such tea') && await orders() === 2, results)

const length = () => fs.statSync(path.join(place, 'ai-log/talks', id)).size
let before = length()
r = await talk({ say: 'refuse this', talk: id }, { cookie: ali }); check('refusal', r.problem?.includes('does not want') && length() === before, r.text)
r = await talk({ say: 'cut off', talk: id }, { cookie: ali }); check('too long', r.problem?.includes('too long') && length() === before, r.text)
r = await talk({ say: 'error in it', talk: id }, { cookie: ali }); check('an error in the middle', r.problem?.includes('broke off') && length() === before, r.text)
r = await talk({ say: 'break', talk: id }, { cookie: ali }); check('the connection breaks', !!r.problem && length() === before, r.text)
r = await talk({ say: 'wrong key', talk: id }, { cookie: ali }); check('the visitor sees no inside', r.problem === 'The helper cannot answer now. Please try again later.' && log.includes('ANTHROPIC_API_KEY') && !log.includes('test-key'), r.text)
turn = 0; r = await talk({ say: 'busy', talk: id }, { cookie: ali }); check('busy', r.done === '' && turn === 3, r.text)
r = await talk({ say: 'switch', talk: id }, { cookie: ali }); check('another model in the middle', r.say === 'First. Second.', r.text)
r = await talk({ say: 'hello', talk: id }, { cookie: ali })
const kept = seen.at(-1).ask.messages.at(-2).content.map(p => p.type).join()
check('only what may stay', kept === 'text,fallback,text', kept)
let n = seen.length
r = await talk({ say: 'forever', talk: id }, { cookie: ali }); check('an end', r.problem?.includes('too many steps') && seen.length - n === 11, `${seen.length - n} ${r.text.slice(-200)}`)
r = await talk({ say: 'hello', talk: id }, { cookie: ali }); check('and it goes on', r.done === '', r.text)

before = spent(); n = closed
const leave = new AbortController(), left = talk({ say: 'hello slowly', talk: id }, { cookie: ali, signal: leave.signal }).catch(() => 'left')
await wait(400)
r = await talk({ say: 'hello', talk: id }, { cookie: ali }); check('one at a time', r.problem?.includes('still being answered'), r.text)
leave.abort(); await left; await wait(1500)
check('a closed page is counted, and frees the rest', spent() > before && spent() - before < 80000, spent() - before)
r = await talk({ say: 'hello', talk: id }, { cookie: ali }); check('a closed page breaks nothing', r.done === '', r.text)

for (const bad of ['../state', '..\\state', '0'.repeat(32), id.toUpperCase(), id + '0', id.slice(0, 31) + '/']) { r = await talk({ act: 'open', talk: bad }, { cookie: ali }); check('a wrong talk: ' + bad, r.gone === '' || r.status >= 400, r.text) }
check('from another site', (await talk({ say: 'hello' }, { headers: { origin: 'https://evil.example' } })).status >= 400)
check('office', (await talk({ say: 'hello' }, { app: 'office' })).status === 401 && (await talk({ say: 'hello' }, { app: 'office', cookie: ali })).status === 403)
r = await talk({ say: 'please order' }, { app: 'office', cookie: boss })
check('only its own tools', seen.at(-1).ask.tools.length === 1 && seen.at(-1).ask.messages.at(-1).content[0].content.includes('no such tool') && await orders() === 2, r.text)
check('no page, no address', (await talk({ say: 'hello' }, { app: 'only-here' })).status === 404)
check('empty', (await talk({})).status === 204)

await stop(); await start({ MORE: 'Be kind.' })
r = await talk({ say: 'hello', talk: id }, { cookie: ali })
s = seen.at(-1).ask
check('new rules in an old talk', r.done === '' && s.system.includes('Be kind.') && !JSON.stringify(s.messages).includes('"thinking"') && s.messages.length > 20, r.text)
r = await talk({ say: 'hello', talk: id }, { cookie: ali }); check('and further', r.done === '', r.text)
let last
for (let i = 0; i < 20; i++) { last = await talk({ say: 'expensive' }); if (last.problem) break }
check('the limit of one person', last.problem?.includes('tomorrow') && (await talk({ say: 'hello' }, { cookie: sara })).done === '', last.text)
r = await talk({ act: 'new', talk: id }, { cookie: ali })
check('a new talk deletes the old one', !fs.existsSync(path.join(place, 'ai-log/talks', id)) && (await talk({ act: 'open', talk: id }, { cookie: ali })).gone === '')
const old = path.join(place, 'ai-log/talks', 'a'.repeat(32)); fs.writeFileSync(old, ''); fs.utimesSync(old, 1, 1)
await talk({ say: 'hello' }, { cookie: sara }); check('old talks go', !fs.existsSync(old))
const page = await (await fetch(site + '/')).text(), office = await (await fetch(site + '/office', { headers: { cookie: boss } })).text()
check('the pages', page.includes('data-chat="tea-shop"') && page.includes('chat.js') && office.includes('data-chat="office"') && office.includes('data-yes="Do it"') && !page.includes('You help'))
await stop()
check('the service would take every question', !problems.length, [...new Set(problems)])

// ---------- The terminal ----------
const many = run(asaan, ['talk', path.join(here, 'talk.an')])
const [named, wrong] = await Promise.all([run(asaan, ['talk', path.join(here, 'talk.an'), 'Only here'], {}, 'find mint\nexit\n'), run(asaan, ['talk', path.join(here, 'talk.an'), 'Nobody'], {}, '')])
check('asaan talk with a name', named.text.includes('Only here') && named.text.includes('* Mint tea Rs 500') && named.text.includes('Finished'), named.text)
check('asaan talk with a wrong name', wrong.code !== 0 && wrong.text.includes('Tea Shop') && wrong.text.includes('Office'), wrong.text)
const asked = await many
check('asaan talk without a name', asked.code !== 0 && asked.text.includes('Tea Shop'), asked.text)
server.close(); server.closeAllConnections()
try { fs.rmSync(place, { recursive: true, force: true }) } catch { }
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
