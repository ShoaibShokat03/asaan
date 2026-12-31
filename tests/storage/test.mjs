// Large files of asaan/storage, with a server that acts like S3: it checks every signature, and makes mistakes when it is told to.
// node tests/storage/test.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import crypto from 'node:crypto'
import fs from 'node:fs'
import http from 'node:http'
const windows = process.platform === 'win32', compiler = process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan')
const root = process.cwd(), folder = root + '/build/storage-test', MB = 1 << 20
let bad = 0, count = 0
const check = (name, ok, more) => { count++; if (!ok) { bad++; console.log(`FAIL storage: ${name}`, more ?? '') } }
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })

const sha = x => crypto.createHash('sha256').update(x).digest('hex'), hmac = (k, x) => crypto.createHmac('sha256', k).update(x).digest()
const files = new Map(), uploads = new Map(), seen = []
let trouble = () => null, wrongSignature = 0
const escape = s => encodeURIComponent(s).replace(/[!'()*]/g, c => '%' + c.charCodeAt(0).toString(16).toUpperCase())
function signed(r, body) { // as the documents of Amazon say it
  const u = new URL(r.url, 'http://x'), h = r.headers
  const m = /^AWS4-HMAC-SHA256 Credential=key\/(\d{8})\/auto\/s3\/aws4_request, SignedHeaders=([a-z0-9;-]+), Signature=([0-9a-f]{64})$/.exec(h.authorization ?? '')
  if (!m || h['x-amz-content-sha256'] !== sha(body)) return false
  const query = [...u.searchParams].map(([k, v]) => `${escape(k)}=${escape(v)}`).sort().join('&')
  const asked = [r.method, u.pathname, query, ...m[2].split(';').map(n => `${n}:${h[n]}`), '', m[2], h['x-amz-content-sha256']].join('\n')
  const scope = `${m[1]}/auto/s3/aws4_request`, key = ['auto', 's3', 'aws4_request'].reduce(hmac, hmac('AWS4secret', m[1]))
  return hmac(key, ['AWS4-HMAC-SHA256', h['x-amz-date'], scope, sha(asked)].join('\n')).toString('hex') === m[3]
}
const server = http.createServer((r, a) => {
  const parts = []
  r.on('data', x => parts.push(x)); r.on('error', () => {})
  r.on('end', () => {
    const body = Buffer.concat(parts), u = new URL(r.url, 'http://x'), q = u.searchParams, name = decodeURIComponent(u.pathname).replace('/shop/', '')
    const what = q.has('uploads') ? 'start' : q.has('partNumber') ? 'part ' + q.get('partNumber') : q.has('uploadId') ? (r.method === 'DELETE' ? 'forget' : 'end') : r.method.toLowerCase() + (r.headers.range ? ' ' + r.headers.range : '')
    seen.push(what)
    const say = (status, text = '', headers = {}) => { a.writeHead(status, headers); a.end(text) }
    if (!signed(r, body)) return wrongSignature++, say(403, '<Error><Message>The signature is wrong</Message></Error>')
    const t = trouble(what, name)
    if (t === 'cut') return r.socket.destroy()
    if (t === 'wait') return
    if (t) return say(t[0], t[1], t[2])
    const mark = x => `"${crypto.createHash('md5').update(x).digest('hex')}"`
    if (what === 'start') { const id = 'id/+' + uploads.size; uploads.set(id, { name, type: r.headers['content-type'], parts: [] }); return say(200, `<X><UploadId>${id}</UploadId></X>`) }
    if (q.has('uploadId')) {
      const up = uploads.get(q.get('uploadId'))
      if (!up) return say(404, '<Error><Message>No such upload</Message></Error>')
      if (what === 'forget') return uploads.delete(q.get('uploadId')), say(204)
      if (what !== 'end') { up.parts[+q.get('partNumber')] = body; return say(200, '', { ETag: mark(body) }) }
      const listed = [...body.toString().matchAll(/<Part><PartNumber>(\d+)<\/PartNumber><ETag>&quot;(\w+)&quot;<\/ETag><\/Part>/g)]
      const right = listed.length === up.parts.length - 1 && listed.every((m, i) => +m[1] === i + 1 && mark(up.parts[i + 1]) === `"${m[2]}"`) && up.parts.slice(1, -1).every(p => p.length >= 5 * MB)
      if (!right) return say(400, '<Error><Message>The list of parts is wrong</Message></Error>')
      files.set(name, { data: Buffer.concat(up.parts.slice(1)), type: up.type }); uploads.delete(q.get('uploadId'))
      return say(200, '<Done/>')
    }
    if (r.method === 'PUT') return files.set(name, { data: body, type: r.headers['content-type'] }), say(200)
    const f = files.get(name)
    if (!f) return say(404, '<Error><Message>No such key</Message></Error>')
    if (r.headers['if-match'] && r.headers['if-match'] !== mark(f.data)) return say(412)
    const m = /^bytes=(\d+)-(\d+)$/.exec(r.headers.range ?? '')
    if (!m) return say(200, f.data)
    if (+m[1] >= f.data.length) return say(416)
    const part = f.data.subarray(+m[1], +m[2] + 1)
    say(206, part, { ETag: mark(f.data), 'Content-Range': `bytes ${m[1]}-${+m[1] + part.length - 1}/${f.data.length}` })
  })
})
await new Promise(r => server.listen(0, '127.0.0.1', r))
const program = folder + (windows ? '/files.exe' : '/files')
// AddressSanitizer keeps freed memory for a while, so its programs cannot have a small limit
let source = 'tests/storage/files.an'
if (process.env.ASAAN_SANITIZED) fs.writeFileSync(folder + '/files.an', fs.readFileSync(source, 'utf8').replace(/^app\.memory.*$/m, '')), source = folder + '/files.an'
const made = spawnSync(compiler, ['build', source, '-o', program], { encoding: 'utf8' })
if (made.status) { console.log('FAIL storage: build', made.stdout + made.stderr); process.exit(1) }
const run = (...words) => new Promise(done => {
  seen.length = 0
  const p = spawn(program, words, { cwd: folder, env: { ...process.env, ASAAN_CHECK_MEMORY: '1', STORAGE_URL: `http://127.0.0.1:${server.address().port}` } })
  let text = ''
  p.stdout.on('data', x => text += x); p.stderr.on('data', x => text += x); p.on('exit', () => done(text.replaceAll('\r', '').trim()))
})
const left = () => fs.readdirSync(folder).filter(n => n.startsWith('.asaan-'))
const once = (which, answer) => { let done = false; trouble = what => !done && what === which ? (done = true, answer) : null }

// 100 MB, while the program may use only 80 MB
const big = crypto.randomBytes(1 << 16), all = Buffer.alloc(100 * MB + 12345)
for (let i = 0; i < all.length; i += big.length) big.writeUInt32LE(i, 0), big.copy(all, i)
fs.writeFileSync(folder + '/big.bin', all)
once('part 2', [500, '<Error><Message>Busy</Message></Error>'])
let said = await run('send', 'films/سفر a+b.mp4', 'big.bin')
check('a large file is sent', said === 'good' && files.get('films/سفر a+b.mp4')?.data.equals(all), said)
check('its type comes from its name', files.get('films/سفر a+b.mp4')?.type === 'video/mp4', files.get('films/سفر a+b.mp4')?.type)
check('only the part that failed is sent again', seen.filter(x => x === 'part 2').length === 2 && seen.length === 1 + 13 + 1 + 1, seen)
once('get bytes=8388608-16777215', 'cut')
said = await run('get', 'films/سفر a+b.mp4', 'back.bin')
check('a large file is read', said === 'good' && fs.readFileSync(folder + '/back.bin').equals(all), said)
fs.rmSync(folder + '/back.bin', { force: true })

fs.writeFileSync(folder + '/old.txt', 'old')
once('get bytes=16777216-25165823', [403, '<Error><Message>Not for you</Message></Error>'])
said = await run('get', 'films/سفر a+b.mp4', 'old.txt')
check('a failure keeps the old file', said === 'server: The storage said: Not for you' && fs.readFileSync(folder + '/old.txt', 'utf8') === 'old' && !left().length, [said, left()])
trouble = what => { if (what === 'get bytes=8388608-16777215') files.get('films/سفر a+b.mp4').data = all.subarray(1); return null }
said = await run('get', 'films/سفر a+b.mp4', 'old.txt')
check('a file that changes is seen', said === 'server: The file `films/سفر a+b.mp4` changed in the storage while it was read' && !left().length, said)
trouble = what => what === 'get bytes=0-8388607' ? [206, 'abc', { 'Content-Range': 'bytes 0-2/99999999999' }] : null
said = await run('get', 'films/سفر a+b.mp4', 'old.txt')
check('a wrong answer is refused', said === 'server: The storage did not send the right part of `films/سفر a+b.mp4`' && !left().length, said)

trouble = what => what === 'part 3' ? [403, '<Error><Message>Not for you</Message></Error>'] : null
said = await run('send', 'x.bin', 'big.bin')
check('a failed upload is removed', said === 'server: The storage said: Not for you' && seen.at(-1) === 'forget' && !uploads.size && !files.has('x.bin'), [said, seen])
trouble = what => what === 'part 1' ? 'cut' : null
said = await run('send', 'x.bin', 'big.bin')
check('it stops after four times', said.startsWith('network: ') && seen.filter(x => x === 'part 1').length === 4 && !uploads.size, [said, seen])
once('end', [200, '<Error><Message>Internal</Message></Error>'])
said = await run('send', 'x.bin', 'big.bin')
check('an error with status 200', said === 'server: The storage said: Internal' && !uploads.size, said)
trouble = what => { if (what === 'part 4') fs.appendFileSync(folder + '/big.bin', 'x'); return null }
said = await run('send', 'x.bin', 'big.bin')
check('a file that changes while it is sent', said === 'server: The file `big.bin` changed while it was sent' && !uploads.size && !files.has('x.bin'), said)
trouble = () => null

// small files, and the edges
for (const size of [0, 1, 8 * MB, 8 * MB + 1, 16 * MB]) {
  fs.writeFileSync(folder + '/edge.bin', all.subarray(0, size))
  const sent = await run('send', 'edge.bin', 'edge.bin'), asked = seen.length, got = await run('get', 'edge.bin', 'edge2.bin')
  check(`a file of ${size} bytes`, sent === 'good' && got === 'good' && asked === (size > 8 * MB ? 4 : 1) && fs.readFileSync(folder + '/edge2.bin').equals(all.subarray(0, size)), [sent, got, asked])
}
fs.writeFileSync(folder + '/note.txt', 'Salam')
check('the type can be given', await run('sendAs', 'note.txt', 'note.txt') === 'good' && files.get('note.txt').type === 'text/x-own')
check('save still works', await run('save', 'big', 'edge.bin') === 'good' && files.get('big').data.length === 16 * MB)
check('no file on the disk', (said = await run('send', 'a', 'none.bin')) === 'server: The file `none.bin` was not found' && !seen.length, said)
check('no file in the storage', (said = await run('get', 'none', 'old.txt')) === 'server: The storage has no file `none`' && !left().length, said)
check('no folder to save in', (said = await run('get', 'note.txt', 'none/a.txt')) === 'server: The folder for the file `none/a.txt` was not found' && !seen.length, said)
check('a folder is not a file', (said = await run('get', 'note.txt', '../storage-test')).endsWith('is a folder, not a file'), said)
trouble = () => null
if (!process.env.ASAAN_SANITIZED) check('the limit of memory is real', (said = await run('save', 'big', 'big.bin')).includes('this program may use only 80 MB of memory'), said)

// a visitor who leaves
const site = folder + (windows ? '/site.exe' : '/site'), built = spawnSync(compiler, ['build', 'tests/storage/site.an', '-o', site], { encoding: 'utf8' })
check('the website is built', !built.status, built.stdout + built.stderr)
if (!built.status) {
  const port = 21000 + Math.floor(Math.random() * 8000), p = spawn(site, [], { cwd: folder, env: { ...process.env, PORT: port, ASAAN_CHECK_MEMORY: '1', STORAGE_URL: `http://127.0.0.1:${server.address().port}` } }), wait = ms => new Promise(r => setTimeout(r, ms))
  let text = ''
  p.stdout.on('data', x => text += x); p.stderr.on('data', x => text += x)
  for (let i = 0; i < 100 && !text.includes('Ctrl+C'); i++) await wait(100)
  files.set('slow', { data: all }); seen.length = 0
  trouble = what => what === 'get bytes=16777216-25165823' ? 'wait' : null
  const ask = http.get(`http://localhost:${port}/get`); ask.on('error', () => {})
  for (let i = 0; i < 100 && seen.length < 3; i++) await wait(50)
  check('the file grows next to its place', left().length === 1 && !fs.existsSync(folder + '/slow.bin'), [left(), seen, text])
  ask.socket.resetAndDestroy()
  for (let i = 0; i < 100 && left().length; i++) await wait(50)
  check('nothing stays when the visitor leaves', !left().length, left())
  p.kill(); await new Promise(r => p.on('exit', r))
}
check('every signature was right', !wrongSignature, wrongSignature)
server.closeAllConnections(); server.close()
fs.rmSync(folder, { recursive: true, force: true })
console.log(`${count - bad} of ${count} storage tests passed`)
process.exit(bad ? 1 : 0)
