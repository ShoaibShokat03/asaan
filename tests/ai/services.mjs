// OpenAI, Gemini, a local model, every other service with the same form, and `backup`. One stand-in plays all of them. No key, no cost.
// node tests/ai/services.mjs
import http from 'node:http'; import fs from 'node:fs'; import path from 'node:path'; import os from 'node:os'; import { spawn } from 'node:child_process'
const here = path.dirname(new URL(import.meta.url).pathname.replace(/^\/(\w:)/, '$1')), root = path.resolve(here, '../..')
const asaan = path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
let good = 0, bad = 0
const check = (name, ok, more = '') => { ok ? good++ : (bad++, console.log(`FAIL ${name} ${(typeof more === 'string' ? more : JSON.stringify(more) ?? '').slice(0, 900)}`)) }
const wait = ms => new Promise(r => setTimeout(r, ms))
const place = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-services-'))

// ---------- The stand-in ----------
const seen = [], problems = [], down = new Set(); let number = 0
const lookChat = (who, ask) => { // what these services refuse
  const known = ['model', 'messages', 'tools', 'stream', 'stream_options', 'response_format', who === 'openai' ? 'max_completion_tokens' : 'max_tokens']
  for (const k of Object.keys(ask)) if (!known.includes(k)) problems.push(`${who} does not know ${k}`)
  if (ask.messages[0].role !== 'system') problems.push('no rules')
  ask.messages.forEach((m, i) => {
    if (m.role === 'assistant' && m.tool_calls) {
      const ids = m.tool_calls.map(c => c.id), back = ask.messages.slice(i + 1, i + 1 + ids.length)
      if (back.some((b, k) => b.role !== 'tool' || b.tool_call_id !== ids[k])) problems.push(`calls ${ids} have no answers`)
      for (const c of m.tool_calls) { JSON.parse(c.function.arguments); if (!/^[\w-]{1,64}$/.test(c.id)) problems.push('a bad id ' + c.id) }
    } else if (m.role === 'assistant' && !m.content) problems.push('an empty answer')
    if (m.role === 'tool' && !['tool', 'assistant'].includes(ask.messages[i - 1].role)) problems.push('an answer without a call')
    if (JSON.stringify(m).includes('"thinking"')) problems.push('thoughts of Claude')
  })
}
const lookClaude = ask => ask.messages.forEach((m, i) => {
  if (m.role !== (i % 2 ? 'assistant' : 'user') || !m.content.length) problems.push('Claude: order of roles')
  for (const p of m.content) {
    if (p.type === 'tool_use' && Object.keys(p).sort().join() !== 'id,input,name,type') problems.push('Claude does not know ' + Object.keys(p))
    if (p.type === 'thinking' && p.signature !== 'mark-of-' + ask.model) problems.push(`${ask.model} got the thoughts of ${p.signature}`)
  }
  const ids = m.content.filter(p => p.type === 'tool_use').map(p => p.id)
  if (ids.length && ids.join() !== (ask.messages[i + 1]?.content ?? []).filter(p => p.type === 'tool_result').map(p => p.tool_use_id).join()) problems.push('Claude: calls without answers')
})
const server = http.createServer((q, a) => {
  let body = ''; q.setEncoding('utf8'); q.on('data', d => body += d); q.on('end', async () => {
    const who = q.url.split('/')[1], ask = JSON.parse(body), claude = who === 'claude'
    seen.push({ who, url: q.url, headers: q.headers, ask }); claude ? lookClaude(ask) : lookChat(who, ask)
    const send = (status, value) => { a.writeHead(status, { 'content-type': 'application/json' }); a.end(JSON.stringify(value)) }
    if (down.has(who) || down.has(ask.model)) return send(503, { error: { message: 'too many' } })
    const last = ask.messages.at(-1), users = ask.messages.filter(m => m.role === 'user' && (typeof m.content === 'string' || m.content.some(p => p.type === 'text')))
    const text = typeof users.at(-1).content === 'string' ? users.at(-1).content : users.at(-1).content.filter(p => p.type === 'text').map(p => p.text).join('\n')
    const answered = claude ? last.content[0].type === 'tool_result' : last.role === 'tool'
    if (text.includes('wrong key')) return send(401, who === 'google' ? [{ error: { message: 'bad' } }] : { error: { message: 'secret words' } })
    if (text.includes('bad question')) return send(400, who === 'google' ? [{ error: { message: 'not like this' } }] : { error: { message: 'not like this' } })
    if (!ask.stream) {
      const say = text.includes('day so good') ? '{"answer":"happy"}' : ask.response_format || ask.output_config?.format ? (who === 'home' ? '```json\n{"answer":{"shop":"Home Tea","total":5,"day":null}}\n```' : '{"answer":{"shop":"Lahore Tea","total":190.5,"day":null}}') : who === 'home' ? '<think>\nHm, a secret.\n</think>\n\nSalam from home' : `Salam from ${who}`
      if (claude) return send(200, { model: ask.model, content: [{ type: 'text', text: say }], stop_reason: 'end_turn', usage: { input_tokens: 1000, output_tokens: 100 } })
      return send(200, { choices: [{ message: { role: 'assistant', content: text.includes('silent') ? '' : say, ...(text.includes('refuse') ? { refusal: 'No' } : {}) }, finish_reason: text.includes('cut off') ? 'length' : 'stop' }], ...(who === 'home' ? {} : { usage: { prompt_tokens: 1000, completion_tokens: 100 } }) })
    }
    a.writeHead(200, { 'content-type': 'text/event-stream' })
    const call = answered ? null : text.includes('two teas') ? [['findTeas', '{"word":"mint"}'], ['findTeas', '{"word":"green"}']] : text.includes('order') ? [['order', '{"id":1,"count":2}']] : text.includes('wrong form') ? [['findTeas', '{"word": oops']] : text.includes('no such') ? [['dropAll', '{}']] : text.includes('mint') ? [['findTeas', '{"word":"mint"}']] : null
    if (claude) {
      const put = (type, data) => a.write(`event: ${type}\ndata: ${JSON.stringify({ type, ...data })}\n\n`)
      put('message_start', { message: { model: ask.model, usage: { input_tokens: 1000, output_tokens: 1 } } })
      put('content_block_start', { index: 0, content_block: { type: 'thinking', thinking: '', signature: '' } }); put('content_block_delta', { index: 0, delta: { type: 'signature_delta', signature: 'mark-of-' + ask.model } })
      if (call) { put('content_block_start', { index: 1, content_block: { type: 'tool_use', id: 'toolu_' + ++number, name: call[0][0], input: {} } }); put('content_block_delta', { index: 1, delta: { type: 'input_json_delta', partial_json: call[0][1] } }) }
      else { put('content_block_start', { index: 1, content_block: { type: 'text', text: '' } }); put('content_block_delta', { index: 1, delta: { type: 'text_delta', text: `Claude ${ask.model} here` } }) }
      put('message_delta', { delta: { stop_reason: call ? 'tool_use' : 'end_turn' }, usage: { output_tokens: 100 } }); put('message_stop', {}); return a.end()
    }
    const put = c => { const all = Buffer.from(`data: ${JSON.stringify(c)}\n\n`); for (let i = 0; i < all.length; i += 41) a.write(all.subarray(i, i + 41)) } // letters are cut in the middle too
    const piece = (delta, finish_reason = null) => put({ choices: [{ index: 0, delta, finish_reason }] })
    if (text.includes('break off')) { piece({ content: 'Half of' }); await wait(60); return a.destroy() }
    if (text.includes('error in')) { piece({ content: 'Half ' }); put({ error: { message: 'Overloaded' } }); return a.end() }
    piece({ role: 'assistant', content: '' })
    if (call && who === 'google') call.forEach(([name, args], index) => piece({ tool_calls: [{ id: '', type: 'function', function: { name, arguments: args }, extra_content: { google: { thought_signature: 'sig+/=' + index } } }] })) // in one piece, without a number and an id
    else if (call) call.forEach(([name, args], index) => { piece({ tool_calls: [{ index, id: 'call_' + ++number, type: 'function', function: { name, arguments: '' } }] }); for (const p of args.match(/.{1,4}/g)) piece({ tool_calls: [{ index, function: { arguments: p } }] }) })
    else {
      const say = answered ? 'Finished: ' + ask.messages.slice(-2).filter(m => m.role === 'tool').map(m => m.content.slice(0, 60)).join(' & ') : who === 'home' ? '\n<think>A secret plan < b</think>\n\nسلام from home' : 'سلام! How are "you"?'
      for (const p of say.match(/.{1,3}/gsu)) { piece({ content: p }); if (text.includes('slowly')) await wait(40) }
    }
    piece({}, call ? (who === 'google' ? 'stop' : 'tool_calls') : text.includes('cut off') ? 'length' : text.includes('refuse') ? 'content_filter' : 'stop')
    if (who !== 'home') put({ choices: [], usage: { prompt_tokens: 1000, completion_tokens: 100 } })
    a.write('data: [DONE]\n\n'); a.end()
  })
})
await new Promise((r, no) => server.on('error', no).listen(28150, '127.0.0.1', r))

