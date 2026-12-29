// The text of PDF files that are written in many ways, also broken and harmful ones.
// node tests/pdf-read/test.mjs [compiler]
import { spawnSync } from 'node:child_process'
import crypto from 'node:crypto'
import fs from 'node:fs'
import path from 'node:path'
import zlib from 'node:zlib'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build/asaan.exe' : 'build/asaan'))
const folder = path.resolve('build/pdf-read')
fs.rmSync(folder, { recursive: true, force: true }); fs.mkdirSync(folder, { recursive: true })
const b = s => Buffer.isBuffer(s) ? s : Buffer.from(s, 'latin1'), join = (...l) => Buffer.concat(l.map(b))

// ---------- Making files ----------

const stream = (data, more = '') => join(`<< /Length ${b(data).length} ${more} >>\nstream\n`, data, '\nendstream')
const font = '<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>'
const line = (text, x = 50, y = 700) => `BT /F1 12 Tf ${x} ${y} Td (${text}) Tj ET\n`

// 1 the catalog, 2 the pages, 3 the font, 4... what is given. Each content is a page
function things(contents, more = {}, resources = '/Font << /F1 3 0 R >>') {
  const all = { 1: '<< /Type /Catalog /Pages 2 0 R >>', 3: font }, kids = []
  let n = 100
  for (const c of contents) {
    all[n] = `<< /Type /Page /Parent 2 0 R /Contents ${n + 1} 0 R /Resources << ${resources} >> >>`
    all[n + 1] = Buffer.isBuffer(c) || c.startsWith('<<') ? c : stream(c)
    kids.push(`${n} 0 R`)
    n += 2
  }
  all[2] = `<< /Type /Pages /Count ${kids.length} /Kids [${kids.join(' ')}] /MediaBox [0 0 600 800] >>`
  return { ...all, ...more }
}

function classic(all, { trailer = '', wrong = 0, places = true } = {}) {
  let out = b('%PDF-1.4\n%\xE2\xE3\xCF\xD3\n')
  const at = {}, numbers = Object.keys(all).map(Number)
  for (const n of numbers) at[n] = out.length, out = join(out, `${n} 0 obj\n`, all[n], '\nendobj\n')
  if (!places) return out
  const start = out.length, size = Math.max(...numbers) + 1
  let text = 'xref\n0 1\n0000000000 65535 f \n'
  for (const n of numbers) text += `${n} 1\n${String(at[n] + wrong).padStart(10, '0')} 00000 n \n`
  return join(out, `${text}trailer\n<< /Size ${size} /Root 1 0 R ${trailer} >>\nstartxref\n${start + wrong}\n%%EOF\n`)
}

// The newer way: objects are packed together, and the list of places is a packed stream with differences between its rows
function packed(all) {
  let out = b('%PDF-1.5\n')
  const inside = Object.keys(all).map(Number).filter(n => !b(all[n]).includes('stream')), rows = []
  let head = '', body = ''
  for (const n of inside) head += `${n} ${body.length} `, body += b(all[n]).toString('latin1') + '\n'
  const outside = { ...Object.fromEntries(Object.entries(all).filter(([n]) => !inside.includes(+n))), 90: stream(zlib.deflateSync(b(head + body)), `/Type /ObjStm /N ${inside.length} /First ${head.length} /Filter /FlateDecode`) }
  for (const n of Object.keys(outside).map(Number)) rows[n] = [1, out.length, 0], out = join(out, `${n} 0 obj\n`, outside[n], '\nendobj\n')
  inside.forEach((n, i) => rows[n] = [2, 90, i])
  const start = out.length, size = Math.max(rows.length, 92)
  rows[91] = [1, start, 0]
  let before = Buffer.alloc(5), list = b('')
  for (let n = 0; n < size; n++) {
    const [kind, a, c] = rows[n] ?? [0, 0, 0], row = Buffer.from([kind, a >> 16, a >> 8 & 255, a & 255, c])
    list = join(list, Buffer.from([2]), Buffer.from(row.map((v, i) => v - before[i] & 255))), before = row
  }
  return join(out, '91 0 obj\n', stream(zlib.deflateSync(list), `/Type /XRef /Size ${size} /W [1 3 1] /Root 1 0 R /Filter /FlateDecode /DecodeParms << /Predictor 12 /Columns 5 >>`), `\nendobj\nstartxref\n${start}\n%%EOF`)
}

