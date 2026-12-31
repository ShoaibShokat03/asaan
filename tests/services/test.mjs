// Messages by SMS, WhatsApp and phone (asaan/notify), and live changes of Supabase and Firebase. The services are stand-ins in this file.
// node tests/services/test.mjs [compiler]
import { createServer } from 'node:http'
import { createHash, generateKeyPairSync, createVerify } from 'node:crypto'
import { spawn, spawnSync } from 'node:child_process'
import { mkdtempSync, readFileSync, writeFileSync, rmSync } from 'node:fs'
import os from 'node:os'
import path from 'node:path'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build/asaan.exe' : 'build/asaan')), here = path.resolve('tests/services')
const sleep = ms => new Promise(r => setTimeout(r, ms)), folder = mkdtempSync(path.join(os.tmpdir(), 'asaan-services-'))
let good = 0, bad = 0
const is = (name, got, want) => { if (JSON.stringify(got) === JSON.stringify(want)) good++; else bad++, console.log(`FAIL ${name}\n  got  ${JSON.stringify(got)}\n  want ${JSON.stringify(want)}`) }
const { publicKey, privateKey } = generateKeyPairSync('rsa', { modulusLength: 2048, publicKeyEncoding: { type: 'spki', format: 'pem' }, privateKeyEncoding: { type: 'pkcs8', format: 'pem' } })

const asked = [], queries = [], commits = []
let answers = {}, notes = [], firestoreStatus = 200
const server = createServer(async (q, r) => {
  let body = ''
  for await (const part of q) body += part
  if (q.url.includes('/documents/many?')) { // three pages
    const page = +(new URL(q.url, 'http://x').searchParams.get('pageToken') ?? 0)
    return r.end(JSON.stringify({ documents: [0, 1].map(i => ({ name: `projects/shop/databases/(default)/documents/many/m${page * 2 + i}`, fields: { text: { stringValue: 'T' + (page * 2 + i) }, at: { integerValue: '1' } } })), ...(page < 2 && { nextPageToken: String(page + 1) }) }))
  }
  if (q.url.endsWith(':commit')) { commits.push(JSON.parse(body)); return r.end('{}') }
  if (q.url.endsWith(':runQuery')) {
    const ask = JSON.parse(body).structuredQuery, after = ask.where?.fieldFilter
    queries.push(ask)
    if (firestoreStatus !== 200) return r.writeHead(firestoreStatus).end('{"error":{"message":"busy"}}')
    let found = notes.filter(n => !after || n.at >= Number(after.value.integerValue)).sort((a, b) => a.at - b.at)
    if (ask.orderBy[0].direction === 'DESCENDING') found.reverse()
    return r.end(JSON.stringify(found.length ? found.slice(0, ask.limit).map(n => ({ document: { name: `projects/shop/databases/(default)/documents/notes/${n.id}`, fields: { text: { stringValue: n.text }, at: { integerValue: String(n.at) } } } })) : [{ readTime: 'now' }]))
  }
  if (q.url === '/token') {
    const [head, claim, sign] = new URLSearchParams(body).get('assertion').split('.')
    asked.push('token ' + createVerify('RSA-SHA256').update(`${head}.${claim}`).verify(publicKey, sign, 'base64url'))
    return r.end('{"access_token":"google-ticket"}')
  }
  asked.push({ url: q.url, who: q.headers.authorization ?? '', type: q.headers['content-type'], body })
  const [status, text] = answers[q.url] ?? [200, '{}']
  r.writeHead(status).end(text)
})

