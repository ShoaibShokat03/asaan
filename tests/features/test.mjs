// goTo with values, flash, pager, the documents of apis, installing on a phone, and the commands routes and logs.
// node tests/features/test.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
const windows = process.platform === 'win32', compiler = process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan')
const root = process.cwd(), folder = root + '/build/features-test', port = 21000 + Math.floor(Math.random() * 8000), site = `http://localhost:${port}`
let bad = 0, count = 0
const check = (name, ok, more) => { count++; if (!ok) { bad++; console.log(`FAIL features: ${name}`, more ?? '') } }
const wait = ms => new Promise(r => setTimeout(r, ms))
const run = (...args) => { const r = spawnSync(compiler, args, { encoding: 'utf8', env: { ...process.env, ASAAN_CHECK_MEMORY: '1' } }); return { code: r.status, text: (r.stdout + r.stderr).replaceAll('\r', '') } }
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })

const visits = run('test', 'tests/features/visit.an')
check('visit in tests', visits.code === 0 && visits.text.includes('6 passed, 0 failed'), visits.text)

const steps = run('test', 'tests/features/before.an')
check('before, after and rules of groups', steps.code === 0 && steps.text.includes('3 passed, 0 failed'), steps.text)

const files = run('test', 'tests/features/group-files.an')
check('one group in several files', files.code === 0 && files.text.includes('3 passed, 0 failed'), files.text)

const texts = run('test', 'tests/features/markdown.an')
check('markdown', texts.code === 0 && texts.text.includes('4 passed, 0 failed'), texts.text)

const events = run('test', 'tests/features/events.an')
check('events', events.code === 0 && events.text.includes('3 passed, 0 failed'), events.text)

const trash = run('test', 'tests/features/trash.an')
check('trash', trash.code === 0 && trash.text.includes('5 passed, 0 failed'), trash.text)

const history = run('test', 'tests/features/history.an')
check('history', history.code === 0 && history.text.includes('5 passed, 0 failed'), history.text)

const testdata = run('test', 'tests/features/testdata.an')
check('testData', testdata.code === 0 && testdata.text.includes('2 passed, 0 failed'), testdata.text)

const owned = run('check', 'tests/features/owner-sql.an')
check('SQL with owned rows', owned.code === 0, owned.text)
const table = run('test', 'tests/features/table.an')
check('dataTable', table.code === 0 && table.text.includes('9 passed, 0 failed'), table.text)

const routes = run('routes', 'tests/features/site.an')
check('asaan routes', routes.code === 0 && /^GET +\/admin\/all +api +role "admin" /m.test(routes.text) && /^DELETE +\/items\/\{id\} +api +signed-in users /m.test(routes.text) && /^GET +\/mine +api +a token /m.test(routes.text) && /^GET +\/ +page +everybody +.*site\.an, line \d+$/m.test(routes.text), routes.text)

const program = folder + (windows ? '/site.exe' : '/site')
const made = run('build', 'tests/features/site.an', '-o', program)
if (made.code) { console.log('FAIL features: build', made.text); process.exit(1) }

const visit = (path, { method, body, cookie, headers } = {}) => new Promise(done => {
  const text = body && new URLSearchParams(body).toString()
  const r = http.request(site + path, { agent: false, method: method ?? (body ? 'POST' : 'GET'), headers: { ...(body && { 'content-type': 'application/x-www-form-urlencoded', 'content-length': Buffer.byteLength(text), origin: site }), ...(cookie && { cookie }), ...headers } }, a => {
    let all = ''; a.setEncoding('utf8'); a.on('data', x => all += x)
    a.on('end', () => done({ status: a.statusCode, text: all, to: a.headers.location, type: a.headers['content-type'], cookie: (a.headers['set-cookie'] ?? []).map(c => c.split(';')[0]).join('; '), set: a.headers['set-cookie'] ?? [] })) })
  r.on('error', e => done({ status: 0, text: '' + e, set: [], cookie: '' })); r.setTimeout(5000, () => r.destroy(new Error('too slow'))); r.end(text)
})
async function start(more = {}) {
  const s = { said: '' }
  s.program = spawn(program, [], { cwd: folder, env: { ...process.env, PORT: port, ASAAN_CHECK_MEMORY: '1', ...more } })
  s.ended = new Promise(r => s.program.on('exit', code => r(s.code = code)))
  s.program.stdout.on('data', x => s.said += x); s.program.stderr.on('data', x => s.said += x)
  for (let i = 0; i < 100 && !s.said.includes('Ctrl+C') && s.code === undefined; i++) await wait(100)
  return s
}
async function stop(s) { await visit('/-stop'); return Promise.race([s.ended, wait(12000).then(() => 'still runs')]) }

