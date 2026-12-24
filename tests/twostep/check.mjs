// node tests/twostep/check.mjs http://localhost:PORT build/twostep.exe
// Reads QR pictures with its own small reader, and signs in to site.an with codes made here.
import { createHmac } from "node:crypto"
import { execFileSync } from "node:child_process"
const [site, exe] = process.argv.slice(2)
let bad = 0, good = 0
const check = (name, ok, more = "") => { ok ? good++ : (bad++, console.log("FAIL", name, more)) }

const EXP = [], LOG = []
for (let i = 0, x = 1; i < 255; i++) { EXP[i] = x; LOG[x] = i; x = x << 1 ^ (x & 128 ? 0x11d : 0) }
const mul = (a, b) => a && b ? EXP[(LOG[a] + LOG[b]) % 255] : 0
// Level M, versions 1 to 10: [error bytes, [how many blocks, data bytes]...]
const KIND = [, [10, [1, 16]], [16, [1, 28]], [26, [1, 44]], [18, [2, 32]], [24, [2, 43]], [16, [4, 27]], [18, [4, 31]], [22, [2, 38], [2, 39]], [22, [3, 36], [2, 37]], [26, [4, 43], [1, 44]]]
const ALIGN = [, [], [6, 18], [6, 22], [6, 26], [6, 30], [6, 34], [6, 22, 38], [6, 24, 42], [6, 26, 46], [6, 28, 50]]
const MASK = [(r, c) => (r + c) % 2, r => r % 2, (r, c) => c % 3, (r, c) => (r + c) % 3, (r, c) => ((r >> 1) + Math.floor(c / 3)) % 2, (r, c) => r * c % 2 + r * c % 3, (r, c) => (r * c % 2 + r * c % 3) % 2, (r, c) => ((r + c) % 2 + r * c % 3) % 2]
const bch = (v, poly, n) => { let r = v << n; for (let i = 31 - n; i >= 0; i--) if (r >> (i + n) & 1) r ^= poly << i; return v << n | r }

function readQr(svg) {
  const n = +/viewBox="0 0 (\d+)/.exec(svg)[1] - 8, v = (n - 17) / 4, m = Array.from({ length: n }, () => Array(n).fill(0))
  for (const [, x, y, w] of svg.matchAll(/M(\d+) (\d+)h(\d+)v1h-\d+z/g)) for (let i = 0; i < +w; i++) m[y - 4][x - 4 + i] = 1
  const used = m.map(r => r.map(() => false)), area = (r, c, h, w) => { for (let i = r; i < r + h; i++) for (let k = c; k < c + w; k++) used[i][k] = true }
  area(0, 0, 9, 9), area(0, n - 8, 9, 8), area(n - 8, 0, 8, 9), area(6, 0, 1, n), area(0, 6, n, 1)
  const finder = (r, c) => ["1111111", "1000001", "1011101", "1011101", "1011101", "1000001", "1111111"].every((row, i) => m[r + i].slice(c, c + 7).join("") === row)
  if (!finder(0, 0) || !finder(0, n - 7) || !finder(n - 7, 0)) throw Error("corner")
  for (let i = 8; i < n - 8; i++) if (m[6][i] !== 1 - i % 2 || m[i][6] !== 1 - i % 2) throw Error("timing")
  const last = ALIGN[v].at(-1)
  for (const r of ALIGN[v]) for (const c of ALIGN[v]) {
    if ((r === 6 && c === 6) || (r === 6 && c === last) || (r === last && c === 6)) continue
    if (["11111", "10001", "10101", "10001", "11111"].some((row, i) => m[r - 2 + i].slice(c - 2, c + 3).join("") !== row)) throw Error("align")
    area(r - 2, c - 2, 5, 5)
  }
  if (v >= 7) {
    area(0, n - 11, 6, 3), area(n - 11, 0, 3, 6)
    let a = 0, b = 0
    for (let i = 17; i >= 0; i--) a = a << 1 | m[Math.floor(i / 3)][n - 11 + i % 3], b = b << 1 | m[n - 11 + i % 3][Math.floor(i / 3)]
    if (a !== b || a !== bch(v, 0x1f25, 12)) throw Error("version")
  }
  // Most important bit first: along row 8 from the left, then up column 8. And the second copy.
  const one = [], two = []
  for (const c of [0, 1, 2, 3, 4, 5, 7, 8]) one.push(m[8][c])
  for (const r of [7, 5, 4, 3, 2, 1, 0]) one.push(m[r][8])
  for (let i = 1; i <= 7; i++) two.push(m[n - i][8])
  for (let i = 8; i >= 1; i--) two.push(m[8][n - i])
  if (one.join() !== two.join()) throw Error("format copies")
  const format = parseInt(one.join(""), 2) ^ 0x5412, kind = format >> 10
  if (format !== bch(kind, 0x537, 10) || kind >> 3) throw Error("format")
  const bits = []
  for (let c = n - 1, up = true; c > 0; c -= 2, up = !up) {
    if (c === 6) c--
    for (let i = 0; i < n; i++) for (const k of [c, c - 1]) { const r = up ? n - 1 - i : i; if (!used[r][k]) bits.push(m[r][k] ^ (MASK[kind & 7](r, k) === 0)) }
  }
  const bytes = []
  for (let i = 0; i + 8 <= bits.length; i += 8) bytes.push(parseInt(bits.slice(i, i + 8).join(""), 2))
  const [ec, ...groups] = KIND[v], sizes = groups.flatMap(([c, s]) => Array(c).fill(s)), blocks = sizes.map(() => [])
  let at = 0
  for (let i = 0; i < Math.max(...sizes); i++) sizes.forEach((s, b) => { if (i < s) blocks[b].push(bytes[at++]) })
  const data = blocks.flatMap(b => [...b])
  for (let i = 0; i < ec; i++) for (const b of blocks) b.push(bytes[at++])
  for (const b of blocks) for (let i = 0; i < ec; i++) if (b.reduce((sum, x) => mul(sum, EXP[i]) ^ x, 0)) throw Error("error bytes")
  const all = data.map(x => x.toString(2).padStart(8, "0")).join(""), wide = v > 9 ? 16 : 8
  if (all.slice(0, 4) !== "0100") throw Error("mode")
  const len = parseInt(all.slice(4, 4 + wide), 2)
  return { v, mask: kind & 7, text: Buffer.from(Array.from({ length: len }, (_, i) => parseInt(all.substr(4 + wide + i * 8, 8), 2))).toString() }
}