function lzw(data) { // real words, with codes that grow
  const out = []
  let bits = 0, count = 0, table, next, size
  const put = code => { bits = bits << size | code, count += size; while (count >= 8) out.push(bits >> (count - 8) & 255), count -= 8; bits &= (1 << count) - 1 }
  const clear = () => { table = new Map(), next = 258, size = 9 }
  clear(), put(256)
  let w = ''
  for (const c of b(data).toString('latin1')) {
    const more = w + c
    if (more.length === 1 || table.has(more)) { w = more; continue }
    put(w.length === 1 ? w.charCodeAt(0) : table.get(w))
    table.set(more, next++)
    if (next + 1 > 1 << size) size++
    if (next >= 4094) size = 12, put(256), clear()
    w = c
  }
  if (w) put(w.length === 1 ? w.charCodeAt(0) : table.get(w)), next++, next + 1 > 1 << size && size < 12 && size++
  put(257)
  if (count) out.push(bits << (8 - count) & 255)
  return Buffer.from(out)
}
function a85(data) {
  let out = ''
  data = b(data)
  for (let i = 0; i < data.length; i += 4) {
    const part = Buffer.alloc(4), n = data.copy(part, 0, i, i + 4)
    let v = part.readUInt32BE(), five = ''
    if (!v && n === 4) { out += 'z'; continue }
    for (let k = 0; k < 5; k++) five = String.fromCharCode(v % 85 + 33) + five, v = Math.floor(v / 85)
    out += five.slice(0, n + 1)
  }
  return out + '~>'
}

// ---------- The files, and what must come out ----------

const files = [], BAD = { problem: true }
const add = (name, data, want, limit = 0) => files.push({ name, data: b(data), want, limit })
const two = [line('Hello Ali'), line('Page two')]
add('classic', classic(things(two)), ['Hello Ali', 'Page two'])
add('packed', packed(things(two)), ['Hello Ali', 'Page two'])
add('wrong places', classic(things(two), { wrong: 7 }), ['Hello Ali', 'Page two'])
add('no places', classic(things(two), { places: false }), ['Hello Ali', 'Page two'])
add('packed, cut at the end', packed(things(two)).subarray(0, -40), ['Hello Ali', 'Page two'])
add('something before it', join('junk\n', classic(things(two), { places: false })), ['Hello Ali', 'Page two'])
{ // a change was added behind the file
  const first = classic(things(two)), old = first.lastIndexOf('xref\n0 1'), at = first.length
  const body = join(first, `101 0 obj\n`, stream(line('Changed')), '\nendobj\n')
  add('changed later', join(body, `xref\n101 1\n${String(at).padStart(10, '0')} 00000 n \ntrailer\n<< /Size 104 /Root 1 0 R /Prev ${old} >>\nstartxref\n${body.length}\n%%EOF`), ['Changed', 'Page two'])
}
const long = Array.from({ length: 60 }, (_, i) => line(`Row ${i} of a long page`, 50, 780 - i * 12)).join(''), longText = Array.from({ length: 60 }, (_, i) => `Row ${i} of a long page`).join('\n')
for (const [name, filter, make] of [['flate', '/FlateDecode', zlib.deflateSync], ['lzw', '/LZWDecode', lzw], ['85', '/ASCII85Decode', a85], ['hex', '/ASCIIHexDecode', d => b(d).toString('hex') + '>'],
  ['run length', '/RunLengthDecode', d => join(...Array.from({ length: Math.ceil(d.length / 100) }, (_, i) => { const s = d.slice(i * 100, i * 100 + 100); return join(Buffer.from([s.length - 1]), s) }), Buffer.from([255, 32, 128]))],
  ['two filters', '[/ASCII85Decode /FlateDecode]', d => a85(zlib.deflateSync(b(d)))]])
  add(name, classic(things([stream(make(long), `/Filter ${filter}`)])), [longText])
