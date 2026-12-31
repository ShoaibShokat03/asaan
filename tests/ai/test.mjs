// ai.write, ai.read, ai.choose, `action` and `ask`. The service is a stand-in, so it needs no key and costs nothing.
// node tests/ai/test.mjs
import http from 'node:http'; import fs from 'node:fs'; import path from 'node:path'; import os from 'node:os'; import { spawn } from 'node:child_process'
const here = path.dirname(new URL(import.meta.url).pathname.replace(/^\/(\w:)/, '$1')), root = path.resolve(here, '../..')
const asaan = path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
let good = 0, bad = 0
const check = (name, ok, more = '') => { ok ? good++ : (bad++, console.log(`FAIL ${name} ${more}`)) }
const run = (args, options = {}) => new Promise(done => { const p = spawn(asaan === args[0] ? asaan : args[0], args.slice(1), { ...options, env: { ...process.env, ANTHROPIC_API_KEY: '', ...options.env } }); let text = ''; p.stdout.on('data', d => text += d); p.stderr.on('data', d => text += d); p.on('close', code => done({ code, text: text.replaceAll('\r', '') })) })
const place = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-ai-'))

const seen = []; let turn = 0
const reply = (text, stop = 'end_turn', out = 100) => ({ id: 'm', type: 'message', model: 'claude-opus-5-6', content: [{ type: 'thinking', thinking: '' }, { type: 'text', text }], stop_reason: stop, usage: { input_tokens: 1000, output_tokens: out } })
const server = http.createServer((q, a) => {
  let body = ''; q.on('data', d => body += d); q.on('end', () => {
    const ask = JSON.parse(body), text = JSON.stringify(ask.messages); seen.push({ headers: q.headers, ask, url: q.url })
    const send = (status, value, headers = {}) => { a.writeHead(status, { 'content-type': 'application/json', ...headers }); a.end(typeof value === 'string' ? value : JSON.stringify(value)) }
    if (text.includes('"image"')) return send(200, reply(turn++ ? '{"answer":{"shop":"Lahore Tea","total":190.50,"day":null,"items":[{"name":"Mint tea","count":2},{"name":"Milk","count":1}]}}' : '{"answer":{"shop":'))
    if (text.includes('What a day')) return send(200, reply('{"answer":"angry"}'))
    if (text.includes('busy')) return ++turn < 3 ? send(429, { error: { message: 'slow down' } }, { 'retry-after': '0' }) : send(200, reply('after waiting'))
    if (text.includes('wrong key')) return send(401, { error: { message: 'bad key' } })
    if (text.includes('refuse')) return send(200, reply('no', 'refusal'))
    if (text.includes('cut off')) return send(200, reply('half', 'max_tokens'))
    if (text.includes('nonsense')) return send(200, '<html>')
    if (text.includes('schema')) return send(200, ++turn < 2 ? reply('', 'schema_enforcement_failed') : reply('second try'))
    if (text.includes('expensive')) return send(200, reply('dear', 'end_turn', 45000))
    if (text.includes('fast')) return setTimeout(() => send(200, reply('ok')), 300)
    send(200, reply('Thank you!'))
  })
})
await new Promise(r => server.listen(0, '127.0.0.1', r))
const env = { ANTHROPIC_BASE_URL: `http://127.0.0.1:${server.address().port}`, ANTHROPIC_API_KEY: 'test-key' }

const exe = path.join(place, 'claude.exe')
const [one, named, talk, built, practice, shop] = await Promise.all([run([asaan, 'test', path.join(here, 'one.an')]), run([asaan, 'test', path.join(here, 'named.an')]), run([asaan, 'test', path.join(here, 'talk-practice.an')]), run([asaan, 'build', path.join(here, 'claude.an'), '-o', exe]), run([asaan, 'run', path.join(here, 'practice.an')], { cwd: place }), run([asaan, 'test', path.join(here, 'shop.an')])])
check('build', built.code === 0, built.text)
if (built.code) process.exit(1)
check('practice AI', practice.text === 'Thank you, Ali!\nThis is the practice AI. You asked: Something else\nangry\nshop 1.5 name 2026\nKarachi Tea 95.5 2 happy\n1\n', practice.text)
check('practice makes no files', !fs.existsSync(path.join(place, 'ai-log')))
check('talk', talk.code === 0 && talk.text.includes('3 passed, 0 failed'), talk.text)
check('one helper without a name', one.code === 0 && one.text.includes('2 passed, 0 failed'), one.text)
check('one helper with a name', named.code === 0 && named.text.includes('1 passed, 0 failed'), named.text)
check('action', shop.code === 0 && shop.text.includes('4 passed, 0 failed'), shop.text)
const ask = async (what, more = {}, folder = 'a') => { const cwd = path.join(place, folder); fs.mkdirSync(cwd, { recursive: true }); turn = 0; return (await run([exe], { cwd, env: { ...env, WHAT: what, ...more } })).text.trim() }
const state = folder => Number(fs.readFileSync(path.join(place, folder, 'ai-log/state')).readBigInt64LE(48)) // see an_ai_state