// ---------- The program ----------
const base = 'http://127.0.0.1:28150', exe = path.join(place, 'shop.exe')
const env = { ...process.env, ASAAN_NO_BROWSER: '1', OPENAI_BASE_URL: base + '/openai/v1', GEMINI_BASE_URL: base + '/google/v1/', LOCAL_AI_URL: base + '/home/v1', ANTHROPIC_BASE_URL: base + '/claude', OPENAI_API_KEY: 'open-key', GEMINI_API_KEY: 'google-key', OTHER_KEY: 'other-key', ANTHROPIC_API_KEY: 'claude-key' }
const built = await new Promise(done => { const p = spawn(asaan, ['build', path.join(here, 'services.an'), '-o', exe], { cwd: place, env }); let text = ''; p.stdout.on('data', d => text += d); p.stderr.on('data', d => text += d); p.on('close', code => done({ code, text })) })
check('build', built.code === 0, built.text)
if (built.code) { console.log(built.text); process.exit(1) }
let program, log = ''; const port = 28151, site = `http://127.0.0.1:${port}`
process.on('exit', () => program?.kill())
const start = async (more = {}) => { program = spawn(exe, [], { cwd: place, env: { ...env, PORT: port, ...more } }); program.stdout.on('data', d => log += d); program.stderr.on('data', d => log += d); for (let i = 0; i < 80; i++) { try { await fetch(site + '/orders'); return } catch { await wait(100) } } }
const stop = async () => { const over = new Promise(r => program.on('close', r)); program.kill(); await over }
const post = async (at, body) => { const a = await fetch(site + at, { method: 'POST', headers: { 'content-type': 'application/json', origin: site }, body: JSON.stringify(body) }), t = await a.text(); try { const j = JSON.parse(t); return typeof j === 'string' ? j : t } catch { return t } }
const talk = async (app, body) => {
  const a = await fetch(`${site}/ai/${app}`, { method: 'POST', headers: { 'content-type': 'application/json', origin: site }, body: JSON.stringify(body) }), text = await a.text(), r = { text, all: text.split('\n').filter(l => l.startsWith('{')).map(l => JSON.parse(l)) }
  for (const name of ['talk', 'ask', 'id', 'problem', 'done']) r[name] = r.all.findLast(e => name in e)?.[name]
  r.say = r.all.filter(e => 'say' in e).map(e => e.say).join(''); r.words = r.all.filter(e => 'say' in e).length
  return r
}
const orders = async () => Number(await (await fetch(site + '/orders')).text())
const spent = () => Number(fs.readFileSync(path.join(place, 'ai-log/state')).readBigInt64LE(48))
const asked = who => seen.filter(s => s.who === who).length
await start()

