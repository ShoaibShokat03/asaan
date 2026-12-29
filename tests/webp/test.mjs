// WebP pictures: the samples were made with another program, and each has a png of how it must look.
// Then small copies of pictures on a website. node tests/webp/test.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import zlib from 'node:zlib'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build/asaan.exe' : 'build/asaan'))
const folder = path.resolve('build/webp'), here = path.resolve('tests/webp')
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(path.join(folder, 'made'), { recursive: true })
let good = 0, bad = 0
const is = (name, got, want) => { if (got === want) good++; else bad++, console.log(`FAIL ${name}\n  got  ${got}\n  want ${want}`) }

function png(file) { // gives { w, h, dots } with 4 bytes for a dot
  const data = fs.readFileSync(file), parts = []
  let w, h, kind, colors, clear, size
  for (let at = 8; at < data.length;) {
    const n = data.readUInt32BE(at), name = data.toString('latin1', at + 4, at + 8), body = data.subarray(at + 8, at + 8 + n)
    if (name === 'IHDR') w = body.readUInt32BE(0), h = body.readUInt32BE(4), size = body[8], kind = body[9]
    if (name === 'PLTE') colors = body
    if (name === 'tRNS') clear = body
    if (name === 'IDAT') parts.push(body)
    at += n + 12
  }
  const raw = zlib.inflateSync(Buffer.concat(parts)), each = { 0: 1, 2: 3, 3: 1, 4: 2, 6: 4 }[kind], row = Math.ceil(w * each * size / 8), step = Math.max(1, each * size / 8)
  const lines = Buffer.alloc(row * h), dots = Buffer.alloc(w * h * 4)
  for (let y = 0; y < h; y++) for (let x = 0; x < row; x++) {
    const a = x >= step ? lines[y * row + x - step] : 0, b = y ? lines[(y - 1) * row + x] : 0, c = x >= step && y ? lines[(y - 1) * row + x - step] : 0
    const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c)
    lines[y * row + x] = raw[y * (row + 1) + 1 + x] + [0, a, b, a + b >> 1, pa <= pb && pa <= pc ? a : pb <= pc ? b : c][raw[y * (row + 1)]]
  }
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const at = y * row + x * each, o = (y * w + x) * 4, few = size < 8 ? lines[y * row + (x * size >> 3)] >> (8 - size - (x * size & 7)) & (1 << size) - 1 : lines[at]
    dots.set(kind === 6 ? lines.subarray(at, at + 4) : kind === 2 ? [...lines.subarray(at, at + 3), 255] : kind === 3 ? [...colors.subarray(few * 3, few * 3 + 3), clear?.[few] ?? 255] : [few, few, few, 255], o)
    if (!dots[o + 3]) dots.fill(0, o, o + 4) // nobody sees its colour
  }
  return { w, h, dots }
}
function compare(name, file, sample, most) { // most: the average difference
  const a = png(file), b = png(sample)
  if (a.w !== b.w || a.h !== b.h) return is(name, `${a.w} x ${a.h}`, `${b.w} x ${b.h}`)
  let sum = 0
  for (let i = 0; i < a.dots.length; i++) {
    const cover = i % 4 === 3 ? 1 : b.dots[i | 3] / 255 // a colour counts as much as it covers
    sum += Math.abs(a.dots[i] - b.dots[i]) * cover
  }
  sum /= a.dots.length
  is(`${name}: ${sum.toFixed(2)}`, sum <= most, true)
}

const names = ['photo', 'strong', 'clear', 'exact', 'colors', 'dot', 'turned', 'moving']
for (const n of names) fs.copyFileSync(path.join(here, n + '.webp'), path.join(folder, n + '.webp'))
const ran = spawnSync(compiler, ['run', path.join(here, 'webp.an')], { cwd: folder, encoding: 'utf8' })
is('the program', ran.stdout.replaceAll('\r', '') + ran.stderr, `photo: 61 x 45
strong: 48 x 33
clear: 40 x 40
exact: 50 x 37
colors: 33 x 21
dot: 1 x 1
turned: 24 x 40
moving: 30 x 20
small: 30 x 22
from a jpg: 20
This picture is broken or not complete
This picture is broken or not complete
A picture can only be saved as jpg, png or webp, like: photo.jpg
\`quality\` must be 1 to 100
A webp picture can have at most 16383 dots on each side
`)
for (const n of names) {
  const sample = path.join(here, n + '.png'), made = path.join(folder, 'made', n)
  compare(`${n} is read`, made + '.png', sample, 0.5)
  compare(`${n} is written exactly`, made + '-again.png', sample, 0.5)
  compare(`${n} is written with a loss`, made + '-lossy.png', sample, 16)
  is(`${n} is a webp`, fs.readFileSync(made + '.webp').toString('latin1', 8, 16), 'WEBPVP8L')
}