// The live line of Supabase
const lines = [], said = []
let refuse = ''
const frame = text => { const d = Buffer.from(text); return Buffer.concat([d.length < 126 ? Buffer.from([129, d.length]) : Buffer.from([129, 126, d.length >> 8, d.length & 255]), d]) }
server.on('upgrade', (q, s) => {
  said.push(q.url)
  s.on('error', () => {})
  s.write(`HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ${createHash('sha1').update(q.headers['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').digest('base64')}\r\n\r\n`)
  s.on('data', d => { // our messages are short, and come one by one
    if ((d[0] & 15) !== 1) return
    const at = (d[1] & 127) < 126 ? 2 : 4, key = d.subarray(at, at + 4), m = JSON.parse(Buffer.from(d.subarray(at + 4)).map((b, i) => b ^ key[i & 3]).toString())
    said.push(m)
    const say = (event, payload, topic = m.topic) => s.write(frame(JSON.stringify({ topic, event, payload, ref: m.ref })))
    if (m.event === 'heartbeat') return say('phx_reply', { status: 'ok', response: {} })
    if (refuse) return say('phx_reply', { status: 'error', response: { reason: refuse } })
    say('phx_reply', { status: 'ok', response: { postgres_changes: [{ id: 1 }] } })
    say('system', { extension: 'postgres_changes', status: 'ok', message: 'Subscribed to PostgreSQL' })
    lines.push({ s, change: data => say('postgres_changes', { ids: [1], data: { schema: 'public', table: 'teas', errors: null, ...data } }) })
  })
})
await new Promise(done => server.listen(0, 'localhost', done))
const place = `http://localhost:${server.address().port}`
writeFileSync(path.join(folder, 'key.json'), JSON.stringify({ project_id: 'shop', client_email: 'a@b.c', private_key: privateKey, token_uri: `${place}/token` }))

function start(args, env) {
  const p = spawn(compiler, args, { cwd: folder, env: { ...process.env, ASAAN_NO_BROWSER: '1', ...env } }), one = { p, text: '', ended: false }
  p.stdout.on('data', d => one.text += d), p.stderr.on('data', d => one.text += d), p.on('exit', () => one.ended = true)
  one.until = async (look, seconds = 60) => { for (let i = 0; i < seconds * 10 && !one.ended && !look(); i++) await sleep(100); return !!look() }
  one.stop = async () => { if (windows) spawnSync('taskkill', ['/pid', p.pid, '/t', '/f']); else p.kill(); await one.until(() => false, 10) }
  return one
}
const running = []
async function site(name, env, work) {
  const s = start(['run', path.join(here, 'site.an')], { PORT: '27651', DATABASE_URL: '', ...env })
  running.push(s)
  if (!await s.until(() => /ready: http/.test(s.text), 90)) return is(`${name} starts`, s.text, '')
  const post = async (where, fields = {}) => { const r = await fetch('http://localhost:27651' + where, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(fields) }); const t = await r.text(); try { return JSON.parse(t) } catch { return t } }
  await work(post, s)
  await s.stop()
}

