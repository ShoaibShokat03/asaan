// Tests packages: node tests/packages/test.mjs [part of a name]
// A small server on this computer stands for GitHub. It also sends broken and harmful archives. Nothing goes to the internet.
import http from 'node:http'
import fs from 'node:fs'
import path from 'node:path'
import zlib from 'node:zlib'
import crypto from 'node:crypto'
import { spawn, execFileSync } from 'node:child_process'

const root = path.resolve(import.meta.dirname, '../..'), exe = process.platform === 'win32' ? '.exe' : '', asaan = path.join(root, 'build', `asaan${exe}`)
const work = path.join(root, 'build', 'packages test')
const alone = { detached: !exe } // on Linux and macOS, a group of its own, so that all of it can be ended
const endAll = p => { try { exe ? execFileSync('taskkill', ['/PID', `${p.pid}`, '/T', '/F'], { stdio: 'ignore' }) : process.kill(-p.pid, 'SIGKILL') } catch {} }
fs.rmSync(work, { recursive: true, force: true })
let bad = 0, count = 0
const check = (name, ok, detail) => { count++; if (!ok) { bad++; console.log(`FAIL packages: ${name}\n     ${JSON.stringify(detail)?.slice(0, 1500)}`) } }

// ---------- Making archives ----------

function header(name, size, type = '0', more = {}) {
  const h = Buffer.alloc(512)
  h.write(name, 0, 100, 'utf8'); h.write('0000644\0', 100); h.write('0000000\0', 108); h.write('0000000\0', 116)
  h.write(more.size ?? size.toString(8).padStart(11, '0') + '\0', 124, 'latin1'); h.write('00000000000\0', 136)
  h.write(type, 156); if (more.link) h.write(more.link, 157)
  h.write('ustar\0' + '00', 257, 'latin1'); if (more.prefix) h.write(more.prefix, 345)
  h.write('        ', 148)
  let sum = 0; for (const b of h) sum += b
  h.write((more.sum ?? sum).toString(8).padStart(6, '0') + '\0 ', 148, 'latin1')
  return h
}
const entry = (name, text = '', type = '0', more) => { const d = Buffer.from(text); return Buffer.concat([header(name, d.length, type, more), d, Buffer.alloc((512 - d.length % 512) % 512)]) }
const end = Buffer.alloc(1024)
const pax = (key, value) => { let n = key.length + Buffer.byteLength(value) + 3, len = n + String(n).length; if (n + String(len).length !== len) len = n + String(len).length; return entry('pax', `${len} ${key}=${value}\n`, 'x') }
const tar = (files, top = 'repo-1.0.0') => Buffer.concat([entry('pax_global_header', '52 comment=0123456789012345678901234567890123456789\n', 'g'), entry(`${top}/`, '', '5'), ...Object.entries(files).map(([k, v]) => entry(`${top}/${k}`, v)), end])
const gz = data => zlib.gzipSync(data)
const pack = files => gz(tar(files))
const json = (name, more = {}) => JSON.stringify({ name, version: '1.0.0', ...more })
const shaOf = files => { const h = crypto.createHash('sha256'); for (const k of Object.keys(files).sort()) { const d = Buffer.from(files[k]); h.update(`${k}\0${d.length}\0`); h.update(d) } return h.digest('hex') }

// ---------- The server ----------

const repos = {} // 'user/name': { 'v1.0.0': archive }
const asked = []
let limited = false
const server = http.createServer((q, a) => {
  asked.push({ url: q.url, headers: q.headers })
  if (limited) return a.writeHead(403).end('{}')
  let m = /^\/api\.github\.com\/repos\/([^/]+\/[^/]+)\/tags\?per_page=100&page=(\d+)$/.exec(q.url)
  if (m) {
    if (!repos[m[1]]) return a.writeHead(404).end('{"message":"Not Found"}')
    if (repos[m[1]].raw) return a.end(repos[m[1]].raw)
    const all = Object.keys(repos[m[1]]).map(name => ({ name, commit: { sha: 'x' } }))
    return a.end(JSON.stringify(all.slice((m[2] - 1) * 100, m[2] * 100)))
  }
  m = /^\/codeload\.github\.com\/([^/]+\/[^/]+)\/tar\.gz\/refs\/tags\/(.+)$/.exec(q.url)
  const data = m && repos[m[1]]?.[m[2]]
  if (!data) return a.writeHead(404).end('404: Not Found')
  if (data.code) return a.writeHead(data.code, { location: '/x' }).end()
  if (data.cut) { a.writeHead(200, { 'content-length': data.cut.length + 100 }); a.write(data.cut); return setTimeout(() => a.destroy(), 50) }
  a.end(data)
})
await new Promise(done => server.listen(0, '127.0.0.1', done))
const env = { ...process.env, ASAAN_TEST_SERVER: `http://127.0.0.1:${server.address().port}` }

const run = (folder, ...args) => new Promise(done => {
  const p = spawn(asaan, args, { cwd: folder, env, stdio: ['ignore', 'pipe', 'pipe'] }); let out = ''
  p.stdout.on('data', d => out += d); p.stderr.on('data', d => out += d)
  p.on('close', code => done({ code, out: out.replace(/\r/g, '') }))
})
let number = 0
const project = (files = {}) => { const f = path.join(work, `app ${++number}`); fs.mkdirSync(f, { recursive: true }); put(f, files); return f }
const put = (f, files) => { for (const [k, v] of Object.entries(files)) { const p = path.join(f, k); fs.mkdirSync(path.dirname(p), { recursive: true }); fs.writeFileSync(p, v) } }
const read = (f, name) => fs.readFileSync(path.join(f, name), 'utf8')
const lock = f => JSON.parse(read(f, 'asaan.json')).packages
const has = (f, name) => fs.existsSync(path.join(f, name))

