// GIF pictures: made here, read by Asaan, saved as png, and compared dot by dot. node tests/gif/test.mjs [compiler]
import { spawnSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
import zlib from 'node:zlib'
const compiler = path.resolve(process.argv[2] ?? (process.platform === 'win32' ? 'build/asaan.exe' : 'build/asaan')), folder = path.resolve('build/gif-test')
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })
let good = 0, bad = 0
const is = (name, got, want) => { if (got === want) good++; else bad++, console.log(`FAIL ${name}\n  got  ${got}\n  want ${want}`) }
const two = n => [n & 255, n >> 8]

function pack(list, first) { // the words of GIF
  const out = []; let kept = 0, bits = 0, size, next, words
  const put = code => { kept |= code << bits; bits += size; while (bits >= 8) out.push(kept & 255), kept >>>= 8, bits -= 8 }
  const clear = () => { size ??= first + 1; put(1 << first); size = first + 1; next = (1 << first) + 2; words = new Map() }
  clear()
  let now = String(list[0]), code = list[0]
  for (const n of list.slice(1)) {
    const longer = now + ',' + n
    if (words.has(longer)) { now = longer; code = words.get(longer); continue }
    put(code)
    if (next < 4096) { words.set(longer, next++); if (next - 1 === 1 << size && size < 12) size++ } else clear()
    now = String(n); code = n
  }
  put(code); put((1 << first) + 1); if (bits) out.push(kept & 255)
  const blocks = []
  for (let i = 0; i < out.length; i += 255) blocks.push(Math.min(255, out.length - i), ...out.slice(i, i + 255))
  return [first, ...blocks, 0]
}

// dot(x, y): the number of the color. part: [left, top, width, height] of the piece with dots
function make(name, w, h, bits, dot, { turns, clear, part = [0, 0, w, h], own, second } = {}) {
  const colors = [...Array(1 << bits).keys()].map(i => [i * 37 & 255, i * 91 + 20 & 255, 255 - i * 13 & 255])
  const [left, top, wide, high] = part, rows = [...Array(high).keys()]
  const order = turns ? [...rows.filter(y => y % 8 === 0), ...rows.filter(y => y % 8 === 4), ...rows.filter(y => y % 4 === 2), ...rows.filter(y => y % 2 === 1)] : rows
  const list = order.flatMap(y => [...Array(wide).keys()].map(x => dot(x, y)))
  const table = colors.flat(), piece = data => [0x2C, ...two(left), ...two(top), ...two(wide), ...two(high), (turns ? 0x40 : 0) | (own ? 0x80 | bits - 1 : 0), ...(own ? table : []), ...pack(data, Math.max(2, bits))]
  const file = [...Buffer.from('GIF89a'), ...two(w), ...two(h), own ? 0 : 0x80 | bits - 1, 0, 0, ...(own ? [] : table), 0x21, 0xFE, 3, 65, 66, 67, 0,
    ...(clear === undefined ? [] : [0x21, 0xF9, 4, 1, 0, 0, clear, 0]), ...piece(list), ...(second ? piece(list.map(() => 0)) : []), 0x3B]
  fs.writeFileSync(path.join(folder, name + '.gif'), Buffer.from(file))
  const want = Buffer.alloc(w * h * 4)
  for (const y of rows) for (let x = 0; x < wide; x++) { const n = dot(x, y); if (n !== clear && y + top < h && x + left < w) want.set([...colors[n], 255], ((y + top) * w + x + left) * 4) }
  return { name, w, h, want }
}

function png(file) {
  const data = fs.readFileSync(file), parts = []; let w, h, kind
  for (let at = 8; at < data.length;) {
    const n = data.readUInt32BE(at), name = data.toString('latin1', at + 4, at + 8), body = data.subarray(at + 8, at + 8 + n)
    if (name === 'IHDR') w = body.readUInt32BE(0), h = body.readUInt32BE(4), kind = body[9]
    if (name === 'IDAT') parts.push(body)
    at += n + 12
  }
  const raw = zlib.inflateSync(Buffer.concat(parts)), step = kind === 6 ? 4 : 3, row = w * step, lines = Buffer.alloc(row * h), dots = Buffer.alloc(w * h * 4)
  for (let y = 0; y < h; y++) for (let x = 0; x < row; x++) {
    const a = x >= step ? lines[y * row + x - step] : 0, b = y ? lines[(y - 1) * row + x] : 0, c = x >= step && y ? lines[(y - 1) * row + x - step] : 0
    const p = a + b - c, pa = Math.abs(p - a), pb = Math.abs(p - b), pc = Math.abs(p - c)
    lines[y * row + x] = raw[y * (row + 1) + 1 + x] + [0, a, b, a + b >> 1, pa <= pb && pa <= pc ? a : pb <= pc ? b : c][raw[y * (row + 1)]]
  }
  for (let i = 0; i < w * h; i++) { dots.set(lines.subarray(i * step, i * step + step), i * 4); if (step === 3) dots[i * 4 + 3] = 255; if (!dots[i * 4 + 3]) dots.fill(0, i * 4, i * 4 + 4) }
  return { w, h, dots }
}