add('ways to write', classic(things([`BT /F1 12 Tf 14 TL 50 700 Td (one) Tj T* (two) Tj (three) ' 0 0 (four) " [(fi) -20 (ve) -400 (six)] TJ ET BT /F1 12 Tf 1 0 0 1 50 500 Tm <7365 76656E> Tj ( \\(8\\) \\101\\\n9) Tj ET`])), ['one\ntwo\nthree\nfourfive six\nseven (8) A9'])
add('columns of a table', classic(things([line('Item') + line('Price', 300) + line('Tea', 50, 680) + line('350', 300, 680)])), ['Item\tPrice\nTea\t350'])
add('drawn from below', classic(things([line('last', 50, 100) + line('first', 50, 700)])), ['first\nlast'])
add('drawn twice', classic(things([line('Bold') + line('Bold', 50.3)])), ['Bold'])
add('names of letters', classic(things([line('\\001\\002\\003 \\004')], { 3: '<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding << /Differences [1 /eacute /uni0416 /f_i /Euro] >> >>' })), ['éЖfi €'])
const map = '/CIDInit /ProcSet findresource begin begincmap 1 begincodespacerange <0000> <FFFF> endcodespacerange 2 beginbfchar <0001> <0041> <0002> <00660069> endbfchar 2 beginbfrange <0010> <0012> <0627> <0020> <0021> [<D83DDE00> <0042>] endbfrange endcmap'
const wide = { 3: '<< /Type /Font /Subtype /Type0 /BaseFont /X /Encoding /Identity-H /DescendantFonts [4 0 R] /ToUnicode 5 0 R >>', 4: '<< /Type /Font /Subtype /CIDFontType2 /DW 500 /W [1 [600 700] 16 18 400] >>', 5: stream(map) }
add('two bytes', classic(things(['BT /F1 12 Tf 50 700 Td <000100020020 0021> Tj ET'], wide)), ['Afi😀B'])
add('right to left', classic(things(['BT /F1 12 Tf 50 700 Td <0010 0011 0012> Tj ET'], wide)), ['\u0629\u0628\u0627'])
const form = (text, more = '') => stream(text, `/Type /XObject /Subtype /Form /BBox [0 0 600 800] /Resources << /Font << /F1 3 0 R >> /XObject << /X1 6 0 R >> >> ${more}`)
add('drawings in each other', classic(things(['q 1 0 0 1 0 -50 cm /X1 Do Q ' + line('page', 50, 600)], { 6: form(line('form') + '/X1 Do') }, '/Font << /F1 3 0 R >> /XObject << /X1 6 0 R >>')), ['form\npage'])
add('text of a mark', classic(things([`/Span << /ActualText (real) >> BDC ${line('xxxx')} EMC ${line('after', 90)}`])), ['real after'])
add('a small picture', classic(things([`${line('before')} BI /W 2 /H 2 /BPC 8 /CS /G ID \x01 EI\x02\x03 \nEI Q ${line('after', 50, 600)}`])), ['before\nafter'])
add('a box of a form', classic({ ...things([line('Name:')]), 100: '<< /Type /Page /Parent 2 0 R /Contents 101 0 R /Resources << /Font << /F1 3 0 R >> >> /Annots [<< /Subtype /Widget /Rect [100 695 200 715] /AP << /N 7 0 R >> >>] >>', 7: stream('BT /F1 12 Tf 2 5 Td (Ali) Tj ET', '/Subtype /Form /BBox [0 0 100 20] /Resources << /Font << /F1 3 0 R >> >>') }), ['Name: Ali'])
add('an empty page', classic(things([line('')])), [''])
add('a page without a content', classic({ ...things([line('x')]), 101: 'null' }), [''])

// What cannot be read
add('locked', classic(things(two), { trailer: '/Encrypt << /Filter /Standard /V 2 >>' }), BAD)
add('no pdf', 'Hello', BAD); add('nothing', '', BAD); add('only the start', '%PDF-1.4', BAD)
// Harmful: each one must end soon, with or without text
const slow = (name, data) => add(name, data, null, 1)
slow('pages in a circle', classic({ ...things(two), 2: '<< /Type /Pages /Kids [2 0 R 2 0 R 100 0 R] /Parent 2 0 R >>' }))
slow('places in a circle', join(classic(things(two)).toString('latin1').replace(/Root 1 0 R/, m => m + ' /Prev 9').replace('9', '9')))
slow('a value that is itself', classic({ ...things(two), 101: '101 0 R' }))
slow('lists in each other', classic({ ...things(two), 9: '['.repeat(400000) }, { wrong: 3 }))
slow('lists in the commands', classic(things(['['.repeat(400000)])))
slow('brackets', classic(things(['('.repeat(400000)])))
slow('many trailers', join('%PDF-1.4\n', 'trailer%'.repeat(1500000)))
slow('many trailers with a list', join('%PDF-1.4\n', 'trailer<<'.repeat(500000)))
slow('many objects', join('%PDF-1.4\n', '1 0 obj<</Length 9>>stream '.repeat(200000)))
slow('many different objects', join('%PDF-1.4\n', Array.from({ length: 150000 }, (_, i) => `${i + 1} 0 obj<</Type/ObjStm/N 9/First 9>>stream `).join(''), 'trailer<</Root 1 0 R>>'))
slow('a bomb', classic(things([stream(zlib.deflateSync(Buffer.alloc(400 << 20)), '/Filter /FlateDecode')])))
slow('a bomb in a bomb', classic(things([stream(zlib.deflateSync(zlib.deflateSync(Buffer.alloc(400 << 20))), '/Filter [/FlateDecode /FlateDecode]')])))
slow('forms that call forms', classic(things(['/X1 Do '.repeat(50)], Object.fromEntries(Array.from({ length: 12 }, (_, i) => [6 + i, stream(`/X1 Do `.repeat(50) + line('x'), `/Subtype /Form /Resources << /Font << /F1 3 0 R >> /XObject << /X1 ${7 + i} 0 R >> >>`)])), '/XObject << /X1 6 0 R >>')))
const marks = { ...wide, 5: stream(map.replace('<0001> <0041>', '<0001> <0301>')), 4: '<< /Type /Font /Subtype /CIDFontType2 /DW 0 >>' }
slow('many marks on a letter', classic(things([`BT /F1 12 Tf 50 700 Td <0002${'0001'.repeat(450000)}> Tj ET`], marks)))
slow('too many signs', classic(things([`BT /F1 12 Tf 50 700 Td (${'x '.repeat(2000000)}) Tj ET`])))
slow('huge numbers', classic(things([`BT /F1 1e99 Tf 99999999999999999999999999 0 0 99999999999999999999 0 0 cm 9999999999999999 9999999999999999 Td (a) Tj ${'99999999999999 0 0 99999999999999 0 0 cm '.repeat(40)} (b) Tj ET`])))
slow('huge numbers in the places', join('%PDF-1.4\nxref\n0 99999999\n', '0000000009 00000 n \n'.repeat(100), 'trailer<</Root 1 0 R>>\nstartxref\n9\n%%EOF'))
slow('one page many times', classic(Object.assign(things([long.repeat(40)]), Object.fromEntries(Array.from({ length: 3000 }, (_, i) => [200 + i, '<< /Type /Page /Contents 101 0 R /Resources << /Font << /F1 3 0 R >> >> >>'])), { 2: `<< /Type /Pages /Kids [${Array.from({ length: 3000 }, (_, i) => `${200 + i} 0 R`).join(' ')}] >>` })))