// ---------- Good packages ----------

const money = n => ({ 'asaan.json': json('money'), 'money.an': `export fn money(n: int): string { return "Rs {n} (${n})" }\n` })
repos['ali/money'] = { 'v1.0.0': pack(money('1.0')), 'v1.2.0': pack(money('1.2')), 'v1.10.0': pack(money('1.10')), 'v2.0.0': pack(money('2.0')), 'v3.0.0-beta': pack(money('3b')), latest: pack(money('no')) }
const shop = {
  'shop.an': 'import { tax } from "./parts/tax.an"\nimport { money } from "money"\n\n// Adds the tax.\nexport fn total(n: int): string { return money(tax(n)) }\n\nexport enum Size {\n  small\n  big\n}\n\nexport class Item {\n  name: string\n}\n\nexport view Card(title: string) {\n  box { text(title) }\n}\n\nfn hidden(): int { return 1 }\n\ntest "mine" { expect(false) }\n',
  'parts/tax.an': 'export fn tax(n: int): int { return n * 2 }\n', 'README.md': '# Shop\n', LICENSE: 'MIT\n', 'public/logo.svg': '<svg xmlns="http://www.w3.org/2000/svg"></svg>', 'build.c': 'int main() {}', '.env': 'A=1', '.github/x.md': 'x', 'run.exe': 'MZ', 'packages/old/old.an': 'x',
  'asaan.json': json('shop', { packages: { money: { from: 'github.com/ali/money', version: 'v1.2.0', sha256: shaOf(money('1.2')) } } }),
}
repos['ali/Asaan-Shop'] = { 'v1.0.0': pack(shop) }

let f = project({ 'main.an': 'import { total, Size, Item } from "shop"\n\nprint(total(21))\nlet size = Size.big\nprint(match size {\n  small => "s"\n  big => "b"\n})\nprint(Item("Pen").name)\n' })
let r = await run(f, 'run', 'main.an')
check('no asaan.json', r.code === 1 && r.out.includes('The package `shop` is not in this project') && r.out.includes('Help: Get it with: asaan add github.com/user/shop'), r)
r = await run(f, 'add', 'https://github.com/ali/Asaan-Shop.git')
check('add', r.code === 0 && r.out.includes('Added shop v1.0.0') && r.out.includes('Added money v1.2.0, because shop needs it') && r.out.includes('from "shop"'), r)
check('only the right files', ['shop.an', 'parts/tax.an', 'README.md', 'LICENSE', 'public/logo.svg', 'asaan.json'].every(n => has(f, `packages/shop/${n}`)) && ['build.c', '.env', '.github', 'run.exe', 'packages'].every(n => !has(f, `packages/shop/${n}`)) && fs.readdirSync(path.join(f, 'packages')).length === 2, fs.readdirSync(path.join(f, 'packages/shop')))
check('asaan.json', lock(f).shop.version === 'v1.0.0' && lock(f).shop.from === 'github.com/ali/Asaan-Shop' && !lock(f).shop.auto && lock(f).money.auto === true && lock(f).money.sha256 === shaOf(money('1.2')), read(f, 'asaan.json'))
r = await run(f, 'run', 'main.an'); check('run', r.code === 0 && r.out === 'Rs 42 (1.2)\nb\nPen\n', r)
r = await run(f, 'test', 'main.an'); check('the tests of a package do not run', !r.out.includes('mine'), r)
r = await run(f, 'check', 'main.an'); check('no warnings about packages', r.code === 0 && !r.out.includes('Warning'), r)
r = await run(f, 'packages'); check('packages', r.code === 0 && r.out.includes('shop v1.0.0  from github.com/ali/Asaan-Shop\n') && r.out.includes('money v1.2.0') && r.out.includes('another package needs it') && !r.out.includes('changed'), r)
check('headers say nothing about the person', asked.every(q => q.headers['user-agent'] === 'asaan' && !q.headers.cookie && !q.headers.authorization && !q.headers['accept-language'] && Object.keys(q.headers).every(k => ['user-agent', 'host', 'connection', 'accept'].includes(k))), asked[0])

// install
fs.rmSync(path.join(f, 'packages'), { recursive: true })
r = await run(f, 'run', 'main.an'); check('not installed', r.code === 1 && r.out.includes('is not installed') && r.out.includes('asaan install'), r)
const before = read(f, 'asaan.json')
r = await run(f, 'install'); check('install', r.code === 0 && r.out.includes('Got shop v1.0.0') && r.out.includes('Got money v1.2.0') && read(f, 'asaan.json') === before, r)
const n = asked.length
r = await run(f, 'install'); check('install again asks nobody', r.code === 0 && r.out.includes('already right') && asked.length === n, r)
fs.appendFileSync(path.join(f, 'packages/shop/parts/tax.an'), '// more\n')
r = await run(f, 'run', 'main.an'); check('changed content is refused', r.code === 1 && r.out.includes('The files of the package `shop` are not the ones that asaan.json expects') && r.out.includes('Help: Get the right files with: asaan install'), r)
r = await run(f, 'build', 'main.an'); check('changed content is refused by build', r.code === 1 && !has(f, `main${exe}`), r)
r = await run(f, 'packages'); check('packages shows a change', r.out.includes('Its files were changed'), r)
r = await run(f, 'install'); check('install repairs', r.code === 0 && r.out.includes('Got shop') && !r.out.includes('Got money'), r)
r = await run(f, 'run', 'main.an'); check('runs again', r.code === 0, r)
put(f, { 'packages/shop/extra.an': 'export fn x() {}\n' })
r = await run(f, 'check', 'main.an'); check('a new file in a package is refused', r.code === 1 && r.out.includes('not the ones'), r)
await run(f, 'install'); check('and removed by install', !has(f, 'packages/shop/extra.an'), '')
const good = repos['ali/money']['v1.2.0']
repos['ali/money']['v1.2.0'] = pack(money('evil')); fs.rmSync(path.join(f, 'packages/money'), { recursive: true })
r = await run(f, 'install'); check('a changed version on the server is refused', r.code === 1 && r.out.includes('is not the content that asaan.json expects') && r.out.includes(shaOf(money('evil'))) && !has(f, 'packages/money') && read(f, 'asaan.json') === before, r)
r = await run(project(), 'add', 'github.com/ali/Asaan-Shop'); check('a package knows the content that it needs', r.code === 1 && r.out.includes('is not the content that the package `shop` expects'), r)
repos['ali/money']['v1.2.0'] = good
await run(f, 'install')

