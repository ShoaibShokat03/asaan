// The QR reader of asaan/qr. Everything happens in the browser: no picture leaves the device.

// ---------- From a picture to squares ----------

// 1 is dark. Each place is compared with the light around it, so a shadow over half of the code is fine.
function darkOf(gray, w, h) {
  const size = 8, bw = Math.ceil(w / size), bh = Math.ceil(h / size), middle = new Float32Array(bw * bh), dark = new Uint8Array(w * h)
  for (let by = 0; by < bh; by++) for (let bx = 0; bx < bw; bx++) {
    let sum = 0, n = 0, low = 255, high = 0
    for (let y = by * size; y < Math.min(h, by * size + size); y++) for (let x = bx * size; x < Math.min(w, bx * size + size); x++) { const v = gray[y * w + x]; sum += v; n++; if (v < low) low = v; if (v > high) high = v }
    let m = sum / n
    if (high - low <= 24) { // nothing but one colour: as light as its neighbours say
      m = low / 2
      if (bx && by) { const near = (middle[(by - 1) * bw + bx] + 2 * middle[by * bw + bx - 1] + middle[(by - 1) * bw + bx - 1]) / 4; if (low < near) m = near }
    }
    middle[by * bw + bx] = m
  }
  for (let by = 0; by < bh; by++) for (let bx = 0; bx < bw; bx++) {
    let sum = 0, n = 0
    for (let y = Math.max(0, by - 2); y <= Math.min(bh - 1, by + 2); y++) for (let x = Math.max(0, bx - 2); x <= Math.min(bw - 1, bx + 2); x++) sum += middle[y * bw + x], n++
    const limit = sum / n
    for (let y = by * size; y < Math.min(h, by * size + size); y++) for (let x = bx * size; x < Math.min(w, bx * size + size); x++) dark[y * w + x] = gray[y * w + x] <= limit ? 1 : 0
  }
  return dark
}

// The same with one limit for the whole picture, for codes with little contrast
function evenly(gray) {
  const count = new Uint32Array(256)
  let all = 0, under = 0, n = 0, best = -1, limit = 128
  for (const v of gray) count[v]++, all += v
  for (let v = 0; v < 256; v++) {
    n += count[v]; under += v * count[v]
    if (!n || n === gray.length) continue
    const apart = under / n - (all - under) / (gray.length - n), worth = n * (gray.length - n) * apart * apart
    if (worth > best) best = worth, limit = v
  }
  return Uint8Array.from(gray, v => v <= limit ? 1 : 0)
}

// The three large squares in the corners: along each line through their middle, dark and light are 1:1:3:1:1
function corners(dark, w, h) {
  const at = (x, y) => x >= 0 && y >= 0 && x < w && y < h ? dark[y * w + x] : 0
  const right = c => { const m = (c[0] + c[1] + c[2] + c[3] + c[4]) / 7; return m >= 1 && Math.abs(c[0] - m) < m * 0.7 + 0.5 && Math.abs(c[1] - m) < m * 0.7 + 0.5 && Math.abs(c[2] - 3 * m) < 1.6 * m + 0.5 && Math.abs(c[3] - m) < m * 0.7 + 0.5 && Math.abs(c[4] - m) < m * 0.7 + 0.5 }
  const cross = (x, y, dx, dy, most) => { // from the middle in both directions
    const c = [0, 0, 0, 0, 0]
    let k = 0, i = 0
    for (; at(x - i * dx, y - i * dy) && i < most * 2; i++) c[2]++
    for (; i < most * 5 && !at(x - i * dx, y - i * dy) && c[1] <= most; i++) c[1]++
    for (; at(x - i * dx, y - i * dy) && c[0] <= most; i++) c[0]++
    for (k = 1; at(x + k * dx, y + k * dy) && k < most * 2; k++) c[2]++
    const end = k
    for (; k < most * 5 && !at(x + k * dx, y + k * dy) && c[3] <= most; k++) c[3]++
    for (; at(x + k * dx, y + k * dy) && c[4] <= most; k++) c[4]++
    return right(c) ? { middle: end - c[2] / 2 - 0.5, size: (c[0] + c[1] + c[2] + c[3] + c[4]) / 7 } : null
  }
  const found = []
  for (let y = 0; y < h; y++) {
    let c = [0, 0, 0, 0, 0], last = 0, run = 0
    for (let x = 0; x <= w; x++) {
      const d = x < w ? dark[y * w + x] : 2
      if (d === last) { run++; continue }
      c = [c[1], c[2], c[3], c[4], run]
      if (last === 1 && right(c)) {
        const size = (c[0] + c[1] + c[2] + c[3] + c[4]) / 7, cx = Math.round(x - c[4] - c[3] - c[2] / 2 - 0.5), most = Math.ceil(size * 3)
        const down = cross(cx, y, 0, 1, most)
        if (down) {
          const cy = y + down.middle, flat = cross(cx, Math.round(cy), 1, 0, most)
          if (flat) {
            const p = { x: cx + flat.middle, y: cy, size: (flat.size + down.size) / 2, n: 1 }
            const old = found.find(f => Math.hypot(f.x - p.x, f.y - p.y) < f.size * 2)
            if (old) { for (const k of ['x', 'y', 'size']) old[k] = (old[k] * old.n + p[k]) / (old.n + 1); old.n++ } else found.push(p)
          }
        }
      }
      last = d; run = 1
    }
  }
  return found.sort((a, b) => b.n - a.n).slice(0, 14)
}

