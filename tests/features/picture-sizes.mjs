// The right size of a picture for each screen: uploads with `from`, and the storage with asaan/pictures. The storage is a stand-in in this file.
// node tests/features/picture-sizes.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import http from 'node:http'
import path from 'node:path'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build\\asaan.exe' : 'build/asaan'))
const folder = path.resolve('build/picture-sizes'), port = 21000 + Math.floor(Math.random() * 8000), program = folder + (windows ? '/site.exe' : '/site')
let bad = 0, count = 0
const is = (name, got, want) => { count++; if (JSON.stringify(got) !== JSON.stringify(want)) { bad++; console.log(`FAIL picture-sizes: ${name}\n  got  ${JSON.stringify(got)?.slice(0, 700)}\n  want ${JSON.stringify(want)?.slice(0, 700)}`) } }
const wait = ms => new Promise(r => setTimeout(r, ms))
fs.rmSync(folder, { recursive: true, force: true })
for (const f of ['uploads/7', 'other']) fs.mkdirSync(`${folder}/${f}`, { recursive: true })
fs.copyFileSync('tests/features/picture-sizes.an', folder + '/site.an')
fs.copyFileSync('tests/webp/photo.webp', folder + '/photo.webp')
fs.writeFileSync(folder + '/maker.an', `let photo = try await image.read("photo.webp")
try await photo.crop(1500, 1000).save("uploads/tea.jpg", quality: 90)
try await photo.crop(1400, 700).save("uploads/7/cake.png")
try await photo.crop(300, 200).save("uploads/small.jpg")
try await photo.crop(1500, 1000).save("secret.jpg")
`)
const run = spawnSync(compiler, ['run', 'maker.an'], { cwd: folder, encoding: 'utf8' })
is('making pictures', run.stderr, '')
const made = spawnSync(compiler, ['build', folder + '/site.an', '-o', program], { encoding: 'utf8' })
if (made.status) { console.log('FAIL picture-sizes: build', made.stdout + made.stderr); process.exit(1) }

const kept = new Map(); let full = 0
const storage = http.createServer((q, a) => {
  const parts = []; q.on('data', x => parts.push(x)); q.on('end', () => {
    const name = decodeURIComponent(q.url.split('?')[0]).replace('/shop/', '')
    if (q.method === 'PUT') { if (full && kept.size >= full) { a.writeHead(507); return a.end('<Error><Message>full</Message></Error>') } kept.set(name, Buffer.concat(parts)); return a.writeHead(200).end() }
    if (q.method === 'DELETE') { kept.delete(name); return a.writeHead(204).end() }
    a.writeHead(404).end()
  })
})
await new Promise(r => storage.listen(0, '127.0.0.1', r))
let said = ''
const server = spawn(program, [], { cwd: folder, windowsHide: true, env: { ...process.env, PORT: port, CORES: 1, STORAGE_URL: `http://127.0.0.1:${storage.address().port}`, ASAAN_CHECK_MEMORY: '1' } })
server.stdout.on('data', x => said += x); server.stderr.on('data', x => said += x)
for (let i = 0; i < 200 && !said.includes('Ctrl+C'); i++) await wait(50)
const get = async (where, accept = 'image/avif,image/webp,*/*', more = {}) => {
  const a = await fetch(`http://localhost:${port}${where}`, { headers: { accept, ...more } }), body = Buffer.from(await a.arrayBuffer())
  return { status: a.status, type: a.headers.get('content-type'), headers: a.headers, body, text: body.toString() }
}
const images = html => [...html.matchAll(/<img[^>]*>/g)].map(m => m[0])
const wide = b => b.toString('latin1', 8, 16) === 'WEBPVP8L' ? (b.readUInt32LE(21) & 0x3FFF) + 1 : b.toString('latin1', 12, 16) === 'VP8X' ? b.readUIntLE(24, 3) + 1 : b.toString('latin1', 12, 16) === 'VP8 ' ? b.readUInt16LE(26) & 0x3FFF : 0