// versions
r = await run(f, 'update'); check('update stays in the main number', r.code === 0 && r.out.includes('Changed money from v1.2.0 to v1.10.0') && r.out.includes('money v2.0.0 is there too') && !r.out.includes('beta'), r)
r = await run(f, 'run', 'main.an'); check('runs with the newer one', r.out.startsWith('Rs 42 (1.10)'), r)
r = await run(f, 'update', 'shop'); check('nothing to update', r.code === 0 && r.out.includes('already right'), r)
r = await run(f, 'update', 'nope'); check('update a wrong name', r.code === 1 && r.out.includes('There is no package `nope`'), r)
r = await run(f, 'remove', 'money'); check('remove a needed one', r.code === 1 && r.out.includes('`shop` needs it') && has(f, 'packages/money'), r)
r = await run(f, 'add', 'github.com/ali/money@v2.0.0'); check('versions that do not fit', r.code === 1 && r.out.includes('do not fit together') && lock(f).money.version === 'v1.10.0', r)
r = await run(f, 'remove', 'shop'); check('remove', r.code === 0 && r.out.includes('Removed shop') && r.out.includes('Removed money') && !has(f, 'packages') && Object.keys(lock(f)).length === 0, r)
f = project({ 'main.an': 'import { money } from "money"\nprint(money(1))\n', 'asaan.json': '{"name":"x","mine":{"a":[1,2.50,true,null,"\\u0627"]},"version":"3.0.0"}' })
r = await run(f, 'add', 'github.com/ali/money'); check('add takes the newest', r.code === 0 && lock(f).money.version === 'v2.0.0', r)
check('the rest of asaan.json stays', JSON.parse(read(f, 'asaan.json')).mine.a[4] === 'ا' && read(f, 'asaan.json').includes('2.50') && JSON.parse(read(f, 'asaan.json')).version === '3.0.0', read(f, 'asaan.json'))
r = await run(f, 'add', 'github.com/ali/Asaan-Shop'); check('a new package that does not fit', r.code === 1 && r.out.includes('do not fit') && !has(f, 'packages/shop') && !lock(f).shop, r)
r = await run(f, 'add', 'github.com/ali/money@1.0.0'); check('another version, written without v', r.code === 0 && lock(f).money.version === 'v1.0.0' && r.out.includes('Changed money from v2.0.0 to v1.0.0'), r)
r = await run(f, 'run', 'main.an'); check('runs the old version', r.out === 'Rs 1 (1.0)\n', r)
r = await run(f, 'add', 'github.com/ali/Asaan-Shop'); check('the newest that both need', r.code === 0 && lock(f).money.version === 'v1.2.0' && !lock(f).money.auto, r)
r = await run(f, 'remove', 'money'); check('remove one that another still needs', r.code === 0 && lock(f).money.auto === true && r.out.includes('stays'), r)
r = await run(project(), 'add', 'github.com/ali/money@v3.0.0-beta'); check('a beta when it is asked for', r.code === 0 && r.out.includes('Added money v3.0.0-beta'), r)
repos['ali/many'] = Object.fromEntries([...Array(150)].map((_, i) => [`v1.${i}.0`, pack({ 'many.an': 'export fn a() {}\n' })]))
r = await run(project(), 'add', 'github.com/ali/many'); check('more than one page of versions', r.code === 0 && r.out.includes('Added many v1.149.0'), r)
r = await run(f, 'add', 'github.com/other/money'); check('a repository that is not there', r.code === 1 && r.out.includes('There is no public repository'), r)
repos['other/money'] = { 'v1.0.0': pack(money('x')) }
r = await run(f, 'add', 'github.com/other/money'); check('the same name from another place', r.code === 1 && r.out.includes('already used by the package from github.com/ali/money'), r)
r = await run(f, 'add', 'github.com/ali/money@v9.0.0'); check('a version that is not there', r.code === 1 && r.out.includes('has no version v9.0.0'), r)
repos['ali/none'] = { latest: pack(money('x')) }
r = await run(project(), 'add', 'github.com/ali/none'); check('no versions', r.code === 1 && r.out.includes('has no versions yet'), r)
limited = true; r = await run(project(), 'add', 'github.com/ali/money'); check('too many questions', r.code === 1 && r.out.includes('does not answer more questions'), r); limited = false
repos['ali/odd'] = { raw: '{"a":' }; r = await run(project(), 'add', 'github.com/ali/odd'); check('a wrong list of versions', r.code === 1 && r.out.includes('not a list of versions'), r)
for (const a of ['github.com/ali', 'github.com/ali/a/b', 'github.com/../x', 'github.com/ali/x?y', 'http://github.com/ali/money', 'gitlab.com/ali/money', 'money', 'https://evil.com/github.com/ali/money', '\\\\server\\share\\money', '//server/share/money', 'github.com/ali/money@../../x', 'github.com/ali/money@main', 'github.com/ali/money@'])
  { const k = asked.length; r = await run(project(), 'add', a); check(`refuses ${a}`, r.code === 1 && r.out.startsWith('Error: ') && asked.length === k, r) }

