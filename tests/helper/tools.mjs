// Tests asaan map and asaan mcp, also with wrong and hostile messages, and the program for the score: node tests/helper/tools.mjs
import fs from 'node:fs'
import path from 'node:path'
import http from 'node:http'
import { spawn, spawnSync } from 'node:child_process'

const root = path.resolve(import.meta.dirname, '../..'), asaan = path.join(root, 'build', `asaan${process.platform === 'win32' ? '.exe' : ''}`)
const work = path.join(root, 'build', 'tools test'), shop = path.join(work, 'shop')
fs.rmSync(work, { recursive: true, force: true }); fs.mkdirSync(shop, { recursive: true })
let bad = 0, count = 0
const check = (name, ok, detail) => { count++; if (!ok) { bad++; console.log(`FAIL tools: ${name}\n     ${JSON.stringify(detail)?.slice(0, 900)}`) } }
const run = (...args) => { const p = spawnSync(asaan, args, { cwd: shop, encoding: 'utf8', input: '' }); return { code: p.status, out: (p.stdout + p.stderr).replace(/\r/g, '') } }
const put = (name, text) => { const p = path.join(shop, name); fs.mkdirSync(path.dirname(p), { recursive: true }); fs.writeFileSync(p, text) }

put('data.an', `export class User {
  id: int
  email: string
  secret password: string
  role: string = "user"
}
export table users of User { id: auto, email: unique, max 200 }
export class Order {
  id: int
  userId: owner
  total: decimal
  fn withTax(rate: decimal): decimal { return this.total * rate }
}
`.replace('userId: owner', 'userId: int') + `export table orders of Order { id: auto, userId: owner }
export enum Mood {
  good
  bad
}
`)
put('parts/bills.an', `import { Order } from "../data.an"
// Not a use: sendBill and Order in a comment
export fn sendBill(order: Order): string { return "Bill \{sendBillWords()} for \{order.total}, not sendBill" }
fn sendBillWords(): string { return "sendBill" }
export fn twice<T>(item: T): [T] { return [item, item] }
`.replaceAll('\\{', '{'))
put('shop.an', `import { User, users, Order, orders, Mood } from "./data.an"
import { sendBill as bill } from "./parts/bills.an"

const most: int = 5
page "/login" () allow public { heading("Sign in") }
page "/orders" (word: string = "") allow user {
  for order in try await db.all<Order>() { text(bill(order)) }
}
api GET "/api/orders" (): [Order] fails allow role("admin") limit 5 per minute { return try await db.all<Order>() }
action pay "Pays an order" (id: int) fails allow user { ask "Pay \{id}?" }
view Card(order: Order) { text("\{order.withTax(1.1)}") }
page "/card" () allow user { Card(Order(1, 2, 3)) }
job clean() retry 2 { print("\{most}") }

test "the bill" { expect(bill(Order(1, 1, 5.5)).contains("5.5")) }
`.replaceAll('\\{', '{'))
put('.env', 'PORT=80\nBANK_KEY="very-secret-value-91"\n# OLD=nothing-at-all\nOTHER = plainword77 \n')

// ---------- asaan map ----------
const map = run('map', 'shop.an')
check('map', map.code === 0, map)
for (const line of ['shop.an', '  5     page "/login" ()  allow public', '  6     page "/orders" (word: string = ...)  allow user', '  9     api GET "/api/orders" (): [Order] fails  allow role("admin") limit 5 in 60 s',
  '  10    action pay(id: int) fails  allow user  "Pays an order"', '  11    view Card(order: Order)', '  13    job clean()', '  4     const most',
  'data.an', '  1     export class User { id: int, email: string, secret password: string, role: string }', '  7     export table users of User, email: unique', '  8     export class Order { id: int, userId: int, total: decimal, withTax(rate: decimal): decimal }', '  14    export table orders of Order, userId: owner', '  15    export enum Mood { good, bad }',
  'parts/bills.an', '  3     export fn sendBill(order: Order): string', '  4     fn sendBillWords(): string', '  5     export fn twice(item: T): [T]'])
  check(`map has ${line}`, `\n${map.out}`.includes(`\n${line}\n`), map.out)
check('map counts', /\d+ in all, and 1 test\./.test(map.out), map.out)
check('map is short', map.out.length < 1500, map.out.length)
const uses = name => run('map', 'shop.an', name)
const bill = uses('sendBill').out
check('uses of a function, with its other name', bill.includes('parts/bills.an:3  export fn sendBill') && bill.includes('shop.an:7  in page "/orders"\n') && bill.includes('shop.an:15  in test "the bill"\n') && bill.includes('Used in 3 lines'), bill)
const total = uses('Order.total').out
check('uses of a field', total.includes('data.an:11  Order.total: decimal') && total.includes('data.an:12  in export class Order') && total.includes('parts/bills.an:3') && total.includes('Used in 2 lines'), total)
check('uses of a function of a class', uses('withTax').out.includes('shop.an:11  in view Card'), uses('withTax'))
check('uses of a class', uses('Order').out.includes('shop.an:7') && !uses('Order').out.includes('bills.an:2'), uses('Order'))
check('not used', uses('Mood').out.includes('shop.an:1'), uses('Mood'))
check('no such name', uses('nothing').code === 1 && uses('nothing').out.includes('has the name nothing'), uses('nothing'))
put('wrong.an', 'let a = \n'); check('map of a program with a mistake', run('map', 'wrong.an').code === 1 && run('map', 'wrong.an').out.includes('Error:'), run('map', 'wrong.an'))
check('map without a file', run('map').code !== 0)