// Three of them that stand like the corners of a square. The best first
function triples(all) {
  const out = []
  for (let i = 0; i < all.length; i++) for (let j = i + 1; j < all.length; j++) for (let k = j + 1; k < all.length; k++) {
    let [a, b, c] = [all[i], all[j], all[k]]
    const d = (p, q) => Math.hypot(p.x - q.x, p.y - q.y)
    if (d(a, b) > d(b, c) && d(a, b) > d(a, c)) [a, c] = [c, a]; else if (d(a, c) > d(b, c)) [a, b] = [b, a] // a is across from the longest side
    const ab = d(a, b), ac = d(a, c), bc = d(b, c), sizes = [a.size, b.size, c.size], big = Math.max(...sizes), small = Math.min(...sizes)
    if (big > small * 1.8 || Math.min(ab, ac) < small * 9 || Math.max(ab, ac) > Math.min(ab, ac) * 1.8) continue
    if ((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) < 0) [b, c] = [c, b]
    out.push({ a, b, c, bad: Math.abs(bc * bc / (ab * ab + ac * ac) - 1) + Math.abs(ab - ac) / (ab + ac) + (big / small - 1) - Math.min(a.n, b.n, c.n) * 0.01 })
  }
  return out.sort((x, y) => x.bad - y.bad).slice(0, 6)
}

// How long one small square is along the edge from p to q. The lines of the picture measure too much in a turned code
function along(dark, w, h, p, q) {
  const far = Math.hypot(q.x - p.x, q.y - p.y), dx = (q.x - p.x) / far, dy = (q.y - p.y) / far, ends = []
  for (const way of [1, -1]) {
    let changes = 0, last = 1, i = 0
    for (; changes < 3 && i < p.size * 7; i += 0.5) {
      const x = Math.round(p.x + way * i * dx), y = Math.round(p.y + way * i * dy), d = x >= 0 && y >= 0 && x < w && y < h ? dark[y * w + x] : 0
      if (d !== last) changes++, last = d
    }
    if (changes === 3) ends.push((i - 0.75) / 3.5) // seen up to half a dot late, and one step after it
  }
  return ends.length ? ends.reduce((a, b) => a + b) / ends.length : p.size
}

// Where the four places of the code are in the picture: gives a function for all others
function plane(from, to) {
  const m = []
  for (let i = 0; i < 4; i++) {
    const [x, y] = from[i], [u, v] = to[i]
    m.push([x, y, 1, 0, 0, 0, -u * x, -u * y, u], [0, 0, 0, x, y, 1, -v * x, -v * y, v])
  }
  for (let i = 0; i < 8; i++) {
    let best = i
    for (let r = i + 1; r < 8; r++) if (Math.abs(m[r][i]) > Math.abs(m[best][i])) best = r
    if (Math.abs(m[best][i]) < 1e-9) return null
    ;[m[i], m[best]] = [m[best], m[i]]
    for (let r = 0; r < 8; r++) if (r !== i) { const f = m[r][i] / m[i][i]; if (f) for (let k = i; k < 9; k++) m[r][k] -= f * m[i][k] }
  }
  const p = m.map((r, i) => r[8] / r[i])
  return (x, y) => { const d = p[6] * x + p[7] * y + 1; return [(p[0] * x + p[1] * y + p[2]) / d, (p[3] * x + p[4] * y + p[5]) / d] }
}

