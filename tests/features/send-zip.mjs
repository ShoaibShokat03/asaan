// sendZip makes a ZIP file while it sends it: right bytes, a small memory, no files that nobody may have, and a clear end after a mistake.
// node tests/features/send-zip.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import { crc32, inflateRawSync } from 'node:zlib'
import { randomBytes } from 'node:crypto'
import fs from 'node:fs'
import http from 'node:http'
import path from 'node:path'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan'))
const folder = path.resolve('build/send-zip'), port = 21000 + Math.floor(Math.random() * 8000), program = folder + (windows ? '/site.exe' : '/site')
let bad = 0, count = 0
const is = (name, got, want) => { count++; if (JSON.stringify(got) !== JSON.stringify(want)) { bad++; console.log(`FAIL send-zip: ${name}\n  got  ${JSON.stringify(got)?.slice(0, 600)}\n  want ${JSON.stringify(want)?.slice(0, 600)}`) } }
const wait = ms => new Promise(r => setTimeout(r, ms))
fs.rmSync(folder, { recursive: true, force: true })
const put = (name, data) => { const to = `${folder}/${name}`; fs.mkdirSync(path.dirname(to), { recursive: true }); fs.writeFileSync(to, data); return data }
const words = Array.from({ length: 90000 }, (_, i) => `row ${i}, ${i * 7919 % 1000}\n`).join(''), photo = randomBytes(700001)
const files = { 'a.txt': 'hello', 'deep/more/words.csv': words, 'deep/photo.jpg': photo, 'deep/random.bin': randomBytes(300000), 'empty.txt': '', 'exact.txt': 'x'.repeat(262144), 'خط.txt': 'سلام' }
for (const [name, data] of Object.entries(files)) put('files/' + name, data)
put('files/.env', 'KEY=secret'), put('files/deep/.git/config', 'secret'), put('secret.txt', 'secret'), fs.mkdirSync(folder + '/empty')
// AddressSanitizer needs more memory itself, so its program has no limit
fs.writeFileSync(folder + '/site.an', fs.readFileSync('tests/features/send-zip.an', 'utf8').replace(process.env.ASAAN_SANITIZED ? /^app\.memory.*$/m : /$^/, ''))
const tests = spawnSync(compiler, ['test', folder + '/site.an'], { encoding: 'utf8', cwd: folder })
is('asaan test', [tests.status, tests.status ? tests.stdout + tests.stderr : ''], [0, ''])
const made = spawnSync(compiler, ['build', folder + '/site.an', '-o', program], { encoding: 'utf8' })
if (made.status) { console.log('FAIL send-zip: build', made.stdout + made.stderr); process.exit(1) }

// A reader of its own, from the list at the end, as every program does it
const open = b => {
  const end = b.lastIndexOf(Buffer.from('PK\x05\x06')), all = {}
  let at = b.readUInt32LE(end + 16)
  for (let i = b.readUInt16LE(end + 10); i--;) {
    const crc = b.readUInt32LE(at + 16), packed = b.readUInt32LE(at + 20), size = b.readUInt32LE(at + 24), n = b.readUInt16LE(at + 28), place = b.readUInt32LE(at + 42), name = b.toString('utf8', at + 46, at + 46 + n)
    const from = place + 30 + b.readUInt16LE(place + 26) + b.readUInt16LE(place + 28), data = inflateRawSync(b.subarray(from, from + packed)), after = from + packed
    all[name] = data.length === size && crc32(data) === crc && b.readUInt32LE(after) === 0x08074B50 && b.readUInt32LE(after + 4) === crc && b.readUInt32LE(after + 8) === packed && b.readUInt32LE(after + 12) === size ? data : 'broken'
    at += 46 + n
  }
  return at === end ? all : 'broken list'
}
const right = (got, want) => Object.keys(want).length === Object.keys(got).length && Object.entries(want).every(([name, data]) => got[name] && Buffer.compare(Buffer.from(got[name]), Buffer.from(data)) === 0)

let said = '', ended = ''
const server = spawn(program, [], { cwd: folder, windowsHide: true, env: { ...process.env, PORT: port, CORES: 1, ASAAN_CHECK_MEMORY: '1' } })
server.stdout.on('data', x => said += x); server.stderr.on('data', x => said += x); server.on('exit', (code, signal) => ended = `${code ?? signal}`)
for (let i = 0; i < 200 && !said.includes('Ctrl+C'); i++) await wait(50)
const get = (where, { method = 'GET', on } = {}) => new Promise(done => {
  const started = Date.now(), r = http.request({ port, path: where, method, agent: false }, a => {
    const parts = []; let first = 0, size = 0
    a.on('data', x => { first ||= Date.now() - started; size += x.length; if (on) on(x, a); else parts.push(x) })
    a.on('end', () => done({ status: a.statusCode, headers: a.headers, body: Buffer.concat(parts), first, size, whole: a.complete }))
    a.on('error', () => done({ status: a.statusCode, size, whole: false }))
  })
  r.on('error', e => done({ status: 0, text: '' + e })); r.end()
})
const list = (...names) => '/chosen?' + names.map(n => 'files=' + encodeURIComponent(n)).join('&')

