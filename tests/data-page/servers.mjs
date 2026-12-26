// The database page on a real server. Used by tests/servers/test.mjs, which starts the server.
import fs from 'fs'; import path from 'path'; import { spawn, spawnSync } from 'child_process'
export async function pageOnServer({ check, asaan, work, env, kind, sql, stopServer, startServer }) {
  const pg = kind === 'postgres', words = o => new URLSearchParams(o).toString(), dir = path.join(work, 'page')
  fs.mkdirSync(path.join(dir, 'temp'), { recursive: true })
  const all = { ...process.env, ...env, ASAAN_NO_BROWSER: '1', TEMP: path.join(dir, 'temp') }
  const is = (name, got, wanted) => check('page: ' + name, JSON.stringify(got) === JSON.stringify(wanted), `is      ${JSON.stringify(got)}\n   must be ${JSON.stringify(wanted)}`)
  const has = (name, got, word) => check('page: ' + name, String(typeof got === 'string' ? got : JSON.stringify(got)).includes(word), `${JSON.stringify(got)?.slice(0, 900)}\n   has no ${word}`)
  fs.writeFileSync(path.join(dir, 'shop.an'), fs.readFileSync(path.join(import.meta.dirname, 'shop.an'), 'utf8').replace('Database("sqlite:old.db")', 'Database(env("OLD_PAGE"))'))
  const auto = pg ? 'bigserial primary key' : 'bigint auto_increment primary key'
  let r = sql(`${pg ? '\\c page_old' : 'use page_old;'}\ncreate table words (id ${auto}, text varchar(100) not null); insert into words (text) values ('one'), ('two');`)
  check('page: an old table', r.code === 0, r.text)
  const open = () => new Promise(done => {
    const p = spawn(asaan, ['db', 'shop.an'], { cwd: dir, env: all, windowsHide: true }); let out = ''
    p.stdout.on('data', d => { out += d; const m = out.match(/localhost:(\d+)\/#key=([\da-f]{32})[^]*Ctrl/); if (m) done({ p, out, port: m[1], key: m[2] }) })
    p.stderr.on('data', d => out += d); p.on('exit', () => done({ out }))
  })
  const s = await open(); if (!s.port) return check('page: it starts', false, s.out)
  const send = async (url, o, body) => (await fetch(`http://localhost:${s.port}${url}`, { method: 'POST', headers: { 'X-Asaan-Key': s.key }, body: body ?? words(o ?? {}) })).text()
  const ask = async (url, o, body) => JSON.parse(await send(url, o, body))
  const products = (url, o) => ask(url, { base: 'db', table: 'products', ...o }), users = (url, o) => ask(url, { base: 'db', table: 'users', ...o }), run = (text, o) => ask('/sql', { base: 'db', sql: text, ...o })
  const number = async text => Number((await run(text)).rows[0][0])
  try {
    has('before the program has run', (await products('/rows')).error, 'does not fit its class yet')
    r = spawnSync(asaan, ['run', 'shop.an'], { cwd: dir, env: all, encoding: 'utf8', windowsHide: true }); check('page: the program', r.status === 0, r.stderr + r.stdout)
    let got = await ask('/start')
    is('databases and tables', got.bases.map(b => [b.name, b.kind, b.place, b.near, b.edit, b.tables.map(t => [t.name, t.rows])]), [['db', pg ? 'PostgreSQL' : 'MySQL', 'page', true, true, [['users', 2], ['products', 120]]], ['old', pg ? 'PostgreSQL' : 'MySQL', 'page_old', true, true, [['words', 2]]]])
    got = await products('/rows', { page: 3 }); is('the last page', [got.total, got.page, got.rows.length, got.rows[1].slice(0, 11)], [120, 3, 20, ['102', 'Thing 102', '', '12.5', null, '5', true, null, 'green', '[]', '1']])
    is('searching', [(await products('/rows', { search: 'tHING 11' })).total, (await products('/rows', { search: '%' })).total, (await products('/rows', { search: '12.5' })).total, (await products('/rows', { search: "'" })).total, (await products('/rows', { search: '\\' })).total], [11, 0, 120, 0, 0])
    is('a link to a row', (await products('/rows', { by: 'user_id', is: 1 })).total, 60)
    is('sorting', (await products('/rows', { sort: 'name', down: 1 })).rows[0][1], 'Thing 99')
    is('secrets are dots', (await users('/rows')).rows, [['1', 'ali@example.com', true, true, 'Lahore'], ['2', 'sara@example.com', true, null, null]])
    is('another database', (await ask('/rows', { base: 'old', table: 'words' })).rows, [['1', 'one'], ['2', 'two']])

    const values = { 'v.name': 'Tea; "x" ä €', 'v.text': 'a\r\nb\\c\'d 😀', 'v.price': '1234567.123456', 'v.color': 'deepBlue', 'v.tags': '["a","b"]', 'v.day': '2026-01-02T03:04:05.678Z', 'v.active': 'false', 'v.checked': 'true', 'v.weight': '0.1', 'v.stock': '9007199254740993' }
    got = await products('/save', values); is('a new row', got.id, '121')
    let row = await products('/row', { id: 121 })
    is('every value comes back', row.row.slice(0, 12), ['121', 'Tea; "x" ä €', 'a\r\nb\\c\'d 😀', '1234567.123456', '0.1', '9007199254740993', false, true, 'deepBlue', '["a","b"]', null, '2026-01-02T03:04:05.678Z'])
    is('searching with ä', (await products('/rows', { search: 'TEA; "X" ' })).total, 1)
    has('unique', (await products('/save', { 'v.name': 'Thing 7', 'v.price': 1 })).fields?.name, '`id` 7 already')
    has('references', (await products('/save', { 'v.name': 'z', 'v.price': 1, 'v.user_id': 99 })).fields?.user_id, 'no row 99 in `users`')
    is('changing one field', await products('/save', { id: 121, sign: row.sign, 'v.price': '2.50', 'n.checked': 1 }), { id: '121' })
    got = await products('/save', { id: 121, sign: row.sign, 'v.stock': 1 }); is('somebody else was faster', [got.changed, got.row[3], got.row[7]], [true, '2.5', null])
    is('deleting', [await products('/delete', { id: 121, sign: got.sign }), (await products('/delete', { id: 121, sign: got.sign })).gone], [{}, true])
    has('rows that point to it', (await users('/delete', { id: 1, sign: (await users('/row', { id: 1 })).sign })).error, '60 rows in `products` still point')
    is('changing another database', (await ask('/save', { base: 'old', table: 'words', 'v.text': 'three' })).id, '3')

    is('select', (await run('select id, name, price, active from products order by id limit 1')).rows[0].slice(0, 3), ['1', 'Thing 1', '12.5'])
    got = await run('update products set stock = 1 where id < 4'); is('it asks first', [got.ask, got.changed, await number('select stock from products where id = 1')], [true, 3, 5])
    got = await run('update products set stock = 1 where id < 4', { save: 1 }); is('then it saves', [got.saved, got.changed, await number('select stock from products where id = 1')], [true, 3, 1])
    got = await run('delete from products where id = 2'); is('a delete is undone', [got.changed, await number('select count(*) from products')], [1, 120])
    for (const text of ['drop table users', 'truncate table users', 'alter table users add x int']) has(text, (await run(text)).error, 'classes of your program')
    for (const text of ['set autocommit = 1', 'begin', 'commit', pg ? "copy users to 'x'" : "select * from words into outfile 'x'"]) has(text, (await run(text)).error, 'select, insert, update and delete')
    if (pg) {
      check('page: a select that writes is refused', !!(await run("select setval('products_id_seq', 1)")).error)
      is('it wrote nothing', Number((await products('/save', { 'v.name': 'After setval', 'v.price': 1 })).id) > 120, true)
      got = await run("with gone as (delete from products where id = 3 returning id) select * from gone"); is('a delete inside with', [got.ask, await number('select count(*) from products where id = 3')], [true, 1])
      got = await run('explain analyze delete from products where id = 3'); is('explain analyze', [got.ask, await number('select count(*) from products where id = 3')], [true, 1])
    } else await products('/save', { 'v.name': 'After setval', 'v.price': 1 })
    for (const text of ['select * from users', 'with t as (select * from users) select * from t', "select 1, 'a', 'b', 'c', 'd' union all select * from users", ...(pg ? ['select u from users u', 'select to_json(u) from users u', 'select * from users as t(a, b, c, d, e)', 'select array_agg(u) from users u'] : [])]) {
      const answer = await send('/sql', { base: 'db', sql: text }); is(text, [/hash-of|7777/.test(answer), answer.includes('"secret":true')], [false, true])
    }
    has('a secret by name', (await run('select password_hash from users')).error, 'is secret')
    has('a mistake', JSON.stringify(await run('select * from nowhere')), '"error"')
    is('it works after a mistake', await number('select 1'), 1)
    is('show and explain', [!(await run(pg ? 'show server_version' : 'show tables')).error, !(await run('explain select * from products')).error], [true, true])

    for (const [i, text] of ['=1+1', "it's", 'a,b;c', '"quoted"', 'two\nlines', ' spaces ', '', 'اردو ä €', '\\', '😀'].entries()) await products('/save', { 'v.name': 'Hard ' + i, 'v.price': '1234.5', 'v.weight': '0.25', 'v.text': text, 'v.day': '2026-01-02T03:04:05.678Z' })
    const file = await send('/export', { base: 'db', table: 'products', between: ';' })
    is('the same file changes nothing', await ask('/import?base=db&table=products', null, file), { ask: true, added: 0, changed: 0, same: 131 })
    await run("update products set text = 'other', price = 1, user_id = null, day = null", { save: 1 })
    got = await ask('/import?base=db&table=products&save=1', null, file); is('import puts everything back', [got.saved, got.changed, await send('/export', { base: 'db', table: 'products', between: ';' }) === file], [true, 131, true])
    got = await ask('/import?base=db&table=products&save=1', null, 'name,price\nFine,1\nThing 9,2\n'); has('a double name in a file', got.mistakes?.[0], 'Line 3: `name` must be unique')
    is('all or nothing', await number('select count(*) from products'), 131)
    const start = Date.now(); got = await ask('/import?base=db&table=products&save=1', null, 'name,price\n' + Array.from({ length: 5000 }, (_, i) => `Many ${i},1`).join('\n')); is('5000 rows from a file', got.added, 5000); console.log(`     5000 rows in ${Date.now() - start} ms`)

    await stopServer()
    got = await ask('/start'); check('page: the server is down', got.bases.every(b => b.problem) && !JSON.stringify(got).includes(env.DATABASE_PASSWORD), got.bases.map(b => b.problem))
    has('rows when it is down', JSON.stringify(await products('/rows')), '"error"')
    check('page: the server starts again', await startServer())
    is('the page works again by itself', [(await products('/rows')).total, (await products('/save', { 'v.name': 'Back', 'v.price': 1 })).id !== undefined], [5131, true])
  } finally { spawnSync('taskkill', ['/T', '/F', '/PID', String(s.p.pid)]) }
}