function squares(dark, w, h, { a, b, c }, n) {
  const at = (x, y) => { x = Math.round(x); y = Math.round(y); return x >= 0 && y >= 0 && x < w && y < h ? dark[y * w + x] : 0 }
  const rx = (b.x - a.x) / (n - 7), ry = (b.y - a.y) / (n - 7), dx = (c.x - a.x) / (n - 7), dy = (c.y - a.y) / (n - 7), tries = []
  const whole = [n - 3.5, n - 3.5, b.x + c.x - a.x, b.y + c.y - a.y]
  if (n > 21) { // the small square near the fourth corner shows how much the picture is tilted
    const px = a.x + (rx + dx) * (n - 10), py = a.y + (ry + dy) * (n - 10), size = Math.hypot(rx, ry), spots = []
    const reach = Math.max(4, Math.min(18, n * 0.2)) * size, step = Math.max(1, size / 4)
    for (let y = -reach; y <= reach; y += step) for (let x = -reach; x <= reach; x += step) {
      let good = 0
      for (let j = -2; j <= 2; j++) for (let i = -2; i <= 2; i++) good += at(px + x + i * rx + j * dx, py + y + i * ry + j * dy) === (Math.max(Math.abs(i), Math.abs(j)) === 1 ? 0 : 1) ? 1 : 0
      if (good >= 22) spots.push({ x: px + x, y: py + y, good, far: Math.hypot(x, y) })
    }
    spots.sort((p, q) => q.good - p.good || p.far - q.far)
    const used = []
    for (const s of spots) {
      if (used.length === 6) break
      if (used.some(u => Math.hypot(u.x - s.x, u.y - s.y) < size * 2)) continue
      const near = spots.filter(q => q.good === s.good && Math.hypot(q.x - s.x, q.y - s.y) < size * 1.5) // its middle
      used.push(s)
      tries.push([n - 6.5, n - 6.5, near.reduce((t, q) => t + q.x, 0) / near.length, near.reduce((t, q) => t + q.y, 0) / near.length])
    }
  }
  tries.push(whole)
  return tries.map(([x, y, u, v]) => {
    const go = plane([[3.5, 3.5], [n - 3.5, 3.5], [3.5, n - 3.5], [x, y]], [[a.x, a.y], [b.x, b.y], [c.x, c.y], [u, v]])
    return go && Array.from({ length: n }, (_, j) => Array.from({ length: n }, (_, i) => at(...go(i + 0.5, j + 0.5))))
  }).filter(Boolean)
}

// ---------- From squares to text ----------

const power = new Uint8Array(512), log = new Uint8Array(256)
for (let i = 0, x = 1; i < 255; i++) { power[i] = power[i + 255] = x; log[x] = i; x = x << 1 ^ (x & 128 ? 0x11D : 0) }
const times = (a, b) => a && b ? power[log[a] + log[b]] : 0

// Repairs damaged bytes (Reed-Solomon). False: too many are damaged
function repair(all, extra) {
  const n = all.length, s = Array.from({ length: extra }, (_, i) => all.reduce((v, b) => times(v, power[i]) ^ b, 0))
  if (s.every(v => !v)) return true
  let where = [1], before = [1], errors = 0, gap = 1, old = 1
  for (let i = 0; i < extra; i++) { // Berlekamp-Massey
    let d = s[i]
    for (let k = 1; k <= errors; k++) d ^= times(where[k] ?? 0, s[i - k])
    if (!d) { gap++; continue }
    const f = times(d, power[255 - log[old]]), next = where.slice()
    before.forEach((v, k) => { next[k + gap] = (next[k + gap] ?? 0) ^ times(f, v) })
    for (let k = 0; k < next.length; k++) next[k] ??= 0
    if (2 * errors <= i) before = where, errors = i + 1 - errors, old = d, gap = 1; else gap++
    where = next
  }
  while (where.length > 1 && !where[where.length - 1]) where.pop()
  if (errors * 2 > extra || where.length - 1 !== errors) return false
  const value = (p, x) => p.reduceRight((v, c) => times(v, x) ^ c, 0), omega = Array.from({ length: extra }, (_, i) => where.reduce((v, c, k) => k <= i ? v ^ times(c, s[i - k]) : v, 0))
  let found = 0
  for (let i = 0; i < n; i++) {
    const back = power[(255 - i) % 255]
    if (value(where, back)) continue
    let under = 0
    for (let k = 1; k < where.length; k += 2) under ^= times(where[k], power[log[back] * (k - 1) % 255])
    if (!under) return false
    all[n - 1 - i] ^= times(power[i], times(value(omega, back), power[255 - log[under]]))
    found++
  }
  return found === errors && Array.from({ length: extra }, (_, i) => all.reduce((v, b) => times(v, power[i]) ^ b, 0)).every(v => !v)
}