check('write', await ask('Thank Ali') === 'Thank you!')
let s = seen.at(-1)
check('headers', s.url === '/v1/messages' && s.headers['x-api-key'] === 'test-key' && s.headers['anthropic-version'] === '2026-10-21' && s.headers['anthropic-beta'] === 'server-side-fallback-2026-07-01')
check('body', s.ask.model === 'claude-opus-5-6' && s.ask.output_config.effort === 'medium' && !s.ask.output_config.format && s.ask.fallbacks === 'default' && !('temperature' in s.ask) && !('thinking' in s.ask) && s.ask.system.includes('20 words'), JSON.stringify(s.ask))
check('the cost is counted', state('a') === 6001, state('a')) // 1000 in and 100 out: 0.6 cents
const PHOTO = path.join(root, 'editor/vscode/icon.png')
check('a photo becomes an object, at the second try', await ask('photo', { PHOTO }) === 'Lahore Tea 190.5 2 Milk true')
s = seen.at(-1)
const part = s.ask.messages[0].content[0]
check('the photo comes first', part.type === 'image' && part.source.media_type === 'image/jpeg' && Buffer.from(part.source.data, 'base64').subarray(0, 2).toString('hex') === 'ffd8')
const shape = s.ask.output_config.format.schema.properties.answer
check('the shape', shape.additionalProperties === false && shape.required.join() === 'shop,total,day,items' && shape.properties.day.anyOf[1].type === 'null')
check('choose', await ask('choose') === 'angry')
s = seen.at(-1)
check('another model', s.ask.model === 'claude-haiku-5-5' && !s.ask.fallbacks && s.ask.output_config.effort === 'low')
check('the text cannot end the data', s.ask.messages[0].content[0].text.split('</content>').length === 2)
check('busy', await ask('busy') === 'after waiting')
check('schema', await ask('schema') === 'second try')
check('wrong key', (await ask('wrong key')).includes('ANTHROPIC_API_KEY'))
check('no key', (await ask('x', { ANTHROPIC_API_KEY: '' })).includes('practice()'))
check('refuse', (await ask('refuse')).includes('does not want'))
check('cut off', (await ask('cut off')).includes('too long'))
const before = state('a')
check('nonsense', (await ask('nonsense')).includes('cannot be read') && state('a') === before)
check('nobody there', (await ask('x', { ANTHROPIC_BASE_URL: 'http://127.0.0.1:1' }, 'b')).includes('cannot be reached'))
check('expensive', await ask('expensive', {}, 'c') === 'dear' && state('c') === 904001, state('c'))
check('the limit', (await ask('x', {}, 'c')).includes('limit for today: 1'))
const count = seen.length, refused = Number(await ask('many', {}, 'd'))
check('20 at the same moment', refused > 0 && seen.length - count === 20 - refused && refused >= 10, `${refused} refused, ${seen.length - count} asked`)
const three = await Promise.all(['e', 'e', 'e'].map(f => ask('many', {}, f)))
check('3 programs together', three.reduce((a, b) => a + Number(b), 0) > 40, three.join())
fs.writeFileSync(path.join(place, 'c/ai-log/state'), 'broken')
check('a damaged file stops everything', (await ask('x', {}, 'c')).includes('damaged'))
const log = fs.readdirSync(path.join(place, 'a/ai-log')).find(f => f.endsWith('.jsonl')), lines = fs.readFileSync(path.join(place, 'a/ai-log', log), 'utf8').trim().split('\n').map(JSON.parse).filter(l => l.kind !== 'rules') // the first line is the version of the rules
check('the log', lines[0].name === 'write' && lines[0].step === 'done' && lines[0].inTokens === 1000 && lines[0].outTokens === 100 && Math.abs(lines[0].dollars - 0.006) < 1e-9 && !JSON.stringify(lines).includes('Ali'), JSON.stringify(lines[0]))
server.close()
fs.rmSync(place, { recursive: true, force: true })
console.log(`ai: ${good} passed, ${bad} failed`)
process.exit(bad ? 1 : 0)
