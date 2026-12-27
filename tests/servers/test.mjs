// Tests the databases on a real MySQL, MariaDB or PostgreSQL server. It starts the server itself, from a folder, and only for this PC.
//   node tests/servers/test.mjs mysql build/servers/mysql       (or: mariadb, postgres). Add `login` for the long test of logins too, or `page` for only the page of `asaan db`, or `store` for only the last part.
// The folder is the unpacked ZIP file of the maker. build\asaan.exe and build\db\live.exe (tests\db\run.ps1) must be there.
import { spawn, spawnSync } from 'child_process'; import fs from 'fs'; import path from 'path'; import { pageOnServer } from '../data-page/servers.mjs'
const [kind, folder, more] = process.argv.slice(2), root = path.resolve(import.meta.dirname, '..', '..'); process.chdir(root)
if (!['mysql', 'mariadb', 'postgres'].includes(kind) || !fs.existsSync(folder ?? '')) { console.log('Use it like: node tests/servers/test.mjs mysql folder-of-the-server'); process.exit(2) }
const bin = path.resolve(folder, 'bin'), work = path.resolve('build', `server-${kind}`), data = path.join(work, 'data'), pg = kind === 'postgres', maria = kind === 'mariadb'
const port = 21000 + Math.floor(Math.random() * 15000), pw = 'asaan-test-only', asaan = path.resolve('build/asaan.exe'), scheme = pg ? 'postgres' : 'mysql'
fs.rmSync(work, { recursive: true, force: true }); fs.mkdirSync(work, { recursive: true })
let bad = 0, count = 0, server
const sleep = ms => new Promise(r => setTimeout(r, ms)), start = Date.now()
const check = (name, ok, got = '') => { count++; if (ok) return console.log(`ok   ${kind}: ${name}`); bad++; console.log(`FAIL ${kind}: ${name}\n   ${String(typeof got === 'string' ? got : JSON.stringify(got)).slice(0, 1800)}`) }
const run = (program, args, env = {}, options = {}) => { const r = spawnSync(program, args, { encoding: 'utf8', env: { ...process.env, ...env }, windowsHide: true, timeout: 900000, ...options }); return { code: r.status, text: ((r.stdout ?? '') + (r.stderr ?? '')).replaceAll('\r', '') + (r.error ?? '') } }
const exe = (...names) => names.map(n => path.join(bin, n + '.exe')).find(f => fs.existsSync(f)) ?? names[0]
const address = (user, name, password = '') => `${scheme}://${user}${password && ':' + password}@127.0.0.1:${port}/${name}`

const daemon = exe('mariadbd', 'mysqld'), client = exe('mariadb', 'mysql')
const sql = (text, password = pw) => pg ? run(exe('psql'), ['-X', '-q', '-v', 'ON_ERROR_STOP=1', '-h', '127.0.0.1', '-p', port, '-U', 'root', '-d', 'postgres'], { PGPASSWORD: password }, { input: text })
  : run(client, ['--protocol=tcp', '-h', '127.0.0.1', '-P', port, '-u', 'root', '--default-character-set=utf8mb4', ...(password ? [`-p${password}`] : [])], {}, { input: text })
async function startServer() {
  const log = path.join(work, 'server.txt')
  if (pg) { const r = spawnSync(exe('pg_ctl'), ['start', '-w', '-D', data, '-l', log, '-o', `-p ${port} -c listen_addresses=127.0.0.1 -c shared_buffers=64MB`], { stdio: 'ignore', windowsHide: true }); return r.status === 0 }
  const args = ['--no-defaults', `--basedir=${path.resolve(folder)}`, `--datadir=${data}`, `--port=${port}`, '--bind-address=127.0.0.1', '--innodb-buffer-pool-size=64M', '--console', '--max-allowed-packet=64M']
  if (!maria) args.push('--no-monitor', '--mysqlx=0', '--mysql-native-password=ON', '--performance-schema=OFF')
  server = spawn(daemon, args, { stdio: ['ignore', fs.openSync(log, 'a'), fs.openSync(log, 'a')], windowsHide: true })
  const from = fs.statSync(log).size
  for (let i = 0; i < 300; i++) { if (server.exitCode !== null) return false; if (/ready for connections[^\n]*(\n[^\n]*)?port: \d{4,}/i.test(fs.readFileSync(log, 'utf8').slice(from))) return true; await sleep(200) }
  return false
}
async function stopServer() {
  if (pg) return void spawnSync(exe('pg_ctl'), ['stop', '-m', 'fast', '-w', '-D', data], { stdio: 'ignore', windowsHide: true })
  if (!server || server.exitCode !== null) return
  const done = new Promise(r => server.on('exit', r)); server.kill(); await done
}

