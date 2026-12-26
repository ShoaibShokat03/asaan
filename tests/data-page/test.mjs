// `asaan db`: starts the page for shop.an, and asks its server everything that the browser would ask. Opens no browser.
import fs from 'fs'; import path from 'path'; import http from 'http'; import { spawn, spawnSync } from 'child_process'; import { DatabaseSync } from 'node:sqlite'
const root = path.resolve(import.meta.dirname, '../..'), dir = path.join(root, 'build', 'data-page'), win = process.platform === 'win32'
const asaan = process.argv[2] || path.join(root, 'build', win ? 'asaan.exe' : 'asaan')
fs.rmSync(dir, { recursive: true, force: true }); fs.mkdirSync(dir, { recursive: true })
fs.copyFileSync(path.join(import.meta.dirname, 'shop.an'), path.join(dir, 'shop.an'))
fs.mkdirSync(path.join(dir, 'temp')) // the pages are ended hard, so their programs stay there
const env = { ...process.env, ASAAN_NO_BROWSER: '1', TEMP: path.join(dir, 'temp'), TMPDIR: path.join(dir, 'temp') }; delete env.DATABASE_URL
let bad = 0, good = 0
const say = text => { bad++; console.log('FAIL data-page:', text) }
const is = (what, got, wanted) => { const a = JSON.stringify(got), b = JSON.stringify(wanted); a === b ? good++ : say(`${what}\n  is     ${a}\n  must be ${b}`) }
const has = (what, got, word) => (typeof got === 'string' ? got : JSON.stringify(got)).includes(word) ? good++ : say(`${what} has no ${JSON.stringify(word)}: ${JSON.stringify(got).slice(0, 400)}`)