// Uploads
let [one, two] = images((await get('/uploads?file=tea.jpg', 'text/html')).text)
is('its size and widths', [one.includes(' width="1500" height="1000"'), one.match(/srcset="([^"]*)"/)?.[1]], [true, '/photos/tea.jpg?w=320 320w, /photos/tea.jpg?w=640 640w, /photos/tea.jpg?w=960 960w, /photos/tea.jpg?w=1280 1280w, /photos/tea.jpg 1500w'])
is('without `from`, nothing is known', [two.includes('srcset'), two.includes('width=')], [false, false])
const whole = await get('/photos/tea.jpg'), small = await get('/photos/tea.jpg?w=640'), old = await get('/photos/tea.jpg?w=640', 'image/png,*/*')
is('the whole picture', [whole.status, whole.type, whole.body.equals(fs.readFileSync(folder + '/uploads/tea.jpg'))], [200, 'image/jpeg', true])
is('a small one', [small.status, small.type, wide(small.body), small.body.length < whole.body.length / 2], [200, 'image/webp', 640, true])
is('its headers', [small.headers.get('cache-control'), small.headers.get('vary'), small.headers.get('content-security-policy')?.includes('sandbox')], ['no-cache', 'Accept', true])
is('for an old browser', [old.type, old.body.length < whole.body.length], ['image/jpeg', true])
is('the browser has it already', (await get('/photos/tea.jpg?w=640', undefined, { 'if-none-match': small.headers.get('etag') })).status, 304)
is('a width that is not offered', (await get('/photos/tea.jpg?w=641')).body.length, whole.body.length)
;[one] = images((await get('/uploads?file=cake.png&user=7', 'text/html')).text)
is('a folder that is made while the program runs', [one.includes(' width="1400" height="700"'), one.includes('/photos/7/cake.png?w=960 960w')], [true, true])
is('a small copy from there', wide((await get('/photos/7/cake.png?w=960')).body), 960)
;[one] = images((await get('/uploads?file=small.jpg', 'text/html')).text)
is('a small picture needs no other sizes', [one.includes(' width="300" height="200"'), one.includes('srcset')], [true, false])
for (const file of ['../secret.jpg', '..%2Fsecret.jpg', 'none.jpg', '.env', '']) is(`nothing about ${file}`, /width=|srcset/.test(images((await get('/uploads?file=' + encodeURIComponent(file), 'text/html')).text)[0]), false)
is('another folder', [(await get('/photos/..%2Fsecret.jpg?w=640')).status, (await get('/photos/none.jpg?w=640')).status], [400, 404])
await wait(1100)
fs.copyFileSync(folder + '/uploads/7/cake.png', folder + '/uploads/new.png'); fs.copyFileSync(folder + '/uploads/small.jpg', folder + '/uploads/tea.jpg')
is('a file that was replaced', wide((await get('/photos/tea.jpg?w=640')).body), 300)

// The storage
const keep = async file => { const form = new FormData(); form.append('photo', new Blob([fs.readFileSync(file)]), path.basename(file)); const a = await fetch(`http://localhost:${port}/keep`, { method: 'POST', body: form }); return { status: a.status, text: await a.text() } }
const { text: name } = await keep(folder + '/secret.jpg'), start = name.replace('.webp', '')
is('the name says how big it is', /^photos\/[0-9a-f]{32}_1500x1000\.webp$/.test(name), true)
is('what is kept', [...kept].map(([n, b]) => [n.replace(start, ''), wide(b)]).sort(), [['-1280.webp', 1280], ['-320.webp', 320], ['-640.webp', 640], ['-960.webp', 960], ['.webp', 1500]])
let third
;[one, two, third] = images((await get('/stored?name=' + encodeURIComponent(name), 'text/html')).text)
const list = one.match(/srcset="([^"]*)"/)?.[1].split(', ') ?? []
is('links for each size', [list.map(l => l.split(' ')[1]), list.every(l => l.includes('X-Amz-Signature=') && l.includes('&amp;')), one.includes(' width="1500" height="1000"')], [['320w', '640w', '960w', '1280w', '1500w'], true, true])
is('a public address', two.includes(`https://cdn.myshop.com/${start}-640.webp 640w`), true)
is('addresses that are not safe stay out', third.match(/srcset="([^"]*)"/)?.[1], '/ok.png?a=1&amp;b=2 500w')
const forget = await fetch(`http://localhost:${port}/forget`, { method: 'POST', headers: { 'content-type': 'application/json' }, body: JSON.stringify({ name }) })
is('all sizes are removed', [forget.status, kept.size], [204, 0])
full = 3
is('when the storage is full, nothing stays', [(await keep(folder + '/secret.jpg')).status, kept.size], [500, 0])
fs.writeFileSync(folder + '/fake.jpg', Buffer.concat([Buffer.from([0xFF, 0xD8, 0xFF, 0xE0]), Buffer.alloc(3000)]))
is('a broken picture', [(await keep(folder + '/fake.jpg')).status >= 400, kept.size], [true, 0])
is('no mistakes in the log', said.split('\n').filter(l => /mistake in Asaan|not given back|AddressSanitizer/i.test(l)), [])
server.kill('SIGKILL'); storage.close(); await wait(200)
for (let i = 0; i < 20; i++) try { fs.rmSync(folder, { recursive: true, force: true }); break } catch { await wait(100) }
console.log(`picture-sizes: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
