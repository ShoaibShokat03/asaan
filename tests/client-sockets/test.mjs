// openSocket and connect(safe: true) of asaan/net, against a WebSocket server that is written here. node tests/client-sockets/test.mjs [compiler] [real]
// With `real` it also asks https://example.com, to see that a good certificate is accepted.
import { createServer } from 'node:http'
import { createHash } from 'node:crypto'
import { spawn } from 'node:child_process'
import path from 'node:path'
const words = process.argv.slice(2), real = words.includes('real'), windows = process.platform === 'win32'
const compiler = path.resolve(words.find(w => w !== 'real') ?? (windows ? 'build/asaan.exe' : 'build/asaan'))
let good = 0, bad = 0
const is = (name, got, want) => { if (got === want) good++; else bad++, console.log(`FAIL ${name}\n  got  ${JSON.stringify(got)}\n  want ${JSON.stringify(want)}`) }

const frame = (kind, data, last = true) => {
  data = Buffer.from(data)
  const head = data.length < 126 ? Buffer.from([0, data.length]) : data.length < 65536 ? Buffer.from([0, 126, data.length >> 8, data.length & 255]) : Buffer.concat([Buffer.from([0, 127]), (b => (b.writeBigUInt64BE(BigInt(data.length)), b))(Buffer.alloc(8))])
  head[0] = kind | (last ? 128 : 0)
  return Buffer.concat([head, data])
}
const seen = []
const server = createServer((q, r) => { r.statusCode = 404; r.end('no') })
server.on('upgrade', (q, s) => {
  if (q.url !== '/x') return s.end('HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\n\r\n')
  seen.push('header ' + q.headers['x-test'])
  s.write('HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSEC-WebSocket-Accept: ' + createHash('sha1').update(q.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64') + '\r\n\r\n')
  let data = Buffer.alloc(0)
  s.on('error', () => {})
  s.on('data', async more => {
    data = Buffer.concat([data, more])
    while (data.length >= 6) {
      let size = data[1] & 127, at = 2
      if (!(data[1] & 128)) return seen.push('NOT MIXED'), s.destroy()
      if (size === 126) size = data.readUInt16BE(2), at = 4
      else if (size === 127) { if (data.length < 14) return; size = Number(data.readBigUInt64BE(2)), at = 10 }
      if (data.length < at + 4 + size) return
      const kind = data[0] & 15, key = data.subarray(at, at + 4), text = Buffer.from(data.subarray(at + 4, at + 4 + size)).map((b, i) => b ^ key[i & 3]).toString()
      data = data.subarray(at + 4 + size)
      if (kind === 10) seen.push('pong ' + text)
      else if (kind === 8) seen.push('end'), s.end()
      else if (text === 'hello') { // in three parts, with a question between them, and cut in the middle of a letter
        const all = Buffer.concat([frame(1, Buffer.from('Salam é').subarray(0, 7), false), frame(9, 'there?'), frame(0, Buffer.from('Salam é').subarray(7), false), frame(0, '!')])
        s.write(all.subarray(0, 5)), setTimeout(() => s.write(all.subarray(5)), 100)
      } else if (text === 'long') s.write(frame(1, 'é'.repeat(300000)))
      else if (text === 'bye') s.write(frame(8, Buffer.concat([Buffer.from([3, 232]), Buffer.from('closing time')])))
      else if (text === 'rubbish') s.write(Buffer.from([0xff, 0x80, 1, 2]))
      else s.write(frame(1, `${text.length} letters`))
    }
  })
})
await new Promise(done => server.listen(0, 'localhost', done))

// A server whose certificate nobody knows
const site = spawn(compiler, ['dev', '--https', path.resolve('tests/client-sockets/site.an')], { env: { ...process.env, PORT: '27641', ASAAN_NO_BROWSER: '1' } })
let said = ''
site.stdout.on('data', d => said += d), site.stderr.on('data', d => said += d)
for (let i = 0; i < 600 && !/ready/.test(said); i++) await new Promise(r => setTimeout(r, 100))

const program = spawn(compiler, ['run', path.resolve('tests/client-sockets/client.an')], { env: { ...process.env, PLAIN_PORT: String(server.address().port), SAFE_PORT: '27641', ...(real ? { REAL_SERVER: '1' } : {}) } })
let out = ''
program.stdout.on('data', d => out += d), program.stderr.on('data', d => out += d)
await new Promise(done => program.on('exit', done))
const want = ['Salam é!', 'The other side took too long true', '300000', '200000 letters', 'end', 'closing time false', 'The other server does not follow the rules of WebSockets false',
  'The other server did not open the WebSocket: HTTP/1.1 403 Forbidden', 'The certificate of the other server is not trusted', ...(real ? ['HTTP/1.1 200 OK', 'true'] : [])]
const got = out.trim().split(/\r?\n/)
for (let i = 0; i < Math.max(want.length, got.length); i++) is(`line ${i + 1}`, got[i], want[i])
is('what the server saw', seen.join(', '), 'header yes, pong there?, end, header yes')
if (process.platform === 'win32') (await import('node:child_process')).spawnSync('taskkill', ['/pid', site.pid, '/t', '/f']); else site.kill('SIGINT')
server.close()
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