const seen = new Set(), masks = new Set()
for (const len of [1, 14, 15, 26, 42, 62, 84, 106, 107, 122, 152, 180, 181, 200, 213]) {
  try {
    const q = readQr(execFileSync(exe, [String(len)]).toString())
    seen.add(q.v), masks.add(q.mask)
    check(`picture of ${len}`, q.text === Array.from({ length: len }, (_, i) => String.fromCharCode(33 + i * 7 % 90)).join(""), q.text)
  } catch (e) { check(`picture of ${len}`, false, e.message) }
}
check("all versions", seen.size === 10, [...seen])
check("too long", execFileSync(exe, ["214"]).toString().includes("too long"))
console.log("masks used:", [...masks].join())

const totp = (secret, step) => {
  const bits = [...secret].map(c => "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567".indexOf(c).toString(2).padStart(5, "0")).join(""), b = Buffer.alloc(8)
  b.writeBigUInt64BE(BigInt(step))
  const h = createHmac("sha1", Buffer.from(bits.match(/.{8}/g).map(x => parseInt(x, 2)))).update(b).digest()
  return String((h.readUInt32BE(h[19] & 15) & 0x7fffffff) % 1e6).padStart(6, "0")
}
const step = () => Math.floor(Date.now() / 30000)
const visitor = () => {
  const jar = {}
  return async (path, form) => {
    const r = await fetch(site + path, { method: form ? "POST" : "GET", redirect: "manual", body: form && new URLSearchParams(form), headers: { origin: site, cookie: Object.entries(jar).map(p => p.join("=")).join("; ") } })
    for (const c of r.headers.getSetCookie()) { const [, k, x] = /^([^=]+)=([^;]*)/.exec(c); x ? jar[k] = x : delete jar[k] }
    return { status: r.status, to: r.headers.get("location"), cache: r.headers.get("cache-control"), text: await r.text() }
  }
}
const password = "correct horse 77"
async function join(email) {
  const go = visitor()
  await go("/signup", { email, password })
  const start = await go("/two-step/start", {})
  check("start", start.to === "/two-step", JSON.stringify(start))
  const page = await go("/two-step")
  const url = new URL(readQr(/<svg[\s\S]*?<\/svg>/.exec(page.text)[0]).text), secret = url.searchParams.get("secret")
  check("address", url.protocol === "otpauth:" && decodeURIComponent(url.pathname).endsWith("localhost:" + email) && url.searchParams.get("issuer") === "localhost" && /^[A-Z2-7]{32}$/.test(secret), url.href)
  check("not kept by the browser", page.cache === "no-store", page.cache)
  check("secret not in the page text", !page.text.includes(secret))
  return { go, secret }
}
const fresh = async () => { while (Date.now() % 30000 > 15000) await new Promise(r => setTimeout(r, 500)) }
const { go, secret } = await join("ali@x.pk")
await fresh()
let r = await go("/two-step/on", { code: totp(secret, step() - 1) })
check("turn on, one step late", r.to === "/", JSON.stringify(r))
const login = (code, email = "ali@x.pk") => visitor()("/login", { email, password, code })
const now = totp(secret, step())
r = await login("")
check("no code", r.status === 400 && /Wrong code/.test(r.text), JSON.stringify(r))
r = await login(now.slice(0, 3) + " " + now.slice(3))
check("right code with a space", r.status === 303 && r.to === "/", JSON.stringify(r))
r = await login(now)
check("same code twice", r.status === 400 && /Wrong code/.test(r.text), JSON.stringify(r))
r = await login(totp(secret, step() - 1))
check("an older code after a newer one", r.status === 400, JSON.stringify(r))
r = await login(totp(secret, step() + 4))
check("a code of later", r.status === 400, JSON.stringify(r))
const next = totp(secret, step() + 1), both = await Promise.all(Array.from({ length: 5 }, () => login(next)))
check("five at the same moment: one gets in", both.filter(x => x.status === 303).length === 1, both.map(x => x.status + x.text).join())
const second = await join("sara@x.pk")
await fresh()
r = await second.go("/two-step/on", { code: totp(second.secret, step() - 1) })
check("sara on", r.to === "/", JSON.stringify(r))
const wrong = String((+totp(second.secret, step()) + 500000) % 1e6).padStart(6, "0")
let stopped = 0
for (let i = 0; i < 14 && !stopped; i++) if (/Too many tries/.test((await login(wrong, "sara@x.pk")).text)) stopped = i + 1
check("many wrong codes are stopped at the 11th", stopped === 11, stopped)
r = await login(totp(second.secret, step()), "sara@x.pk")
check("then the right code must wait too", /Too many tries/.test(r.text), JSON.stringify(r))
console.log(bad ? `${bad} FAILED` : `All ${good} two-step checks passed`)
process.exit(bad ? 1 : 0)