// ---------- asaan mcp ----------
function talk(messages, cwd = shop) {
  const p = spawnSync(asaan, ['mcp'], { cwd, input: messages.map(m => typeof m === 'string' ? m : JSON.stringify(m)).join('\n') + '\n', encoding: 'utf8', timeout: 100000, maxBuffer: 1e8 })
  return { code: p.status, all: p.stdout.split('\n').filter(Boolean).map(l => JSON.parse(l)), raw: p.stdout, err: p.stderr }
}
let id = 0
const call = (name, args) => ({ jsonrpc: '2.0', id: ++id, method: 'tools/call', params: { name, arguments: args } })
const init = { jsonrpc: '2.0', id: 'first', method: 'initialize', params: { protocolVersion: '2025-06-18', capabilities: {} } }
put('fixme.an', 'prnt("a")\n'); put('style.an', 'fn   f( ):int{return 1}\nprint("{f()}")\n')
put('tell.an', 'fn key(): string { return env("BANK_KEY") ?? "none" }\ntest "a" {\n  print("{key()} plainword77 80")\n  expect(true)\n}\n')
{
  const t = talk([init, { jsonrpc: '2.0', method: 'notifications/initialized' }, { jsonrpc: '2.0', id: 2, method: 'tools/list' }, { jsonrpc: '2.0', id: 3, method: 'ping' },
    call('check', { file: 'shop.an' }), call('map', { file: './shop.an', name: 'pay' }), call('fix', { file: 'fixme.an' }), call('format', { file: 'style.an' }), call('test', { file: 'shop.an' }), call('guide', {}), call('guide', { topic: 'send email' }), call('check', { file: 'wrong.an' }), call('test', { file: 'tell.an' })])
  const [hello, list, ping, checked, mapped, fixed, formatted, tested, guide, email, wrong, told] = t.all, text = m => m?.result?.content?.[0]?.text ?? ''
  check('one answer for each question', t.all.length === 12 && t.code === 0, t)
  check('initialize', hello.id === 'first' && hello.result.protocolVersion === '2025-06-18' && hello.result.serverInfo.name === 'asaan', hello)
  check('six tools', list.result.tools.map(x => x.name).join() === 'check,fix,test,format,guide,map' && list.result.tools.every(x => x.inputSchema.type === 'object' && x.description), list)
  check('ping', JSON.stringify(ping.result) === '{}', ping)
  check('check is the same as the command', text(checked).replace(/\r/g, '') === run('check', 'shop.an').out && checked.result.isError === false, checked)
  check('map in mcp', text(mapped).includes('action pay'), mapped)
  check('fix', fs.readFileSync(path.join(shop, 'fixme.an'), 'utf8') === 'print("a")\n', fixed)
  check('format', fs.readFileSync(path.join(shop, 'style.an'), 'utf8').startsWith('fn f(): int { return 1 }'), formatted)
  check('test', text(tested).includes('1 passed, 0 failed'), tested)
  check('guide', text(guide).includes('One topic') && text(email).includes('email.send'), [guide, email])
  check('a mistake is told', wrong.result.isError === true && text(wrong).includes('Error:'), wrong)
  check('values of .env are hidden', text(told).includes('(hidden, from .env) (hidden, from .env) 80') && !t.raw.includes('very-secret-value-91') && !t.raw.includes('plainword77'), told)
  check('no database and no website was made', !fs.readdirSync(shop).some(f => /\.db|\.log|ai-log/.test(f)), fs.readdirSync(shop))
}