let got = await get('/all')
is('the whole folder, without hidden files', [got.status, got.headers['content-type'], right(open(got.body), files)], [200, 'application/zip', true])
is('its name', got.headers['content-disposition']?.includes('filename="files.zip"'), true)
fs.writeFileSync(folder + '/all.zip', got.body)
got = await get('/inside')
is('a folder in it', [got.status, Object.keys(open(got.body)).sort()], [200, ['more/words.csv', 'photo.jpg', 'random.bin']])
got = await get(list('deep/photo.jpg', 'a.txt', 'a.txt'))
is('chosen files, each once', [got.status, right(open(got.body), { 'a.txt': 'hello', 'deep/photo.jpg': photo })], [200, true])
const singles = await Promise.all(Array.from({ length: 60 }, () => get('/one/deep?name=photo.jpg')))
is('sendFile from a folder that the program puts together', singles.filter(a => a.status !== 200 || a.size !== photo.length).length, 0)
is('a name in another language', got.headers['content-disposition']?.includes("filename*=UTF-8''my%20photos%20%C3%A4.zip"), true)
for (const wrong of ['../secret.txt', '.env', 'deep/.git/config', 'deep', '', 'no.txt', '/etc/passwd', 'C:/Windows/win.ini', 'deep\\photo.jpg', 'deep/../../secret.txt']) {
  const a = await get(list('a.txt', wrong))
  is(`not given: ${wrong}`, [a.status, a.body.includes('hello') || a.body.includes('secret')], [404, false])
}
is('no files chosen', (await get('/chosen')).status >= 400, true)
is('an empty folder', (await get('/none')).status >= 400, true)
is('no such folder', (await get('/missing-folder')).status >= 400, true)
is('two files with one name', (await get('/said?one=a.txt&two=A.txt')).body.toString(), 'Two files would have the same name in the ZIP file')
got = await get('/all', { method: 'HEAD' })
is('only the headers', [got.status, got.size], [200, 0])

// Asaan opens it too
put('open.an', 'print((try await zip.list("all.zip")).length)\ntry await zip.open("all.zip", to: "copy")\n')
const opened = spawnSync(compiler, ['run', 'open.an'], { encoding: 'utf8', cwd: folder })
is('zip.open', [opened.stdout.trim(), opened.stderr, Object.entries(files).every(([name, data]) => Buffer.compare(fs.readFileSync(`${folder}/copy/${name}`), Buffer.from(data)) === 0)], ['7', '', true])

// 300 MB, with a program that may use 150 MB
fs.mkdirSync(folder + '/big')
for (const name of ['big/film.mp4', 'big/log.txt']) { const f = fs.openSync(`${folder}/${name}`, 'w'); fs.ftruncateSync(f, 150 << 20); fs.closeSync(f) }
const two = await Promise.all([get('/big', { on() { } }), get('/big', { on() { } })])
is('300 MB, two at a time', two.map(a => [a.status, a.whole, a.size > 150 << 20 && a.size < 153 << 20]), [[200, true, true], [200, true, true]])
is('the first bytes come at once', two.every(a => a.first < 2000), true)

// One file gets shorter while the visitor is still reading: the visitor must see that the ZIP file is not complete
let cut = false
got = await get('/big', { on(x, a) { if (cut) return; cut = true; a.pause(); try { fs.truncateSync(folder + '/big/log.txt', 1000) } catch { } setTimeout(() => a.resume(), 100) } })
is('a file that changes', windows ? true : got.whole, windows ? true : false)
const gone = await new Promise(done => { const r = http.get({ port, path: '/big', agent: false }, a => a.once('data', () => { r.destroy(); done(true) })); r.on('error', () => done(false)) })
await wait(300)
is('the visitor goes away, and the server goes on', [gone, (await get(list('a.txt'))).status], [true, 200])
is('no mistakes in the log', said.split('\n').filter(l => /mistake in Asaan|not given back|AddressSanitizer/i.test(l)), [])
if (bad || ended) console.log(`send-zip: the server ${ended ? 'stopped with ' + ended : 'still runs'}. The end of what it said:\n${said.slice(-3000)}`)
server.kill('SIGKILL'); await wait(200)
for (let i = 0; i < 20; i++) try { fs.rmSync(folder, { recursive: true, force: true }); break } catch { await wait(100) }
console.log(`send-zip: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