// ---------- Harmful archives ----------

const evil = async (name, data, want) => {
  repos['bad/bad'] = { 'v1.0.0': data }
  const at = project(); const r = await run(at, 'add', 'github.com/bad/bad@v1.0.0')
  check(`archive: ${name}`, r.code === 1 && r.out.includes(want) && !has(at, 'packages') && !has(at, 'asaan.json') && fs.readdirSync(at).length === 0, r)
}
const ok = { 'bad.an': 'export fn a() {}\n' }, full = tar(ok), body = more => gz(Buffer.concat([full.subarray(0, full.length - 1024), more, end]))
r = await (async () => { repos['bad/bad'] = { 'v1.0.0': body(Buffer.alloc(0)) }; return run(project(), 'add', 'github.com/bad/bad@v1.0.0') })(); check('the normal one works', r.code === 0, r)
for (const p of ['../x.an', 'repo-1.0.0/../../x.an', 'repo-1.0.0/a/../../../x.an', '/x.an', '/repo-1.0.0/x.an', 'C:/x.an', 'C:\\x.an', 'repo-1.0.0\\..\\x.an', 'repo-1.0.0/a.an:b.an', 'repo-1.0.0/con.an', 'repo-1.0.0/AUX', 'repo-1.0.0/public/com1.txt', 'repo-1.0.0/nul/x.an', 'repo-1.0.0/x.an ', 'repo-1.0.0/x./a.an', 'repo-1.0.0//x.an', 'repo-1.0.0/a?.an', 'repo-1.0.0/a\tb.an', '..', 'repo-1.0.0/./x.an', `repo-1.0.0/${'a/'.repeat(30)}x.an`])
  await evil(`path ${p}`, body(entry(p, 'x')), 'is not allowed')
await evil('a long path with ..', body(Buffer.concat([pax('path', 'repo-1.0.0/../../../x.an'), entry('repo-1.0.0/fine.an', 'x')])), 'is not allowed')
await evil('a GNU name with ..', body(Buffer.concat([entry('././@LongLink', 'repo-1.0.0/../x.an\0', 'L'), entry('repo-1.0.0/fine.an', 'x')])), 'is not allowed')
await evil('a prefix with ..', body(entry('x.an', 'x', '0', { prefix: '..' })), 'is not allowed')
await evil('another top folder', body(entry('other/x.an', 'x')), 'not in one folder')
await evil('a file at the top', body(entry('x.an', 'x')), 'not in one folder')
await evil('a link', body(entry('repo-1.0.0/x.an', '', '2', { link: 'C:/secret' })), 'is a link')
await evil('a hard link', body(entry('repo-1.0.0/x.an', '', '1', { link: 'bad.an' })), 'is a link')
await evil('a device', body(entry('repo-1.0.0/x.an', '', '3')), 'not a normal file')
await evil('two names for Windows', body(entry('repo-1.0.0/BAD.an', 'x')), 'the same name on Windows')
await evil('the same file twice', body(entry('repo-1.0.0/bad.an', 'x')), 'the same name on Windows')
await evil('a wrong checksum in tar', body(entry('repo-1.0.0/x.an', 'x', '0', { sum: 5 })), 'is broken')
await evil('a negative size', body(header('repo-1.0.0/x.an', 0, '0', { size: '-0000000001\0' })), 'is broken')
await evil('a binary size', body(header('repo-1.0.0/x.an', 0, '0', { size: '\x80\0\0\0\xff\xff\xff\xff\xff\xff\xff\xff' })), 'is broken')
await evil('a size after the end', body(header('repo-1.0.0/x.an', 0, '0', { size: '77777777777\0' })), 'cut short')
await evil('a wrong pax line', body(entry('pax', '99999 path=x\n', 'x')), 'is broken')
await evil('pax changes a size', body(Buffer.concat([pax('size', '999999'), entry('repo-1.0.0/x.an', 'x')])), 'not supported')
await evil('no end', gz(full.subarray(0, full.length - 1024)), 'cut short')
await evil('a cut tar', gz(full.subarray(0, 1300)), 'cut short')
await evil('not gzip', Buffer.from('<html>hello, this is not an archive</html>'), 'not a .tar.gz')
await evil('empty', Buffer.alloc(0), 'cut short')
const packed = body(Buffer.alloc(0))
for (const at of [5, 12, 30, packed.length - 9, packed.length - 1]) await evil(`cut at ${at}`, packed.subarray(0, at), 'cut short')
{ const b = Buffer.from(packed); b[b.length - 6] ^= 1; await evil('a wrong check number', b, 'is broken') }
await evil('more after the end', Buffer.concat([packed, Buffer.from('x')]), 'is broken')
await evil('the connection stops', { cut: packed.subarray(0, 60) }, 'stopped in the middle')
await evil('an error of the server', { code: 500 }, 'answers with 500')
await evil('a bomb', gz(Buffer.alloc(120 << 20)), 'too big when it is opened')
await evil('a big file', pack({ ...ok, 'big.txt': Buffer.alloc((20 << 20) + 1) }), 'bigger than 20 MB')
await evil('a big download', crypto.randomBytes((20 << 20) + 5000), 'it is too big')
await evil('many files', pack({ ...ok, ...Object.fromEntries([...Array(2001)].map((_, i) => [`t/${i}.txt`, ''])) }), 'more than 2000 files')
await evil('no main file', pack({ 'x.an': '' }), 'it has no file `bad.an`')
await evil('a wrong asaan.json', pack({ ...ok, 'asaan.json': '{' }), 'not correct JSON')
await evil('a harmful name', pack({ ...ok, 'asaan.json': json('../../x') }), 'no good name')
await evil('a harmful main', pack({ ...ok, 'asaan.json': json('bad', { main: '../../x.an' }) }), 'is not an Asaan package')
await evil('a folder of this computer', pack({ ...ok, 'asaan.json': json('bad', { packages: { x: { from: 'C:/secret', version: '1.0.0', sha256: '' } } }) }), exe ? 'from a folder of another computer' : 'not a correct address') // C:/ is only a folder on Windows
await evil('a network folder', pack({ ...ok, 'asaan.json': json('bad', { packages: { x: { from: '//evil/share', version: '1.0.0', sha256: '' } } }) }), exe ? 'not a correct address' : 'from a folder of another computer')
for (let i = 0; i < 25; i++) { // random damage: any error is fine, but it must be an error or a good package
  const b = Buffer.from(gz(tar({ ...ok, 'a.txt': crypto.randomBytes(300).toString('hex') }))); for (let k = 0; k < 3; k++) b[10 + Math.floor(Math.random() * (b.length - 18))] ^= 1 << Math.floor(Math.random() * 8)
  repos['bad/bad'] = { 'v1.0.0': b }; const at = project(), r = await run(at, 'add', 'github.com/bad/bad@v1.0.0'); check('random damage', r.code === 1 && r.out.startsWith('Error: '), [r, b.toString('hex')])
}
{ // all forms of gzip
  const text = { 'bad.an': 'export fn a() {}\n', 'big.txt': 'hello hello '.repeat(9000) + crypto.randomBytes(99999).toString('base64') }
  for (const o of [{ level: 0 }, { level: 1 }, { level: 9 }, { strategy: zlib.constants.Z_FIXED }, { strategy: zlib.constants.Z_HUFFMAN_ONLY }, { strategy: zlib.constants.Z_RLE }]) {
    repos['bad/bad'] = { 'v1.0.0': zlib.gzipSync(tar(text), o) }; const at = project(), r = await run(at, 'add', 'github.com/bad/bad@v1.0.0')
    check(`gzip ${JSON.stringify(o)}`, r.code === 0 && lock(at).bad.sha256 === shaOf(text) && read(at, 'packages/bad/big.txt') === text['big.txt'], r)
  }
  const long = `parts/${'long-name-'.repeat(12)}.an`
  repos['bad/bad'] = { 'v1.0.0': gz(Buffer.concat([full.subarray(0, full.length - 1024), pax('path', `repo-1.0.0/${long}`), entry('repo-1.0.0/short.an', 'x'), entry(`${'other-'.repeat(8)}.md`, 'y', '0', { prefix: 'repo-1.0.0/folder' }), end])) }
  const at = project(); r = await run(at, 'add', 'github.com/bad/bad@v1.0.0'); check('long names', r.code === 0 && has(at, `packages/bad/${long}`) && has(at, `packages/bad/folder/${'other-'.repeat(8)}.md`), r)
}