let s = await start()
// goTo with values
const go = async id => (await visit('/go', { body: { id } })).to
check('values go into the address', await go(1) === '/p/1?word=x+y%26z' || await go(1) === '/p/1?word=x%20y%26z', await go(1))
const two = await go(2)
check('a list, an enum, a bool and a time', /^\/\?tag=red&tag=blue&size=Big&n=5&ok=true&day=\d{4}-/.test(two), two)
check('the page reads them', (await visit(two)).text.includes('tags red|blue size Big n 5 ok true false'))
check('null is left out, and # stays last', await go(3) === '/?n=9#end', await go(3))
check('an address that is not fixed', await go(4) === '/thanks?a=1&a=2&b=1.5', await go(4))

// flash
const saved = await visit('/save', { body: {} }), once = await visit(saved.to, { cookie: saved.cookie })
check('flash text is there, and safe', once.text.includes('Saved &lt;b&gt;') && once.text.includes('role="status"'), once.text)
check('flash removes itself', once.set.some(c => c.startsWith('asaan_flash') && /max-age=0|1970/i.test(c)), once.set)
check('nobody else sees it', !(await visit('/')).text.includes('Saved'))
const order = await visit('/order', { body: {} })
check('another page does not take it', !(await visit('/', { cookie: order.cookie })).set.some(c => c.startsWith('asaan_flash')))
check('flash object', (await visit('/thanks', { cookie: order.cookie })).text.includes('order 7 Tea 2.5'))
check('only once', (await visit('/thanks', { cookie: order.cookie })).text.includes('nothing'))
check('never from the address', (await visit('/thanks?order=%7B%22id%22%3A1%7D')).text.includes('nothing'))