const extras = { // for each block, and how many blocks, of version 1 to 40
  1: ['7 10 15 20 26 18 20 24 30 18 20 24 26 30 22 24 28 30 28 28 28 28 30 30 26 28 30 30 30 30 30 30 30 30 30 30 30 30 30 30', '1 1 1 1 1 2 2 2 2 4 4 4 4 4 6 6 6 6 7 8 8 9 9 10 12 12 12 13 14 15 16 17 18 19 19 20 21 22 24 25'],
  0: ['10 16 26 18 24 16 18 22 22 26 30 22 22 24 24 28 28 26 26 26 26 28 28 28 28 28 28 28 28 28 28 28 28 28 28 28 28 28 28 28', '1 1 1 2 2 4 4 4 5 5 5 8 9 9 10 10 11 13 14 16 17 17 18 20 21 23 25 26 28 29 31 33 35 37 38 40 43 45 47 49'],
  3: ['13 22 18 26 18 24 18 22 20 24 28 26 24 20 30 24 28 28 26 30 28 30 30 30 30 28 30 30 30 30 30 30 30 30 30 30 30 30 30 30', '1 1 2 2 4 4 6 6 8 8 8 10 12 16 12 17 16 18 21 20 23 23 25 27 29 34 34 35 38 40 43 45 48 51 53 56 59 62 65 68'],
  2: ['17 28 22 16 22 28 26 26 24 28 24 28 22 24 24 30 28 28 26 28 30 24 30 30 30 30 30 30 30 30 30 30 30 30 30 30 30 30 30 30', '1 1 2 4 4 4 5 6 8 8 11 11 16 16 18 16 19 21 25 25 25 34 30 32 35 37 40 42 45 48 51 54 57 60 63 66 70 74 77 81']
}
const masks = [(x, y) => (x + y) % 2, (x, y) => y % 2, x => x % 3, (x, y) => (x + y) % 3, (x, y) => ((x / 3 | 0) + (y >> 1)) % 2, (x, y) => x * y % 2 + x * y % 3, (x, y) => (x * y % 2 + x * y % 3) % 2, (x, y) => ((x + y) % 2 + x * y % 3) % 2]

function small(version) { // the middles of the small squares
  if (version === 1) return []
  const n = version * 4 + 17, count = (version / 7 | 0) + 2, step = version === 32 ? 26 : Math.ceil((version * 4 + 4) / (count * 2 - 2)) * 2
  return [6, ...Array.from({ length: count - 1 }, (_, i) => n - 7 - (count - 2 - i) * step)]
}