// ---------- A website ----------

const site = path.join(folder, 'site'), port = 8931
fs.mkdirSync(path.join(site, 'public'), { recursive: true })
const maker = path.join(folder, 'maker.an')
fs.writeFileSync(maker, `let photo = try await image.read("photo.webp")
try await photo.crop(61, 40).save("made/part.png")
try await photo.crop(1500, 1000).save("site/public/big.jpg", quality: 90)
try await photo.crop(1500, 1000).save("site/public/draw.png")
try await photo.crop(1500, 1000).save("site/public/other.webp", quality: 95)
`)
is('making pictures', spawnSync(compiler, ['run', maker], { cwd: folder, encoding: 'utf8' }).stderr, '')
fs.copyFileSync(path.join(here, 'site.an'), path.join(site, 'site.an'))
const exe = path.join(site, windows ? 'site.exe' : 'site')
const built = spawnSync(compiler, ['build', 'site.an', '-o', exe], { cwd: site, encoding: 'utf8' })
is('building the website', built.status, 0)
if (!built.status) {
  const server = spawn(exe, { cwd: site, env: { ...process.env, PORT: port, ASAAN_NO_BROWSER: '1' }, stdio: 'ignore' })
  const get = (address, accept, more = {}) => fetch(`http://localhost:${port}${address}`, { headers: { accept, ...more } })
  try {
    let page
    for (let i = 0; i < 100 && !page; i++) page = await get('/', 'text/html').catch(() => new Promise(r => setTimeout(r, 100)))
    const html = await page.text()
    if (windows) {
      for (const n of ['big.jpg', 'draw.png', 'other.webp']) {
        is(`${n} has small copies`, html.includes(`/${n}?w=640 640w`), true)
        const type = { jpg: 'image/jpeg', png: 'image/png', webp: 'image/webp' }[n.split('.')[1]]
        const now = await get(`/${n}?w=640`, 'image/avif,image/webp,*/*'), old = await get(`/${n}?w=640`, 'image/png,*/*')
        const a = Buffer.from(await now.arrayBuffer()), b = Buffer.from(await old.arrayBuffer())
        is(`${n} for a new browser`, `${now.status} ${now.headers.get('content-type')} ${a.toString('latin1', 8, 12)}`, '200 image/webp WEBP')
        is(`${n} for an old browser`, `${old.status} ${old.headers.get('content-type')}`, `200 ${type}`)
        if (n !== 'other.webp') {
          is(`${n} says that the answer changes`, `${now.headers.get('vary')} ${old.headers.get('vary')}`, 'Accept Accept')
          is(`${n} is smaller as webp (${a.length} and ${b.length})`, a.length < b.length, true)
          is(`${n} has two tags`, now.headers.get('etag') !== old.headers.get('etag'), true)
        }
        is(`${n} is known`, (await get(`/${n}?w=640`, 'image/webp', { 'if-none-match': now.headers.get('etag') })).status, 304)
      }
    }
    const form = new FormData()
    form.append('photo', new Blob([fs.readFileSync(path.join(site, 'public/big.jpg'))]), 'me.jpg')
    const sent = await fetch(`http://localhost:${port}/send`, { method: 'POST', body: form }), name = JSON.parse(await sent.text())
    is('an upload becomes a webp', /^[0-9a-f]+\.webp$/.test(name) && fs.readFileSync(path.join(site, 'uploads', name)).toString('latin1', 8, 12), 'WEBP')
  } finally { server.kill() }
}
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