const names = ['live', 'v_values', 'site', 'old', 'types', 'store_app', 'store_new', 'store_time', 'store_rules', 'store_direct', 'store_conditions', 'store_fuzz', 'owner_app', 'together_app', 'login_site', 'login_test', 'login_sample', 'page', 'page_old']
async function all() {
  let r
  if (pg) { fs.writeFileSync(path.join(work, 'pw.txt'), pw); r = run(exe('initdb'), ['-D', data, '-U', 'root', '-A', 'scram-sha-256', `--pwfile=${path.join(work, 'pw.txt')}`, '-E', 'UTF8', '--locale=C']) }
  else if (maria) r = run(exe('mariadb-install-db', 'mysql_install_db'), [`--datadir=${data}`])
  else r = run(daemon, ['--no-defaults', '--initialize-insecure', `--basedir=${path.resolve(folder)}`, `--datadir=${data}`])
  if (r.code) return check('the data folder', false, r.text)
  const ready = await startServer(); check('the server starts', ready, fs.readFileSync(path.join(work, 'server.txt'), 'utf8').slice(-1500)); if (!ready) return
  if (!pg) { r = sql(`alter user 'root'@'localhost' identified by '${pw}';`, ''); if (r.code) return check('the password', false, r.text) }
  r = sql(names.map(n => pg ? `create database ${n};` : `create database ${n} character set utf8mb4;`).join('\n')); check('the databases', r.code === 0, r.text)

  const page = () => pageOnServer({ check, asaan, work, kind, sql, stopServer, startServer, env: { DATABASE_URL: address('root', 'page'), DATABASE_PASSWORD: pw, OLD_PAGE: address('root', 'page_old', pw) } })
  if (more === 'page') return page()
  if (more === 'store') return scripts()

  // Signing in, in every way that the server has.
  const hello = (user, password, name = 'types') => run(asaan, ['run', 'tests/servers/hello.an'], { DATABASE_URL: address(user, name), DATABASE_PASSWORD: password, ASAAN_CHECK_MEMORY: '1' }).text.trim()
  const users = pg ? { scram: null, md5: null } : maria ? { native: "identified by 'P@ss: \\'ü 1'" } : { sha2: "identified with caching_sha2_password by 'P@ss: \\'ü 1'", native: "identified with mysql_native_password by 'P@ss: \\'ü 1'", sha256: "identified with sha256_password by 'P@ss: \\'ü 1'" }
  if (pg) {
    r = sql(`create user u_scram password 'P@ss: ''ü 1'; set password_encryption = 'md5'; create user u_md5 password 'P@ss: ''ü 1';`); check('the users', r.code === 0, r.text)
    const hba = path.join(data, 'pg_hba.conf'); fs.writeFileSync(hba, `host all u_md5 127.0.0.1/32 md5\n` + fs.readFileSync(hba, 'utf8')); run(exe('pg_ctl'), ['reload', '-D', data])
  } else { r = sql(Object.entries(users).map(([n, how]) => `create user 'u_${n}'@'localhost' ${how}; grant all on types.* to 'u_${n}'@'localhost'; create user 'e_${n}'@'localhost' ${how.replace(/by .*/, "by ''")}; grant all on types.* to 'e_${n}'@'localhost';`).join('\n')); check('the users', r.code === 0, r.text) }
  for (const n of Object.keys(users)) {
    for (const turn of ['first', 'again']) { const got = hello(`u_${n}`, "P@ss: 'ü 1"); check(`${turn} sign-in with ${n}`, got === '42', got) }
    const got = hello(`u_${n}`, 'not-this-1'); check(`a wrong password with ${n}`, /user name or (the )?password is wrong/.test(got), got)
    if (!pg) { const none = hello(`e_${n}`, ''); check(`no password with ${n}`, none === '42', none) }
  }
  r = hello('root', pw, 'nowhere'); check('a database that is not there', /this database does not exist/.test(r), r)

  // The driver itself, every kind of value, and tables that follow their classes.
  r = run(path.resolve('build/db/live.exe'), [address('root', 'live'), pw]); check('the driver', r.code === 0 && !/FAIL/.test(r.text), r.text)
  r = run(asaan, ['run', 'tests/servers/values.an'], { DATABASE_URL: address('root', 'v_values'), DATABASE_PASSWORD: pw, ASAAN_CHECK_MEMORY: '1' })
  const want = fs.readFileSync('tests/servers/values.out', 'utf8').replaceAll('\r', '').split('\n'), got = r.text.split('\n'), other = [...want.keys()].concat(got.length > want.length ? [want.length] : []).filter(i => want[i] !== got[i])
  check('every value and promise is the same as in SQLite', !other.length, other.slice(0, 6).map(i => `line ${i + 1}\n   wanted: ${want[i]}\n   got:    ${got[i]}`).join('\n   '))
  r = run(asaan, ['run', 'tests/servers/values.an'], { DATABASE_URL: address('root', 'v_values'), DATABASE_PASSWORD: pw })
  check('a second start finds nothing to change in the tables', /already exists, and it must be unique/.test(r.text) && !/column|was changed/.test(r.text), r.text)

  await website()
  await page()
  scripts()
}

