// The QR reader without a browser: codes of every size, turned, tilted, in shadow, damaged. node tests/ready-libraries/qr.mjs
import fs from 'node:fs'
import { data, maker, bin, bytesOf, digits, letters, photo, flat, turned, random } from './make-qr.mjs'
const { readCode } = await import('data:text/javascript;base64,' + fs.readFileSync('runtime/qr_reader.js').toString('base64'))
let good = 0, bad = 0
const equal = (name, got, want) => { if (got === want) return good++; bad++; console.log(`FAIL qr: ${name}\n  is:     ${JSON.stringify(got)?.slice(0, 200)}\n  wanted: ${JSON.stringify(want).slice(0, 200)}`) }

for (let v = 1; v <= 40; v++) { const level = 'LMQH'[v % 4], long = Math.floor(data[level][v - 1] * .8) - 3, t = 'https://asaan.dev/?q='.padEnd(long, 'aB3-x').slice(0, long), m = maker(bytesOf(t, v), v, level, v % 8); equal(`version ${v}${level}`, readCode(...photo(m, ...flat(m, 3))), t) }
for (const level of 'LMQH') for (const v of [1, 7, 14]) { const m = maker(digits('0123456789012', v), v, level, 3); equal(`digits ${v}${level}`, readCode(...photo(m, ...flat(m, 4.3))), '0123456789012') }
for (let mask = 0; mask < 8; mask++) { const m = maker(letters('ASAAN 0.9 $%*+-./:', 3), 3, 'M', mask); equal(`mask ${mask}`, readCode(...photo(m, ...flat(m, 5))), 'ASAAN 0.9 $%*+-./:') }
const url = 'https://asaan.dev/tables/17?from=qr', urdu = 'سلام، دنیا 🙂 é', m4 = maker(bytesOf(url, 4), 4, 'M', 2)
{ const m = maker(bytesOf(urdu, 5), 5, 'M', 1); equal('other letters', readCode(...photo(m, ...flat(m, 4))), urdu) }
{ const m = maker(digits('2027', 3) + letters('-A', 3) + bytesOf('ß', 3), 3, 'M', 1); equal('three kinds together', readCode(...photo(m, ...flat(m, 4))), '2027-Aß') }
{ const m = maker('0100' + bin(2, 8) + bin(0xE9, 8) + bin(0x21, 8), 1, 'M', 1); equal('old letters', readCode(...photo(m, ...flat(m, 4))), 'é!') }
{ const m = maker('1000' + bin(2, 8) + bin(0x0D9F, 13) + bin(0x1AAA, 13), 1, 'M', 1); equal('Japanese, the example of the standard', readCode(...photo(m, ...flat(m, 4))), '点茗') }
for (let a = 0; a < 360; a += 15) equal(`turned by ${a}`, readCode(...photo(m4, ...turned(m4, 7, a * Math.PI / 180), { noise: 30 })), url)
let tilted = 0
for (const tilt of [.15, .3, -.3, .45]) for (const a of [0, 20, 45, 100, 200, 300]) tilted += readCode(...photo(m4, ...turned(m4, 7, a * Math.PI / 180, tilt), { noise: 20 })) === url
equal('tilted: at least 22 of 24', tilted >= 22, true); console.log(`qr: ${tilted} of 24 tilted ones`)
{ const m = maker(bytesOf(url.repeat(5), 12), 12, 'M', 2); let n = 0; for (const tilt of [.1, .2, -.2]) for (const a of [5, 50, 190]) n += readCode(...photo(m, ...turned(m, 5.5, a * Math.PI / 180, tilt, 700, 700), { noise: 15 })) === url.repeat(5); console.log(`qr: ${n} of 9 large tilted ones`); equal('large and tilted: at least 7 of 9', n >= 7, true) }
equal('in shadow', readCode(...photo(m4, ...turned(m4, 7, .3), { shade: x => 1 - .65 * x, noise: 10 })), url)
equal('a soft edge of light', readCode(...photo(m4, ...turned(m4, 7, .1), { shade: (x, y) => x + y > 1 ? .45 : 1 })), url)
equal('little contrast', readCode(...photo(m4, ...flat(m4, 6), { dark: 110, light: 160, noise: 8 })), url)
equal('light on dark', readCode(...photo(m4, ...flat(m4, 6), { dark: 230, light: 30 })), url)
equal('in a mirror', readCode(...photo(m4.map((_, y) => m4.map((r) => r[y])), ...flat(m4, 6))), url)
{ const m = maker(bytesOf(url, 5), 5, 'H', 4).map(r => r.slice()); for (let y = 14; y < 22; y++) for (let x = 14; x < 23; x++) m[y][x] = 1; equal('a picture in the middle', readCode(...photo(m, ...flat(m, 5))), url) }
{ const m = m4.map(r => r.slice()); for (let y = 9; y < 25; y++) for (let x = 9; x < 25; x++) m[y][x] = random() > .5 ? 1 : 0; equal('too much is damaged: nothing, and not a wrong text', readCode(...photo(m, ...flat(m, 5))), null) }
equal('nothing there', readCode(...photo([[0]], 640, 480, () => [0, 0], { noise: 60 })), null)
{ const from = Date.now(); for (let i = 0; i < 10; i++) readCode(...photo([[0]], 800, 450, () => [0, 0])); const p = photo(m4, ...turned(m4, 7, .2, 0, 800, 450)), t = performance.now(); for (let i = 0; i < 10; i++) readCode(...p); console.log(`qr: ${((performance.now() - t) / 10).toFixed(0)} ms for a picture of the camera`) }
console.log(`qr: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
