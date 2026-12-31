// Makes QR codes and photos of them, for the tests in this folder.
// A maker of its own, written from the standard and not from the reader
export const each = { L: [7, 10, 15, 20, 26, 18, 20, 24, 30, 18, 20, 24, 26, 30, 22, 24, 28, 30, 28, 28, 28, 28, 30, 30, 26, 28, ...Array(14).fill(30)], M: [10, 16, 26, 18, 24, 16, 18, 22, 22, 26, 30, 22, 22, 24, 24, 28, 28, 26, 26, 26, 26, ...Array(19).fill(28)], Q: [13, 22, 18, 26, 18, 24, 18, 22, 20, 24, 28, 26, 24, 20, 30, 24, 28, 28, 26, 30, 28, 30, 30, 30, 30, 28, ...Array(14).fill(30)], H: [17, 28, 22, 16, 22, 28, 26, 26, 24, 28, 24, 28, 22, 24, 24, 30, 28, 28, 26, 28, 30, 24, ...Array(18).fill(30)] }
export const data = { L: [19, 34, 55, 80, 108, 136, 156, 194, 232, 274, 324, 370, 428, 461, 523, 589, 647, 721, 795, 861, 932, 1006, 1094, 1174, 1276, 1370, 1468, 1531, 1631, 1735, 1843, 1955, 2071, 2191, 2306, 2434, 2566, 2702, 2812, 2956], M: [16, 28, 44, 64, 86, 108, 124, 154, 182, 216, 254, 290, 334, 365, 415, 453, 507, 563, 627, 669, 714, 782, 860, 914, 1000, 1062, 1128, 1193, 1267, 1373, 1455, 1541, 1631, 1725, 1812, 1914, 1992, 2102, 2216, 2334], Q: [13, 22, 34, 48, 62, 76, 88, 110, 132, 154, 180, 206, 244, 261, 295, 325, 367, 397, 445, 485, 512, 568, 614, 664, 718, 754, 808, 871, 911, 985, 1033, 1115, 1171, 1231, 1286, 1354, 1426, 1502, 1582, 1666], H: [9, 16, 26, 36, 46, 60, 66, 86, 100, 122, 140, 158, 180, 197, 223, 253, 283, 313, 341, 385, 406, 442, 464, 514, 538, 596, 628, 661, 701, 745, 793, 845, 901, 961, 986, 1054, 1096, 1142, 1222, 1276] } // table 7 of the standard
export const mul = (a, b) => { let r = 0; for (; b; b >>= 1) { if (b & 1) r ^= a; a = a << 1 ^ (a & 128 ? 0x11D : 0) } return r }
export function maker(bits, v, level, mask) {
  const n = v * 4 + 17, m = Array.from({ length: n }, () => Array(n).fill(null)), set = (x, y, d) => { if (x >= 0 && y >= 0 && x < n && y < n) m[y][x] = d ? 1 : 0 }
  for (let i = 0; i < n; i++) set(i, 6, i % 2 === 0), set(6, i, i % 2 === 0)
  for (const [cx, cy] of [[3, 3], [n - 4, 3], [3, n - 4]]) for (let y = -4; y < 5; y++) for (let x = -4; x < 5; x++) { const d = Math.max(Math.abs(x), Math.abs(y)); set(cx + x, cy + y, d !== 2 && d !== 4) }
  const spots = v < 2 ? [] : [6], many = Math.floor(v / 7) + 2
  if (v > 1) { const gap = v === 32 ? 26 : Math.ceil((n - 13) / (many - 1) / 2) * 2; for (let p = n - 7; spots.length < many; p -= gap) spots.splice(1, 0, p) }
  spots.forEach((sx, i) => spots.forEach((sy, j) => { if ((!i && !j) || (!i && j === many - 1) || (!j && i === many - 1)) return; for (let y = -2; y < 3; y++) for (let x = -2; x < 3; x++) set(sx + x, sy + y, Math.max(Math.abs(x), Math.abs(y)) !== 1) }))
  const code = { L: 1, M: 0, Q: 3, H: 2 }[level] << 3 | mask
  let r = code; for (let i = 0; i < 10; i++) r = r << 1 ^ (r >> 9) * 0x537
  const f = (code << 10 | r) ^ 0x5412
  for (let i = 0; i < 6; i++) set(8, i, f >> i & 1)
  set(8, 7, f >> 6 & 1); set(8, 8, f >> 7 & 1); set(7, 8, f >> 8 & 1)
  for (let i = 9; i < 15; i++) set(14 - i, 8, f >> i & 1)
  for (let i = 0; i < 8; i++) set(n - 1 - i, 8, f >> i & 1)
  for (let i = 8; i < 15; i++) set(8, n - 15 + i, f >> i & 1)
  set(8, n - 8, 1)
  if (v > 6) { let r = v; for (let i = 0; i < 12; i++) r = r << 1 ^ (r >> 11) * 0x1F25; const b = v << 12 | r; for (let i = 0; i < 18; i++) set(n - 11 + i % 3, Math.floor(i / 3), b >> i & 1), set(Math.floor(i / 3), n - 11 + i % 3, b >> i & 1) }
  let free = 0; for (const row of m) for (const c of row) free += c === null
  const all = free >> 3, room = data[level][v - 1], ec = each[level][v - 1], blocks = (all - room) / ec
  if (!Number.isInteger(blocks)) throw `the tables do not fit: ${v}${level}`
  if (bits.length > room * 8) return null
  bits += '0'.repeat(Math.min(4, room * 8 - bits.length)); while (bits.length % 8) bits += '0'
  const bytes = bits.match(/.{8}/g)?.map(b => parseInt(b, 2)) ?? []
  for (let p = 0xEC; bytes.length < room; p ^= 0xEC ^ 0x11) bytes.push(p)
  let g = [1]; for (let i = 0, a = 1; i < ec; i++, a = mul(a, 2)) g = [...g, 0].map((c, k) => c ^ (k ? mul(g[k - 1], a) : 0))
  const short = blocks - all % blocks, len = Math.floor(all / blocks) - ec, parts = []
  for (let b = 0, at = 0; b < blocks; b++) { const d = bytes.slice(at, at += len + (b >= short ? 1 : 0)), rest = [...d, ...Array(ec).fill(0)]; for (let i = 0; i < d.length; i++) { const c = rest[i]; if (c) g.forEach((q, k) => { rest[i + k] ^= mul(q, c) }) } parts.push([d, rest.slice(d.length)]) }
  const out = []
  for (let i = 0; i <= len; i++) for (const [d] of parts) if (i < d.length) out.push(d[i])
  for (let i = 0; i < ec; i++) for (const [, e] of parts) out.push(e[i])
  const stream = out.map(b => b.toString(2).padStart(8, '0')).join(''), rules = [(x, y) => (x + y) % 2, (x, y) => y % 2, x => x % 3, (x, y) => (x + y) % 3, (x, y) => (Math.floor(y / 2) + Math.floor(x / 3)) % 2, (x, y) => (x * y) % 2 + (x * y) % 3, (x, y) => ((x * y) % 2 + (x * y) % 3) % 2, (x, y) => ((x + y) % 2 + (x * y) % 3) % 2]
  for (let x = n - 1, at = 0, up = true; x > 0; x -= 2, up = !up) { if (x === 6) x = 5; for (let k = 0; k < n; k++) for (const c of [x, x - 1]) { const y = up ? n - 1 - k : k; if (m[y][c] === null) m[y][c] = +(stream[at++] ?? 0) ^ (rules[mask](c, y) === 0 ? 1 : 0) } }
  return m
}
export const bin = (v, n) => v.toString(2).padStart(n, '0')
const group = v => v < 10 ? 0 : v < 27 ? 1 : 2
export const bytesOf = (t, v) => { const b = Buffer.from(t); return '0100' + bin(b.length, v < 10 ? 8 : 16) + [...b].map(c => bin(c, 8)).join('') }
export const digits = (t, v) => '0001' + bin(t.length, [10, 12, 14][group(v)]) + t.match(/.{1,3}/g).map(p => bin(+p, [0, 4, 7, 10][p.length])).join('')
const abc = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:'
export const letters = (t, v) => '0010' + bin(t.length, [9, 11, 13][group(v)]) + t.match(/.{1,2}/g).map(p => p.length > 1 ? bin(abc.indexOf(p[0]) * 45 + abc.indexOf(p[1]), 11) : bin(abc.indexOf(p), 6)).join('')