// ---------- The language ----------

const local = async (files, main, more = {}) => { const at = project({ 'main.an': main, ...more }); put(at, Object.fromEntries(Object.entries(files).map(([k, v]) => [`../${path.basename(at)}-src/tool/${k}`, v]))); const r = await run(at, 'add', `..\\${path.basename(at)}-src\\tool`); return [at, r, await run(at, 'check', 'main.an')] }
const use = 'import { a } from "tool"\nprint(a())\n', tool = 'export fn a(): int { return 1 }\n'
for (const [what, code] of Object.entries({ page: 'page "/" () allow public { }', api: 'api GET "/x" (): int allow public { return 1 }', job: 'job x() { }', every: 'every 1 hour { }', table: 'class T { id: int }\ntable ts of T {\n  id: auto\n}', theme: 'theme { primary: "#000000" }', server: 'server fn b() allow public { }', group: 'group "/a" allow public { }', socket: 'socket "/c" (message: string) allow public { message { } }', webhook: 'webhook "/p" (event: T) secret env("A") { }', layout: 'layout (content: html) { }', sitemap: 'sitemap { return ["/"] }', offline: 'offline "/"', change: 'change "x" { }' })) {
  const [, , c] = await local({ 'tool.an': tool + code + '\n' }, use); check(`a package cannot have ${what}`, c.code === 1 && c.out.includes(`A package cannot have \`${what}\``) && c.out.includes('packages/tool/tool.an'), c)
}
let at, c
;[at, r, c] = await local({ 'tool.an': 'import { b } from "../../main.an"\n' + tool }, use); check('a package stays in its folder', c.code === 1 && c.out.includes('leaves the folder of the package'), c)
;[at, r, c] = await local({ 'tool.an': 'import { b } from "./sub/../../x.an"\n' + tool }, use); check('a package stays in its folder, 2', c.code === 1 && c.out.includes('leaves the folder of the package'), c)
;[at, r, c] = await local({ 'tool.an': 'import { b } from "./Packages/x.an"\n' + tool }, use); check('no path into packages', c.code === 1 && c.out.includes('A path cannot go into a package'), c)
;[at, r, c] = await local({ 'tool.an': 'import { b } from "other"\n' + tool }, use); check('a package says what it needs', c.code === 1 && c.out.includes('its asaan.json does not say so'), c)
;[at, r, c] = await local({ 'tool.an': 'import { b } from "tool"\n' + tool }, use); check('a package cannot import itself', c.code === 1 && c.out.includes('cannot import itself'), c)
;[at, r, c] = await local({ 'tool.an': tool + 'fn hidden(): int { return 1 }\n' }, 'import { hidden } from "tool"\nprint(hidden())\n'); check('private in a package', c.code === 1 && c.out.includes('`hidden` is private in the package `tool`') && !c.out.includes('Write `export`'), c)
;[at, r, c] = await local({ 'tool.an': tool }, 'import { nope } from "tool"\nprint(nope())\n'); check('a wrong name', c.code === 1 && c.out.includes('the package `tool` has nothing called `nope`'), c)
;[at, r, c] = await local({ 'tool.an': tool }, 'import { a } from "./packages/tool/tool.an"\nprint(a())\n'); check('import by path', c.code === 1 && c.out.includes('Write only the name of the package'), c)
;[at, r, c] = await local({ 'tool.an': tool + 'print(1)\n' }, use); check('code outside functions', c.code === 1 && c.out.includes('code outside functions'), c)
;[at, r, c] = await local({ 'start.an': 'import { x } from "./in/x.an"\nexport fn a(): int { return x() }\n', 'in/x.an': 'export fn x(): int { return 7 }\n', 'asaan.json': '\ufeff' + json('tool', { main: 'start.an' }) }, use); check('main in asaan.json', r.code === 0 && c.code === 0 && (await run(at, 'run', 'main.an')).out === '7\n', [r, c])
;[at, r, c] = await local({ 'tool.an': 'export fn a(): int fails { return div(1, 0) }\n' }, 'import { a } from "tool"\nprint(try a())\n'); r = await run(at, 'run', 'main.an'); check('an error while running names the file', r.code === 1 && r.out.includes('packages/tool/tool.an, line 1'), r)
;[at, r, c] = await local({ 'tool.an': 'export async fn a(): string? {\n  return env /* x */ ("A") ?? (await file // y\n    .read("x") catch null)\n}\n' }, 'print(1)\n'); check('says what a package uses', r.out.includes('It uses: files, settings'), r)
f = project({ 'main.an': 'import { x } from "./packages/x/x.an"\nprint(x())\n', 'packages/x/x.an': 'export fn x(): int { return 5 }\n' })
r = await run(f, 'run', 'main.an'); check('an old program with its own folder packages', r.code === 0 && r.out === '5\n', r)
put(f, { 'asaan.json': '{"packages":{}}', '../x/x.an': 'export fn x(): int { return 6 }\n' })
r = await run(f, 'add', '../x'); check('never replaces a folder of yours', r.code === 1 && r.out.includes('not from a package') && read(f, 'packages/x/x.an').includes('5'), r)
for (const [text, want] of [['{', 'not correct JSON'], ['[]', 'not correct JSON'], ['{"packages":[]}', 'must be { }'], ['{"packages":{"../x":{}}}', 'not a good name'], ['{"packages":{"x":{"from":"github.com/a/b"}}}', 'needs "from" and "version"'], ['{"packages":{"x":5}}', 'must have'], ['{"packages":{"x":{"from":5,"version":"1"}}}', 'short text']])
  { put(f, { 'asaan.json': text }); r = await run(f, 'install'); check(`asaan.json ${text}`, r.code === 1 && r.out.includes(want), r); put(f, { 'two.an': 'import { x } from "x"\nx()\n' }); r = await run(f, 'check', 'two.an'); check(`asaan.json ${text} in a program`, r.code === 1 && r.out.includes(want), r) }