// ---------- A talk with OpenAI ----------
let r = await talk('smart', { say: 'hello slowly' }), s = seen.at(-1)
check('words', r.say === 'سلام! How are "you"?' && r.words > 4 && r.done === '', r.text)
check('the question', s.url === '/openai/v1/chat/completions' && s.headers.authorization === 'Bearer open-key' && !s.headers['x-api-key'] && !s.headers['anthropic-version'] && s.ask.model === 'gpt-5' && s.ask.stream === true && s.ask.stream_options.include_usage && s.ask.max_completion_tokens >= 1200, s)
check('rules and tools', s.ask.messages[0].content.startsWith('You help customers.') && s.ask.tools.map(t => t.function.name).join() === 'findTeas,order' && s.ask.tools[1].function.parameters.required.join() === 'id,count' && s.ask.messages.at(-1).content.endsWith('hello slowly'), s.ask)
check('the cost is counted', Math.abs(spent() - (1000 * 1.25 + 100 * 10)) <= 2, spent())
r = await talk('smart', { say: 'find mint', talk: r.talk }); const id = r.talk
check('a tool with cards', r.all.some(e => e.show?.includes('Mint tea') && e.show.includes('Rs 95')) && r.say.startsWith('Finished: [{'), r.text)
r = await talk('smart', { say: 'two teas', talk: id }); check('two calls at once', r.say.includes('Mint') && r.say.includes('Green') && r.say.includes(' & '), r.text)
r = await talk('smart', { say: 'wrong form', talk: id }); check('wrong JSON goes back to the AI', r.say.startsWith('Finished: ') && r.say.includes('did not work') && seen.at(-1).ask.messages.at(-1).content.startsWith('Error: '), r.text)
r = await talk('smart', { say: 'no such', talk: id }); check('a tool that is not there', r.say.includes('no such tool'), r.text)
r = await talk('smart', { say: 'order it', talk: id }); check('an action asks', r.ask === 'Order 2 Mint tea, Rs 190?' && await orders() === 0, r.text)
r = await talk('smart', { act: 'yes:' + r.id, talk: id }); check('yes', await orders() === 1 && r.say.startsWith('Finished'), r.text)
r = await talk('smart', { say: 'cut off', talk: id }); check('too long', r.problem?.includes('too long'), r.text)
r = await talk('smart', { say: 'refuse', talk: id }); check('refused', r.problem?.includes('does not want'), r.text)
let before = asked('claude')
r = await talk('smart', { say: 'break off', talk: id }); check('broken in the middle', r.problem !== undefined && r.done === undefined && asked('claude') === before, r.text)
r = await talk('smart', { say: 'error in', talk: id }); check('an error in the middle', r.problem?.includes('broke off') && asked('claude') === before, r.text)
r = await talk('smart', { say: 'wrong key', talk: id }); check('a wrong key is no work for the backup', r.problem?.includes('cannot answer now') && log.includes('OPENAI_API_KEY') && !r.text.includes('secret') && asked('claude') === before, r.text + log)