const open = (args, more = {}) => new Promise(done => {
  const p = spawn(asaan, ['db', ...args], { cwd: dir, env: { ...env, ...more } }); let out = ''
  p.stdout.on('data', d => { out += d; const m = out.match(/localhost:(\d+)\/#key=([\da-f]{32})[^]*Ctrl/); if (m) done({ p, out, port: +m[1], key: m[2] }) })
  p.stderr.on('data', d => out += d)
  p.on('exit', code => done({ code, out }))
})
const close = s => win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(s.p.pid)]) : s.p.kill()
const send = (s, url, body = '', more = {}) => new Promise(done => http.request({ host: '127.0.0.1', port: s.port, path: url, method: 'POST', agent: false, ...more, headers: { 'X-Asaan-Key': s.key, 'Content-Length': Buffer.byteLength(body), ...more.headers } }, r => {
  const parts = []; r.on('data', d => parts.push(d)); r.on('end', () => { const text = Buffer.concat(parts).toString('utf8'); let json; try { json = JSON.parse(text) } catch { } done({ status: r.statusCode, text, json, head: r.headers }) })
}).on('error', e => done({ status: String(e) })).end(body))
const words = o => new URLSearchParams(o).toString()

// ---------- Before the program has run ----------
let s = await open(['shop.an'])
if (!s.port) { say('it did not start: ' + s.out); process.exit(1) }
let got = await send(s, '/start')
is('no file is made', fs.existsSync(path.join(dir, 'app.db')), false)
has('a missing file', got.json.bases[0].problem.error, 'Start your program once')
close(s)
new DatabaseSync(path.join(dir, 'old.db')).exec("create table words (id integer primary key autoincrement, text text not null); insert into words (text) values ('one'), ('two')")
const ran = spawnSync(asaan, ['run', 'shop.an'], { cwd: dir, env, encoding: 'utf8' })
if (ran.status) say('the program: ' + ran.stderr + ran.stdout)
const file = new DatabaseSync(path.join(dir, 'app.db')), sql = (text, ...v) => file.prepare(text).all(...v)

s = await open(['shop.an'])
const ask = async (url, o) => (await send(s, url, words(o))).json
const products = (url, o = {}) => ask(url, { base: 'db', table: 'products', ...o }), users = (url, o = {}) => ask(url, { base: 'db', table: 'users', ...o })
const run = (text, o = {}) => ask('/sql', { base: 'db', sql: text, ...o })

// ---------- Who may ask ----------
is('no key', (await send(s, '/start', '', { headers: { 'X-Asaan-Key': '' } })).status, 403)
is('a wrong key', (await send(s, '/start', '', { headers: { 'X-Asaan-Key': '0'.repeat(32) } })).status, 403)
is('another name', (await send(s, '/start', '', { headers: { Host: 'example.com' } })).status, 403)
is('the page', (await send(s, '/', '', { method: 'GET' })).status, 200)
is('only GET and POST', (await send(s, '/', '', { method: 'PUT' })).status, 405)
is('no other files', (await send(s, '/app.db', '', { method: 'GET' })).status, 404)
has('strict rules for the page', (await send(s, '/', '', { method: 'GET' })).head['content-security-policy'], "default-src 'none'")
const net = (await import('net')).default, quiet = Array.from({ length: 60 }, () => net.connect(s.port, '127.0.0.1').on('error', () => { }))
is('others do not have to wait', (await send(s, '/start')).status, 200)
quiet.forEach(q => q.destroy())

// ---------- Looking ----------
got = (await send(s, '/start')).json
is('the databases', got.bases.map(b => [b.name, b.kind, b.edit, b.tables.map(t => [t.name, t.rows])]), [['db', 'SQLite', true, [['users', 2], ['products', 120]]], ['old', 'SQLite', true, [['words', 2]]]])
const columns = Object.fromEntries(got.bases[0].tables[1].columns.map(c => [c.name, c]))
is('a choice', [columns.color.kind, columns.color.choices, columns.color.usual], ['choice', ['red', 'green', 'deepBlue'], 'green'])
is('rules', [columns.name.unique, columns.name.max, columns.user_id.references, columns.created_at.now, columns.created_at.kind, columns.tags.kind, columns.stock.usual], [true, 40, 'users', true, 'time', 'json', '5'])
is('a table that needs a secret', got.bases[0].tables[0].needs, 'password_hash')
got = await products('/rows', { page: 3 })
is('the last page', [got.total, got.page, got.rows.length, got.rows[0][0]], [120, 3, 20, '101'])
is('one row', got.rows[1].slice(0, 11), ['102', 'Thing 102', '', '12.5', null, '5', true, null, 'green', '[]', '1'])
is('sorting', (await products('/rows', { sort: 'name', down: 1 })).rows[0][1], 'Thing 99')
is('searching', (await products('/rows', { search: 'tHING 11' })).total, 11)
is('% is only a letter', (await products('/rows', { search: '%' })).total, 0)
is('a link to a row', (await products('/rows', { by: 'user_id', is: 1 })).total, 60)
is('sorting by a wrong name', (await products('/rows', { sort: 'name; drop table users' })).rows[0][0], '1')
got = await users('/rows')
is('a secret is only `true`', got.rows, [['1', 'ali@example.com', true, true, 'Lahore'], ['2', 'sara@example.com', true, null, null]])
is('a secret is not searched', (await users('/rows', { search: 'hash-of' })).total, 0)
is('nor sorted', (await users('/rows', { sort: 'pin' })).rows[0][0], '1')
is('another database', (await ask('/rows', { base: 'old', table: 'words' })).rows, [['1', 'one'], ['2', 'two']])

// ---------- Changing ----------
got = await products('/save', { 'v.name': 'Tea; "x" ä', 'v.text': 'a\r\nb', 'v.price': '0.10', 'v.color': 'deepBlue', 'v.tags': '[ "a" , "b" ]', 'v.day': '2026-01-02T03:04:05Z', 'v.active': 'false', 'n.checked': 1, 'v.weight': '1.5' })
is('a new row', got, { id: '121' })
const { created_at, ...tea } = sql('select * from products where id = 121')[0]
is('its values', tea, { id: 121, name: 'Tea; "x" ä', text: 'a\r\nb', price: '0.1', weight: 1.5, stock: 5, active: 0, checked: null, color: 'deepBlue', tags: '["a","b"]', user_id: null, day: Date.UTC(2026, 0, 2, 3, 4, 5) })
is('the time of now', Math.abs(created_at - Date.now()) < 60000, true)
let row = await products('/row', { id: 121 })
is('reading it', row.row.slice(1, 4), ['Tea; "x" ä', 'a\r\nb', '0.1'])
got = await products('/save', { 'v.name': 'x'.repeat(41), 'v.price': 'abc', 'v.stock': '1.5', 'v.color': 'pink', 'v.tags': '[1]', 'v.day': 'today' })
is('all mistakes at once', Object.keys(got.fields), ['name', 'price', 'stock', 'color', 'tags', 'day'])
has('max', got.fields.name, 'at most 40'); has('choices', got.fields.color, 'one of the choices')
is('a missing value', Object.keys((await products('/save', { 'v.name': 'y' })).fields), ['price'])
is('null is not allowed', Object.keys((await products('/save', { 'n.name': 1, 'v.price': 1 })).fields), ['name'])
has('unique', (await products('/save', { 'v.name': 'Thing 7', 'v.price': 1 })).fields.name, '`id` 7 already')
has('references', (await products('/save', { 'v.name': 'z', 'v.price': 1, 'v.user_id': 99 })).fields.user_id, 'no row 99 in `users`')
got = await products('/save', { id: 121, sign: row.sign, 'v.stock': '9007199254740993' })
is('changing one field', [got, sql('select cast(stock as text) as s, name from products where id = 121')[0]], [{ id: '121' }, { s: '9007199254740993', name: 'Tea; "x" ä' }])
got = await products('/save', { id: 121, sign: row.sign, 'v.stock': 1 })
is('somebody else was faster', [got.changed, got.row[5]], [true, '9007199254740993'])
is('deleting an old row', (await products('/delete', { id: 121, sign: row.sign })).changed, true)
is('deleting', await products('/delete', { id: 121, sign: got.sign }), {})
is('it is gone', (await products('/delete', { id: 121, sign: got.sign })).gone, true)
row = await users('/row', { id: 1 })
is('a secret in one row', row.row[2], true)
has('rows that point to it', (await users('/delete', { id: 1, sign: row.sign })).error, '60 rows in `products` still point to this row')
has('a secret cannot be set', (await users('/save', { 'v.email': 'x@x', 'v.password_hash': 'mine' })).fields.password_hash, 'secret')
await users('/save', { id: 1, sign: row.sign, 'v.password_hash': 'mine', 'v.city': 'Multan' })
is('nor changed', sql('select password_hash, city from users where id = 1')[0], { password_hash: 'hash-of-ali', city: 'Multan' })
is('changing another database', (await ask('/save', { base: 'old', table: 'words', 'v.text': 'three' })).id, '3')

// ---------- SQL ----------
got = await run('select id, name from products order by id limit 2')
is('select', [got.columns, got.rows, got.total], [[{ name: 'id', kind: 'int' }, { name: 'name', kind: 'string' }], [['1', 'Thing 1'], ['2', 'Thing 2']], 2])
got = await run("update products set stock = 1 where id < 4")
is('it asks first', [got.ask, got.changed, sql('select stock from products where id = 1')[0].stock], [true, 3, 5])
got = await run("update products set stock = 1 where id < 4", { save: 1 })
is('then it saves', [got.saved, got.changed, sql('select stock from products where id = 1')[0].stock], [true, 3, 1])
got = await run('/* x */ with a as (select 1) delete from products where id = 5')
is('a hidden delete', [got.ask, got.changed, sql('select count(*) as n from products')[0].n], [true, 1, 120])
for (const text of ['drop table users', 'alter table users add x int', 'create table x (id int)']) has(text, (await run(text)).error, 'classes of your program')
for (const text of ['pragma query_only = off', 'attach \'x.db\' as x', 'begin', 'commit', 'vacuum']) has(text, (await run(text)).error, 'select, insert, update and delete')
has('two commands', (await run('select 1; delete from users')).error, 'Only one command')
has('nothing', (await run(' -- hello')).error, 'Write a command first')
has('a mistake', (await run('select * from nowhere')).error, 'nowhere')
got = await run('select * from users')
is('secret columns', got.rows[0], ['1', 'ali@example.com', { secret: true }, { secret: true }, 'Multan'])
for (const text of ['select password_hash from users', 'select "PASSWORD_HASH" as x from users', 'select length(pin) from users', "update users set password_hash = 'x'", 'delete from users where pin = 7777']) has(text, (await run(text)).error, 'is secret')
for (const text of ['with t(a, b, c, d, e) as (select * from users) select * from t', 'select 1, 2, 3, 4, 5 union select * from users']) {
  got = (await send(s, '/sql', words({ base: 'db', sql: text }))).text
  is(text, [/hash-of|7777/.test(got), got.includes('"secret":true')], [false, true])
}
is('still the same rows', sql('select count(*) as n from users')[0].n, 2)
is('writing works after reading', (await run('update products set stock = 2 where id = 1', { save: 1 })).saved, true)
is('many rows', await run('with recursive t(n) as (select 1 union all select n + 1 from t where n < 3000) select n from t').then(r => [r.rows.length, r.total]), [500, 3000])

// ---------- CSV ----------
const csv = async (o = {}) => (await send(s, '/export', words({ base: 'db', table: 'products', ...o })))
const load = async (text, save, table = 'products') => (await send(s, '/import?' + words({ base: 'db', table, ...(save ? { save: 1 } : {}) }), text)).json
const hard = { 'v.price': '1234.5', 'v.weight': '0.25' }
for (const [i, text] of ['=1+1', "'=1", "it's", 'a,b;c', '"quoted"', 'two\nlines', ' spaces ', '', 'اردو ä €', '-5', '\t', '@x', "''"].entries()) await products('/save', { ...hard, 'v.name': 'Hard ' + i, 'v.text': text })
for (const between of [',', ';']) {
  const before = sql('select * from products order by id'), made = await csv({ between })
  is('a CSV file', [made.head['content-type'].split(';')[0], made.text.charCodeAt(0)], ['text/csv', 0xFEFF])
  has('a formula is stopped', made.text, `${between}'=1+1${between}`)
  has('numbers for this Excel', made.text, between === ';' ? ';1234,5;0,25;' : ',1234.5,0.25,')
  is('the same file changes nothing', await load(made.text), { ask: true, added: 0, changed: 0, same: 133 })
  await run("update products set text = 'other', price = 1, tags = '[\"q\"]', user_id = null, day = 5", { save: 1 })
  got = await load(made.text, true)
  is('import puts everything back', [got.saved, got.changed, JSON.stringify(sql('select * from products order by id')) === JSON.stringify(before)], [true, 133, true])
}
is('only what was searched', (await csv({ search: 'hard 1' })).text.trim().split('\r\n').length, 5)
got = await send(s, '/export', words({ base: 'db', table: 'users' }))
is('no secrets in a CSV file', got.text.slice(1).split('\r\n')[0], 'id,email,city')
is('a new row', [await load('name,price\r\nNew 1,3\r\nNew 2,4\r\n\r\n'), sql("select count(*) as n from products where name like 'New%'")[0].n], [{ ask: true, added: 2, changed: 0, same: 0 }, 0])
is('and saved', [(await load('Name;Price;id;active\nNew 1;3,75;;WAHR\nThing one;1;1;0\n', true)), sql("select price, active from products where name = 'New 1'")[0], sql('select name, active from products where id = 1')[0]], [{ saved: true, added: 1, changed: 1, same: 0 }, { price: '3.75', active: 1 }, { name: 'Thing one', active: 0 }])
const before = sql('select count(*) as n from products')[0].n
got = await load('name,price,stock\nOk,1,1\nBad,abc,x\n"two\nlines",1\n', true)
is('every wrong line', [got.mistakes.map(m => m.match(/^Line \d+/)[0]), sql('select count(*) as n from products')[0].n], [['Line 3', 'Line 3', 'Line 4'], before])
has('twice in one file', (await load('name,price\nTwin,1\nTwin,2\n', true)).mistakes[0], 'Line 3')
has('used already', (await load('name,price\nFine,1\nThing 9,2\n', true)).mistakes[0], 'Line 3: `name` must be unique, and the row with `id` 9')
is('all or nothing', sql('select count(*) as n from products')[0].n, before)
has('a wrong id', (await load('id,price\n999,1\n')).mistakes[0], 'no row with `id` 999')
has('a wrong column', (await load('nme,price\nx,1\n')).mistakes[0], 'no column `nme`')
has('a secret column', (await load('email,pin\nx,1\n', false, 'users')).mistakes[0], 'is secret')
has('a needed secret', (await load('email\nx@x\n', false, 'users')).mistakes[0], 'only your program')
has('an open quote', (await load('name,price\n"x,1\n')).mistakes[0], 'not closed')
has('an empty file', (await load('')).mistakes[0], 'empty'); has('no rows', (await load('name,price\n')).mistakes[0], 'no rows')
const start = Date.now(); got = await load('name,price\n' + Array.from({ length: 20000 }, (_, i) => `Many ${i},1`).join('\n'), true)
is('20000 rows', got.added, 20000); const took = Date.now() - start
is('and out again', (await csv()).text.split('\r\n').length, sql('select count(*) as n from products')[0].n + 2)

// ---------- The program writes at the same time ----------
file.exec('begin immediate'); setTimeout(() => file.exec('commit'), 700)
is('it waits for a moment', (await ask('/save', { base: 'db', table: 'users', id: 2, sign: (await users('/row', { id: 2 })).sign, 'v.city': 'Quetta' })).id, '2')
const second = await open(['shop.an'])
is('two pages have two ports and two keys', [second.port === s.port, second.key === s.key], [false, false])
close(second); close(s)

// ---------- A database on another computer ----------
const site = path.join(dir, 'far.an')
fs.writeFileSync(site, 'class Note {\n  id: int\n  text: string\n}\ntable notes of Note { id: auto }\nlet far = Database("mysql", host: "db.example.test", user: "u", password: env("FAR_PASSWORD"), name: "shop")\nprint("x")\n')
for (const edit of [false, true]) {
  s = await open(edit ? ['far.an', '--edit'] : ['far.an'], { DATABASE_URL: 'postgres://u@db.example.test/shop', DATABASE_PASSWORD: 'geheim', FAR_PASSWORD: 'geheim' })
  if (!s.port) { say('far.an: ' + s.out); continue }
  has('it says so', s.out, edit ? 'CHANGES GO TO THAT DATABASE' : 'only for reading')
  got = await send(s, '/start')
  is('reading only', got.json.bases.map(b => [b.near, b.edit]), [[false, edit], [false, edit]])
  is('never the password', got.text.includes('geheim'), false)
  const answers = [await ask('/save', { base: 'db', table: 'notes', 'v.text': 'x' }), await ask('/delete', { base: 'db', table: 'notes', id: 1, sign: 'x' }), await ask('/sql', { base: 'far', sql: 'delete from x' }), (await send(s, '/import?base=db&table=notes&save=1', 'text\nx\n')).json]
  is('no change is tried', answers.map(a => /--edit/.test(a.error)), Array(4).fill(!edit))
  close(s)
}

// ---------- In memory, and a class that is newer than its table ----------
s = await open(['shop.an'], { DATABASE_URL: 'sqlite::memory:' })
has('in memory', (await send(s, '/start')).json.bases[0].problem.error, 'only in the memory of your program')
close(s)
fs.writeFileSync(path.join(dir, 'newer.an'), fs.readFileSync(path.join(dir, 'shop.an'), 'utf8').replace('  city: string?', '  city: string?\n  age: int = 1').replace('table words of Word in old', 'class Fresh { id: int }\ntable fresh of Fresh { id: auto }\ntable words of Word in old'))
s = await open(['newer.an'])
if (!s.port) say('newer.an: ' + s.out)
else {
  for (const table of ['users', 'fresh']) has(table, (await ask('/rows', { base: 'db', table })).error, 'does not fit its class yet')
  is('the page changes no table', sql("select count(*) as n from sqlite_master where name = 'fresh'")[0].n, 0)
  close(s)
}

// ---------- Never in a finished program ----------
fs.writeFileSync(path.join(dir, 'none.an'), 'print("x")\n')
has('no database', (await open(['none.an'])).out, 'has no database')
const built = spawnSync(asaan, ['build', 'shop.an', '-o', 'shop'], { cwd: dir, env, encoding: 'utf8' })
const program = fs.readFileSync(path.join(dir, win ? 'shop.exe' : 'shop'), 'latin1')
is('it is not in a finished program', [built.status, /X-Asaan-Key|page\.js|Export CSV/.test(program)], [0, false])
console.log(`data-page: ${good} good, ${bad} bad (20000 rows from CSV in ${took} ms)`)
process.exit(bad ? 1 : 0)