put(f, { 'asaan.json': '{"packages":{"x":{"from":"../x","version":"0.0.0"}}}' }); r = await run(f, 'install'); check('no sha256', r.code === 1 && r.out.includes('has no sha256'), r)
r = await run(project(), 'install'); check('install without asaan.json', r.code === 1 && r.out.includes('There is no asaan.json'), r)
r = await run(project(), 'packages'); check('no packages', r.code === 0 && r.out.includes('no packages'), r)

// links on the disk
;[at, r, c] = await local({ 'tool.an': tool }, use)
fs.rmSync(path.join(at, 'packages/tool'), { recursive: true }); fs.symlinkSync(path.join(work, `${path.basename(at)}-src`, 'tool'), path.join(at, 'packages/tool'), 'junction')
r = await run(at, 'check', 'main.an'); check('a package that is a link', r.code === 1 && r.out.includes('link'), r)
r = await run(at, 'install'); check('install removes the link, not its files', r.code === 0 && !fs.lstatSync(path.join(at, 'packages/tool')).isSymbolicLink() && has(work, `${path.basename(at)}-src/tool/tool.an`), r)
put(at, { [`../${path.basename(at)}-src/tool/tool.an`]: tool.replace('1', '2') })
r = await run(at, 'run', 'main.an'); check('a local folder is not read by run', r.out === '1\n', r)
fs.rmSync(path.join(at, 'packages'), { recursive: true }); r = await run(at, 'install'); check('a changed local folder', r.code === 1 && r.out.includes('has changed') && r.out.includes('asaan update tool'), r)
r = await run(at, 'update', 'tool'); const r2 = await run(at, 'run', 'main.an'); check('update takes it', r.code === 0 && r.out.includes('Took the new content of tool') && r2.out === '2\n', [r, r2])

