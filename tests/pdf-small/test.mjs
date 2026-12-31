// pdf.shrink: PDF files that are made here become smaller, and keep their text, links and pictures. node tests/pdf-small/test.mjs [compiler]
import { spawnSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import zlib from 'node:zlib'
const compiler = path.resolve(process.argv[2] ?? (process.platform === 'win32' ? 'build/asaan.exe' : 'build/asaan')), folder = path.resolve('build/pdf-small')
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })
let good = 0, bad = 0
const is = (name, got, want) => { if (got === want) good++; else bad++, console.log(`FAIL ${name}\n  got  ${got}\n  want ${want}`) }
const b = s => Buffer.isBuffer(s) ? s : Buffer.from(s, 'latin1'), join = (...l) => Buffer.concat(l.map(b))
const run = (name, text) => { fs.writeFileSync(path.join(folder, name), text); const r = spawnSync(compiler, ['run', name], { cwd: folder, encoding: 'utf8', env: { ...process.env, ASAAN_CHECK_MEMORY: '1' } }); return r.stdout.replaceAll('\r', '') + r.stderr }

// A photo: soft colors with some noise
let seed = 5; const luck = n => (seed = seed * 1103515245 + 12345 & 0x7fffffff, (seed >> 8) % n)
const W = 1800, H = 1200, dots = Buffer.alloc(W * H * 3), gray = Buffer.alloc(W * H)
for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
  const at = (y * W + x) * 3, n = luck(9)
  dots[at] = x / W * 200 + n, dots[at + 1] = y / H * 200 + n, dots[at + 2] = 120 + n, gray[y * W + x] = x / W * 240 + n
}
const crc = zlib.crc32, part = (name, data) => { const n = Buffer.alloc(4), c = Buffer.alloc(4); n.writeUInt32BE(data.length); c.writeUInt32BE(crc(join(name, data))); return join(n, name, data, c) }
const head = Buffer.alloc(13); head.writeUInt32BE(W, 0); head.writeUInt32BE(H, 4); head[8] = 8; head[9] = 2
const rows = Buffer.alloc((W * 3 + 1) * H); for (let y = 0; y < H; y++) dots.copy(rows, y * (W * 3 + 1) + 1, y * W * 3, (y + 1) * W * 3)
fs.writeFileSync(path.join(folder, 'photo.png'), join('\x89PNG\r\n\x1A\n', part('IHDR', head), part('IDAT', zlib.deflateSync(rows, { level: 1 })), part('IEND', b(''))))
is('making a jpg', run('jpg.an', 'try await (try await image.read("photo.png")).save("photo.jpg", quality: 97)\n'), '')
const jpg = fs.readFileSync(path.join(folder, 'photo.jpg'))
// The note of a camera: turn it. Readers of PDF files do not
const turned = join(jpg.subarray(0, 2), Buffer.from([0xFF, 0xE1, 0, 34]), 'Exif\0\0MM\0*\0\0\0\x08\0\x01\x01\x12\0\x03\0\0\0\x01\0\x06\0\0\0\0\0\0', jpg.subarray(2))