// ---------- The backup ----------
down.add('openai'); before = asked('openai')
r = await talk('smart', { say: 'find mint', talk: id })
check('the backup takes over', r.say === 'Finished' || r.say.includes('claude-haiku-5-5') && r.all.some(e => e.show?.includes('Mint tea')) && r.problem === undefined, r.text)
check('without waiting', asked('openai') - before === 2, asked('openai') - before)
down.clear()
r = await talk('smart', { say: 'hello again', talk: id }); check('and the first one goes on', r.say.startsWith('سلام') && seen.at(-1).who === 'openai' && seen.at(-1).ask.messages.some(m => m.content?.includes?.('claude-haiku-5-5')), r.text)
r = await talk('deep', { say: 'hello' }); const deep = r.talk; check('Claude', r.say === 'Claude claude-opus-5-6 here', r.text)
down.add('claude-opus-5-6'); r = await talk('deep', { say: 'find mint', talk: deep }); check('another Claude as backup', r.say === 'Claude claude-haiku-5-5 here', r.text); down.clear()
r = await talk('deep', { say: 'hello', talk: deep }); check('each Claude has only its own thoughts', r.say === 'Claude claude-opus-5-6 here' && JSON.stringify(seen.at(-1).ask).includes('mark-of-claude-opus-5-6') && !JSON.stringify(seen.at(-1).ask).includes('mark-of-claude-haiku'), r.text)
down.add('openai').add('claude'); r = await talk('smart', { say: 'hello', talk: id }); check('both are down', r.problem?.includes('in a minute') && log.includes('The backup claude-haiku-5-5 cannot answer'), r.text); down.clear()

// ---------- Gemini ----------
r = await talk('google', { say: 'two teas' }); s = seen.at(-1)
check('Gemini', s.url === '/google/v1/chat/completions' && s.headers.authorization === 'Bearer google-key' && s.ask.max_tokens >= 1200 && r.say.includes(' & '), r.text)
check('it gets its marks back', s.ask.messages.find(m => m.tool_calls).tool_calls.map(c => c.extra_content?.google.thought_signature).join() === 'sig+/=0,sig+/=1', s.ask.messages)
down.add('google'); r = await talk('google', { say: 'hello', talk: r.talk }); check('Claude does not get these marks', r.say.includes('claude-haiku') && !JSON.stringify(seen.at(-1).ask).includes('extra_content'), r.text); down.clear()