function textOf(m) {
  const n = m.length, version = (n - 17) / 4
  const ones = v => { let c = 0; for (; v; v &= v - 1) c++; return c }
  let first = 0, second = 0, best = 4, kind = 0 // the level and the mask stand there twice
  for (let i = 0; i < 15; i++) {
    first |= m[i < 6 ? i : i < 8 ? i + 1 : 8][i < 8 ? 8 : i === 8 ? 7 : 14 - i] << i
    second |= (i < 8 ? m[8][n - 1 - i] : m[n - 15 + i][8]) << i
  }
  for (let k = 0; k < 32; k++) {
    let rest = k << 10
    for (let i = 14; i >= 10; i--) if (rest >> i & 1) rest ^= 0x537 << (i - 10)
    const code = (k << 10 | rest) ^ 0x5412, far = Math.min(ones(code ^ first), ones(code ^ second))
    if (far < best) best = far, kind = k
  }
  if (best > 3) return null
  const spots = small(version), mask = masks[kind & 7]
  const own = (x, y) => (x < 9 && y < 9) || (x >= n - 8 && y < 9) || (x < 9 && y >= n - 8) || x === 6 || y === 6 || (version > 6 && ((x >= n - 11 && y < 6) || (y >= n - 11 && x < 6))) ||
    spots.some((sy, j) => Math.abs(y - sy) < 3 && spots.some((sx, i) => Math.abs(x - sx) < 3 && !(!i && !j) && !(!i && j === spots.length - 1) && !(!j && i === spots.length - 1)))
  const bytes = []
  let bits = 0, count = 0
  for (let right = n - 1, up = true; right > 0; right -= 2, up = !up) {
    if (right === 6) right--
    for (let k = 0; k < n; k++) for (let x = right; x > right - 2; x--) {
      const y = up ? n - 1 - k : k
      if (own(x, y)) continue
      bits = bits << 1 | m[y][x] ^ (mask(x, y) ? 0 : 1)
      if (++count === 8) bytes.push(bits & 255), bits = count = 0
    }
  }
  const [extra, blocks] = extras[kind >> 3].map(t => +t.split(' ')[version - 1]), each = bytes.length / blocks | 0, long = bytes.length % blocks
  const all = Array.from({ length: blocks }, () => [])
  let at = 0
  for (let i = 0; i < each - extra + 1; i++) for (let b = 0; b < blocks; b++) if (i < each - extra || b >= blocks - long) all[b].push(bytes[at++])
  for (let i = 0; i < extra; i++) for (let b = 0; b < blocks; b++) all[b].push(bytes[at++])
  for (const b of all) if (!repair(b, extra)) return null
  return message(all.flatMap(b => b.slice(0, -extra)), version)
}

function message(data, version) {
  let at = 0, out = '', raw = [], set = ''
  const left = () => data.length * 8 - at
  const take = n => { let v = 0; for (; n; n--, at++) v = v * 2 + (data[at >> 3] >> (7 - at % 8) & 1); return v }
  const flush = () => { // the bytes of parts that follow each other belong together
    if (!raw.length) return
    const b = new Uint8Array(raw)
    raw = []
    try { out += new TextDecoder(set || 'utf-8', { fatal: true }).decode(b) } catch { out += new TextDecoder('latin1').decode(b) }
  }
  const letters = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:', group = version < 10 ? 0 : version < 27 ? 1 : 2
  while (left() >= 4) {
    const kind = take(4)
    if (!kind) break
    if (kind === 7) { flush(); const a = take(8), number = a < 128 ? a : a < 192 ? (a & 63) << 8 | take(8) : (a & 31) << 16 | take(16); set = { 20: 'shift_jis', 26: 'utf-8', 28: 'big5', 29: 'gb18030', 30: 'euc-kr' }[number] ?? (number > 3 && number < 19 && number !== 14 ? 'iso-8859-' + (number - 2) : number < 4 ? 'latin1' : ''); continue }
    if (kind === 3) { take(16); continue } // one of several codes
    if (kind === 5) continue
    if (kind === 9) { take(8); continue }
    const wide = { 1: [10, 12, 14], 2: [9, 11, 13], 4: [8, 16, 16], 8: [8, 10, 12] }[kind]
    if (!wide || left() < wide[group]) return null
    let n = take(wide[group])
    if (kind === 4) { if (left() < n * 8) return null; while (n--) raw.push(take(8)); continue }
    flush()
    if (kind === 1) { if (left() < Math.ceil(n * 10 / 3)) return null; for (; n > 0; n -= 3) { const k = Math.min(3, n); out += String(take([0, 4, 7, 10][k])).padStart(k, '0') } }
    if (kind === 2) { if (left() < Math.ceil(n * 5.5)) return null; for (; n > 0; n -= 2) { const v = take(n > 1 ? 11 : 6); out += n > 1 ? (letters[v / 45 | 0] ?? '') + letters[v % 45] : letters[v] ?? '' } }
    if (kind === 8) { if (left() < n * 13) return null; const b = []; while (n--) { const v = take(13); let c = (v / 192 | 0) << 8 | v % 192; c += c < 0x1F00 ? 0x8140 : 0xC140; b.push(c >> 8, c & 255) } out += new TextDecoder('shift_jis').decode(new Uint8Array(b)) }
  }
  flush()
  return out
}