const stream = (data, more = '') => join(`<< /Length ${b(data).length} ${more} >>\nstream\n`, data, '\nendstream')
const photo = (data, filter, space = '/DeviceRGB', more = '') => stream(data, `/Type /XObject /Subtype /Image /Width ${W} /Height ${H} /BitsPerComponent 8 /ColorSpace ${space} ${filter} ${more}`)
const screen = Buffer.alloc(400 * 300 * 3, 255); screen.fill(0, 1000, 9000)
const all = {
  1: '<< /Type /Catalog /Pages 2 0 R /Names << /A#20b (one \\(two\\) \\\\ \\r end) >> >>',
  2: '<< /Type /Pages /Count 2 /Kids [4 0 R 6 0 R] /MediaBox [0 0 600.5 -.25] >>',
  3: '<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>',
  4: '<< /Type /Page /Parent 2 0 R /Contents 5 0 R /Resources << /Font << /F1 3 0 R >> /XObject << /A 10 0 R /B 11 0 R /C 12 0 R /D 13 0 R /E 14 0 R >> >> /Annots [8 0 R] >>',
  5: stream('BT /F1 12 Tf 50 700 Td (First page) Tj ET q 200 0 0 100 0 0 cm /A Do Q '.repeat(1) + '% nothing nothing nothing nothing nothing\n'.repeat(40)),
  6: '<< /Type /Page /Parent 2 0 R /Contents 7 0 R /Resources << /Font << /F1 3 0 R >> >> >>',
  7: stream('BT /F1 12 Tf 50 700 Td (Second page) Tj ET'),
  8: '<< /Type /Annot /Subtype /Link /Rect [0 0 10 10] /A << /S /URI /URI (https://example.com/a) >> /P 4 0 R >>',
  9: '<< /Title (The title) >>',
  10: photo(turned, '/Filter /DCTDecode'),
  11: photo(zlib.deflateSync(dots, { level: 1 }), '/Filter [/FlateDecode]', '[/ICCBased 15 0 R]', '/SMask 16 0 R'),
  12: photo(zlib.deflateSync(gray, { level: 1 }), '/Filter /FlateDecode', '/DeviceGray'),
  13: stream(zlib.deflateSync(screen), '/Subtype /Image /Width 400 /Height 300 /BitsPerComponent 8 /ColorSpace /DeviceRGB /Filter /FlateDecode'),
  14: photo(jpg.subarray(0, 60000), '/Filter /DCTDecode /Decode [1 0 1 0 1 0]'), // turned colors: it stays
  15: stream('a profile', '/N 3'),
  16: stream(zlib.deflateSync(Buffer.alloc(W * H, 200)), `/Subtype /Image /Width ${W} /Height ${H} /BitsPerComponent 8 /ColorSpace /DeviceGray /Filter /FlateDecode`),
  17: stream('NOBODY USES THIS '.repeat(30)),
}
function classic(all, trailer = '/Info 9 0 R', root = 1) {
  let out = b('%PDF-1.4\n'); const at = {}, numbers = Object.keys(all).map(Number)
  for (const n of numbers) at[n] = out.length, out = join(out, `${n} 0 obj\n`, all[n], '\nendobj\n')
  const start = out.length
  return join(out, 'xref\n0 1\n0000000000 65535 f \n', numbers.map(n => `${n} 1\n${String(at[n]).padStart(10, '0')} 00000 n \n`).join(''), `trailer << /Size 50 /Root ${root} 0 R ${trailer} >>\nstartxref\n${start}\n%%EOF`)
}
const whole = classic(all), save = (name, data) => fs.writeFileSync(path.join(folder, name), data)
save('whole.pdf', whole)
save('signed.pdf', classic({ ...all, 1: '<< /Type /Catalog /Pages 2 0 R /AcroForm << /SigFlags 3 >> >>' }))
save('locked.pdf', classic(all, '/Encrypt << /Filter /Standard >>'))
save('other.pdf', 'hello')
save('lost.pdf', join(whole.subarray(0, whole.lastIndexOf('xref\n0 1')), 'trailer << /Root 1 0 R >>'))
const small = classic({ 1: all[1], 2: '<< /Type /Pages /Count 1 /Kids [6 0 R] >>', 3: all[3], 6: all[6], 7: all[7] }, '')
save('tiny.pdf', small)
fs.mkdirSync(path.join(folder, 'broken'))
const few = classic({ ...all, 10: all[13], 11: all[13], 12: all[13], 14: all[13] })
for (let i = 0; i < 300; i++) {
  let x = Buffer.from(few)
  if (i < 60) x = x.subarray(0, luck(x.length)); else for (let k = 0; k <= i % 9; k++) x[luck(x.length)] = luck(256)
  save(`broken/${i}.pdf`, x)
}
is('the program', run('small.an', `for name in ["whole", "lost", "tiny"] {
  try await pdf.shrink("{name}.pdf", to: "{name}-small.pdf", maxSide: 900)
  print("{name}: {(try await pdf.read("{name}-small.pdf")).join("|")}")
}
try await pdf.shrink("whole-small.pdf", to: "again.pdf", maxSide: 900)
print((try await pdf.read("again.pdf")).length)
for name in ["signed", "locked", "other", "missing"] {
  await pdf.shrink("{name}.pdf", to: "never.pdf") catch err { print("{name}: {err.message}") }
}
await pdf.shrink("whole.pdf", to: "never.pdf", max: "10 kb") catch err { print(err.message) }
await pdf.shrink("whole.pdf", to: "never.pdf", quality: 0) catch err { print(err.message) }
await pdf.shrink("whole.pdf", to: "never.pdf", maxSide: 2) catch err { print(err.message) }
let doc = Pdf("Own")
doc.heading("Own file")
doc.text("${process.platform === 'win32' ? "پاکستان" : "Pakistan"}")
try await doc.save("own.pdf")
try await pdf.shrink("own.pdf", to: "own-small.pdf")
print((try await pdf.read("own-small.pdf")).join("") == (try await pdf.read("own.pdf")).join(""))
for i in 0..299 {
  await pdf.shrink("broken/{i}.pdf", to: "broken/small.pdf") catch err { continue }
}
print("no broken file stops it")
`), `whole: First page|Second page
lost: First page|Second page
tiny: Second page
2
signed: This PDF file is signed. A smaller copy would lose the signature
locked: This PDF file is locked with a password. Save it without one, then read it
other: This is not a PDF file
missing: The file \`missing.pdf\` was not found
This PDF file is bigger than the limit. The limit is 10 kb
\`quality\` must be 1 to 100
\`maxSide\` must be 100 to 30000
true
no broken file stops it
`)