// ---------- The program ----------

let bad = 0
const fail = (name, ...more) => { bad++; console.log(`FAIL pdf-read: ${name}`, ...more) }
const program = path.join(folder, windows ? 'read.exe' : 'read'), made = spawnSync(compiler, ['build', 'tests/pdf-read/read.an', '-o', program], { encoding: 'utf8' })
if (made.status) { console.log('FAIL pdf-read: build', made.stdout + made.stderr); process.exit(1) }
files.forEach((f, i) => fs.writeFileSync(f.path = path.join(folder, `${i}.pdf`), f.data))
const good = files.filter(f => !f.limit), run = list => spawnSync(program, list.map(f => f.path), { encoding: 'utf8', env: { ...process.env, ASAAN_CHECK_MEMORY: '1' }, timeout: 60000, maxBuffer: 1 << 30 })
const all = run(good), lines = all.stdout.trim().split('\n').map(l => { try { return JSON.parse(l) } catch { return { pages: null, problem: l } } })
if (all.status || all.stderr) fail('all the good files', all.status, all.stderr.slice(0, 400))
good.forEach((f, i) => {
  const got = lines[i] ?? { pages: null }
  if (f.want === BAD ? !got.problem : got.problem || JSON.stringify(got.pages) !== JSON.stringify(f.want)) fail(f.name, JSON.stringify(got).slice(0, 300), 'want', JSON.stringify(f.want).slice(0, 300))
})
let slowest = 0
for (const f of files.filter(f => f.limit)) {
  const start = Date.now(), r = run([f]), time = Date.now() - start
  if (process.env.SHOW) console.log(`${f.name}: ${time} ms, ${r.stdout.slice(0, 150).trim()}`)
  slowest = Math.max(slowest, time)
  if (r.status || r.stderr || time > 20000) fail(f.name, `${time} ms`, r.status, r.stderr.slice(0, 300))
}

// Every way to cut a file, and random damage. The answer is not important, but the program must go on.
const seeds = good.filter(f => f.data.length > 200), damaged = []
for (let i = 0; i < 400; i++) {
  const s = seeds[i % seeds.length], d = Buffer.from(s.data)
  for (let k = crypto.randomInt(1, 6); k; k--) d[crypto.randomInt(d.length)] = crypto.randomInt(3) ? d[crypto.randomInt(d.length)] : crypto.randomInt(256)
  damaged.push({ path: path.join(folder, `d${i}.pdf`), data: i % 4 ? d : d.subarray(0, crypto.randomInt(d.length)) })
  fs.writeFileSync(damaged[i].path, damaged[i].data)
}
for (let i = 0; i < 400; i += 100) {
  const r = run(damaged.slice(i, i + 100))
  if (r.status || r.stderr || r.stdout.trim().split('\n').length !== 100) fail(`damaged files from ${i} on`, r.status, r.signal, r.stderr.slice(0, 300))
}
if (!bad && !process.env.KEEP) fs.rmSync(folder, { recursive: true, force: true })
console.log(`pdf-read: ${files.length + 400} files, ${bad} failed. The slowest harmful one took ${slowest} ms`)
process.exit(bad ? 1 : 0)
