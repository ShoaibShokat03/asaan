// Takes 70 seconds: who signs out loses an open socket, even when their program only sends pings.
//   node tests/live/test.mjs, and then: node tests/live/signed-out.mjs
import { spawn } from 'child_process'; import net from 'net'; import path from 'path'
const work = path.resolve(import.meta.dirname, '..', '..', 'build', 'live'), port = 20777, site = `http://localhost:${port}`
const server = spawn(path.join(work, process.platform === 'win32' ? 'site.exe' : 'site'), [], { cwd: work, env: { ...process.env, PORT: `${port}`, DATABASE_URL: 'sqlite:out.db', ASAAN_CHECK_MEMORY: '1' } }); const wait = ms => new Promise(r => setTimeout(r, ms)); await wait(2000)
const post = (where, body, headers = {}) => fetch(site + where, { method: 'POST', headers: { 'Content-Type': 'application/json', ...headers }, body: JSON.stringify(body) })
const who = { email: `a${Date.now()}@example.com`, password: 'a long password here' }; await post('/signup', who, { Origin: site })
const token = (await (await post('/token', who)).text()).replace(/"/g, ''), auth = { Authorization: `Bearer ${token}` }
let closed = false, got = ''; const s = net.connect(port, 'localhost', () => s.write(`GET /chat HTTP/1.1\r\nHost: localhost:${port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nAuthorization: Bearer ${token}\r\n\r\n`))
s.on('data', d => got += d.toString('latin1')); s.on('close', () => closed = true); s.on('error', () => { }); await wait(500)
const opened = got.includes('Welcome'), out = await fetch(site + '/token', { method: 'DELETE', headers: auth }), began = Date.now()
while (!closed && Date.now() - began < 75000) { s.write(Buffer.from([0x89, 0x80, 1, 2, 3, 4])); await wait(5000) }
await fetch(site + '/-stop').catch(() => { }); await wait(1000); server.kill()
const ok = opened && out.status < 400 && closed; console.log(ok ? `ok   signed out, and closed after ${Math.round((Date.now() - began) / 1000)} seconds` : `FAIL ${JSON.stringify({ opened, status: out.status, closed })}`); process.exit(ok ? 0 : 1)