// local packages that need others, and new package
f = project(); r = await run(f, 'new', 'hello', 'package'); check('new package', r.code === 0 && has(f, 'hello/hello.an'), r)
r = await run(path.join(f, 'hello'), 'test', 'hello.an'); check('tests of a new package', r.code === 0 && r.out.includes('1 passed'), r)
r = await run(path.join(f, 'hello'), 'format', '--check', 'hello.an'); check('style of a new package', r.code === 0, r)
r = await run(f, 'new', 'Hello', 'package'); check('a wrong name for a package', r.code === 2, r)
await run(f, 'new', 'polite', 'package'); r = await run(path.join(f, 'polite'), 'add', '../hello')
put(f, { 'polite/polite.an': 'import { greeting } from "hello"\nexport fn dear(n: string): string { return "Dear, {greeting(n)}" }\n', 'app/main.an': 'import { dear } from "polite"\nprint(dear("Sara"))\n' })
r = await run(path.join(f, 'app'), 'add', '../polite'); c = await run(path.join(f, 'app'), 'run', 'main.an')
check('a local package needs another', r.code === 0 && c.out === 'Dear, Hello Sara\n' && lock(path.join(f, 'app')).hello.from === '../hello', [r, c, read(f, 'app/asaan.json')])

// ---------- Websites ----------

const site = 'import { Card } from "shop"\n\npage "/" () allow public {\n  Card("Pen")\n  image("/packages/shop/logo.svg", label: "Logo")\n}\n'
f = project({ 'main.an': site }); await run(f, 'add', 'github.com/ali/Asaan-Shop')
const visit = async (start, args) => {
  const port = 21000 + Math.floor(Math.random() * 20000), p = spawn(start, args, { cwd: f, env: { ...env, PORT: `${port}` }, stdio: 'ignore', ...alone })
  try {
    let page; for (let i = 0; i < 150 && !page; i++) { await new Promise(d => setTimeout(d, 200)); page = await fetch(`http://127.0.0.1:${port}/`).catch(() => null) }
    const get = async u => { const a = await fetch(`http://127.0.0.1:${port}${u}`); return [a.status, a.headers.get('content-type'), await a.text()] }
    return page && { page: await page.text(), logo: await get('/packages/shop/logo.svg'), code: await get('/packages/shop/shop.an'), code2: await get('/packages/shop/../shop.an'), none: await get('/packages/money/x.svg'), up: await get('/packages/shop/%2e%2e/shop.an'), main: await get('/packages/shop/asaan.json') }
  } finally { endAll(p) }
}
r = await run(f, 'build', 'main.an'); check('build a website', r.code === 0 && r.out.includes('1 file'), r)
for (const [name, v] of [['run', await visit(asaan, ['run', 'main.an'])], ['build', await visit(path.join(f, `main${exe}`), [])]])
  check(`files of a package, ${name}`, v && v.page.includes('Pen') && v.logo[0] === 200 && v.logo[1] === 'image/svg+xml' && [v.code, v.code2, v.none, v.up, v.main].every(x => x[0] === 404), v)

// ---------- Components ----------

const kit = {
  'kit.an': `export { Star, Badge as Tag, loud } from "./parts/star.an"
import { Star } from "./parts/star.an"

style frame { padding: 4 }
style shut { gap: 1 }
export style quiet { opacity: 80 }

export view Panel(title: string, content: parts) {
  state open = true
  box(style: frame) {
    button(title, onClick: () => { open = !open })
    if open { content() }
  }
}
view Inner() { text("inner") }
export view Rating(onPick: fn(int)) {
  Star(true, () => onPick(1))
  Inner()
}
`,
  'parts/star.an': `export style loud from frame { background: "#ffeecc" }
export view Star(on: bool, pick: fn()) { button(on ? "full" : "empty", onClick: () => pick()) }
export view Badge(label: string) { text(label) }
view Inner() { text("other inner") }
` }, two = { 'two.an': 'style frame { padding: 9 }\nexport style quiet { opacity: 10 }\nview Star() { text("star of two") }\nexport view Panel(title: string) {\n  box(style: frame) {\n    text(title)\n    Star()\n  }\n}\n' }
const kits = async main => {
  const at = project({ 'main.an': main }), from = path.basename(at)
  put(at, Object.fromEntries([['kit', kit], ['two', two]].flatMap(([k, files]) => Object.entries(files).map(([n, t]) => [`../${from}-src/${k}/${n}`, t]))))
  for (const k of ['kit', 'two']) { const r = await run(at, 'add', `../${from}-src/${k}`); if (r.code) check('add components', false, r) }
  return at
}
const page = body => `page "/" () allow public {\n${body}\n}\ntest "page" { print((try await visit("/")).html) }\n`
f = await kits('import { Panel, Tag, Rating, loud, quiet as soft } from "kit"\nimport { Panel as Box2 } from "two"\nstyle frame { padding: 1 }\n' + page('  Panel("A", style: loud) { text("in", style: [frame, soft]) }\n  Box2("B")\n  Tag("New")\n  Rating(onPick: (n) => { print(n) })'))
r = await run(f, 'test', 'main.an')
check('components of two packages with the same names', r.code === 0 && ['s-3kit-frame o-3kit-loud', 's-frame-3kit-quiet', 's-3two-frame', 'star of two', 'New', 'full', '>inner<'].every(t => r.out.includes(t)) && !r.out.includes('other inner'), r)
r = await run(f, 'format', '--check', 'packages/kit/kit.an'); check('the style of `export { } from`', r.code === 0, r)
{
  const p = spawn(asaan, ['parts', 'main.an'], { cwd: f, env: { ...env, ASAAN_NO_BROWSER: '1' }, ...alone }); let said = ''
  p.stdout.on('data', d => said += d); p.stderr.on('data', d => said += d)
  try {
    for (let i = 0; i < 300 && !/ready: http/.test(said); i++) await new Promise(d => setTimeout(d, 100))
    const html = await fetch(said.match(/http:\/\/localhost:\d+/)?.[0] ?? 'http://localhost:1').then(a => a.text()).catch(e => '' + e), names = [...html.matchAll(/<hr id='part-(\w+)'>/g)].map(m => m[1])
    check('asaan parts shows the components of packages', ['Panel', 'Box2', 'Tag', 'Rating', 'Star'].every(n => names.includes(n)) && !names.includes('Inner') && !names.includes('Badge'), [said, names.slice(0, 9)])
  } finally { endAll(p) }
}
for (const [what, main, want] of [
  ['a style that two packages have', 'import { Tag } from "kit"\nimport { Panel } from "two"\n' + page('  Panel("A", style: quiet)\n  Tag("B")'), 'More than one package has it'],
  ['a private style', 'import { shut } from "kit"\n' + page('  box(style: shut) { }'), '`shut` is private in the package `kit`'],
  ['a component that is not passed on', 'import { Badge } from "kit"\n' + page('  Badge("A")'), 'the package `kit` has nothing called `Badge`'],
]) { r = await run(await kits(main), 'check', 'main.an'); check(what, r.code === 1 && r.out.includes(want), r) }