// Reads the new file: its list of places, and each thing
function things(data) {
  const text = data.toString('latin1'), start = +text.slice(text.lastIndexOf('startxref') + 9).trim().split(/\s/)[0]
  const one = at => {
    const n = parseInt(text.slice(at)), from = text.indexOf('<<', at), s = text.indexOf('>>\nstream\n', from), dict = text.slice(from, s + 2), len = +dict.match(/\/Length (\d+)>>$/)[1], raw = data.subarray(s + 10, s + 10 + len)
    if (text.slice(s + 10 + len, s + 27 + len) !== '\nendstream\nendobj') throw Error('the length of ' + n)
    return { n, dict, raw, data: dict.includes('/Filter/FlateDecode/Length') ? zlib.inflateSync(raw) : raw }
  }
  const list = one(start), size = +list.dict.match(/\/Size (\d+)/)[1], out = { list }
  for (let i = 1; i < size; i++) {
    const row = list.data.subarray(i * 7, i * 7 + 7), at = row.readUInt32BE(1)
    if (row[0] === 1) out[i] = one(at); else if (row[0] === 2) out[i] = { holder: at, index: row.readUInt16BE(5) }; else throw Error('no place for ' + i)
    if (row[0] === 1 && out[i].n !== i) throw Error('wrong place for ' + i)
  }
  for (const [i, t] of Object.entries(out)) if (t.holder) {
    const h = out[t.holder], first = +h.dict.match(/\/First (\d+)/)[1], numbers = h.data.toString('latin1', 0, first).trim().split(' ').map(Number)
    if (numbers[t.index * 2] !== +i) throw Error('wrong number for ' + i)
    t.dict = h.data.toString('latin1', first + numbers[t.index * 2 + 1]).split('\n')[0]
  }
  return out
}
if (fs.existsSync(path.join(folder, 'whole-small.pdf'))) {
  const file = fs.readFileSync(path.join(folder, 'whole-small.pdf')), t = things(file), list = Object.values(t), text = list.map(x => x.dict).join('\n')
  is(`much smaller: ${whole.length} to ${file.length}`, file.length < whole.length / 8, true)
  const pictures = list.filter(x => x.dict.includes('/Subtype/Image'))
  is('pictures', pictures.map(x => `${x.dict.match(/Width (\d+)/)[1]}x${x.dict.match(/Height (\d+)/)[1]} ${x.dict.match(/Filter\/(\w+)/)[1]}`).join(', '), '900x600 DCTDecode, 900x600 DCTDecode, 900x600 DCTDecode, 400x300 FlateDecode, 1800x1200 DCTDecode, 1800x1200 FlateDecode')
  is('the text in names', text.includes('/A#20b(one \\(two\\) \\\\ \\r end)'), true)
  is('the link', text.includes('/URI(https://example.com/a)'), true)
  is('the title', text.includes('/Title(The title)') && /\/Info \d+ 0 R/.test(t.list.dict), true)
  is('the size of the pages', text.includes('/MediaBox[ 0 0 600.5 -0.25]'), true)
  is('nobody uses it', list.some(x => x.data?.includes('NOBODY')), false)
  pictures.slice(0, 3).forEach((x, i) => fs.writeFileSync(path.join(folder, `out${i}.jpg`), x.raw))
  is('the pictures', run('look.an', `for i in 0..2 {
  let p = try await image.read("out{i}.jpg")
  print("{p.width} x {p.height}")
}
`), '900 x 600\n'.repeat(3))
}
is('a small file stays the same', fs.readFileSync(path.join(folder, 'tiny-small.pdf')).length <= small.length, true)
is('an error writes nothing', fs.existsSync(path.join(folder, 'never.pdf')), false)
console.log(bad ? `pdf-small: ${bad} of ${good + bad} failed` : `pdf-small: ${good} good`)
process.exit(bad ? 1 : 0)