try {
  await site('without settings', {}, async post => {
    is('no SMS settings', await post('/sms', { to: '+923001234567', text: 'x' }), 'To send SMS, set SMS_FROM in the file .env')
    is('no WhatsApp settings', await post('/send', { whatsapp: '+923001234567' }), 'To send WhatsApp, set WHATSAPP_PHONE_ID in the file .env')
    is('no phone settings', await post('/push'), 'To send messages to phones, set FIREBASE_KEY_FILE in the file .env')
    is('nothing was asked', asked.length, 0)
  })
  const twilio = '/2010-04-01/Accounts/AC1/Messages.json', whatsapp = { WHATSAPP_ADDRESS: `${place}/v27.0`, WHATSAPP_PHONE_ID: '777', WHATSAPP_TOKEN: 'wa-token' }
  await site('Twilio', { SMS_ADDRESS: place + twilio, SMS_USER: 'AC1', SMS_PASSWORD: 'geheim', SMS_FROM: '+15550001111', SITE_URL: 'https://shop.example', FIREBASE_KEY_FILE: path.join(folder, 'key.json'), FCM_ADDRESS: place, ...whatsapp }, async (post, s) => {
    is('a wrong number', await post('/sms', { to: '0300 1234567', text: 'x' }), 'Write the number with the code of the country, like +923001234567')
    is('sendSms', await post('/sms', { to: '+92 (300) 123-4567', text: 'Tea & cake é' }), 'sent')
    is('what Twilio got', asked.pop(), { url: twilio, who: 'Basic ' + Buffer.from('AC1:geheim').toString('base64'), type: 'application/x-www-form-urlencoded', body: 'To=%2B923001234567&From=%2B15550001111&Body=Tea%20%26%20cake%20%C3%A9' })
    answers[twilio] = [400, '{"code":21211,"message":"Invalid To"}']
    is('Twilio says no', await post('/sms', { to: '+923001234567', text: 'x' }), 'The company that sends the messages said no: Invalid To')
    asked.length = 0
    is('notify', await post('/send', { sms: '+923001234567', whatsapp: '+923001234568', text: 'It is warm' }), 'ok 1')
    await s.until(() => asked.length >= 2 && /was not sent/.test(s.text), 20)
    is('the job of the SMS', new URLSearchParams(asked.find(a => a.url === twilio)?.body).get('Body'), 'Order ready: It is warm https://shop.example/orders/7')
    is('the job of WhatsApp', JSON.parse(asked.find(a => a.url === '/v27.0/777/messages')?.body ?? '{}'), { messaging_product: 'whatsapp', recipient_type: 'individual', to: '+923001234568', type: 'text', text: { body: 'Order ready\nIt is warm https://shop.example/orders/7' } })
    is('its key', asked.find(a => a.url === '/v27.0/777/messages')?.who, 'Bearer wa-token')
    is('a refused SMS is not tried again, and is in the log', /A SMS was not sent. The company that sends the messages said no: Invalid To/.test(s.text), true)
    is('no secret in the log', /geheim|wa-token/.test(s.text), false)
    asked.length = 0
    is('push', await post('/push'), 'ok')
    await s.until(() => asked.length >= 2, 20)
    is('the key file signs', asked[0], 'token true')
    is('what Google got', [asked[1]?.url, asked[1]?.who, asked[1]?.body], ['/v1/projects/shop/messages:send', 'Bearer google-ticket', '{"message":{"token":"abc","notification":{"title":"x","body":""}}}'])
  })
  await site('another company, and a template', { SMS_ADDRESS: `${place}/send.php`, SMS_FIELDS: 'api_token=PASSWORD&mobile=TO&sender=FROM&message=TEXT&unicode=1', SMS_PASSWORD: 'k&y', SMS_FROM: 'Shop', WHATSAPP_TEMPLATE: 'order', WHATSAPP_LANGUAGE: 'ur', ...whatsapp }, async post => {
    asked.length = 0
    is('sendSms', await post('/sms', { to: '+923001234567', text: 'TO=1' }), 'sent')
    is('own fields', [asked[0]?.who, asked[0]?.body], ['', 'api_token=k%26y&mobile=%2B923001234567&sender=Shop&message=TO%3D1&unicode=1'])
    is('sendWhatsApp', await post('/whatsapp', { to: '+923001234567', title: 'Order\n  ready' }), 'sent')
    is('the template', JSON.parse(asked[1]?.body ?? '{}').template, { name: 'order', language: { code: 'ur' }, components: [{ type: 'body', parameters: [{ type: 'text', text: 'Order ready' }, { type: 'text', text: '-' }] }] })
    answers['/v27.0/777/messages'] = [400, '{"error":{"message":"Outside the window","code":131047}}']
    is('WhatsApp says no', await post('/whatsapp', { to: '+923001234567', title: 'x' }), 'The company that sends the messages said no: Outside the window')
  })

  // The example of the guide: a change reaches an open page
  const page = readFileSync('docs/guide/supabase.md', 'utf8').replaceAll('\r\n', '\n').split('```js check\n').map(p => p.split('\n```')[0]).find(p => p.includes('follow('))
  writeFileSync(path.join(folder, 'live.an'), page + '\n')
  answers['/rest/v1/products?select=*&limit=100&offset=0&order=name'] = [200, '[{"id":1,"name":"Tea","price":5}]']
  const live = start(['run', path.join(folder, 'live.an')], { PORT: '27651', SUPABASE_URL: place, SUPABASE_KEY: 'k' })
  running.push(live)
  await live.until(() => lines.length, 90)
  is('the page of the guide', /Tea: 5/.test(await (await fetch('http://localhost:27651/')).text()), true)
  const news = []
  const line = new WebSocket('ws://localhost:27651/changes')
  line.onmessage = e => news.push(e.data)
  await new Promise((done, no) => (line.onopen = done, line.onerror = () => no(new Error('no line ' + live.text))))
  lines[0]?.change({ type: 'INSERT', record: { id: 2, name: 'Cake', price: 9 }, old_record: {} })
  await live.until(() => news.length, 10)
  is('an open page hears of the change', news, ['new'])
  line.close()
  await live.stop()
  lines.length = said.length = 0

  // Live changes
  notes = [{ id: 'old', text: 'Old', at: 5 }]
  const f = start(['run', path.join(here, 'follow.an')], { PLACE: String(server.address().port), FIRESTORE_EMULATOR_HOST: `localhost:${server.address().port}` })
  running.push(f)
  await f.until(() => lines.length && queries.length, 90)
  is('the address', said[0], '/realtime/v1/websocket?apikey=public-key&vsn=1.0.0')
  is('what is asked', said[1]?.payload, { config: { broadcast: { self: false }, presence: { key: '' }, postgres_changes: [{ event: '*', schema: 'public', table: 'teas', filter: 'city=eq."Lahore, old"' }] }, access_token: 'ticket-1' })
  lines[0]?.change({ type: 'INSERT', record: { id: 7, name: 'Chai "é"', price: 2.5, city: 'x' }, old_record: {} })
  lines[0]?.change({ type: 'UPDATE', record: { id: 7, name: 'Green', price: 3 }, old_record: { id: 7 } })
  lines[0]?.change({ type: 'DELETE', record: {}, old_record: { id: 7 } })
  await sleep(1500)
  notes.push({ id: 'a', text: 'New', at: 5 }, { id: 'b', text: 'Newer', at: 9 })
  await f.until(() => /Newer/.test(f.text), 10)
  firestoreStatus = 503
  await sleep(1500)
  firestoreStatus = 200
  notes.push({ id: 'c', text: 'Last', at: 9 })
  lines[0]?.s.destroy()
  await f.until(() => lines.length > 1 && /Last/.test(f.text) && /missed/.test(f.text), 20)
  lines[1]?.change({ type: 'INSERT', record: { id: 8, name: 'Black' }, old_record: {} })
  await f.until(() => /Black/.test(f.text), 10)
  is('teas', f.text.split(/\r?\n/).filter(l => l.startsWith('tea')), ['tea insert 7 Chai "é"', 'tea update 7 Green', 'tea delete 7 -', 'tea missed  -', 'tea insert 8 Black'])
  is('each', f.text.split(/\r?\n/).filter(l => l.startsWith('many')), ['many m0 T0', 'many m1 T1', 'many m2 T2', 'many m3 T3', 'many m4 T4', 'many m5 T5'])
  const at = 'projects/shop/databases/(default)/documents/'
  is('together', commits, [{ writes: [{ update: { name: at + 'notes/a b', fields: { id: { stringValue: '' }, text: { stringValue: 'He said "hi"' }, at: { integerValue: '3' } } } }, { delete: at + 'many/m1' }] }])
  is('notes', f.text.split(/\r?\n/).filter(l => l.startsWith('note')), ['note a New', 'note b Newer', 'note c Last'])
  await f.until(() => said.some(m => m.event === 'heartbeat'), 30)
  is('it says that it is still there', said.some(m => m.event === 'heartbeat'), true)
  refuse = 'Unable to subscribe'
  firestoreStatus = 403
  lines[1]?.s.destroy()
  await f.until(() => f.ended, 20)
  is('a no ends it', f.text.trim().split(/\r?\n/).slice(-2).sort(), ['Firebase: busy', 'Supabase does not send the changes of `teas`: Unable to subscribe'])
} finally {
  for (const one of running) if (!one.ended) await one.stop()
  server.close()
  try { rmSync(folder, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }) } catch {}
}
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