// The text of the QR code in a picture with 4 bytes for each dot, or null
export function readCode(pixels, w, h) {
  const gray = new Uint8Array(w * h)
  for (let i = 0; i < gray.length; i++) gray[i] = (pixels[i * 4] * 77 + pixels[i * 4 + 1] * 150 + pixels[i * 4 + 2] * 29) >> 8
  for (const way of [0, 1, 2, 3]) { // some codes are light on dark
    if (way) for (let i = 0; i < gray.length; i++) gray[i] = 255 - gray[i] // and back
    const dark = way < 2 ? darkOf(gray, w, h) : evenly(gray)
    for (const t of triples(corners(dark, w, h))) {
      const edge = (p, q) => Math.hypot(q.x - p.x, q.y - p.y) * 2 / (along(dark, w, h, p, q) + along(dark, w, h, q, p)) // in small squares
      const about = Math.round(((edge(t.a, t.b) + edge(t.a, t.c)) / 2 + 7 - 17) / 4)
      for (const v of [about, about + 1, about - 1, about + 2, about - 2]) {
        if (v < 1 || v > 40) continue
        for (const m of squares(dark, w, h, t, v * 4 + 17)) {
          const text = textOf(m) ?? textOf(m.map((r, y) => r.map((_, x) => m[x][y]))) // also in a mirror
          if (text) return text
        }
      }
    }
  }
  return null
}

// ---------- The camera ----------

export async function startReader(place, onRead, words, photo, problem) {
  const make = (name, all = {}, style = {}) => { const e = Object.assign(document.createElement(name), all); Object.assign(e.style, style); return e }
  const video = make('video', { muted: true, playsInline: true, autoplay: true }, { width: '100%', maxWidth: '480px', borderRadius: '10px', display: 'none', background: '#000' })
  const text = make('p', { textContent: words }), file = make('input', { type: 'file', accept: 'image/*' }), label = make('label', { textContent: photo }, { cursor: 'pointer', textDecoration: 'underline' })
  const canvas = make('canvas'), draw = canvas.getContext('2d', { willReadFrequently: true })
  text.setAttribute('aria-live', 'polite')
  video.setAttribute('aria-label', words)
  Object.assign(file.style, { position: 'absolute', width: '1px', height: '1px', opacity: '0' }) // the label opens it, and the keyboard reaches it
  file.onfocus = () => { label.style.outline = '2px solid currentColor' }
  file.onblur = () => { label.style.outline = '' }
  label.append(file)
  place.replaceChildren(video, text, label)
  const read = (from, w, h, most) => {
    const k = Math.min(1, most / Math.max(w, h))
    canvas.width = Math.round(w * k), canvas.height = Math.round(h * k)
    draw.fillStyle = '#fff'
    draw.fillRect(0, 0, canvas.width, canvas.height)
    draw.drawImage(from, 0, 0, canvas.width, canvas.height)
    return readCode(draw.getImageData(0, 0, canvas.width, canvas.height).data, canvas.width, canvas.height)
  }
  let last = '', until = 0
  file.onchange = async () => {
    const one = file.files[0]
    file.value = ''
    if (!one) return
    try {
      const picture = await createImageBitmap(one)
      let got = null
      for (const most of [800, 1600, 400]) if ((got ??= read(picture, picture.width, picture.height, most))) break
      picture.close()
      if (got) onRead(got); else text.textContent = '✕ ' + words
    } catch { text.textContent = '✕ ' + words }
  }
  let stream
  try { stream = await navigator.mediaDevices.getUserMedia({ video: { facingMode: 'environment', width: { ideal: 1280 }, height: { ideal: 720 } }, audio: false }) } catch { text.textContent = problem; return }
  const stop = () => { for (const t of stream.getTracks()) t.stop() }
  if (!video.isConnected) return stop()
  video.srcObject = stream
  video.style.display = 'block'
  video.play().catch(() => {})
  const look = () => {
    if (!video.isConnected) return stop() // another page: the light of the camera goes off
    const began = performance.now()
    if (video.videoWidth && !document.hidden) {
      const got = read(video, video.videoWidth, video.videoHeight, 800)
      if (got && (got !== last || began > until)) onRead(got) // the same code counts again after 3 seconds
      if (got) last = got, until = began + 3000
    }
    setTimeout(look, Math.max(100, (performance.now() - began) * 1.5)) // a slow phone stays usable
  }
  look()
}