function scripts() { // they share their output folders, so test only one server at a time
  let r
  const env = { ASAAN_TEST_SERVER: address('root', '').slice(0, -1), DATABASE_PASSWORD: pw }
  for (const [name, file] of [['tables change with their classes, 50 visitors, owners', 'tests/store/run.ps1'], ...(more === 'login' ? [['logins', 'tests/login/run.ps1']] : [])]) {
    r = run('powershell', ['-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', file], env); check(name, r.code === 0, r.text.split('\n').filter((l, i, a) => /FAIL|wanted|got|passed|failed/.test(l) || /got:/.test(a[i - 1] ?? '')).join('\n')); fs.writeFileSync(path.join(work, path.basename(path.dirname(file)) + '.txt'), r.text)
  }
}

// Many visitors and few connections: everybody gets a turn, in order.
async function queue(site, get) {
  const right = '200 "true true true 1"', plain = '200 true true true 1', good = t => t === right || t === plain
  const visit = async p => { const from = Date.now(), text = await get(p); return { text, ms: Date.now() - from } }
  const all = await Promise.all(Array.from({ length: 100 }, () => visit('/turn?ms=20'))), times = all.map(a => a.ms).sort((a, b) => a - b)
  check('100 visitors with transactions', all.every(a => good(a.text)), all.find(a => !good(a.text))?.text)
  console.log(`     100 visitors: middle ${times[50]} ms, slowest ${times[99]} ms`)
  // Under constant load nobody may wait much longer than the others.
  const end = Date.now() + 4000, long = [], wrong = []
  await Promise.all(Array.from({ length: 40 }, async () => { while (Date.now() < end) { const a = await visit('/turn?ms=5'); long.push(a.ms); if (!good(a.text)) wrong.push(a.text) } }))
  check('every visit under load', !wrong.length, `${wrong.length} wrong: ${wrong[0]}`)
  long.sort((a, b) => a - b); const middle = long[long.length >> 1], slowest = long[long.length - 1]
  check('nobody waits much longer than the others', slowest < middle * 6 + 500, `${long.length} visits, middle ${middle} ms, slowest ${slowest} ms`)
  console.log(`     ${long.length} visits of 40 visitors in 4 s: middle ${middle} ms, slowest ${slowest} ms`)
  // Visitors who leave while they wait, or in their transaction.
  for (let round = 0; round < 5; round++) {
    const leave = new AbortController(), gone = Array.from({ length: 40 }, () => fetch(site + '/turn?ms=100', { signal: leave.signal }).catch(() => {}))
    const stay = Array.from({ length: 5 }, () => visit('/turn?ms=1')); await sleep(30 + round * 40); leave.abort(); await Promise.all(gone)
    const left = await Promise.all(stay); check('those who stay get their turn', left.every(a => good(a.text)), left.find(a => !good(a.text))?.text)
  }
  let count; for (let i = 0; i < 50 && (count = await get('/count')) !== '200 4'; i++) await sleep(100)
  check('nothing is left of those who went away', count === '200 4', count)
}
async function website() {
  let r = sql(pg ? `\\c old\ncreate table things (id bigserial primary key, title varchar(100) not null, price numeric(10,2) not null, made timestamp not null default '2020-01-02 03:04:05', day date, code uuid); insert into things (title, price) values ('one', 1.25), ('two', 2);`
    : `use old; create table things (id bigint auto_increment primary key, title varchar(100) not null, price decimal(10,2) not null, made datetime not null default '2020-01-02 03:04:05', day date, code char(36)) character set utf8mb4; insert into things (title, price) values ('one', 1.25), ('two', 2);`)
  check('an old table', r.code === 0, r.text)
  r = run(asaan, ['build', 'tests/servers/site.an', '-o', path.join(work, 'site.exe')]); if (r.code) return check('the website is built', false, r.text)
  const web = 37000 + Math.floor(Math.random() * 3000), site = `http://localhost:${web}`
  const env = { ...process.env, PORT: web, ASAAN_CHECK_MEMORY: '1', DATABASE_URL: address('root', 'site'), DATABASE_PASSWORD: pw, OLD_DB: address('root', 'old', pw), WRONG_USER: address('nobody', 'old', 'not-this-1'), WRONG_NAME: address('root', 'nowhere', pw) }
  const program = spawn(path.join(work, 'site.exe'), { env, windowsHide: true }); let out = ''; program.stdout.on('data', d => { out += d }); program.stderr.on('data', d => { out += d })
  try {
    for (let i = 0; i < 100 && !/ready/.test(out); i++) await sleep(100)
    const get = async p => { try { const a = await fetch(site + p, { signal: AbortSignal.timeout(20000) }); return `${a.status} ${await a.text()}` } catch (e) { return `${e} ${e.cause?.code ?? ''} ${e.cause?.message ?? ''}` } }
    let text = await get('/status'); const lines = JSON.parse(text.slice(4).startsWith('[') ? text.slice(4) : '[]')
    const real = pg ? 'PostgreSQL' : maria ? 'MariaDB' : 'MySQL'
    check('status of both databases', lines.length === 4 && [['site', 0], ['old', 1]].every(([n, i]) => new RegExp(`^true\\|(${real}|MySQL)\\|\\d+\\.\\d+[^| ]*\\|127\\.0\\.0\\.1\\|true\\|${n}\\|root\\|true\\|[1-9]\\d*\\|$`).test(lines[i])), text)
    check('status of a wrong user', /^false.*password is wrong/.test(lines[2] ?? ''), lines[2]); check('status of a wrong name', /^false.*does not exist/.test(lines[3] ?? ''), lines[3]); console.log('     ' + lines[1])
    text = await get('/copy'); check('two databases together', text === '200 "2 6.25 1 2"' || text === '200 2 6.25 1 2', text)
    const many = await Promise.all(Array.from({ length: 80 }, () => get('/count'))); check('80 visits at the same time', many.every(t => t === '200 4'), many.find(t => t !== '200 4'))
    text = await get('/dates'); check('dates and codes of an old table', /2020-01-02 03:04:05/.test(text) && text.includes('2026-02-28 23:59:58|2026-02-28|1b4e28ba-2fa1-11d2-883f-0016d3cca427|1|a: b') && /server|refused/.test(text), text)
    await queue(site, get)
    const waiting = Array.from({ length: 60 }, () => get('/turn?ms=300')); await sleep(500) // some hold a connection and the others wait for one
    await stopServer(); const stopped = Date.now(), ends = await Promise.all(waiting)
    check('all who waited get an answer when the server stops', ends.every(t => /^(200|5\d\d) /.test(t) && !t.includes(pw)) && ends.some(t => /^5/.test(t)) && Date.now() - stopped < 15000, `${Date.now() - stopped} ms ${ends.find(t => !/^(200|5\d\d) /.test(t))}`)
    await sleep(100) // so that Node sees which old connections the website has closed meanwhile
    const before = Date.now(); text = await get('/status'); const time = Date.now() - before
    check('status when the server is down', !text.includes('true|' + real) && /\["false/.test(text) && time < 8000, `${time} ms ${text}`)
    text = await get('/count'); check('a page when the server is down', /^5\d\d/.test(text) && !text.includes(pw), text)
    check('the server starts again', await startServer())
    // Some had saved their transaction and could not remove the row any more. A row with the first price would be half a transaction.
    r = sql(`${pg ? '\\c old\n' : 'use old;'} select concat('half=', count(*), '.') from things where title = 'turn' and price <> 2; delete from things where title = 'turn';`)
    check('no half transaction is saved', /half=0\./.test(r.text), r.text)
    const after = await Promise.all(Array.from({ length: 10 }, () => get('/count'))); check('the website works again by itself', after.every(t => t === '200 4'), after)
    text = await get('/status'); check('status works again', /\["true/.test(text), text)
    await get('/-stop'); for (let i = 0; i < 50 && program.exitCode === null; i++) await sleep(100)
    check('no lost memory, and no password in the output', program.exitCode === 0 && !/Memory:/.test(out) && !out.includes(pw), out)
  } finally { if (program.exitCode === null) program.kill() }
}
try { await all() } catch (e) { check('the test itself', false, e.stack) } finally { await stopServer() }
console.log(`${kind}: ${count} checks, ${bad} failed, ${Math.round((Date.now() - start) / 1000)} s`)
process.exit(bad ? 1 : 0)