let seed = 7; const luck = n => (seed = seed * 1103515245 + 12345 & 0x7fffffff, (seed >> 8) % n)
const noise = [...Array(300 * 200)].map(() => luck(256))
const all = [
  make('plain', 40, 30, 4, (x, y) => (x >> 2) + y & 15), make('one', 1, 1, 1, () => 1), make('two', 9, 5, 1, (x, y) => x + y & 1),
  make('full', 300, 200, 8, (x, y) => noise[y * 300 + x]), // the list of words gets full more than once
  make('same', 200, 200, 3, () => 5), make('turns', 33, 27, 5, (x, y) => x * y & 31, { turns: true }), make('low', 10, 3, 2, (x, y) => x & 3, { turns: true }),
  make('clear', 30, 20, 3, (x, y) => x > 9 && y > 5 ? 6 : 2, { clear: 6 }), make('part', 30, 20, 4, (x, y) => x & 15, { part: [5, 4, 12, 9], own: true }),
  make('outside', 20, 20, 4, (x, y) => y & 15, { part: [10, 12, 30, 30] }), make('moving', 25, 25, 6, (x, y) => x + y & 63, { second: true })]
// Broken files must give an error, or a picture, and never stop the program
const whole = fs.readFileSync(path.join(folder, 'turns.gif'))
fs.mkdirSync(path.join(folder, 'broken'))
for (let i = 0; i < 400; i++) {
  let b = Buffer.from(whole)
  if (i < 100) b = b.subarray(0, luck(b.length)); else for (let k = 0; k <= i % 4; k++) b[luck(i < 250 ? 140 : b.length)] = luck(256)
  fs.writeFileSync(path.join(folder, 'broken', i + '.gif'), b)
}
// The size of the first word, which must be 1 to 8. It stands after the head, 32 colors, a note and the place of the part
const sizeAt = 13 + 32 * 3 + 7 + 10
is('the size is there', whole[sizeAt], 5)
;[0, 9, 29, 45, 128, 255].forEach((n, i) => { const b = Buffer.from(whole); b[sizeAt] = n; fs.writeFileSync(path.join(folder, 'broken', 'size' + i + '.gif'), b) })
fs.writeFileSync(path.join(folder, 'gif.an'), `for name in ${JSON.stringify(all.map(a => a.name))} {
  let picture = try await image.read("{name}.gif")
  print("{name} {picture.width} x {picture.height}")
  try await picture.save("{name}.png")
}
var said = 0
for i in 0..399 {
  let data = try await file.readBytes("broken/{i}.gif")
  let picture = await image.from(data) catch err {
    said += 1
    continue
  }
  let small = await picture.toBytes("png") catch err { continue }
  if small.length == 0 { print("empty {i}") }
}
for i in 0..5 {
  let _picture = await image.read("broken/size{i}.gif") catch err { continue }
  print("size {i} was read")
}
print(if said > 90 { "broken ones are refused" } else { "only {said} are refused" })
`)
const ran = spawnSync(compiler, ['run', 'gif.an'], { cwd: folder, encoding: 'utf8', env: { ...process.env, ASAAN_CHECK_MEMORY: '1' } })
is('the program', ran.stdout.replaceAll('\r', '') + ran.stderr, all.map(a => `${a.name} ${a.w} x ${a.h}\n`).join('') + 'broken ones are refused\n')
for (const a of all) {
  const file = path.join(folder, a.name + '.png'), got = fs.existsSync(file) ? png(file) : null
  let other = -1
  for (let i = 0; got && i < a.want.length && other < 0; i++) if (Math.abs(got.dots[i] - a.want[i]) > 1) other = i // Windows rounds a color by one
  is(a.name, got ? other : 'no picture', -1)
}
console.log(bad ? `gif: ${bad} of ${good + bad} failed` : `gif: ${good} good`)
process.exit(bad ? 1 : 0)
