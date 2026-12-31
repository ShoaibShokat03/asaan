// notify and inLanguage give each user the text in their own language, whoever sends it.
// node tests/features/user-language.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
import path from 'node:path'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan'))
const folder = path.resolve('build/user-language'), port = 21000 + Math.floor(Math.random() * 8000), program = folder + (windows ? '/site.exe' : '/site')
let bad = 0, count = 0
const is = (name, got, want) => { count++; if (JSON.stringify(got) !== JSON.stringify(want)) { bad++; console.log(`FAIL user-language: ${name}\n  got  ${JSON.stringify(got)}\n  want ${JSON.stringify(want)}`) } }
const wait = ms => new Promise(r => setTimeout(r, ms))
const until = async (what, ms = 10000) => { for (const end = Date.now() + ms; Date.now() < end; await wait(50)) if (await what()) return true; return false }
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })
fs.copyFileSync('tests/features/user-language.an', folder + '/site.an')
const tests = spawnSync(compiler, ['test', folder + '/site.an'], { encoding: 'utf8', cwd: folder })
is('asaan test', tests.status, 0)
const made = spawnSync(compiler, ['build', folder + '/site.an', '-o', program], { encoding: 'utf8' })
if (made.status) { console.log('FAIL user-language: build', made.stdout + made.stderr); process.exit(1) }

let server, said = ''
async function start() {
  said = ''
  server = spawn(program, [], { cwd: folder, windowsHide: true, env: { ...process.env, PORT: port, CORES: 1, SECRET_KEY: 'a long text only for this test 0123456789', ASAAN_CHECK_MEMORY: '1' } })
  server.ended = new Promise(r => server.on('exit', r))
  server.stdout.on('data', x => said += x); server.stderr.on('data', x => said += x)
  if (!await until(() => said.includes('Ctrl+C'))) { console.log('FAIL user-language: start', said); process.exit(1) }
}
const stop = () => { server.kill('SIGKILL'); return server.ended }

class Browser { // with its own cookies
  constructor(asks) { this.asks = asks; this.cookies = {} }
  send(method, where) {
    return new Promise(done => {
      const headers = { origin: `http://localhost:${port}`, cookie: Object.entries(this.cookies).map(c => c.join('=')).join('; ') }
      if (this.asks) headers['accept-language'] = this.asks
      const r = http.request(`http://localhost:${port}${where}`, { method, headers, agent: false }, a => {
        for (const c of a.headers['set-cookie'] ?? []) { const [, name, value] = /^([^=]+)=([^;]*)/.exec(c); this.cookies[name] = value }
        let text = ''; a.setEncoding('utf8'); a.on('data', x => text += x); a.on('end', () => done(`${a.statusCode} ${text}`))
      })
      r.on('error', e => done('0 ' + e)); r.end()
    })
  }
  get(where) { return this.send('GET', where) }
  async post(where) { const a = await this.send('POST', where); if (!a.startsWith('2')) is('POST ' + where, a, '2..'); return a }
}
const visitor = new Browser('en'), list = async id => JSON.parse((await visitor.get('/messages/' + id)).slice(4))
const say = async id => JSON.parse((await visitor.get('/for/' + id)).slice(4))
const ur = 'جلد آئیں'

await start()
const ali = new Browser('ur'), dora = new Browser('de-AT,de;q=0.8'), tom = new Browser('en')
for (const [who, name] of [[ali, 'ali'], [dora, 'dora'], [tom, 'tom']]) await who.post(`/in/${name}`), await who.get('/')

is('page of a user', (await ali.get('/')).includes(ur), true)
is('sender has no language', [await say(1), await say(2), await say(3)], [ur + ' / Come soon', 'Komm bald / Come soon', 'Come soon / Come soon'])
is('nobody with this id', await say(99), 'Come soon / Come soon')
for (const to of [1, 2, 3]) await dora.post(`/send/${to}/7`)
is('notify, Urdu', await list(1), [`آپ کا آرڈر 7 تیار ہے|shop: ${ur}`])
is('notify, German', await list(2), ['Bestellung 7 ist fertig|shop: Komm bald'])
is('notify, as in the code, from a German sender', await list(3), ['Your order 7 is ready|shop: Come soon'])
await dora.post('/plain/1')
is('text without t', (await list(1))[0], 'Plain|As it is')

is('codes', [await visitor.get('/say/ur'), await dora.get('/say/fr'), await dora.get('/say/de?n=4')], [`200 "${ur}"`, '200 "Come soon"', '200 "Bestellung 4 ist fertig"'])
is('wrong code', (await visitor.get('/say/' + encodeURIComponent('no language'))).slice(0, 3), '500')
is('goes on after it', await visitor.get('/say/de'), '200 "Komm bald"')

for (const id of [1, 2]) await tom.post('/remind/' + id)
is('in a job', await until(() => said.includes('reminded: ' + ur) && said.includes('reminded: Komm bald')), true)

// What was chosen counts more than what another browser of the same user asks for.
await tom.post('/choose/ur'); await tom.get('/')
is('chosen', await say(3), ur + ' / Come soon')
const phone = new Browser('de')
await phone.post('/in/tom'); await phone.get('/')
is('phone of the same user', await say(3), ur + ' / Come soon')
await phone.post('/choose/de'); await phone.get('/')
is('chosen again on the phone', await say(3), 'Komm bald / Come soon')
ali.asks = 'de'; await ali.get('/')
is('nothing chosen, so the last browser', await say(1), 'Komm bald / Come soon')
ali.asks = ''; await ali.get('/')
is('a program that asks for no language', await say(1), 'Komm bald / Come soon')

await stop(); await start()
is('after a new start', [await say(1), await say(2), await say(3)], ['Komm bald / Come soon', 'Komm bald / Come soon', 'Komm bald / Come soon'])
is('no warning and no memory left', said.split('\n').filter(l => /warning|memory|error/i.test(l)), [])
await stop()
for (let i = 0; i < 20; i++) try { fs.rmSync(folder, { recursive: true, force: true }); break } catch { await wait(100) }
console.log(`user-language: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