// A photo: `to` gives the place in the code for each dot
let seed = 7
export const random = () => (seed = (seed * 48271) % 2147483647) / 2147483647
export function photo(m, w, h, back, { dark = 40, light = 215, noise = 0, shade = () => 1 } = {}) {
  const p = new Uint8ClampedArray(w * h * 4), n = m.length
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    let sum = 0
    for (const [a, b] of [[.25, .25], [.75, .25], [.25, .75], [.75, .75]]) { const [u, v] = back(x + a, y + b), i = Math.floor(u), j = Math.floor(v); sum += i >= 0 && j >= 0 && i < n && j < n && m[j][i] ? dark : light }
    const c = sum / 4 * shade(x / w, y / h) + (random() - .5) * noise
    p[(y * w + x) * 4] = p[(y * w + x) * 4 + 1] = p[(y * w + x) * 4 + 2] = c, p[(y * w + x) * 4 + 3] = 255
  }
  return [p, w, h]
}
export const flat = (m, size, edge = 4) => { const w = Math.round((m.length + 2 * edge) * size); return [w, w, (x, y) => [x / size - edge, y / size - edge]] }
export const turned = (m, size, angle, tilt = 0, w = 640, h = 480) => [w, h, (x, y) => { const X = x - w / 2, Y = y - h / 2, d = 1 + tilt * X / w + tilt * .6 * Y / h, c = Math.cos(angle), s = Math.sin(angle); return [(X * c + Y * s) / size / d + m.length / 2, (-X * s + Y * c) / size / d + m.length / 2] }]