// ---------- A model on this computer ----------
const money = spent()
r = await talk('home', { say: 'hello' }); s = seen.at(-1); const home = r.talk
check('a local model without a key', s.url === '/home/v1/chat/completions' && !s.headers.authorization && r.done === '', s.headers)
check('nobody sees what it thinks', r.say === 'سلام from home', r.text)
r = await talk('home', { talk: home, act: 'open' }); check('also later', r.text.includes('from home') && !r.text.includes('secret'), r.text)
check('it costs nothing', spent() - money <= 2, spent() - money)
r = await talk('home', { say: 'find mint', talk: home }); check('it uses tools', r.say.startsWith('Finished: [{'), r.text)
before = asked('claude'); down.add('home'); r = await talk('home', { say: 'hello', talk: home }); check('a local talk never goes to a service', r.problem?.includes('in a minute') && asked('claude') === before, r.text)
check('ai.write neither', (await post('/write', { what: 'hi', which: 'home' })).startsWith('error: ') && asked('claude') === before); down.clear()

// ---------- ai.write, ai.read, ai.choose ----------
check('write', await post('/write', { what: 'hi' }) === 'Salam from openai'); s = seen.at(-1)
check('its question', !s.ask.stream && s.ask.messages.length === 2 && s.ask.max_completion_tokens > 1000 && !s.ask.response_format, s.ask)
check('write at home', await post('/write', { what: 'hi', which: 'home' }) === 'Salam from home')
check('another service', await post('/write', { what: 'hi', which: 'other' }) === 'Salam from other' && seen.at(-1).headers.authorization === 'Bearer other-key' && seen.at(-1).ask.model === 'some/model')
check('read', await post('/bill', { what: 'a bill' }) === 'Lahore Tea 190.5 true'); s = seen.at(-1)
check('its shape', s.ask.response_format.json_schema.strict === true && s.ask.response_format.json_schema.schema.properties.answer.required.join() === 'shop,total,day', s.ask.response_format)
check('JSON between marks', await post('/bill', { what: 'a bill', home: true }) === 'Home Tea 5 true')
check('choose', await post('/mood', { what: 'a day so good' }) === 'happy')
let got; const photo = async body => got = await post("/photo", body)
fs.copyFileSync(path.join(root, 'editor/vscode/icon.png'), path.join(place, 'photo.png')); fs.writeFileSync(path.join(place, 'a.pdf'), '%PDF-1.4 test')
check('a photo', await photo({ which: 'google' }) === 'Lahore Tea' && seen.at(-1).ask.messages[1].content[0].image_url.url.startsWith('data:image/jpeg;base64,/9j/'), got)
check('a PDF file', await photo({ pdf: true }) === 'Lahore Tea' && seen.at(-1).ask.messages[1].content[0].file.file_data.startsWith('data:application/pdf;base64,'), got)
check('not for all', (await post('/photo', { pdf: true, which: 'google' })).includes('cannot read a PDF'))
check('refused', (await post('/write', { what: 'refuse' })).includes('does not want')); check('cut off', (await post('/write', { what: 'cut off' })).includes('too long')); check('silent', (await post('/write', { what: 'silent' })).includes('empty'))
check('wrong key', (await post('/write', { what: 'wrong key', which: 'google' })).includes('GEMINI_API_KEY')); check('the reason', (await post('/write', { what: 'bad question', which: 'google' })).includes('not like this'))
down.add('openai'); before = asked('openai'); check('the backup writes', await post('/write', { what: 'hi' }) === 'Salam from claude' && asked('openai') - before === 1); down.clear()
await stop(); await start({ OPENAI_BASE_URL: 'http://127.0.0.1:1/v1', OTHER_KEY: '' })
check('nobody there: the backup writes', await post('/write', { what: 'hi' }) === 'Salam from claude')
r = await talk('smart', { say: 'hello' }); check('and talks', r.say === 'Claude claude-haiku-5-5 here', r.text)
check('no key', (await post('/write', { what: 'hi', which: 'other' })).includes('OTHER_KEY'))
await stop()

const lines = fs.readdirSync(path.join(place, 'ai-log')).filter(f => f.endsWith('.jsonl')).flatMap(f => fs.readFileSync(path.join(place, 'ai-log', f), 'utf8').trim().split('\n').map(l => JSON.parse(l)))
check('the log', ['gpt-5', 'gemini-2.5-flash', 'llama3.2', 'some/model', 'claude-haiku-5-5'].every(m => lines.some(l => l.model === m)) && !/open-key|google-key|other-key/.test(JSON.stringify(lines) + log))
check('the services had nothing to refuse', problems.length === 0, [...new Set(problems)])
server.close(); fs.rmSync(place, { recursive: true, force: true })
if (bad) console.log(log.slice(-1500))
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