// pager
const pager = async path => [...(await visit(path)).text.matchAll(/<nav class="an-pager[^>]*>.*?<\/nav>/gs)].map(m => m[0])
let p = await pager('/list?page=2&word=a%26b&word=c')
check('pager keeps the other values', p[0].includes('rel="prev" href="/list?word=a%26b&amp;word=c&amp;page=1"') && p[0].includes('2 / 5') && p[0].includes('page=3"'), p[0])
check('one page: hidden', p[1].includes('hidden=""') && p[1].includes('alone'), p[1])
p = await pager('/list?page=5'); check('last page', p[0].includes('aria-disabled="true">Next') && p[0].includes('5 / 5'), p[0])
p = await pager('/list?page=99'); check('after the last page, back goes to the last', p[0].includes('page=5"') && !p[0].includes('rel="next"'), p[0])
p = await pager('/parts?part=2'); check('another name, and no size', p[0].includes('part=1"') && p[0].includes('2 / 3'), p[0])
p = await pager('//evil.example/list?page=2'); check('never to another website', !p.some(x => x.includes('href="//')), p)

// The documents of the apis
const docs = async cookie => JSON.parse((await visit('/docs/docs.json', { cookie })).text)
const all = d => Object.entries(d.paths).flatMap(([path, m]) => Object.keys(m).map(k => `${k} ${path}`)).sort().join()
const signIn = async email => (await visit('/login', { body: { email } })).cookie
const everybody = await docs(), user = await docs(await signIn('b')), admin = await docs(await signIn('a'))
check('the page, before /{name}', (await visit('/docs')).text.includes('My &quot;shop&quot;: apis') && (await visit('/docs/docs.js')).type.startsWith('text/javascript') && (await visit('/docs/docs.css')).type.startsWith('text/css'))
check('a visitor sees only what is public', !/admin|mine|delete/.test(all(everybody)) && !JSON.stringify(everybody).includes('admin') && !everybody.components, all(everybody))
check('a user sees more, but not the apis of an admin', all(user).includes('delete /items/{id}') && all(user).includes('get /mine') && !JSON.stringify(user).includes('admin'), all(user))
check('an admin sees all', all(admin).includes('get /admin/all'), all(admin))
const item = everybody.paths['/items/{id}'].get, post = everybody.paths['/items'].post.requestBody.content['application/json'].schema
check('inputs of an address', item.parameters[0].in === 'path' && item.parameters[0].schema.minimum === 1 && item.parameters[1].in === 'query' && !item.parameters[2].required && item.parameters[2].schema.enum.join() === 'Small,Big', JSON.stringify(item))
check('inputs of a body', post.required.join() === 'name,price' && post.properties.name.maxLength === 20 && post.properties.price.type === 'string', JSON.stringify(post))
check('a file', everybody.paths['/photo'].post.requestBody.content['multipart/form-data'].schema.properties.photo.format === 'binary')

// Installing on a phone
const manifest = JSON.parse((await visit('/manifest.webmanifest')).text), home = (await visit('/')).text
check('manifest', manifest.name === 'My "shop"' && manifest.display === 'standalone' && manifest.icons[0].src === '/icon.png' && manifest.icons[0].sizes === '192x192', manifest)
check('in the head', home.includes('<link rel="manifest" href="/manifest.webmanifest">') && home.includes('<link rel="apple-touch-icon" href="/icon.png">'))

// asaan logs
await visit('/wrong/geheim?q=private'); await visit('/wrong/geheim'); await visit('/wrong/slow')
await visit('/pay', { body: { card: '4111222' } }); await visit('/pay2', { body: { card: '4111222' } })
check('the terminal has it all', s.said.includes('Card 4111222 refused'), s.said)
const file = fs.readFileSync(folder + '/app.log', 'utf8'), logs = run('logs', folder + '/site.an').text
check('no private values in the log', !/geheim|private|4111222/.test(file) && file.includes('GET /wrong/{code}') && file.includes('Card ... refused'), file)
check('asaan logs', /GET \/wrong\/\{code\} {2}2 times\n {2}Position 6 is not in this list.*\n {2}in .*site\.an, line \d+/.test(logs) && /slow: 1\.\d seconds/.test(logs), logs)
fs.appendFileSync(folder + '/app.log', 'x'.repeat(1 << 20) + '\n')
await visit('/pay', { body: { card: '1' } })
check('the log cannot grow for ever', fs.statSync(folder + '/app.log').size < 1000 && fs.existsSync(folder + '/app.log.old'))
check('ends clean', await stop(s) === 0, s.said.slice(-600))

// More programs, more connections, and settings that are switched off
s = await start({ CORES: '3', SAVE_LOGS: 'off', API_DOCS: 'off', MAX_CONNECTIONS: '50', DB_CONNECTIONS: '12' })
check('starts with 3 cores', s.said.includes('It uses 3 cores'), s.said)
let good = 0
for (let i = 0; i < 20; i++) {
  const o = await visit('/order', { body: {} })
  if ((await visit('/thanks', { cookie: o.cookie })).text.includes('order 7') && (await visit('/thanks', { cookie: o.cookie })).text.includes('nothing')) good++
}
check('flash between copies', good === 20, good)
check('documents can be switched off', !(await visit('/docs')).text.includes('apis') && (await visit('/docs/docs.json')).status === 404)
fs.rmSync(folder + '/app.log', { force: true }); await visit('/pay', { body: { card: '1' } })
check('the log can be switched off', !fs.existsSync(folder + '/app.log'))
check('ends clean with cores', await stop(s) === 0, s.said.slice(-600))
for (const [name, value] of [['DB_CONNECTIONS', '0'], ['DB_CONNECTIONS', '33'], ['MAX_CONNECTIONS', '5'], ['API_DOCS', 'docs']]) {
  s = await start({ [name]: value })
  check(`${name}=${value} is refused`, s.code > 0 && s.said.includes(name === 'API_DOCS' ? 'apiDocs' : name), s.said)
  s.program.kill()
}
console.log(`features: ${count - bad} passed, ${bad} failed`)
process.exit(bad ? 1 : 0)