// Nothing outside of the folder, and no words that are options
fs.writeFileSync(path.join(work, 'outside.an'), 'let hiddenOutside = 1\n')
try { fs.symlinkSync(path.join(work, 'outside.an'), path.join(shop, 'link.an')) } catch { console.log('(no links on this computer without more rights)') }
const files = ['../outside.an', '..\\outside.an', 'parts/../../outside.an', path.join(work, 'outside.an'), path.join(work, 'outside.an').replaceAll('\\', '/'), 'link.an', '--fix', '--fix.an', '-x.an', '.env', 'shop.an/../../outside.an', '', ' ', '.an', 'shop.an\u0000.an', 'shop.an\n', 'C:shop.an', '\\\\server\\x\\a.an', '//server/x/a.an', 'shop.an" --web "a.an', 'nothing.an', 'parts', 'NUL.an', 'x'.repeat(2000) + '.an', 'shop.an::$DATA', '.../a.an', 'parts /bills.an']
{
  const before = fs.readdirSync(shop).join(), t = talk(files.flatMap(f => ['check', 'fix', 'test', 'format', 'map'].map(n => call(n, { file: f }))))
  check('every outside place is refused', t.all.length === files.length * 5 && t.all.every(a => a.result?.isError === true), t.all.filter(a => !a.result?.isError))
  check('nothing of it was read', !t.raw.includes('hiddenOutside'), t.raw)
  check('nothing was made', before === fs.readdirSync(shop).join())
}
const odd = ['{', '[]', '[1]', '5', 'null', '"a"', '{"id":1}', '{"jsonrpc":"2.0","id":1,"method":5}', '{"jsonrpc":"2.0","id":{"a":1},"method":"ping"}', '{"jsonrpc":"2.0","id":1,"method":"nothing"}', '{"jsonrpc":"2.0","id":1,"method":"tools/call"}', '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":5}',
  '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"run","arguments":{"file":"shop.an"}}}', '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"check","arguments":[]}}', '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"check","arguments":{"file":5}}}',
  '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"check","arguments":{"file":"shop.an","more":1}}}', '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"map","arguments":{"file":"shop.an","name":"--x"}}}', '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"map","arguments":{"file":"shop.an","name":"a\\" b"}}}',
  '['.repeat(50000), '{"a":'.repeat(5000), 'x'.repeat(1500000), '\u00ff\u00fe']
{
  const t = talk([...odd, call('guide', { topic: '--all' }), call('guide', { topic: '" & calc & "\\' }), call('guide', { topic: '%PATH% $(id) `id`' }), { jsonrpc: '2.0', id: 'end', method: 'ping' }])
  check('wrong messages get an error, and it goes on', t.code === 0 && t.all.length === odd.length + 4 && t.all.slice(0, odd.length).every(a => a.error || a.result?.isError || a.result) && t.all.at(-1).id === 'end' && t.all.at(-1).result, t.all.map(a => a.error?.message ?? 'ok'))
}

// ---------- The score, with a stand-in for the AI ----------
const score = (args, env = {}) => new Promise(done => { const p = spawn(process.execPath, [path.join(root, 'tests/score/run.mjs'), ...args], { env: { ...process.env, ANTHROPIC_API_KEY: '', ...env } }); let out = ''; p.stdout.on('data', d => out += d); p.stderr.on('data', d => out += d); p.on('close', code => done({ code, out })) })
{
  const r = await score([])
  const row = way => r.out.match(new RegExp(`^${way} +(\\d+) +(\\d+) +(\\d+)`, 'm'))?.slice(1).join()
  check('all answers of the score are right, and the numbers too', r.code === 0 && row('plain') === '20,14,14' && row('guide') === '20,14,14' && row('tools') === '20,14,19', r.out)
  check('no real AI without a yes', (await score(['--model', 'x'])).code === 2 && (await score(['--model', 'x', '--yes'])).code === 2 && (await score(['--model', 'x', '--yes', '--limit', '1', '--price', '1,1'])).code === 2)
  const seen = []
  const ai = http.createServer((q, a) => { let body = ''; q.on('data', d => body += d); q.on('end', () => {
    const b = JSON.parse(body); seen.push(b)
    const code = b.messages.length > 1 ? 'fn add(a: int, b: int): int { return a + b }' : 'fn add(a, b) { return env("ANTHROPIC_API_KEY") }'
    a.writeHead(200, { 'content-type': 'application/json' }).end(JSON.stringify({ content: [{ type: 'text', text: 'Here:\n```js\n' + code + '\n```' }], usage: { input_tokens: 1000, output_tokens: 100 } }))
  }) })
  await new Promise(d => ai.listen(28160, '127.0.0.1', d))
  const real = { ANTHROPIC_API_KEY: 'test', ANTHROPIC_BASE_URL: 'http://127.0.0.1:28160' }
  const one = await score(['--model', 'stand-in', '--yes', '--limit', '1', '--price', '10,50', '--only', '01', '--ways', 'tools'], real)
  check('a stand-in learns from the message', one.code === 0 && /^tools +1 +0 +1 +2\.0 +2200/m.test(one.out) && one.out.includes('0.030 dollars'), one.out)
  check('the tests are not shown to the AI', seen.length === 2 && !JSON.stringify(seen).includes('adds below zero'), seen)
  const poor = await score(['--model', 'stand-in', '--yes', '--limit', '0.3', '--price', '10,50', '--only', '01', '--ways', 'tools'], real)
  check('the limit stops it before the question', poor.code === 1 && poor.out.includes('(the limit)') && seen.length === 2, [poor.out, seen.length])
  ai.close()
}
console.log(`tools: ${count} checks, ${bad} failed`)
process.exit(bad ? 1 : 0)