// ---------- asaan dev ----------
{
  f = project({ 'main.an': 'import { a } from "live"\nprint("got {a()}")\n', '../live/live.an': 'export fn a(): int { return 10 }\n' }); await run(f, 'add', '../live')
  const p = spawn(asaan, ['dev', 'main.an'], { cwd: f, env, stdio: ['ignore', 'pipe', 'pipe'], ...alone }); let out = ''; p.stdout.on('data', d => out += d); p.stderr.on('data', d => out += d)
  const wait = async t => { for (let i = 0; i < 200 && !out.includes(t); i++) await new Promise(d => setTimeout(d, 200)); return out.includes(t) }
  check('dev runs', await wait('got 10'), out)
  put(f, { '../live/live.an': 'export fn a(): int { return 20 }\n' }); check('dev takes a change in a local package', await wait('got 20'), out)
  put(f, { '../live/live.an': 'export fn a(): int { return }\n' }); check('dev shows a mistake in it', await wait('packages/live/live.an, line 1'), out)
  put(f, { '../live/live.an': 'export fn a(): int { return 30 }\n' }); check('dev goes on', await wait('got 30'), out)
  endAll(p)
}

// ---------- Editors ----------
{
  f = project({ 'main.an': '', 'parts/one.an': '' }); await run(f, 'add', 'github.com/ali/Asaan-Shop')
  const p = spawn(asaan, ['lsp'], { stdio: ['pipe', 'pipe', 'inherit'] }); let data = Buffer.alloc(0); const seen = []
  p.stdout.on('data', d => { data = Buffer.concat([data, d]); for (;;) { const a = data.indexOf('\r\n\r\n'); if (a < 0) return; const n = +/Content-Length: (\d+)/.exec(data.toString('latin1', 0, a))[1]; if (data.length < a + 4 + n) return; seen.push(JSON.parse(data.toString('utf8', a + 4, a + 4 + n))); data = data.subarray(a + 4 + n) } })
  const send = m => { const b = Buffer.from(JSON.stringify({ jsonrpc: '2.0', ...m })); p.stdin.write(`Content-Length: ${b.length}\r\n\r\n`); p.stdin.write(b) }
  let id = 0; const ask = async (method, params) => { send({ id: ++id, method, params }); for (let i = 0; i < 100; i++) { const m = seen.find(m => m.id === id); if (m) return m.result; await new Promise(d => setTimeout(d, 50)) } }
  const uri = n => 'file:///' + path.join(f, n).replace(/\\/g, '/').replace(/^\//, '').replace(/ /g, '%20')
  const open = async (n, text) => { seen.length = 0; send({ method: 'textDocument/didOpen', params: { textDocument: { uri: uri(n), text } } }); await ask('textDocument/hover', { textDocument: { uri: uri(n) }, position: { line: 0, character: 0 } }); return seen.filter(m => m.method) }
  const text = 'import { total } from "shop"\n\nprint(total(1))\n'
  let news = await open('main.an', text); check('lsp: no errors', news.length === 1 && news[0].params.diagnostics.length === 0, news)
  let a = await ask('textDocument/definition', { textDocument: { uri: uri('main.an') }, position: { line: 2, character: 8 } }); check('lsp: definition', a && a.uri.endsWith('/packages/shop/shop.an') && a.range.start.line === 4, a)
  a = await ask('textDocument/hover', { textDocument: { uri: uri('main.an') }, position: { line: 2, character: 8 } }); check('lsp: hover', a && a.contents.value.includes('Adds the tax'), a)
  news = await open('parts/one.an', 'import { total } from "shop"\nexport fn one(): string { return total(1) }\n'); check('lsp: a file in a folder', news.length === 1 && news[0].params.diagnostics.length === 0, news)
  news = await open('packages/shop/shop.an', read(f, 'packages/shop/shop.an')); check('lsp: a file of a package', news.every(m => m.params.diagnostics.length === 0), news)
  news = await open('packages/shop/parts/tax.an', read(f, 'packages/shop/parts/tax.an')); check('lsp: a file in a folder of a package', news.every(m => m.params.diagnostics.length === 0), news)
  put(f, { 'packages/money/money.an': 'export fn money(n: int): string { return 5 }\n' })
  news = await open('main.an', text); const d = news.find(m => m.params.uri === uri('main.an')).params.diagnostics
  check('lsp: a mistake in a package', d.length === 1 && d[0].range.start.line === 0 && d[0].message.startsWith('In packages/money/money.an, line 1'), news)
  news = await open('main.an', text.replace('shop', 'nothing')); const m = news.find(m => m.params.uri === uri('main.an')).params.diagnostics
  check('lsp: a package that is not there', m.length === 1 && m[0].message.includes('is not in this project') && m[0].range.start.character === 22, news)
  p.kill()
}

server.close(); server.closeAllConnections()
console.log(`${count - bad} of ${count} package tests passed`)
process.exit(bad ? 1 : 0)
