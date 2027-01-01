// The part of Asaan that runs in the browser. The compiler writes app.js, which uses it.
// It connects to the HTML that the server sent, and then changes only the places that use a value
// that changed. tests/screens/SPEC.md says what the compiler must write.

// ---------- Mistakes and errors ----------

// A mistake in the program. It ends the current event, and `catch` in the program does not see it.
export class Stop extends Error {}
// An error that the program must handle: `fail`, or a server call that went wrong.
export class Failure extends Error {
  constructor(kind, message) { // "PublicError", "Error", "network", "badInput", "signedOut", "notAllowed", "oldPage" or the name of an own error
    super(message)
    this.kind = kind
  }
}
export const stop = (message) => { throw new Stop(message) }
export const fail = (message, kind = "Error") => { throw new Failure(kind, message) }
// `fail` with an object: an own error, or one that is passed on.
export const failWith = (error) => { throw error }
// The start of every `catch`: gives the error, or passes a mistake on.
export const caught = (e) => {
  if (e instanceof Failure) return e
  throw e
}

// After int(text) with a wrong text: a mistake, which `catch` does not see.
export const mustNot = (e) => stop(caught(e).message)

let problemBox = null
const hideProblem = () => { problemBox?.remove(); problemBox = null }
function problem(e) {
  console.error(e)
  hideProblem()
  problemBox = document.createElement("div")
  problemBox.className = "an-problem"
  problemBox.setAttribute("role", "alert")
  problemBox.textContent = "Something went wrong"
  document.body.appendChild(problemBox)
}

// ---------- Values that the screen follows ----------
// Reading `.v` while something is being worked out makes it depend on that value.
// Setting `.v` marks everything that depends on it, and the screen is updated right after.

let reader = null // what is being worked out now
let owner = null // the piece of screen that new things belong to
let journal = null // what `optimistic` changed
let waiting = [], inOrder = true, planned = false, nextId = 1, round = 0

class Source {
  users = new Set()
  used() {
    if (reader) {
      this.users.add(reader)
      reader.sources.add(this)
    }
  }
  changed() { for (const user of this.users) user.wake() }
}

const forget = (user) => {
  for (const source of user.sources) source.users.delete(user)
  user.sources.clear()
}

function follow(user, work) {
  const before = reader
  forget(user)
  reader = user
  try { return work() } finally { reader = before }
}

class State extends Source {
  constructor(value) { super(); this.value = value }
  get v() { this.used(); return this.value }
  set v(value) {
    if (value === this.value) return
    if (journal && !journal.has(this)) journal.set(this, this.value)
    this.value = value
    this.changed()
  }
}

class Computed extends Source {
  sources = new Set()
  old = true
  busy = false
  constructor(work) { super(); this.work = work; owner?.things.push(this) }
  get v() {
    this.used()
    if (this.busy) stop("This `computed` value uses itself")
    if (this.old) {
      this.old = false
      this.busy = true
      this.error = null
      try { this.value = follow(this, this.work) } catch (e) { this.error = e } finally { this.busy = false }
    }
    if (this.error) throw this.error
    return this.value
  }
  wake() {
    if (this.old) return
    this.old = true
    this.changed()
  }
  end() { forget(this) }
}

// Works something out, and calls `use` when the result is new.
class Watcher {
  sources = new Set()
  id = nextId++
  queued = false
  ended = false
  round = 0
  count = 0
  constructor(work, use, same) {
    this.work = work
    this.use = use
    this.same = same
    owner?.things.push(this)
  }
  wake() {
    if (this.queued || this.ended) return
    this.queued = true
    waiting.push(this)
    inOrder = false
    if (!planned) planned = true, queueMicrotask(update)
  }
  run() {
    if (this.round !== round) this.round = round, this.count = 0
    if (++this.count > 100) stop("This `watch` never ends, because it changes what it watches")
    const value = follow(this, this.work)
    if (this.same(value, this.value)) return
    this.value = value
    quietly(() => this.use(value))
  }
  end() { this.ended = true; forget(this) }
}

function quietly(work) { // reads inside do not count
  const before = reader
  reader = null
  try { return work() } finally { reader = before }
}

// The oldest first: an `if` was made before the parts inside it, so it can remove them before they
// read a value that is no longer there.
function update() {
  round++
  while (waiting.length) {
    if (!inOrder) waiting.sort((a, b) => b.id - a.id), inOrder = true
    const next = waiting.pop()
    next.queued = false
    if (next.ended) continue
    try { next.run() } catch (e) { problem(e) }
  }
  planned = false
}

// Everything that belongs to one piece of screen, so that it can end together.
class Scope {
  things = []
  run(work) {
    const before = owner
    owner = this
    try { return quietly(work) } finally { owner = before }
  }
  end() {
    for (const thing of this.things) thing.end()
    this.things = []
  }
}

export const state = (value) => new State(value)

// `state` outside the pages. Every page and view that uses the name gets the same one.
// `t` is its type when the browser saves it. `forPage`: it starts again on the next page.
const kept = new Map()
export function shared(name, make, t, forPage) {
  let s = kept.get(name)?.s
  if (!s) {
    s = state(make())
    kept.set(name, { s, forPage })
    if (t) keep("an-state:" + name, s, make, t)
  }
  // The server only knows the first value. With another one, its HTML is not right.
  if (connecting && !alike(s.value, make())) throw Object.assign(new Mismatch(name), { expected: true })
  return s
}
function keep(key, s, make, t) {
  const read = (text) => {
    try { return text === null ? make() : t.read(JSON.parse(text)) } catch { return make() } // such as one of an older version
  }
  try { s.value = read(localStorage.getItem(key)) } catch { return } // the visitor does not allow it
  const text = () => JSON.stringify(t.write(s.v)), before = owner
  owner = null // it belongs to no page, so it does not end
  try {
    const w = new Watcher(text, (now) => { try { localStorage.setItem(key, now) } catch { /* full */ } }, (a, b) => a === b)
    w.value = follow(w, text)
    window.addEventListener("storage", (e) => { // another tab changed it
      if (e.key !== key && e.key !== null) return
      const now = e.key === null ? null : e.newValue
      if (now === w.value) return
      w.value = now
      s.v = read(now)
    })
  } finally { owner = before }
}
// The same contents, also of objects.
function alike(a, b) {
  if (a instanceof State && b instanceof State) return alike(a.value, b.value)
  if (a === b) return true
  if (typeof a !== "object" || typeof b !== "object" || !a || !b || Object.getPrototypeOf(a) !== Object.getPrototypeOf(b)) return false
  if (a instanceof Map || a instanceof Set) return a.size === b.size && alike([...a], [...b])
  const names = Object.keys(a)
  return names.length === Object.keys(b).length && names.every((k) => Object.hasOwn(b, k) && alike(a[k], b[k]))
}

// user with { age: 31 }: a new object of the same class. Its fields that can change get a state of their own.
export function changedCopy(object, changes) {
  const made = Object.create(Object.getPrototypeOf(object))
  for (const [name, value] of Object.entries(object)) made[name] = value instanceof State ? state(value.v) : value
  if (origins.has(object)) origins.set(made, origins.get(object)) //? offline
  return Object.assign(made, changes)
}
export const computed = (work) => new Computed(work)
// form.isValid and others: form_more.js says it for the form that was used last.
let formNow = null
export function form(name) {
  if (!formNow) {
    formNow = state({ isValid: true, isSending: false, isChanged: false, mistakes: 0 })
    document.addEventListener("an-form", (event) => { formNow.v = event.detail })
  }
  return formNow.v[name]
}
export function watch(work, use) {
  const w = new Watcher(work, use, (a, b) => same(a, b, false))
  w.value = follow(w, work)
}

// optimistic { likes += 1  await like() } catch err { }. What changes before the first `await` is
// shown at once. The function that this gives puts it back, except what something else changed since.
export function optimistic() {
  const before = new Map(), now = new Map(), outer = journal
  const stop = () => {
    if (journal !== before) return
    journal = outer
    for (const s of before.keys()) now.set(s, s.value)
  }
  journal = before
  queueMicrotask(stop)
  return () => {
    stop()
    for (const [s, value] of before) if (s.value === now.get(s)) s.v = value
  }
}

// computed price = await getPrice(size): asks again when what it uses changes. Only the newest
// answer counts, and the last good one stays until then.
export function asked(work) {
  const result = state(null), loading = state(true), error = state(""), times = state(0)
  let turn = 0, ended = false
  owner?.things.push({ end() { ended = true } })
  const use = async (answer) => {
    const mine = ++turn
    let value, failed = null
    loading.v = true
    try { value = await answer } catch (e) { failed = e }
    if (ended || mine !== turn) return
    if (failed && !(failed instanceof Failure)) problem(failed)
    if (!failed) result.v = value
    error.v = failed ? (failed instanceof Failure && failed.message) || "Something went wrong" : ""
    loading.v = false
  }
  const w = new Watcher(() => { times.v; return work() }, use, () => false)
  w.value = follow(w, w.work)
  quietly(() => use(w.value))
  return Object.assign(result, { loading, error, again() { times.v = times.value + 1 } })
}

// onMount { } runs when the page or view is on the screen, and onDestroy { } when it goes away.
export function onMount(work) {
  let ended = false
  owner?.things.push({ end() { ended = true } })
  queueMicrotask(async () => {
    if (ended) return
    try { await work() } catch (e) { problem(e) }
  })
}
export function onDestroy(work) {
  let shown = false
  queueMicrotask(() => { shown = true })
  owner?.things.push({ async end() {
    if (!shown) return // it was never on the screen
    try { await quietly(work) } catch (e) { problem(e) }
  } })
}

// Runs `work` again and again. The time starts again when the work is done, so it never runs twice at once.
export function timer(time, work) {
  let ended = false, id = 0, next = performance.now()
  const plan = () => {
    const now = performance.now(), wait = limit(quietly(time), 50, 2 ** 31 - 1)
    next = Math.max(next + wait, now + 50) // a late one does not make the others late
    id = setTimeout(run, Math.min(next - now, wait))
  }
  const run = async () => {
    try { await work() } catch (e) { problem(e) }
    if (!ended) plan()
  }
  owner?.things.push({ end() { ended = true; clearTimeout(id) } })
  plan()
}

// Calls `use` now, and again after each change. `value` may also be a plain value.
// Gives the watcher, which remembers the last value that was used.
function each(value, use) {
  if (typeof value !== "function") return quietly(() => use(value))
  const w = new Watcher(value, use, (a, b) => a === b)
  w.value = follow(w, value)
  quietly(() => use(w.value))
  return w
}

// ---------- Numbers ----------

const MOST = Number.MAX_SAFE_INTEGER
const INT_BIG = "The result is too big for `int`"
const DEC_BIG = "The result is too big for `decimal`"
const ZERO = "Cannot divide by zero"
const ONE = 1000000000000n
const DEC_MOST = (1n << 127n) - 1n

const whole = (n) => (n >= -MOST && n <= MOST ? n + 0 : stop(INT_BIG)) // + 0 turns -0 into 0
const real = (x) => (x - x === 0 ? x : stop("The result is too big for `float`"))
const size = (a) => (a < 0n ? -a : a)
const exact = (d) => (size(d) <= DEC_MOST ? d : stop(DEC_BIG))
const loose = (d) => (d === -DEC_MOST - 1n ? d : exact(d)) // plus and minus can reach one further

// Rounds to the nearest. An exact half goes to the even digit, as banks do.
function split(up, down) {
  const minus = up < 0n !== down < 0n
  up = size(up)
  down = size(down)
  let n = up / down
  const twice = (up % down) * 2n
  if (twice > down || (twice === down && n & 1n)) n++
  return exact(minus ? -n : n)
}

export const addInt = (a, b) => whole(a + b)
export const subInt = (a, b) => whole(a - b)
export const mulInt = (a, b) => whole(a * b)
export const restInt = (a, b) => (b === 0 ? stop(ZERO) : (a % b) + 0)
// The signs of JavaScript only use 32 bits, but an `int` has 64.
const small = (a, b) => (a | 0) === a && (b | 0) === b
const shift = (b) => (b >= 0 && b <= 63 ? 2 ** b : stop("The number after `<<` and `>>` must be from 0 to 63"))
export const andInt = (a, b) => (small(a, b) ? a & b : whole(Number(BigInt(a) & BigInt(b))))
export const orInt = (a, b) => (small(a, b) ? a | b : whole(Number(BigInt(a) | BigInt(b))))
export const xorInt = (a, b) => (small(a, b) ? a ^ b : whole(Number(BigInt(a) ^ BigInt(b))))
export const leftInt = (a, b) => whole(a * shift(b))
export const rightInt = (a, b) => Math.floor(a / shift(b)) + 0
export const div = (a, b) => (b === 0 ? stop(ZERO) : (a - (a % b)) / b + 0)
export const addFloat = (a, b) => real(a + b)
export const subFloat = (a, b) => real(a - b)
export const mulFloat = (a, b) => real(a * b)
export const divideFloat = (a, b) => (b === 0 ? stop(ZERO) : real(a / b))
export const addDec = (a, b) => loose(a + b)
export const subDec = (a, b) => loose(a - b)
export const mulDec = (a, b) => split(a * b, ONE)
export const divideDec = (a, b) => (b === 0n ? stop(ZERO) : split(a * ONE, b))

export const intToFloat = (n) => n
export const intToDec = (n) => BigInt(n) * ONE
export const floatToInt = (x) => whole(Math.trunc(x))
export const decToInt = (d) => { const n = d / ONE; return size(n) <= BigInt(MOST) ? Number(n) : stop(INT_BIG) }
export const decToFloat = (d) => Number(textDec(d))
// From the shortest digits, so that 0.1 stays exactly 0.1.
export function floatToDec(x) {
  if (!(x > -3e26 && x < 3e26)) stop(DEC_BIG)
  const [digits, power] = Math.abs(x).toExponential().replace(".", "").split("e")
  const keep = Number(power) + 13
  if (keep < 0) return 0n
  let n = BigInt("0" + digits.slice(0, keep).padEnd(keep, "0"))
  if (digits[keep] >= "5") n++
  return exact(x < 0 ? -n : n)
}

function textDec(d) {
  const n = size(d), after = (n % ONE).toString().padStart(12, "0").replace(/0+$/, "")
  return `${d < 0n ? "-" : ""}${n / ONE}${after && "."}${after}`
}

// Reads the digits of a decimal that is known to look like one. Gives a problem as text.
function readDec(s) {
  const [before, after = ""] = s.replace("-", "").split(".")
  if (/[1-9]/.test(after.slice(12))) return "has more than 12 digits after the point"
  const n = BigInt(before + after.slice(0, 12).padEnd(12, "0"))
  return n > DEC_MOST ? "is too big for `decimal`" : s[0] === "-" ? -n : n
}

function badNumber(s, what) {
  let part = "", bytes = 0
  for (const c of s) {
    bytes += c < "\x80" ? 1 : c < "\u0800" ? 2 : c.length === 1 ? 3 : 4
    if (bytes > 40) { part += "..."; break }
    part += c
  }
  fail(`"${part}" ${what}`)
}
export function fromName(s, choices) { // Color(text)
  const found = choices.find((c) => c[0] === s)
  return found ? found[1] : badNumber(s, `is not one of: ${choices.map((c) => c[0]).join(", ")}`)
}
export function parseInt(s) {
  if (!/^-?[0-9]+$/.test(s)) badNumber(s, "is not a whole number")
  const n = Number(s)
  return Number.isSafeInteger(n) ? n + 0 : badNumber(s, "is too big for `int`")
}
export function parseFloat(s) {
  if (!/^-?[0-9]+(\.[0-9]+)?([eE][-+]?[0-9]+)?$/.test(s)) badNumber(s, "is not a number")
  const x = Number(s)
  return x - x === 0 ? x : badNumber(s, "is too big for `float`")
}
export function parseDec(s) {
  if (!/^-?[0-9]+(\.[0-9]+)?$/.test(s)) badNumber(s, "is not a number")
  const d = readDec(s)
  return typeof d === "bigint" ? d : badNumber(s, d)
}

// ---------- Text ----------

const half = /[\uD800-\uDFFF]/gu // half of a character, which UTF-8 cannot hold
const clean = (s) => s.replace(half, "\uFFFD")

// `show` is for a value inside "{ }".
export const show = (x) => (typeof x === "string" ? x : x instanceof One ? show(x.values[0]) : shown(x))
function shown(x) {
  if (x === null) return "null"
  if (typeof x === "string") return `"${x.replace(/["\\\n\r\t]/g, (c) => ({ "\n": "\\n", "\r": "\\r", "\t": "\\t" })[c] ?? "\\" + c)}"`
  if (typeof x === "bigint") return textDec(x)
  if (Array.isArray(x)) return `[${x.map(shown).join(", ")}]`
  if (x instanceof Map) return `{${Array.from(x, ([k, v]) => `${shown(k)}: ${shown(v)}`).join(", ")}}`
  if (x instanceof Set) return `Set([${Array.from(x, shown).join(", ")}])`
  if (x instanceof One) return shown(x.values[0])
  if (x instanceof Choice) return x.values.length ? `${x.name}(${x.values.map(shown).join(", ")})` : x.name
  if (typeof x === "function") return "function"
  if (typeof x === "object") return x.$equal ? "object" : x.constructor.name
  return String(x)
}

export function length(x) {
  if (typeof x !== "string") return x.size ?? x.length
  let n = 0
  for (const _ of x) n++
  return n
}
// The same spaces as in library.js and in C.
const spaces = "[ \\t-\\r\\u00a0\\u2000-\\u200a\\u2028\\u2029\\u202f\\u205f\\u3000\\ufeff]+"
const space = new RegExp(`^${spaces}|${spaces}$`, "g")
export const trim = (s) => s.replace(space, "")
export const splitText = (s, by) => (by ? s.split(by) : [...s])
export const replace = (s, old, by) => (old ? s.split(old).join(by) : s)

const evenPair = (c) => (c >= 0x100 && c <= 0x137 && c !== 0x130 && c !== 0x131) || (c >= 0x14a && c <= 0x177) || (c >= 0x460 && c <= 0x481) || (c >= 0x48a && c <= 0x4bf) || (c >= 0x4d0 && c <= 0x52f)
const oddPair = (c) => (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17e) || (c >= 0x4c1 && c <= 0x4ce)
const pairs = [[0x3ac, 0x386], [0x3ad, 0x388], [0x3ae, 0x389], [0x3af, 0x38a], [0x3cc, 0x38c], [0x3cd, 0x38e], [0x3ce, 0x38f], [0xff, 0x178], [0x4cf, 0x4c0]]
const between = (c, ...ends) => ends.some(([from, to]) => c >= from && c <= to)
// The same letters as the server changes, which are fewer than the browser knows.
function changeCase(s, upper) {
  return s.replace(/[A-Za-z\u0080-\u07ff]/g, (letter) => {
    let c = letter.charCodeAt(0)
    const pair = pairs.find((p) => p[upper ? 0 : 1] === c)
    if (evenPair(c)) c = upper ? c & ~1 : c | 1
    else if (oddPair(c)) c = upper ? c - !(c & 1) : c + (c & 1)
    else if (pair) c = pair[upper ? 1 : 0]
    else if (upper) {
      if ((between(c, [0x61, 0x7a], [0xe0, 0xfe], [0x3b1, 0x3cb], [0x430, 0x44f])) && c !== 0xf7 && c !== 0x3c2) c -= 32
      else if (c === 0x3c2) c = 0x3a3
      else if (between(c, [0x450, 0x45f])) c -= 80
    } else {
      if (between(c, [0x41, 0x5a], [0xc0, 0xde], [0x391, 0x3ab], [0x410, 0x42f]) && c !== 0xd7 && c !== 0x3a2) c += 32
      else if (between(c, [0x400, 0x40f])) c += 80
    }
    return String.fromCharCode(c)
  })
}
export const upper = (s) => changeCase(s, true)
export const lower = (s) => changeCase(s, false)

// ---------- Lists, maps and choices ----------
// A list or map never changes: each change gives a new one, so older copies keep their values.

const placeIn = (list, i) => {
  if (i >= 0 && i < list.length) return i
  stop(list.length ? `Position ${i} is not in this list. Its positions are 0 to ${list.length - 1}` : `Position ${i} is not in this list, because it is empty`)
}
export const at = (list, i) => list[placeIn(list, i)]
export const get = (from, key) => (from instanceof Map ? from.get(key) : from[key]) ?? null
export const add = (list, item) => (list instanceof Set ? new Set(list).add(item) : [...list, item])
export function put(from, key, value) {
  if (from instanceof Map) return new Map(from).set(key, value)
  const list = from.slice()
  list[placeIn(from, key)] = value
  return list
}
export function remove(from, key) {
  if (Array.isArray(from)) return placeIn(from, key), from.filter((_, i) => i !== key)
  if (!from.has(key)) return from
  const map = from instanceof Set ? new Set(from) : new Map(from)
  map.delete(key)
  return map
}
export const contains = (list, item) => list.some((x) => same(x, item))
export const keys = (map) => [...map.keys()]
export const step = (n) => n || stop("The `step` of a loop cannot be 0")
export function* take(values, most) { // for n in count(100).take(5): it never asks for one more
  if (most > 0) for (const value of values) { yield value; if (!--most) return }
}
export const range = (from, to, by = 1) => Array.from({ length: Math.max(0, Math.floor((to - from) / step(by)) + 1) }, (_, i) => from + i * by)

// Text is compared by character code, as the server does. JavaScript alone would put emoji too early.
const unit = (c) => (c < 0xd800 ? c : c < 0xe000 ? c + 0x2000 : c - 0x800)
export function compare(a, b) {
  if (typeof a === "string") {
    let i = 0
    while (i < a.length && a.charCodeAt(i) === b.charCodeAt(i)) i++
    if (i === a.length || i === b.length) return a.length - b.length
    return unit(a.charCodeAt(i)) - unit(b.charCodeAt(i))
  }
  return a < b ? -1 : a > b ? 1 : 0
}

class Choice {
  constructor(name, values) { this.name = name; this.values = values }
}
// A value of int | string: the name of its type, and the value.
class One extends Choice {}
export const one = (name, value) => (value === null ? null : new One(name, [value]))
export const widen = (x, names) => (x && names[x.name] ? new One(names[x.name], x.values) : x)

// `==`: lists, maps and choices are equal when their contents are. Objects only when they are the same one,
// or when their class has its own `==`. A `watch` does not ask that: with `own` false, another object is a change.
export function same(a, b, own = true) {
  if (a === b) return true
  if (a?.$equal && b) return own && a.$equal(b)
  if (Array.isArray(a) && Array.isArray(b)) return a.length === b.length && a.every((x, i) => same(x, b[i], own))
  if (a instanceof Map && b instanceof Map) {
    if (a.size !== b.size) return false
    for (const [k, v] of a) if (!b.has(k) || !same(v, b.get(k), own)) return false
    return true
  }
  if (a instanceof Set && b instanceof Set) return a.size === b.size && [...a].every((x) => b.has(x))
  if (a instanceof Choice && b instanceof Choice) return a.name === b.name && a.values.every((x, i) => same(x, b.values[i], own))
  return false
}

// ---------- Types: reading and writing JSON ----------

const wrong = () => { throw new TypeError("The data does not have the expected type") }
const need = (ok, x) => (ok ? x : wrong())
const type = (read, write = (x) => x) => ({ read, write })

export const nothing = type(() => undefined)
export const bool = type((j) => need(typeof j === "boolean", j))
export const int = type((j) => need(Number.isSafeInteger(j), j + 0))
export const float = type((j) => need(typeof j === "number" && j - j === 0, j))
const TIME = /^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d\.\d{3}Z$/
export const time = type((j) => {
  const t = need(typeof j === "string" && TIME.test(j), j) && Date.parse(j)
  return need(t === t, t)
}, (t) => new Date(t).toISOString())
export const string = type((j) => need(typeof j === "string", j))
export const decimal = type((j) => {
  const d = need(typeof j === "string" && /^-?[0-9]+(\.[0-9]+)?$/.test(j), j) && readDec(j)
  return need(typeof d === "bigint", d)
}, textDec)
export const maybe = (t) => type((j) => (j === null ? null : t.read(j)), (x) => (x === null ? null : t.write(x)))
export const list = (t) => type((j) => need(Array.isArray(j), j).map((x) => t.read(x)), (x) => x.map((i) => t.write(i)))
// A list of pairs, because JSON objects do not keep the order of keys like "2" and "10".
export const map = (k, t) => type(
  (j) => new Map(need(Array.isArray(j), j).map((p) => need(Array.isArray(p) && p.length === 2, [k.read(p[0]), t.read(p[1])]))),
  (x) => Array.from(x, ([a, b]) => [k.write(a), t.write(b)]))

// A list in JSON, on the server too.
export const set = (t) => type((j) => new Set(need(Array.isArray(j), j).map((x) => t.read(x))), (x) => Array.from(x, (i) => t.write(i)))

// const Payment = choices(["cash"], ["card", () => [["number", string]]]), then Payment.make.cash and
// Payment.make.card("4242"). In JSON: "cash" and {"card": {"number": "4242"}}, the same as in an api.
export function choices(...names) {
  const make = Object.create(null), kinds = new Map()
  for (const [name, fields] of names) {
    kinds.set(name, fields)
    make[name] = fields ? (...values) => new Choice(name, values) : new Choice(name, [])
  }
  return {
    make,
    read(j) {
      const name = typeof j === "string" ? j : Object.keys(need(j !== null && typeof j === "object", j))[0]
      need(kinds.has(name) && !kinds.get(name) === (typeof j === "string"))
      return typeof j === "string" ? make[name] : make[name](...kinds.get(name)().map(([field, t]) => need(Object.hasOwn(j[name], field), t.read(j[name][field]))))
    },
    write: (x) => (x.values.length ? { [x.name]: Object.fromEntries(kinds.get(x.name)().map(([field, t], i) => [field, t.write(x.values[i])])) } : x.name),
  }
}

// union(["int", int], ["string", string]). Between our own server and this page it is [number of the type, value].
export const union = (...types) => type(
  (j) => one(need(Array.isArray(j) && j.length === 2 && types[j[0]], types[j?.[0]])[0], types[j[0]][1].read(j[1])),
  (x) => { const i = types.findIndex(([name]) => name === x.name); return [i, types[i][1].write(x.values[0])] })

// The type of a class. `fields` gives [name, type] in the order of the inputs of `new`.
export const object = (made, fields) => type((j) => {
  need(j !== null && typeof j === "object" && !Array.isArray(j))
  const x = new (made())(...fields().map(([name, t]) => need(Object.hasOwn(j, name), j) && t.read(j[name])))
  origins.set(x, j) //? offline
  return x
}, (x) => {
  const j = Object.create(null)
  for (const [name, t] of fields()) j[name] = t.write(x[jsName(name)])
  return j
})
const jsName = (name) => (name in Object.prototype || name === "then" || name === "prototype" ? name + "$" : name)

// ---------- Making values safe for HTML and CSS: the same rules as on the server ----------

const codes = { "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;", "\r": "&#13;", "\0": "\uFFFD" }
export const escape = (s) => clean(s).replace(/[&<>"'\r\0]/g, (c) => codes[c])
// The same rule as an_web_link_ok: a page of this site, or a normal link. Not javascript: or data:.
const safeAddress = (s) => !/[\0-\x1f\x7f]|^ /.test(s) && (/^(https?:\/\/|mailto:|tel:)/i.test(s) || !/^[^/?#]*:/.test(s))
export const address = (s) => (safeAddress(s) ? escape(s) : "#")
// A value that is one part of an address: everything special becomes %XX.
export const addressPart = (s) => encodeURIComponent(clean(s)).replace(/[!'()*]/g, (c) => "%" + c.charCodeAt(0).toString(16).toUpperCase())

const readColor = (s) => {
  if (!/^#([0-9a-f]{3}|[0-9a-f]{6})$/i.test(s)) return null
  return s.length === 4 ? [1, 2, 3].map((i) => Number("0x" + s[i]) * 17) : [1, 3, 5].map((i) => Number("0x" + s.slice(i, i + 2)))
}
const lightPart = (c) => { const x = c / 255; return x * (x * (x * 0.305306011 + 0.682171111) + 0.012522878) }
const light = ([r, g, b]) => 0.2126 * lightPart(r) + 0.7152 * lightPart(g) + 0.0722 * lightPart(b)
const hex = (c) => "#" + c.map((n) => n.toString(16).padStart(2, "0")).join("")
function darkColor(c, job) {
  let n = c
  if (job === "ink" || (job === "edge" && light(c) <= 0.179)) {
    for (let k = 1; k <= 16 && light(n) < (job === "ink" ? 0.32 : 0.12); k++) n = c.map((x) => x + Math.trunc(((255 - x) * k) / 16))
    return n
  }
  if (light(c) <= 0.179) return c
  for (let k = 63; k >= 0 && light(n) > (job === "behind" ? 0.015 : 0.06); k--) n = c.map((x) => Math.trunc((x * k) / 64))
  return n
}
const bothColors = (c, job) => {
  const day = hex(c), night = hex(darkColor(c, job))
  return day === night ? day : `var(--an-d,${day}) var(--an-l,${night})`
}

const digits = (n, by = 1000) => String(Math.trunc(n * by + (n < 0 ? -0.5 : 0.5)) / 1000)
const pixels = (name) => (n) => {
  if (typeof n === "string") return /width|height/.test(name) && /^\d{1,3}%$/.test(n) && Number(n.slice(0, -1)) <= 100 ? [[name, Number(n.slice(0, -1)) + "%"]] : []
  if (typeof n !== "number" || !(n >= 0 && n <= 10000)) return []
  const letters = name === "font-size"
  return [[name, Math.trunc(n * (letters ? 250 : 4000) + 0.5) / 1000 + (letters ? "rem" : "px")]]
}
const colored = (name, job, before = "") => (s) => { const c = readColor(s); return c ? [[name, before + bothColors(c, job)]] : [] }
const oneOf = (name, from) => (s) => (Object.hasOwn(from, s) ? `${name}:${from[s]}`.split("|").map((one) => [one.slice(0, one.indexOf(":")), one.slice(one.indexOf(":") + 1)]) : [])
const inRange = (from, to, css, whole) => (n) => (typeof n === "number" && n >= from && n <= to && !(whole && n % 1) ? css(digits(n), n) : [])
const moves = (after) => Object.fromEntries(["fade", "up", "down", "start", "end", "grow"].map((name) => [name, `an-${name} ${after}`]))
const corner = (block, inline) => `absolute|z-index:1|inset-block:${block}|inset-inline:${inline}`
const ends = { start: "flex-start", center: "center", end: "flex-end" }
const styleWords = { //= pieces
  padding: pixels("padding"),
  paddingX: pixels("padding-inline"),
  paddingY: pixels("padding-block"),
  margin: pixels("margin"),
  gap: pixels("gap"),
  radius: pixels("border-radius"),
  width: pixels("width"),
  minWidth: pixels("min-width"),
  maxWidth: pixels("max-width"),
  height: pixels("height"),
  minHeight: pixels("min-height"),
  maxHeight: pixels("max-height"),
  fontSize: pixels("font-size"),
  color: colored("color", "ink"),
  background: colored("background-color", "behind"),
  border: colored("border", "edge", "1px solid "),
  fill: (s) => { const c = readColor(s); return c ? [["background-color", hex(c)], ["border-color", hex(c)], ["color", light(c) > 0.179 ? "#000000" : "#ffffff"]] : [] },
  shadow: (n) => ([0, 1, 2, 3].includes(n) ? [["box-shadow", `var(--an-shadow-${n})`]] : []),
  align: oneOf("align-items", { ...ends, stretch: "stretch" }),
  justify: oneOf("justify-content", { ...ends, between: "space-between" }),
  textAlign: oneOf("text-align", { start: "start", center: "center", end: "end" }),
  weight: oneOf("font-weight", { normal: "400", medium: "500", bold: "700" }),
  lineHeight: inRange(0.5, 10, (n) => [["line-height", n]]),
  letterSpacing: inRange(-10, 100, (_, n) => [["letter-spacing", `calc(var(--an-spacing,1)*${digits(n, 10)}em)`]]),
  lines: inRange(1, 100, (n) => [["-webkit-line-clamp", n], ["display", "-webkit-box"], ["-webkit-box-orient", "vertical"], ["overflow", "hidden"]], true),
  opacity: inRange(0, 100, (_, n) => [["opacity", digits(n, 10)]]),
  time: inRange(0, 10000, (n) => [["--an-time", n + "ms"]], true),
  backgroundTo: (s) => { const c = readColor(s); return c ? [["background-image", `linear-gradient(transparent,${bothColors(c, "behind")})`]] : [] },
  borderTop: colored("border-top", "edge", "1px solid "),
  borderBottom: colored("border-bottom", "edge", "1px solid "),
  borderStart: colored("border-inline-start", "edge", "1px solid "),
  borderEnd: colored("border-inline-end", "edge", "1px solid "),
  radiusTopStart: pixels("border-start-start-radius"),
  radiusTopEnd: pixels("border-start-end-radius"),
  radiusBottomStart: pixels("border-end-start-radius"),
  radiusBottomEnd: pixels("border-end-end-radius"),
  underline: oneOf("text-decoration", { true: "underline", false: "none" }),
  italic: oneOf("font-style", { true: "italic", false: "normal" }),
  grow: oneOf("flex", { true: "1 1 0|min-width:0", false: "none" }),
  sticky: oneOf("position", { true: "sticky|top:0|z-index:10", false: "static" }),
  over: oneOf("position", { topStart: corner("8px auto", "8px auto"), topEnd: corner("8px auto", "auto 8px"), bottomStart: corner("auto 8px", "8px auto"), bottomEnd: corner("auto 8px", "auto 8px"),
    center: "absolute|z-index:1|inset:0|margin:auto|width:fit-content|height:fit-content", all: "absolute|z-index:1|inset:0" }),
  animate: oneOf("animation", { ...moves("var(--an-time,.35s) ease-out backwards"), shake: "an-shake var(--an-time,.35s) ease-in-out" }),
  appear: oneOf("animation", moves("linear backwards|animation-timeline:view()|animation-range:entry 0% entry 70%")),
  soft: oneOf("transition", { true: "all var(--an-time,.2s) ease", false: "none" }),
  ratio: (s) => (/^(1:1|4:3|3:2|16:9|21:9|3:4|2:3|9:16)$/.test(s) ? [["aspect-ratio", s.replace(":", "/")]] : []),
}

// ---------- The parts of the screen ----------
// The same HTML as parts.h. `p.name` is the value of an input now, `cls` its classes, and `id` is new
// for each part. [html, where the inside goes, how many elements, how many come before the inside]
// The place inside is a selector, "" for the element itself, and missing when nothing goes in.

const attr = (name, value) => (value === undefined || value === null || value === false ? "" : ` ${name}="${value === true ? "" : escape(value)}"`)
// attr={value} in html. kind: true for an address, null where true and false are words, such as aria-hidden
export const attribute = (name, value, kind) => (value === undefined || value === null ? "" : attr(name, kind === true ? (safeAddress(String(value)) ? value : "#") : kind === null ? String(value) : value))
const cls = (kind, p) => attr("class", p?.class ? `${kind} ${p.class}` : kind)
export const classes = (...all) => () => all.map((c) => (typeof c === "function" ? c() : c)).filter(Boolean).join(" ")
const ownAttribute = (name) => /^(title|role|lang|dir|tabindex|translate|hidden|inputmode|autocomplete|enterkeyhint|spellcheck|(data|aria)-[a-z0-9-]+)$/.test(name) // as in screen.h
const tag = (name, start, inside = "") => `<${name}${start}>${inside}</${name}>`
const either = (value, all, normal) => (all.split(" ").includes(value) ? value : normal)
const limit = (n, from, to) => Math.min(Math.max(n, from), to)
const maybeTag = (name, kind, text) => (text === undefined || text === null ? "" : tag(name, cls(kind), escape(text)))
const link = (name, to) => attr(name, safeAddress(to) ? to : "#")

let iconPaths = {}
export const icons = (all) => { iconPaths = all } // the ones that this program uses
const icon = (name, p, label) => tag("svg", `${cls(name === "arrow" || name === "back" ? "an-icon an-turn" : "an-icon", p)} viewBox="0 0 24 24"${label ? ` role="img"${attr("aria-label", label)}` : ' aria-hidden="true"'}`, `<path d="${escape(iconPaths[name] ?? "")}"/>`)
const given = (s) => s !== undefined && s !== null // an empty text is also given
const picture = (kind, p, src, label) => `<img${cls(kind, p)}${attr("src", safeAddress(src) || /^data:image\/(jpeg|png|webp);base64,[A-Za-z0-9+/=]*$/.test(src) ? src : "#")}${attr("alt", label)}${p?.first ? "" : ' loading="lazy"'} decoding="async">`

const ourWords = { ur: { Menu: "مینو", Close: "بند کریں", "Dark mode": "گہرا رنگ", Pages: "صفحات", Previous: "پچھلا", Next: "اگلا", From: "سے", To: "تک", Clear: "صاف کریں", Show: "دکھائیں", Sent: "بھیج دیا گیا" }, ar: { Menu: "القائمة", Close: "إغلاق", "Dark mode": "الوضع الداكن", Pages: "الصفحات", Previous: "السابق", Next: "التالي", From: "من", To: "إلى" } }
Object.assign(ourWords.ur, { "changes are not sent yet": "تبدیلیاں ابھی نہیں بھیجی گئیں", "change is not sent yet": "تبدیلی ابھی نہیں بھیجی گئی", "Send again": "دوبارہ بھیجیں", Remove: "ہٹا دیں", "Somebody else changed this too": "کسی اور نے بھی اسے بدلا ہے", "Somebody else removed this": "کسی اور نے اسے ہٹا دیا ہے", Yours: "آپ کا", Now: "اب", "Keep mine": "میرا رکھیں", "Keep the other": "دوسرا رکھیں" }) //? offline
Object.assign(ourWords.ar, { "changes are not sent yet": "تغييرات لم تُرسل بعد", "change is not sent yet": "تغيير لم يُرسل بعد", "Send again": "أرسل مرة أخرى", Remove: "إزالة", "Somebody else changed this too": "غيّر شخص آخر هذا أيضًا", "Somebody else removed this": "أزال شخص آخر هذا", Yours: "نسختك", Now: "الآن", "Keep mine": "احتفظ بنسختي", "Keep the other": "احتفظ بالأخرى" }) //? offline
const ourWord = (english) => ourWords[document.documentElement.lang?.slice(0, 2)]?.[english] ?? english
const fromRight = (code) => ["ar", "ur", "fa", "he", "ps", "sd", "ug", "yi", "dv", "ckb"].includes(code.split("-")[0])

const holder = (name, kind) => [(p) => tag(name, cls(kind, p)), ""]
const button = (p, kinds, more, inside) => tag("button", `${cls(`an-button${kinds}`, p)}${more}`, inside)
const ruled = (p) => (p.rules_ ?? "").replaceAll('="today"', () => `="${new Date(Date.now() - new Date().getTimezoneOffset() * 60000).toISOString().slice(0, 10)}"`)
const flags = (p) => attr("name", p.name) + attr("required", p.required) + attr("disabled", p.disabled) + attr("readonly", p.readOnly) + ruled(p) + attr("data-an-say", p.message)
// The words and buttons around a field, and the small texts under it. parts.h writes the same.
const side = (text) => maybeTag("span", "an-side", text)
const sides = (p, inside) => given(p.before) || given(p.after) || p.clear || p.show ? tag("span", ' class="an-with"', side(p.before) + inside + side(p.after)
  + (p.clear ? tag("button", ` class="an-side an-clear an-js" type="button"${attr("aria-label", ourWord("Clear"))}`, icon("close")) : "")
  + (p.show ? tag("button", ' class="an-side an-show an-js" type="button" aria-pressed="false"', ourWord("Show")) : "")) : inside
const under = (p, value) => (p.showCount ? tag("small", ' class="an-count an-js"', String([...(value ?? "")].length)) : "") + maybeTag("small", "an-hint", p.hint)
const field = (p, inside) => tag("label", cls("an-field", p), maybeTag("span", "an-label", p.label) + sides(p, inside) + under(p, p.value))
const tick = (kind, input, p) => tag("label", cls(kind, p), `<input${input}${flags(p)}${attr("checked", p.checked)}>` + tag("span", "", escape(p.label)) + under(p))
const mood = (p) => either(p.kind, "info good warning bad", "info")
const isNumber = (s) => /^[0-9.,\-+% ]+$/.test(s) && /[0-9]/.test(s)
const number = (n) => escape(show(n))

function chart(p) {
  const names = p.names, count = Math.min(names.length, p.values.length), v = p.values.slice(0, count)
  const most = Math.max(0, ...v), least = Math.min(0, ...v), space = most - least > 0 ? most - least : 1
  const caption = tag("figcaption", "", escape(p.label))
  if (count > 1 && p.kind === "line") {
    const points = v.map((n, i) => `${((100 * i) / (count - 1)).toFixed(2)},${(96 - 92 * ((n - least) / space)).toFixed(2)} `).join("")
    const line = tag("svg", ` class="an-line" viewBox="0 0 100 100" preserveAspectRatio="none" role="img"${attr("aria-label", v.map((n, i) => `${names[i]} ${show(n)}`).join(", "))}`, `<polyline points="${points}"/>`)
    return tag("figure", cls("an-chart", p), caption + line + tag("div", ' class="an-ends" aria-hidden="true"', [0, count - 1].map((i) => tag("span", "", `${escape(names[i])}: ${number(v[i])}`)).join("")))
  }
  const bar = (n) => `<svg class="an-bar" height="14" aria-hidden="true"><rect width="${(n > 0 ? (100 * n) / (most > 0 ? most : 1) : 0).toFixed(2)}%" height="14" rx="4"/></svg>`
  return tag("figure", cls("an-chart", p), caption + tag("table", "", v.map((n, i) => tag("tr", "", tag("th", ' scope="row"', escape(names[i])) + tag("td", "", bar(n)) + tag("td", "", number(n)))).join("")))
}

const parts = { //= pieces
  column: holder("div", "an-column"),
  row: holder("div", "an-row"),
  box: [(p) => tag("div", cls("an-box", p) + ("draggable" in p ? ' draggable="true"' : "") + ("onKey" in p ? ' tabindex="0"' : "")), ""],
  footer: holder("footer", "an-footer"),
  tabs: holder("div", "an-tabs"),
  grid: [(p) => tag("div", cls(`an-grid an-n${limit(p.columns ?? 3, 1, 6)}`, p)), ""],
  section: [(p) => {
    const head = maybeTag("h2", "an-heading", p.title) + maybeTag("p", "an-text", p.text)
    return tag("section", cls("an-section", p) + attr("id", p.id), head && tag("div", ' class="an-section-head"', head))
  }, "", 1, (p) => (p.title ?? p.text ?? null) === null ? 0 : 1],
  card: [(p) => tag("article", cls("an-card", p), (given(p.image) ? picture("an-image an-cover", null, p.image, p.label ?? "") : "") + maybeTag("h3", "an-heading", p.title)), "", 1, (p) => (given(p.image) ? 1 : 0) + ((p.title ?? null) === null ? 0 : 1)],
  hero: [(p) => tag("section", cls("an-hero", p), (given(p.image) ? picture("an-image", null, p.image, p.label ?? "") : "") + tag("div", ' class="an-hero-text"', tag("h1", ' class="an-heading"', escape(p.title)) + maybeTag("p", "an-text", p.text) + tag("div", ' class="an-row"'))), ".an-hero-text>.an-row"],
  menu: [(p, id) => tag("header", cls("an-menu", p), tag("a", ' class="an-brand"' + link("href", p.to ?? "/"), escape(p.name))
    + tag("button", ` class="an-button an-menu-button" type="button" popovertarget="${id}"${attr("aria-label", ourWord("Menu"))}`, icon("menu"))
    + tag("nav", ` id="${id}" popover=""${attr("aria-label", ourWord("Menu"))}`)), "nav"],
  tab: [(p, id, place) => `<input class="an-tab" type="radio" name="${place.group}" id="${id}"${place.first ? ' checked=""' : ""}>` + tag("label", ` for="${id}"`, escape(p.title)) + tag("div", cls("an-panel", p)), "", 3],
  accordion: [(p) => tag("details", cls("an-accordion", p) + attr("open", p.open), tag("summary", "", tag("span", "", escape(p.title)) + icon("plus")) + tag("div", ' class="an-panel"')), ".an-panel"],
  dialog: [(p, id) => button(p, "", ` type="button" popovertarget="${id}"`, escape(p.button))
    + tag("dialog", ` class="an-dialog" id="${id}" popover="" aria-labelledby="${id}-title"`, tag("div", ' class="an-dialog-head"', tag("h2", ` class="an-heading" id="${id}-title"`, escape(p.title ?? p.button))
      + tag("button", ` class="an-button an-close" type="button" popovertarget="${id}" popovertargetaction="hide"${attr("aria-label", ourWord("Close"))}`, icon("close"))) + tag("div", ' class="an-panel"')), ".an-panel", 2],
  dropdown: [(p, id) => tag("div", cls("an-dropdown", p), tag("button", ` class="an-button" type="button" popovertarget="${id}"`, escape(p.title)) + tag("div", ` class="an-panel an-drop" id="${id}" popover=""`)), ".an-drop"],
  tooltip: [(p, id) => tag("div", cls("an-tooltip", p) + ` role="group" aria-describedby="${id}"${attr("tabindex", p.focus ? "0" : null)}`, tag("span", ` class="an-tip" id="${id}" role="tooltip"`, escape(p.text))), "", 1, () => 1],
  empty: [(p) => tag("div", cls("an-empty", p), (given(p.icon) ? icon(p.icon) : "") + tag("p", ' class="an-empty-title"', escape(p.title)) + maybeTag("p", "an-empty-text", p.text)), "", 1, (p) => 1 + given(p.icon) + given(p.text)],
  form: [(p) => tag("form", cls("an-form", p) + (p.to === undefined ? "" : link("action", p.to)) + (p.tool ? attr("toolname", (p.to ?? "").replace(/[?#].*/s, "").replace(/[^a-zA-Z0-9-]+/g, "_").replace(/^_/, "").slice(0, 60).replace(/_$/, "") || "form") + attr("tooldescription", p.tool) : "") + attr("method", "onSubmit" in p ? "dialog" : either(p.method, "get post", "post")) + ruled(p) + (p.rules_?.includes("data-an-form") ? attr("data-an-done", p.done ?? ourWord("Sent")) : "")), ""],

  showWhen: [(p) => tag("fieldset", cls("an-when", p) + attr("data-an-when", p.field) + attr("data-an-is", p.is)), ""],
  step: [(p) => tag("section", cls("an-step", p), tag("h2", ' class="an-heading"', escape(p.title)) + maybeTag("p", "an-text", p.text)), "", 1, (p) => 1 + given(p.text)],

  heading: [(p) => tag(`h${limit(p.level ?? 1, 1, 6)}`, cls("an-heading", p), escape(p.text))],
  text: [(p) => tag("p", cls("an-text", p), escape(p.text))],
  link: [(p) => tag("a", cls({ main: "an-link an-button an-main", button: "an-link an-button" }[p.kind] ?? "an-link", p) + link("href", p.to) + (p.to === location.pathname ? ' aria-current="page"' : ""), escape(p.text))],
  button: [(p) => button(p, p.kind && either(p.kind, "main plain danger", "") ? ` an-${p.kind}` : "", ` type="${"onClick" in p ? "button" : "submit"}"${attr("disabled", p.disabled)}`, escape(p.text))],
  image: [(p) => picture("an-image", p, p.src, p.label)],
  video: [(p) => tag("video", `${cls("an-video", p)}${link("src", p.src)}${attr("aria-label", p.label)} controls="" playsinline="" preload="metadata"`)],
  icon: [(p) => icon(p.name, p, p.label)],
  badge: [(p) => tag("span", cls(`an-badge an-${mood(p)}`, p), escape(p.text))],
  alert: [(p) => {
    const kind = mood(p), name = { good: "check", info: "info" }[kind] ?? "warning"
    return tag("div", cls(`an-alert an-${kind}`, p) + ` role="${name === "warning" ? "alert" : "status"}"`, icon(name) + tag("span", "", escape(p.text)))
  }],
  avatar: [(p) => {
    if (given(p.image)) return picture("an-avatar", p, p.image, p.name)
    const words = p.name.split(" ").filter(Boolean), last = words.length > 1 ? words.at(-1) : ""
    return tag("span", cls("an-avatar", p) + ' role="img"' + attr("aria-label", p.name), escape(([...(words[0] ?? "")][0] ?? "") + ([...last][0] ?? "")))
  }],
  pager: [(p) => {
    const name = p.name || "page", size = Math.max(p.size, 1), last = p.count > 0 ? Math.floor((p.count - 1) / size) + 1 : 1, now = Math.max(p.page, 1)
    const code = (s) => encodeURIComponent(s).replace(/[!'()*]/g, (c) => "%" + c.charCodeAt(0).toString(16).toUpperCase())
    const kept = [...new URLSearchParams(location.search)].filter(([k]) => k !== name).map(([k, v]) => `${code(k)}=${code(v)}&`).join("")
    const turn = (page, on, text, rel) => on ? tag("a", ` class="an-button" rel="${rel}"${link("href", `${/^[/][/\\]/.test(location.pathname) ? "" : location.pathname}?${kept}${name}=${page}`)}`, ourWord(text)) : tag("span", ' class="an-button" aria-disabled="true"', ourWord(text))
    return tag("nav", cls("an-pager", p) + attr("hidden", last < 2 && now < 2) + attr("aria-label", ourWord("Pages")), turn(Math.min(now - 1, last), now > 1, "Previous", "prev") + " " + tag("span", "", `${now} / ${last}`) + " " + turn(now + 1, now < last, "Next", "next") + " ")
  }],
  loading: [(p) => tag("span", cls("an-loading", p) + ' role="status"', escape(p.text))],
  progress: [(p) => {
    const max = p.max > 0 ? p.max : 100, digits = (n) => String(Number(n.toPrecision(10)))
    return tag("label", cls("an-progress", p), maybeTag("span", "an-label", p.label) + tag("progress", ` max="${digits(max)}" value="${digits(limit(p.value, 0, max))}"`))
  }],
  table: [(p) => {
    const side = (yes) => (yes ? ' class="an-number"' : "")
    const head = p.columns.map((c, k) => tag("th", ' scope="col"' + side(p.rows.length && p.rows.every((r) => k >= r.length || isNumber(r[k]))), escape(c))).join("")
    const body = p.rows.map((r) => tag("tr", "", r.map((s) => tag("td", side(isNumber(s)), escape(s))).join(""))).join("")
    return tag("div", cls("an-table", p), tag("table", "", (p.label === undefined ? "" : tag("caption", "", escape(p.label))) + tag("thead", "", tag("tr", "", head)) + tag("tbody", "", body)))
  }],
  chart: [chart],

  input: [(p) => {
    const type = either(p.type, "text email password search tel url number date time color range month week datetime file hidden", "text")
    if (type === "hidden") return `<input${cls("an-hidden-input", p)} type="hidden"${flags(p)}${attr("value", p.value)}>`
    return field(p, `<input class="an-input" type="${type === "datetime" ? "datetime-local" : type}"${type === "number" && !p.rules_?.includes(" step=") ? ' step="any"' : ""}${flags(p)}${attr("placeholder", p.placeholder)}${type === "password" || type === "file" ? "" : attr("value", p.value)}>`)
  }],
  textarea: [(p) => field(p, tag("textarea", ` class="an-input${p.maxRows > 0 ? " an-grows" : ""}" rows="${limit(p.rows ?? 4, 1, 50)}"${p.maxRows > 0 ? ` data-an-rows="${limit(p.maxRows, 1, 200)}"` : ""}${flags(p)}${attr("placeholder", p.placeholder)}`, "\n" + escape(p.value ?? "")))],
  select: [(p) => { // the same as in pick.h
    const all = p.options.map((s) => { const [value, off, group, detail, picture, ...rest] = p.packed_ ? s.split("\x1f") : [s, "", "", "", "", s]; return { value, off: off === "true", group, detail, picture, text: rest.join("\x1f") } })
    let found = false
    const option = (c, picked) => tag("option", (p.packed_ ? ` value="${escape(c.value)}"` + attr("data-an-detail", c.detail || null) + attr("data-an-picture", c.picture || null) + attr("disabled", c.off) : "") + attr("selected", picked), escape(c.text))
    const write = (c) => { const picked = p.many ? (p.values ?? []).includes(c.value) : c.value === p.value; found ||= picked; return option(c, picked) }
    const groups = new Map(), html = []
    for (const c of all) {
      if (!c.group) { html.push(write(c)); continue }
      if (!groups.has(c.group)) groups.set(c.group, html.push([]) - 1)
      html[groups.get(c.group)].push(write(c))
    }
    for (const [name, i] of groups) html[i] = tag("optgroup", attr("label", name), html[i].join(""))
    if (!p.many && !found && p.value && (p.add || p.rules_?.includes("data-an-from"))) html.push(`<option value="${escape(p.value)}" selected>${escape(p.valueText ?? p.value)}</option>`)
    const empty = !p.many && (given(p.placeholder) || ((p.required || p.search || p.add) && (p.value ?? null) === null)) ? tag("option", ' value=""', escape(p.placeholder ?? "")) : ""
    return field(p, tag("select", ' class="an-input"' + flags(p) + (p.many ? " multiple" : "") + (p.search || p.add ? " data-an-search" : "") + (p.many ? " data-an-many" : "") + (p.add ? " data-an-add" : "") + attr("data-an-hint", p.placeholder), empty + html.join("")))
  }],
  radio: [(p, id) => tag("fieldset", cls("an-field", p), maybeTag("legend", "an-label", p.label) + tag("div", ' class="an-options"', p.options.map((s) => tag("label", ' class="an-check"',
    `<input class="an-checkbox" type="radio"${attr("name", p.name ?? id)}${attr("required", p.required)}${attr("disabled", p.disabled)}${attr("value", s)}${attr("checked", s === p.value)}${ruled(p)}${attr("data-an-say", p.message)}>` + tag("span", "", escape(s)))).join("")) + under(p))],
  checkboxes: [(p) => tag("fieldset", cls("an-field", p), maybeTag("legend", "an-label", p.label) + tag("div", ' class="an-options"', p.options.map((s) => tag("label", ' class="an-check"',
    `<input class="an-checkbox" type="checkbox"${flags(p)}${attr("value", s)}${attr("checked", (p.values ?? []).includes(s))}>` + tag("span", "", escape(s)))).join("")) + under(p))],
  dateRange: [(p) => tag("fieldset", cls("an-field", p), maybeTag("legend", "an-label", p.label) + tag("div", ' class="an-range"', ["From", "To"].map((side, i) => tag("label", ' class="an-field"', maybeTag("span", "an-label", ourWord(side))
    + `<input class="an-input" type="date"${flags({ name: given(p.name) ? p.name + side : null, required: p.required, disabled: p.disabled })}${attr("min", p.min)}${attr("max", p.max)}${attr("value", p.values ? p.values[i] : i ? p.to : p.from)}>`)).join("")) + under(p))],
  checkbox: [(p) => tick("an-check", ' class="an-checkbox" type="checkbox"', p)],
  switch: [(p) => tick("an-check an-switch", ' type="checkbox" role="switch"', p)],
  darkMode: [(p) => button(p, " an-dark", ` type="button"${attr("aria-label", p.label ?? ourWord("Dark mode"))}`, icon("moon", { class: "an-moon" }) + icon("sun", { class: "an-sun" }))],
}

const parse = (html) => {
  const t = document.createElement("template")
  t.innerHTML = html
  return t.content
}

// Changes `el`, which was made from `old`, so that it is like `now`. What the visitor or the browser
// did with it, such as an open list, stays. The children of `inside` belong to other parts.
function change(el, old, now, inside, oldInside, nowInside) {
  for (const { name } of [...old.attributes]) if (!now.hasAttribute(name)) el.removeAttribute(name)
  for (const { name, value } of [...now.attributes]) if (old.getAttribute(name) !== value) el.setAttribute(name, value)
  if (el.localName === "img" && old.getAttribute("src") !== now.getAttribute("src")) el.removeAttribute("width"), el.removeAttribute("height") // of the old picture
  if (el === inside) return
  const was = [...old.childNodes], want = [...now.childNodes], have = [...el.childNodes]
  if (was.length === want.length && was.every((n, i) => n.nodeName === want[i].nodeName)) {
    was.forEach((n, i) => {
      if (n.nodeType === 1) change(have[i], n, want[i], inside, oldInside, nowInside)
      else if (n.data !== want[i].data) have[i].data = want[i].data
    })
    return
  }
  // Another number of children. The one with the inside stays.
  const keep = inside ? have.findIndex((n) => n.contains(inside)) : -1, to = want.findIndex((n) => n.contains(nowInside))
  have.forEach((n, i) => { if (i !== keep) n.remove() })
  want.forEach((n, i) => { if (i !== to || keep < 0) el.insertBefore(n, keep >= 0 && i < to ? have[keep] : null) })
  if (keep >= 0) change(have[keep], was[keep], want[to], inside, oldInside, nowInside)
}

// ---------- Building the screen ----------

const GROUP = 100 // rows of a long list that come at once
class Mismatch extends Error {}
let connecting = false // to the HTML of the server
const touched = new WeakSet() // elements with events. The next page cannot use them again

// Runs an event. While it is still busy, the same event is ignored, so a double click is safe.
function listen(el, name, work) {
  touched.add(el)
  let busy = false
  el.addEventListener(name, async (event) => {
    if (name === "submit") event.preventDefault()
    if (busy) return
    hideProblem()
    busy = true
    try {
      const result = work(event)
      if (result instanceof Promise) {
        const shown = name === "submit" ? event.submitter ?? el : el
        shown.setAttribute("aria-busy", "true")
        try { await result } finally { shown.removeAttribute("aria-busy") }
      }
    } catch (e) { problem(e) } finally { busy = false }
  })
}

// The key Tab stays in an open dialog.
function stayInside(dialog) {
  dialog.addEventListener("keydown", (e) => {
    if (e.key !== "Tab") return
    const all = [...dialog.querySelectorAll("a[href],button,input,select,textarea,summary,[tabindex='0']")].filter((el) => !el.disabled && el.checkVisibility()), next = all.at(e.shiftKey ? -1 : 0)
    if (document.activeElement === all.at(e.shiftKey ? 0 : -1)) e.preventDefault(), next.focus()
  })
}

// ----- The window and the browser, see src/browser_words.h -----

//? windowNow {
const WINDOW = (visitorLooks) => ({ // what the server uses, how it is now, and who says that it changed
  width: [1024, () => innerWidth, [window, "resize"]],
  height: [768, () => innerHeight, [window, "resize"]],
  isDark: [false, () => (document.documentElement.dataset.look ? document.documentElement.dataset.look === "dark" : visitorLooks.matches), [visitorLooks, "change"]],
  language: ["en", () => navigator.language || "en", [window, "languagechange"]],
  isOnline: [true, () => navigator.onLine, [window, "online", "offline"]],
  isActive: [true, () => document.visibilityState === "visible", [document, "visibilitychange"]],
})
const windowStates = new Map()
export function windowNow(name) {
  const [first, read, [who, ...events]] = WINDOW(matchMedia("(prefers-color-scheme: dark)"))[name]
  let s = windowStates.get(name)
  if (!s) {
    windowStates.set(name, s = state(connecting ? first : read()))
    const look = () => { s.v = read() }
    for (const event of events) who.addEventListener(event, look)
    if (name === "isDark") new MutationObserver(look).observe(document.documentElement, { attributeFilter: ["data-look"] })
  }
  if (connecting) { // it must be as in the HTML of the server, and right after that it changes
    s.value = first
    queueMicrotask(() => { s.v = read() })
  }
  return s.v
}
//? }

// address state tab = "all": the value is in the address, and the back button brings the one before.
const addressStates = new Map()
let addressTime = 0
export function addressState(name, s, first, t) {
  const mine = { s, first, t }
  if (!addressStates.size) window.addEventListener("popstate", alone)
  addressStates.set(name, mine)
  owner?.things.push({ end() { if (addressStates.get(name) === mine) addressStates.delete(name); if (!addressStates.size) window.removeEventListener("popstate", alone) } })
  watch(() => s.v, () => {
    const url = new URL(location.href), given = url.searchParams
    const sent = [t.write(s.value)].flat().filter(given2).map(String), old = given.getAll(name), normal = alike(s.value, first)
    if (normal ? !old.length : JSON.stringify(old) === JSON.stringify(sent)) return
    if (old.length === 1 && sent.length === 1 && !normal) given.set(name, sent[0])
    else {
      given.delete(name)
      if (!normal) for (const one of sent) given.append(name, one)
    }
    // Each letter in a search box is not a place to go back to.
    if (Date.now() - addressTime < 1000) history.replaceState(history.state, "", url.href)
    else history.pushState({ visit: (visit = Date.now()) }, "", url.href)
    addressTime = Date.now()
    shownPath = location.pathname + location.search
  })
}
const given2 = (one) => one !== null && one !== undefined
function addressBack() {
  if (!addressStates.size) return false
  const was = new URL(shownPath, location.href), now = new URL(location.href), values = []
  for (const [name, { s, first }] of addressStates) {
    const text = now.searchParams.get(name), kind = typeof first
    if (text !== null && !/^(string|number|boolean)$/.test(kind)) return false
    values.push([s, text === null ? first : kind === "string" ? text : kind === "number" ? Number(text) : text === "true"])
    was.searchParams.delete(name), now.searchParams.delete(name)
  }
  if (was.pathname !== now.pathname || String(was.searchParams) !== String(now.searchParams)) return false
  shownPath = location.pathname + location.search
  visit = history.state?.visit ?? 0
  for (const [s, v] of values) s.v = v
  return true
}
// Without other pages to go to, nobody else listens.
function alone() {
  return //? $pages
  if (!addressBack()) location.reload()
}

// onLeavePage { }: also when the tab is closed. Then a `server fn` still gets its call, but nobody waits for the answer.
let leaving = false
export function onLeave(work) {
  let done = false
  const run = () => {
    if (done) return
    done = true
    try { Promise.resolve(quietly(work)).catch(problem) } catch (e) { problem(e) }
  }
  const back = () => { done = leaving = false }, hide = () => { leaving = true; run() }
  addEventListener("pagehide", hide)
  addEventListener("pageshow", back)
  owner?.things.push({ end() { removeEventListener("pagehide", hide); removeEventListener("pageshow", back); run() } })
}

const ownAddress = (to) => { if (!safeAddress(to) || to[0] !== "/" || new URL(to, location.href).origin !== location.origin) stop(`"${to}" is not an address of this app, such as "/notes"`); return to }
export function openTab(to) { window.open(ownAddress(to), "_blank", "noopener") }
export function goBack() {
  if (history.length > 1 && (history.state?.visit || document.referrer.startsWith(location.origin + "/"))) history.back()
  else goTo("/")
}
export function copy(text) {
  const old = () => { // on a page without https
    const el = document.createElement("textarea"), before = document.activeElement
    el.value = text
    el.style.cssText = "position:fixed;opacity:0"
    ;(document.querySelector("[popover]:popover-open") ?? document.body).append(el)
    el.select()
    const good = document.execCommand("copy")
    el.remove()
    before?.focus()
    if (!good) throw new Error("The browser did not allow to copy")
  }
  navigator.clipboard ? navigator.clipboard.writeText(text).catch(old).catch(problem) : old()
}
export function share(text) {
  const no = () => { copy(text); toast(ourWord("Copied")) }
  navigator.share ? navigator.share({ text }).catch((e) => { if (e.name !== "AbortError") no() }) : no()
}
export function printPage(title) {
  const before = document.title
  if (title) document.title = title // also the name of the PDF
  window.print()
  document.title = before
}
export function download(name, text) {
  const a = document.createElement("a"), url = text === undefined ? ownAddress(name) : URL.createObjectURL(new Blob([/\.csv$/i.test(name) ? "\ufeff" + text : text], { type: "text/plain;charset=utf-8" })) // Excel needs the mark
  a.href = url
  a.download = name.split("/").at(-1)
  a.hidden = true
  document.body.append(a)
  a.click()
  a.remove()
  if (text !== undefined) setTimeout(() => URL.revokeObjectURL(url), 60000)
}
export async function notify(title, text = "") {
  const no = () => toast(text ? title + ": " + text : title)
  try {
    if (!("Notification" in window)) return no()
    if ((Notification.permission === "default" ? await Notification.requestPermission() : Notification.permission) !== "granted") return no()
    try { new Notification(title, { body: text }) } catch { // phones show it only for a page that works without internet
      const worker = await navigator.serviceWorker?.getRegistration()
      worker ? await worker.showNotification(title, { body: text }) : no()
    }
  } catch { no() }
}
export function speak(text) {
  if (!window.speechSynthesis) return
  speechSynthesis.cancel()
  if (!text) return
  const said = new SpeechSynthesisUtterance(text)
  said.lang = document.documentElement.lang
  speechSynthesis.speak(said)
}
let playing = null, loud = 1
export function playSound(address) {
  if (address === undefined) return void playing?.play().catch((e) => { if (e.name !== "AbortError") problem(e) }) // after sound.pause()
  stopSound()
  playing = new Audio(address.startsWith("data:audio/") ? address : ownAddress(address[0] === "/" ? address : "/" + address))
  playing.volume = loud
  playing.play().catch((e) => { if (e.name !== "AbortError") problem(e) })
}
export function pauseSound() { playing?.pause() }
export function soundVolume(n) { loud = Math.min(100, Math.max(0, n)) / 100; if (playing) playing.volume = loud }
export function stopSound() { playing?.pause(); playing = null }
export function buzz() { navigator.vibrate?.(60) }
export const place = () => new Promise((done) => {
  if (!navigator.geolocation) return done(null)
  navigator.geolocation.getCurrentPosition(({ coords: c }) => done({ latitude: c.latitude, longitude: c.longitude, within: Math.round(c.accuracy) }), () => done(null), { enableHighAccuracy: true, timeout: 25000 })
})
// A phone opens its camera, and a computer lets the person choose a picture. The place of the photo is not in it any more.
export const camera = () => new Promise((done) => {
  const el = document.createElement("input")
  el.type = "file"
  el.accept = "image/*"
  el.setAttribute("capture", "environment")
  el.hidden = true
  const end = (v) => { el.remove(); done(v) }
  el.addEventListener("cancel", () => end(null))
  el.addEventListener("change", async () => {
    try {
      const photo = await createImageBitmap(el.files[0]), small = Math.min(1, 1600 / Math.max(photo.width, photo.height)), paper = document.createElement("canvas")
      paper.width = Math.round(photo.width * small)
      paper.height = Math.round(photo.height * small)
      paper.getContext("2d").drawImage(photo, 0, 0, paper.width, paper.height)
      end(paper.toDataURL("image/jpeg", 0.85))
    } catch { end(null) }
  })
  document.body.append(el)
  el.click()
})
// A box with a button stays until the person stops, or for two minutes.
export async function record() {
  let sound
  try { sound = await navigator.mediaDevices.getUserMedia({ audio: true }) } catch { return null }
  const box = document.createElement("div"), button = document.createElement("button"), pieces = []
  box.className = "an-toasts"
  box.popover = "manual"
  button.className = "an-toast"
  button.textContent = ourWord("Stop recording")
  box.append(button)
  document.body.append(box)
  box.showPopover()
  button.focus()
  try {
    const recorder = new MediaRecorder(sound, { audioBitsPerSecond: 24000 })
    recorder.addEventListener("dataavailable", (e) => pieces.push(e.data))
    await new Promise((done, bad) => {
      recorder.addEventListener("stop", done)
      recorder.addEventListener("error", bad)
      const stopNow = () => { if (recorder.state !== "inactive") recorder.stop() }
      button.addEventListener("click", stopNow)
      setTimeout(stopNow, 120000)
      recorder.start()
    })
    return await new Promise((done) => {
      const reader = new FileReader()
      reader.onload = () => done(reader.result)
      reader.readAsDataURL(new Blob(pieces, { type: recorder.mimeType.split(";")[0] }))
    })
  } catch { return null } finally {
    for (const track of sound.getTracks()) track.stop()
    box.remove()
  }
}

// What a function of `use browser library` gave.
export function fromLibrary(t, value, name) {
  try { return t.read(value ?? null) } catch { stop(`\`${name}\` of the browser library gave a value of another type`) }
}

// ----- A part with a name: input("Search", as: search), and then search.focus() -----

export const partName = (name) => new PartName(name)
class PartName {
  constructor(name) { this.name = name }
  set(main) {
    const here = [main]
    this.here = here
    owner?.things.push({ end: () => { if (this.here === here) this.here = null } })
  }
  get el() { return this.here?.[0]() ?? stop(`\`${this.name}\` is not on the page now`) }
  get field() { return this.el.matches(FIELDS) ? this.el : this.el.querySelector(FIELDS) }
  get film() { return this.el.matches("video") ? this.el : this.el.querySelector("video") }
  get panel() { const el = this.el, button = el.matches("[popovertarget]") ? el : el.querySelector("[popovertarget]"); return button ? document.getElementById(button.getAttribute("popovertarget")) : el }
  after(work) { // what the event changed before this must be on the page first
    if (!planned) return work()
    queueMicrotask(() => { try { work() } catch (e) { problem(e) } })
  }
  focus() { this.after(() => { const el = this.field ?? this.el; if (el === this.el && el.tabIndex < 0) el.tabIndex = -1; el.focus() }) }
  select() { this.after(() => { this.field.focus(); this.field.select() }) }
  scrollTo() { this.after(() => this.el.scrollIntoView({ behavior: gently(), block: "start" })) }
  toTop() { this.after(() => this.el.scrollTo({ behavior: gently(), top: 0 })) }
  toEnd() { this.after(() => this.el.scrollTo({ behavior: gently(), top: this.el.scrollHeight })) }
  fullScreen() { this.after(() => { (this.film ?? this.el).requestFullscreen?.().catch(problem) }) }
  open() { this.after(() => { const el = this.panel; if (el.localName === "details") el.open = true; else if (!el.matches(":popover-open")) el.showPopover() }) }
  close() { this.after(() => { const el = this.panel; if (el.localName === "details") el.open = false; else if (el.matches(":popover-open")) el.hidePopover() }) }
  play() { this.after(() => { this.film.play().catch((e) => { if (e.name !== "AbortError") problem(e) }) }) } // pause() right after it is no mistake
  pause() { this.after(() => this.film.pause()) }
  volume(n) { this.film.volume = Math.min(100, Math.max(0, n)) / 100 }
  seek(seconds) { this.film.currentTime = Math.max(0, seconds) }
  get width() { return Math.round(this.el.getBoundingClientRect().width) }
  get height() { return Math.round(this.el.getBoundingClientRect().height) }
  get x() { return Math.round(this.el.getBoundingClientRect().left) }
  get y() { return Math.round(this.el.getBoundingClientRect().top) }
  get isPlaying() { return !this.film.paused && !this.film.ended }
  get time() { return this.film.currentTime }
  get length() { return this.film.duration || 0 }
}
const FIELDS = "input:not([type=hidden]),textarea,select,button,a,summary"
const gently = () => (matchMedia("(prefers-reduced-motion: reduce)").matches ? "auto" : "smooth")

// ----- Other events, see src/events.h -----

const heldKeys = (e) => [e.ctrlKey || e.metaKey ? "Ctrl" : "", e.shiftKey ? "Shift" : "", e.altKey ? "Alt" : ""].filter(Boolean).join("+")

// For events that come very often: never two at once, and the last one always counts.
function calm(work, wait, most) {
  let plan = 0, last = -1e9, values = null, busy = false
  const run = async () => {
    plan = 0
    if (busy) return
    const now = values
    values = null
    busy = true
    last = performance.now()
    try { await work(...now) } catch (e) { problem(e) } finally { busy = false }
    if (values && !plan) soon()
  }
  const soon = () => {
    if (wait) clearTimeout(plan), plan = setTimeout(run, wait)
    else if (!plan) plan = most ? setTimeout(run, Math.max(0, last + most - performance.now())) : requestAnimationFrame(run)
  }
  return (...all) => { values = all; soon() }
}

const itself = (event, el) => { const own = event.target.closest("a,button,input,select,textarea,label,summary"); return !own || own === el || !el.contains(own) } // not something inside that has its own work

function hears(el, inside, on) {
  touched.add(el)
  const only = on.only?.() === true, wait = on.wait?.() ?? 0, most = on.most?.() ?? 0
  const spot = (e) => { // from the top left of the part. A key has no place, so it is the middle
    const r = el.getBoundingClientRect(), key = e.type === "click" && !e.detail
    return [Math.round(key ? r.width / 2 : e.clientX - r.left), Math.round(key ? r.height / 2 : e.clientY - r.top)]
  }
  const hear = (type, work, more) => el.addEventListener(type, (e) => { if (only) e.stopPropagation(); work(e) }, more)
  const often = (type, work, gives) => { const next = calm(work, wait, most); hear(type, (e) => next(...gives(e)), { passive: true }) }
  const once = (type, work, gives = () => [], fits = () => true, more) => { // like listen: not again while it is busy
    let busy = false
    hear(type, async (e) => {
      if (busy || !fits(e)) return
      busy = true
      hideProblem()
      try { await work(...gives(e)) } catch (e) { problem(e) } finally { busy = false }
    }, more)
  }
  const full = (e) => [...spot(e), heldKeys(e)], leaves = (e) => !el.contains(e.relatedTarget)
  if (only) for (const type of ["click", "dblclick", "pointerdown", "keydown"]) el.addEventListener(type, (e) => e.stopPropagation())
  //? onClick {
  if (on.onClick) {
    if (!el.matches("a,button,input,select,textarea,label,summary")) { // for the keyboard, and people who cannot see it
      el.tabIndex = 0
      el.dataset.anClick = ""
      if (!el.querySelector("a,button,input,select,textarea") && !el.hasAttribute("role")) el.setAttribute("role", "button")
      el.addEventListener("keydown", (e) => { if (e.target === el && (e.key === "Enter" || e.key === " ")) e.preventDefault(), el.click() })
    }
    once("click", on.onClick, full)
  }
  //? }
  if (on.onDoubleClick) once("dblclick", on.onDoubleClick, full) //? onDoubleClick
  //? onRightClick {
  if (on.onRightClick) {
    el.addEventListener("contextmenu", (e) => { e.preventDefault(); e.stopPropagation() })
    once("contextmenu", on.onRightClick, full)
  }
  //? }
  if (on.onHover) once("pointerenter", on.onHover, undefined, (e) => e.pointerType !== "touch") //? onHover
  if (on.onLeave) once("pointerleave", on.onLeave, undefined, (e) => e.pointerType !== "touch") //? onLeave
  //? onPress {
  if (on.onPress) {
    if (on.onMove) el.style.touchAction = "none" // the finger draws, and does not scroll
    el.addEventListener("pointerdown", (e) => { if (!e.button && (on.onMove || on.onRelease) && itself(e, el)) el.setPointerCapture(e.pointerId) }) // so that it also ends outside
    once("pointerdown", on.onPress, full, (e) => !e.button)
  }
  //? }
  if (on.onMove) often("pointermove", on.onMove, full) //? onMove
  if (on.onRelease) once("pointerup", on.onRelease, full), once("pointercancel", on.onRelease, full) //? onRelease
  //? onSwipe {
  if (on.onSwipe) {
    let from = null
    const place = (e) => e.changedTouches?.[0] ?? e
    const start = (e) => { from = e.touches?.length > 1 ? null : { x: place(e).clientX, y: place(e).clientY, time: performance.now() } }
    const way = (e) => {
      if (!from || performance.now() - from.time > 800) return null
      const x = place(e).clientX - from.x, y = place(e).clientY - from.y, wide = Math.abs(x) > Math.abs(y)
      from = null
      return Math.max(Math.abs(x), Math.abs(y)) < 40 ? null : wide ? (x > 0 ? "right" : "left") : y > 0 ? "down" : "up"
    }
    let found = null
    for (const type of ["touchstart", "mousedown"]) el.addEventListener(type, start, { passive: true })
    for (const type of ["touchend", "mouseup"]) once(type, on.onSwipe, () => [found], (e) => (found = way(e)) !== null)
  }
  //? }
  //? onLongPress {
  if (on.onLongPress) {
    let plan = 0, from = null, done = false
    const end = () => { clearTimeout(plan); plan = 0 }
    el.addEventListener("pointerdown", (e) => {
      if (e.button) return
      from = e
      done = false
      end()
      plan = setTimeout(async () => { done = true; try { await on.onLongPress(...spot(from)) } catch (e) { problem(e) } }, 500)
    })
    el.addEventListener("pointermove", (e) => { if (plan && Math.hypot(e.clientX - from.clientX, e.clientY - from.clientY) > 10) end() })
    for (const type of ["pointerup", "pointercancel", "pointerleave"]) el.addEventListener(type, end)
    el.addEventListener("click", (e) => { if (done) done = false, e.preventDefault(), e.stopImmediatePropagation() }, true) // it was no click
    el.addEventListener("contextmenu", (e) => { if (plan || done) e.preventDefault() })
  }
  //? }
  //? onKey {
  if (on.onKey && (wait || most)) often("keydown", on.onKey, (e) => [e.key, heldKeys(e)])
  else if (on.onKey) once("keydown", on.onKey, (e) => [e.key, heldKeys(e)], (e) => !e.isComposing)
  //? }
  if (on.onFocus) once("focusin", on.onFocus, undefined, leaves) //? onFocus
  if (on.onBlur) once("focusout", on.onBlur, undefined, leaves) //? onBlur
  if (on.onPaste) once("paste", on.onPaste, (e) => [clean(e.clipboardData?.getData("text/plain") ?? "")]) //? onPaste
  if (on.onChange) often("input", on.onChange, () => []) //? onChange
  //? onScroll {
  if (on.onScroll) {
    el.dataset.anScroll = ""
    if (el.tabIndex < 0) el.tabIndex = 0 // so that the arrow keys work
    often("scroll", on.onScroll, () => [Math.round(el.scrollLeft), Math.round(el.scrollTop)])
  }
  //? }
  //? onSeen {
  if (on.onSeen) {
    const eye = new IntersectionObserver((all) => { if (all.at(-1).isIntersecting) Promise.resolve().then(on.onSeen).catch(problem) })
    eye.observe(el)
    owner?.things.push({ end() { eye.disconnect() } })
  }
  //? }
  //? onLoad {
  if (on.onLoad) {
    const image = el.matches("img") ? el : el.querySelector("img")
    if (image?.complete && image.naturalWidth) queueMicrotask(async () => { try { await on.onLoad() } catch (e) { problem(e) } }) // before the scripts were ready
    once("load", on.onLoad, undefined, undefined, true)
  }
  //? }
  //? onError {
  if (on.onError) {
    const image = el.matches("img") ? el : el.querySelector("img")
    if (image?.complete && image.getAttribute("src") && !image.naturalWidth) queueMicrotask(async () => { try { await on.onError() } catch (e) { problem(e) } })
    once("error", on.onError, undefined, undefined, true)
  }
  //? }
  if (on.onPlay) once("play", on.onPlay, undefined, undefined, true) //? onPlay
  if (on.onPause) once("pause", on.onPause, undefined, undefined, true) //? onPause
  if (on.onEnd) once("ended", on.onEnd, undefined, undefined, true) //? onEnd
  if (on.onReorder && inside) reorder(inside, on.onReorder) //? onReorder
}

// The visitor gives the parts inside another order: with the mouse, with a finger (hold it a moment), or with Alt and an arrow key.
//? onReorder {
function reorder(el, work) {
  let one = null, from = 0, rects = [], start = null, plan = 0
  const all = () => [...el.children], moves = () => one?.style.translate !== "" && one !== null
  const child = (target) => all().find((c) => c.contains(target))
  const at = (x, y) => rects.findIndex((r) => x >= r.left && x <= r.right && y >= r.top && y <= r.bottom)
  const move = async (a, b) => {
    if (a === b || b < 0 || b >= all().length) return
    try { await work(a, b) } catch (e) { problem(e) }
    requestAnimationFrame(() => { const now = all()[b]; (now?.tabIndex >= 0 ? now : now?.querySelector("a,button,input"))?.focus() }) // it has moved there
  }
  const lift = () => {
    rects = all().map((c) => c.getBoundingClientRect())
    from = all().indexOf(one)
    one.style.translate = "0px 0px"
    one.dataset.anLifted = ""
    el.setPointerCapture(start.pointerId)
  }
  const end = (e) => {
    clearTimeout(plan)
    const lifted = moves(), to = lifted && e?.type === "pointerup" ? at(e.clientX, e.clientY) : -1
    if (one) one.style.translate = "", delete one.dataset.anLifted
    one = start = null
    showOver(null)
    if (lifted) move(from, to)
  }
  el.addEventListener("pointerdown", (e) => {
    const c = child(e.target)
    if (e.button || !c || e.target.closest("a,button,input,select,textarea,label,summary")) return
    one = c
    start = e
    if (e.pointerType !== "mouse") plan = setTimeout(lift, 300)
  })
  el.addEventListener("pointermove", (e) => {
    if (!one) return
    const x = e.clientX - start.clientX, y = e.clientY - start.clientY
    if (!moves()) {
      if (Math.hypot(x, y) < 5) return
      if (e.pointerType !== "mouse") return end() // the finger scrolls
      lift()
    }
    one.style.translate = `${x}px ${y}px`
    const to = at(e.clientX, e.clientY)
    showOver(to >= 0 && to !== from ? all()[to] : null)
  })
  el.addEventListener("pointerup", end)
  el.addEventListener("pointercancel", end)
  el.addEventListener("dragstart", (e) => { if (one) e.preventDefault() }) // a picture inside
  el.addEventListener("selectstart", (e) => { if (one) e.preventDefault() })
  el.addEventListener("touchmove", (e) => { if (moves()) e.preventDefault() }, { passive: false })
  el.addEventListener("keydown", (e) => {
    const step = { ArrowUp: -1, ArrowLeft: -1, ArrowDown: 1, ArrowRight: 1 }[e.key], c = child(e.target)
    if (!e.altKey || !step || !c) return
    e.preventDefault()
    const a = all().indexOf(c)
    move(a, a + step)
  })
  const ready = () => { for (const c of el.children) if (!c.hasAttribute("tabindex") && !c.matches("a,button")) c.tabIndex = 0 }
  ready()
  const eye = new MutationObserver(ready)
  eye.observe(el, { childList: true })
  owner?.things.push({ end() { eye.disconnect() } })
}
//? }

// shortcut "Ctrl+S" { }: for the whole page. On a Mac, Cmd is Ctrl.
export function shortcut(keys, work) {
  const parts = keys.split("+"), key = parts.at(-1) || "+", held = parts.slice(0, -1).filter(Boolean).join("+"), sign = key.length === 1 && !/[A-Z0-9]/.test(key)
  let busy = false
  const hear = async (e) => {
    const now = heldKeys(e), typed = e.key === " " ? "Space" : e.key.length === 1 ? e.key.toUpperCase() : e.key
    const fits = typed === key || (/^[A-Z0-9]$/.test(key) && e.code === (key < "A" ? "Digit" : "Key") + key) // also with other letters on the keyboard
    if (!fits || e.isComposing || (sign ? now.replace(/\+?Shift/, "") !== held : now !== held)) return
    if (!/Ctrl|Alt/.test(held) && /^(.|Space|Enter|Backspace|Delete|Home|End|Arrow.*|Tab)$/.test(key) && e.target.closest?.("input,textarea,select,[contenteditable]")) return // somebody writes
    e.preventDefault()
    if (busy || e.repeat) return
    busy = true
    hideProblem()
    try { await work() } catch (e) { problem(e) } finally { busy = false }
  }
  document.addEventListener("keydown", hear)
  owner?.things.push({ end() { document.removeEventListener("keydown", hear) } })
}

// ----- Dragging a box to another box -----

let dragged = null // { mark, value, el } while a box of this page is dragged
let over = null
function showOver(el) {
  if (over === el) return
  over?.classList.remove("an-over")
  over = el
  over?.classList.add("an-over")
}

function drag(el, value) {
  touched.add(el)
  el.addEventListener("dragstart", (event) => {
    if (event.target.closest?.('[draggable="true"]') !== el) return // a box inside it, or chosen text
    dragged = { mark: "asaan/" + Math.random().toString(36).slice(2), value: quietly(value), el }
    event.dataTransfer.clearData()
    event.dataTransfer.setData(dragged.mark, "")
    event.dataTransfer.effectAllowed = "move"
    event.dataTransfer.setDragImage(el, 10, 10)
  })
  el.addEventListener("dragend", () => { dragged = null; showOver(null) })
}

// Something from outside this page does not have the mark, so it is refused.
function drop(el, [wantsInt, work]) {
  const take = (event) => {
    if (!dragged || dragged.el === el || !event.dataTransfer.types.includes(dragged.mark)) return null
    const v = String(dragged.value)
    if (!wantsInt) return v
    return /^-?\d+$/.test(v) && Number.isSafeInteger(Number(v)) ? Number(v) : null
  }
  const accept = (event) => {
    if (take(event) === null) return
    event.preventDefault()
    event.stopPropagation() // not also the box around it
    event.dataTransfer.dropEffect = "move"
    showOver(el)
  }
  el.addEventListener("dragenter", accept)
  el.addEventListener("dragover", accept)
  el.addEventListener("dragleave", (event) => { if (over === el && !el.contains(event.relatedTarget)) showOver(null) })
  el.addEventListener("drop", (event) => { if (take(event) !== null) event.preventDefault(), event.stopPropagation() })
  listen(el, "drop", (event) => {
    const v = take(event)
    if (v === null) return
    dragged = null
    showOver(null)
    return work(v)
  })
}

// The place where the next part goes. When connecting, the parts are already there and are only found.
// Otherwise they are made, and put before `next`.
class Place {
  constructor(page, parent, next, found) {
    this.page = page
    this.parent = parent
    this.next = next
    this.found = found
  }

  // The next element that the server made. It writes a new line after each part.
  take() {
    let node = this.next
    while (node?.nodeType === 3 && !node.data.trim()) node = node.nextSibling
    this.next = node?.nextSibling ?? null
    return node
  }

  part(name, props, fill) {
    const [html, where, size = 1, before] = parts[name], roots = []
    const main = () => roots[name === "dialog" ? 0 : roots.length - 1] // the one with the look and the events
    const p = new Proxy(props, { get: (all, key) => { const v = all[key]; return typeof v === "function" ? v() : v } })
    let old = null, inside = null, count = 0, id = null
    if (props.bind) props[name === "checkboxes" || name === "dateRange" ? "values" : name === "checkbox" || name === "switch" ? "checked" : "value"] = () => quietly(props.bind[0])
    if (this.found) for (let i = 0; i < size; i++) roots.push(this.take())
    if (this.found && roots.some((el) => el?.nodeType !== 1)) throw new Mismatch(`Expected ${name}`)
    if (this.found) {
      id = name === "tab" ? roots[0].id : name === "radio" ? roots[0].querySelector("input")?.name : roots[0].getAttribute("popovertarget") ?? roots[0].getAttribute("aria-describedby") ?? roots[0].querySelector("[popovertarget]")?.getAttribute("popovertarget")
      if (name === "tab") this.group = roots[0].name, this.first = roots[0].defaultChecked
    } else {
      id = `an-b${++ids}`
      if (name === "tab") this.first = !this.group, this.group ??= `an-b${++ids}`
    }
    const { group, first } = this, find = (all) => (where === undefined ? null : where ? all.map((el) => el.querySelector(where)).find(Boolean) : all.at(-1))
    const draw = () => html(p, id, { group, first })
    const use = (now) => {
      if (old === now) return
      if (old === null && this.found) {
        if (/^<([a-z0-9]+)/.exec(now)[1] !== roots[0].localName) throw new Mismatch(`Expected ${name}`)
        inside = find(roots)
        count = before?.(p) ?? 0
      } else if (old === null) {
        roots.push(...parse(now).children)
        inside = find(roots)
        count = inside === main() ? inside.childNodes.length : 0
        for (const el of roots) this.parent.insertBefore(el, this.next)
      } else {
        const a = [...parse(old).children], b = [...parse(now).children], from = find(a), to = find(b)
        roots.forEach((el, i) => {
          if (a[i].localName === b[i].localName) return change(el, a[i], b[i], inside, from, to)
          b[i].style.cssText = el.style.cssText // such as another level of a heading
          el.replaceWith(b[i])
          roots[i] = b[i]
        })
        if (inside === main() && from.innerHTML !== to.innerHTML) { // the title of a card, before what is inside
          while (count--) inside.firstChild.remove()
          count = to.childNodes.length
          const next = inside.firstChild
          for (const n of [...to.childNodes]) inside.insertBefore(n, next)
        }
        props.bind && showBound?.()
      }
      old = now
    }
    let showBound = null
    each(draw, use)
    //? css {
    for (const [word, value] of Object.entries(props.css ?? {})) {
      let had = []
      each(value, (v) => {
        const el = main(), now = styleWords[word](v)
        for (const [name] of had) if (!now.some((n) => n[0] === name)) el.style.removeProperty(name)
        for (const [name, text] of now) if (el.style.getPropertyValue(name) !== text) el.style.setProperty(name, text)
        had = now
      })
    }
    //? }
    //? attributes {
    if (props.attributes) {
      let had = []
      each(props.attributes, (now) => {
        const el = main(), names = []
        for (const [name, value] of now) if (value && ownAttribute(name)) el.setAttribute(name, clean(value)), names.push(name)
        for (const name of had) if (!names.includes(name)) el.removeAttribute(name)
        had = names
      })
    }
    //? }
    if (fill && inside) fill(new Place(this.page, inside, this.found ? inside.childNodes[count] ?? null : null, this.found))
    if (name === "dialog") stayInside(roots[1]) //? dialog
    if (name === "dropdown") listen(inside, "click", (event) => { if (event.target.closest("a,button:not([popovertarget])")) inside.hidePopover() })
    if (props.onClick) listen(main(), "click", props.onClick)
    if (props.onSubmit) listen(main(), "submit", props.onSubmit) //? onSubmit
    if (props.onDone) listen(main(), "an-done", props.onDone) //? onDone
    if ("draggable" in props) drag(main(), () => p.draggable) //? draggable
    if (props.onDrop) drop(main(), props.onDrop) //? onDrop
    if (props.bind) showBound = this.bind(name, main(), props.bind) //? bind
    if (props.partName) props.partName.set(main) //? partName
    if (props.onKey) hears(main(), inside, { onKey: props.onKey, ...props.partEvents }) //? onKey
    else if (props.partEvents) hears(main(), inside, props.partEvents) //? partEvents
  }

  // `bind` is [read, write]. Until the scripts were ready, the visitor may already have typed
  // something. That is kept, and goes into the state as soon as the page is connected.
  // Gives a function that shows the value again.
  bind(name, el, [read, write]) {
    const all = [...el.querySelectorAll("input,textarea,select")], one = all[0], key = name === "checkbox" || name === "switch" ? "checked" : "value"
    const boxes = () => [...el.querySelectorAll("input")] // of `checkboxes`: the options can change
    const value = () => (name === "dateRange" ? all.map((i) => i.value) : name === "checkboxes" ? boxes().filter((b) => b.checked).map((b) => b.value) : name === "radio" ? all.find((r) => r.checked)?.value ?? "" : key === "checked" ? one.checked : clean(one.value))
    const set = (v) => {
      if (name === "dateRange") all.forEach((i, k) => { if (i.value !== (v[k] ?? "")) i.value = v[k] ?? "" })
      else if (name === "checkboxes") for (const b of boxes()) { if (b.checked !== v.includes(b.value)) b.checked = v.includes(b.value) }
      else if (name === "radio") for (const r of all) { if (r.checked !== (r.value === v)) r.checked = r.value === v }
      else if (one[key] !== v) one[key] = v
    }
    let ready = !this.found
    const shown = each(read, (v) => { if (ready) set(v) })
    const take = () => {
      write(value())
      shown.value = value() // when the state is set back before the next update, the input must follow
      const now = quietly(read)
      if (!same(value(), now)) set(now)
    }
    if (this.found) this.page.after(() => {
      ready = true
      if (all.some(typedIn)) take()
      else if (!same(value(), quietly(read))) set(quietly(read)) // a password, which is not in the HTML
    })
    listen(el, one?.localName === "textarea" || name === "input" ? "input" : "change", take)
    return () => set(quietly(read))
  }

  // ----- Parts that come and go. They are between <!--[--> and <!--]--> -----

  mark(text) {
    let node
    if (this.found) {
      node = this.take()
      if (node?.nodeType !== 8 || node.data !== text) throw new Mismatch(`Expected <!--${text}-->`)
    } else {
      node = document.createComment(text)
      this.parent.insertBefore(node, this.next)
    }
    return node
  }
  // Fills one piece, which can later be moved or removed.
  piece(fill, ...inputs) {
    const start = this.mark("["), scope = new Scope()
    const inside = this.found ? this : new Place(this.page, this.parent, this.next, false)
    try { scope.run(() => fill?.(inside, ...inputs)) } catch (e) {
      scope.end()
      if (!this.found) clear(start, this.next), start.remove()
      throw e
    }
    return { start, end: this.mark("]"), scope }
  }

  if(test, yes, no) { this.match(() => (test() ? 0 : 1), [yes, no]) }
  // Shows fills[number]. Used for `if` and `match`.
  match(number, fills) {
    const start = this.mark("["), scope = new Scope(), { page, parent } = this
    let end = null
    owner.things.push(scope)
    each(number, (n) => {
      scope.end()
      if (end) goAway(start, end)
      const inside = this.found && !end ? this : new Place(page, parent, end ?? this.next, false)
      scope.run(() => fills[n]?.(inside))
      end ??= this.mark("]")
    })
  }

  // One piece for each item. `key` says which item is which, so that its piece can move along with it.
  // Many new ones come in groups: the first at once, and the others while the page can already be used.
  each(items, key, fill) {
    this.mark("[")
    const { page, parent } = this
    let rows = new Map(), end = null, timer = 0
    owner.things.push({ end() { clearTimeout(timer); for (const row of rows.values()) row.scope.end() } })
    each(items, (list) => {
      const next = new Map(), wanted = []
      if (!Array.isArray(list)) list = [...list] // a map or set
      list.forEach((item, i) => {
        let id = key ? key(item, i) : i
        while (next.has(id)) id = `${show(id)}\0` // two items with the same key
        next.set(id, null)
        wanted.push([id, item, i])
      })
      const make = (where, item, i) => {
        const row = { item: new State(item), i: new State(i) }
        return Object.assign(row, where.piece(fill, row.item, row.i))
      }
      clearTimeout(timer)
      if (!end && !this.found && wanted.length > GROUP) end = this.mark("]")
      if (!end) {
        for (const [id, item, i] of wanted) next.set(id, make(this, item, i))
        rows = next
        end = this.mark("]")
        return
      }
      const moved = watchRows(rows)
      for (const [id, row] of rows) {
        if (next.has(id)) continue
        row.scope.end()
        goAway(row.start, row.end)
        row.start.remove()
        row.end.remove()
      }
      wanted.reverse()
      for (const [id] of wanted) if (!rows.has(id)) next.delete(id)
      const bad = new Set()
      let most = GROUP, began = 0
      const draw = () => {
        const old = rows, now = performance.now(), again = began > 0
        if (again) most = limit(Math.round((most * 50) / (now - began)), 20, 2000) // by the time that the browser needed for the last group
        began = now
        let news = wanted.length - next.size - bad.size
        const more = news > most
        rows = next
        keepFocus(() => {
          let after = end
          for (const [id, item, i] of wanted) { // from the end, so the first ones that it meets are for later
            let row = old.get(id)
            if (row) {
              if (!again) row.item.v = item, row.i.v = i
              if (following(row.end) !== after) move(row.start, row.end, after)
            } else if (bad.has(id) || news-- > most) continue
            else {
              try { row = make(new Place(page, parent, after, false), item, i) } catch (e) { bad.add(id); problem(e); continue }
            }
            next.set(id, row)
            after = row.start
          }
        })
        if (more) timer = setTimeout(() => { try { quietly(draw) } catch (e) { problem(e) } })
      }
      draw()
      moved()
    })
  }

  // raw(content) in a `layout`: the page itself is not touched. It can go away and come back, such as in an `if`.
  content() {
    if (this.found) { if (this.take() !== this.page.content) throw new Mismatch("Expected the page") }
    else if (this.page.content) this.parent.insertBefore(this.page.content, this.next)
  }

  // ----- Plain web code -----

  raw(html) {
    let el = this.found ? this.take() : document.createElement("div"), same = this.found
    if (same && el?.className !== "an-raw") throw new Mismatch("Expected raw")
    each(html, (v) => { if (!same) el.innerHTML = v; same = false })
    if (this.found) return
    el.className = "an-raw"
    this.parent.insertBefore(el, this.next)
  }
  // A `layout` can add to the title, such as "Notes - My shop". That stays around it.
  title(text) {
    const tidy = (s) => s.replace(/[\t\n\f\r ]+/g, " ").trim(), alone = document.getElementById("an")?.localName === "main"
    let around = alone ? ["", ""] : null
    each(text, (v) => {
      const t = tidy(v), at = t ? document.title.indexOf(t) : -1
      if (!around && at >= 0) around = [document.title.slice(0, at), document.title.slice(at + t.length)]
      const all = around && around[0] + t + around[1]
      if (around && document.title !== all) document.title = all
    })
  }
  // With a translation, the server already chose. Then this is only the language of the texts in the code.
  language(props) { each(props.code, (v) => { if (!translation()) setLanguage(v, fromRight(v) ? "rtl" : null) }) }
}
let ids = 0
for (const name of Object.keys(parts)) Place.prototype[name] = function (props, fill) { this.part(name, props, fill) }

function setLanguage(code, dir) {
  const root = document.documentElement
  if (code) root.setAttribute("lang", code); else root.removeAttribute("lang")
  if (dir) root.setAttribute("dir", dir); else root.removeAttribute("dir")
}

// The language that the server chose for t"...", or undefined.
const translation = () => document.getElementById("an")?.getAttribute("data-language")
export const translated = (text, all, values) => (all[translation()] ?? text).replace(/\x01([A-Z])/g, (_, letter) => values[letter.charCodeAt(0) - 65])

// setLanguage("ur"). All texts can change, also those of the server, so the page loads again.
export function chooseLanguage(code) {
  if (!/^[A-Za-z]{2}[A-Za-z0-9-]{0,10}$/.test(code)) stop("setLanguage needs the short code of a language, such as setLanguage(\"ur\")")
  const cookie = "an-lang=" + code
  if (document.cookie.split("; ").includes(cookie)) return
  document.cookie = cookie + "; Path=/; Max-Age=31536000; SameSite=Lax" + (location.protocol === "https:" ? "; Secure" : "")
  location.reload()
}

// Did the visitor, or the browser for them, change this input before the page was connected?
function typedIn(el) {
  if (el.type === "checkbox" || el.type === "radio") return el.checked !== el.defaultChecked
  if (el.localName === "select") return el.selectedIndex !== Math.max(0, [...el.options].findIndex((o) => o.defaultSelected))
  if (el.value === el.defaultValue) return false
  const fresh = document.createElement(el.localName) // an input may change its first value itself, such as "a\nb" into "ab"
  if (el.localName === "input") fresh.type = el.type
  fresh.value = el.defaultValue
  return fresh.value !== el.value
}

function clear(start, end) { while (start.nextSibling !== end) start.nextSibling.remove() }
// move.js has its own ones, for parts with `animate`. A part that is on its way out has `anGoes`.
let goAway = clear, watchRows = () => () => { }
function following(node) {
  do node = node.nextSibling; while (node?.anGoes)
  return node
}
function move(start, end, before) {
  for (let node = start, next; node; node = next) {
    next = node === end ? null : node.nextSibling
    before.parentNode.insertBefore(node, before)
  }
}
// toast("Saved"): a short message that goes away by itself, or with a click. It waits while the mouse is on it.
export function toast(text) {
  let box = document.querySelector(".an-toasts")
  if (!box) {
    box = document.createElement("div")
    box.className = "an-toasts"
    box.setAttribute("role", "status")
    box.popover = "manual"
    document.body.append(box)
  }
  if (box.matches(":popover-open")) box.hidePopover() // again on top, also over an open dialog
  box.showPopover()
  const one = document.createElement("div"), end = () => { one.remove(); if (!box.children.length && box.matches(":popover-open")) box.hidePopover() }
  one.className = "an-toast"
  one.textContent = text
  one.onclick = end
  while (box.children.length > 2) box.firstChild.remove()
  setTimeout(() => { // screen readers only read what comes after the box
    box.append(one)
    const wait = () => (one.matches(":hover") ? setTimeout(wait, 1000) : end())
    setTimeout(wait, 3000 + text.length * 50)
  }, 50)
}
// Moving an element takes the focus away in most browsers, so give it back.
function keepFocus(work) {
  const el = document.activeElement
  let from = null, to = null
  try { from = el.selectionStart; to = el.selectionEnd } catch { /* some inputs do not have this */ }
  work()
  if (!el || el === document.activeElement || !el.isConnected || el === document.body) return
  el.focus({ preventScroll: true })
  try { if (from !== null) el.setSelectionRange(from, to) } catch { /* the same */ }
}

// ---------- Pages ----------

const pages = new Map()
const home = new URL("./", import.meta.url)
let current = null // the page on the screen
let arrived = null // the data of a page that is not connected yet

class Page {
  scope = new Scope()
  later = []
  ended = false
  constructor(data, root) { this.data = data; this.root = root }
  // A value that the server sent along: an input of the page, `user`, or the result of `load`.
  get(name, t) { return t.read(this.data.values[name]) }
  load(name, t) { return new State(this.get(name, t)) }
  // live orders = ...: the server says what is new, as long as the page is open. See runtime/live.h.
  live(name, t) {
    const s = this.load(name, t)
    ;(this.lives ??= new Map()).set(name, { s, t })
    return s
  }
  // `states` gives what a `live` line uses. When that changes, the page asks again.
  follow(states) {
    const address = location.href.split("#")[0]
    let line = null, later = 0, fails = 0
    const text = () => JSON.stringify(states())
    const close = () => { clearTimeout(later); line?.abort(); line = null }
    const soon = (ms) => { clearTimeout(later); later = setTimeout(start, ms) }
    const again = () => { // a page of an older version, or the visitor may not see it any more
      if ([...this.root.querySelectorAll(CONTROLS)].some((el) => el === document.activeElement && typedIn(el))) return soon(10000)
      open(new URL(location.href), false)
    }
    const start = async () => {
      close()
      if (this.ended) return
      const mine = line = new AbortController()
      let over = false
      try {
        const ask = encodeURIComponent('{"tag":' + JSON.stringify(this.data.live ?? "") + ',"home":' + JSON.stringify(home.pathname) + (this === around ? ',"around":true' : "") + ',"states":' + quietly(text) + "}")
        const answer = await fetch(this === around ? location.href.split("#")[0] : address, { headers: { "x-an-live": ask, accept: "text/html" }, credentials: "same-origin", cache: "no-store", signal: mine.signal })
        if (answer.status === 404 && this === around) return // an address without a page
        if (!answer.ok || !answer.headers.get("content-type")?.startsWith("application/x-ndjson")) throw answer.status
        const reader = answer.body.pipeThrough(new TextDecoderStream()).getReader()
        let rest = ""
        for (;;) {
          const { value, done } = await reader.read()
          if (mine !== line) return
          if (done) break
          fails = 0
          const lines = (rest + value).split("\n")
          rest = lines.pop()
          for (const one of lines) if (one) over = this.heard(JSON.parse(one)) || over
          if (over) return again()
        }
      } catch { /* no connection, or the visitor left */ }
      if (mine === line) soon(Math.min(30000, 500 * 2 ** fails++) * (0.5 + Math.random()))
    }
    const seen = () => { // a page that nobody looks at does not need a line for ever
      if (document.hidden) later = setTimeout(() => { if (document.hidden) close() }, 60000)
      else if (!line) start()
    }
    const online = () => { fails = 0; start() }
    this.ask = () => soon(80)
    watch(text, this.ask) // not for each letter in a search box
    this.after(() => {
      document.addEventListener("visibilitychange", seen)
      window.addEventListener("online", online)
      this.scope.things.push({ end() { close(); document.removeEventListener("visibilitychange", seen); window.removeEventListener("online", online) } })
      soon(0)
    })
  }
  // True: this page is over. A row is new, or it is at a place in the list that is already here.
  heard({ tag, values, end, old }) {
    if (end || old) return true
    const ready = []
    for (const [name, now] of Object.entries(values)) {
      const { s, t } = this.lives.get(name), had = this.data.values[name]
      const raw = now.rows ? now.rows.flatMap((r) => (Array.isArray(r) ? had.slice(r[0], r[0] + r[1]) : [r.row])) : now.all
      this.data.values[name] = raw
      ready.push([s, t.read(raw)])
    }
    this.data.live = tag
    for (const [s, v] of ready) s.v = v
    return false
  }
  show(fill) { fill(new Place(this, this.root, this.found ? this.root.firstChild : null, this.found)) }
  // Does nothing when the visitor already went to another page.
  goTo(to) { if (!this.ended) goTo(to) }
  start(build, found) {
    this.found = found
    connecting = found
    try { this.scope.run(() => build(this)) } finally { connecting = false }
    const works = this.later
    this.later = null
    for (const work of works) work()
  }
  after(work) { this.later ? this.later.push(work) : work() }
  end() { this.ended = true; this.scope.end() }
}
export function page(id, build) {
  pages.set(id, build)
  connect()
}
// The code of these pages is in files of their own: page-3.js. It comes when the visitor goes there.
export function apart(...ids) {
  for (const id of ids) pages.set(id, null)
  connect()
}
const getPage = (id) => import(new URL(`page-${id}.js`, home).href)

// A `layout` with parts that change. They stay when the visitor goes to another page, and only what the server gave gets its new value.
class Around extends Page {
  lives = new Map()
  content = document.querySelector(".an-page") // the page itself, when it is between such parts
  constructor(data) { super(data, document.body) }
  load(name, t) {
    const s = new State(this.get(name, t))
    this.lives.set(name, { s, t })
    return s
  }
  around(number, fill) {
    const el = document.querySelector(`[data-an-around="${number}"]`)
    if (!el) return
    if (!this.found) el.textContent = ""
    fill(new Place(this, el, this.found ? el.firstChild : null, this.found))
  }
  update(data) {
    const old = this.data.values
    this.data = data
    for (const [name, { s, t }] of this.lives) if (name in data.values && JSON.stringify(old[name]) !== JSON.stringify(data.values[name])) s.v = t.read(data.values[name])
    this.ask?.()
  }
}
let around = null, arrivedAround = null
const arounds = new Map()
const readAround = (from) => { const el = from.getElementById("an-around"); return el && JSON.parse(el.textContent) }
export function around_(id, build) {
  arounds.set(id, build)
  connect()
}
export { around_ as around }
function connectAround() {
  const data = arrivedAround, build = data && arounds.get(data.page)
  if (!build) return
  arrivedAround = null
  if (around) return around.update(data)
  begin(() => around = new Around(data), build, () => around.end())
}
// Finds the parts that the server made. Something else can have changed them on their way here: then they are made again.
function begin(make, build, clear) {
  try {
    try { make().start(build, true) } catch (e) {
      if (!(e instanceof Mismatch)) throw e
      if (!e.expected) console.warn("Asaan: the page was drawn again.", e.message)
      clear()
      make().start(build, false)
    }
  } catch (e) { problem(e) }
}
const pageRoot = () => document.getElementById("an") ?? around?.content?.querySelector("#an")

function connect() {
  connectAround() //? around
  if (arrived?.page === 0) { // app.singlePage(), and this page has nothing that changes
    current = new Page(arrived, pageRoot())
    arrived = null
    document.dispatchEvent(new Event("an-show"))
    return
  }
  const build = arrived && pages.get(arrived.page)
  if (arrived && build === null) return void getPage(arrived.page).catch(problem) //? apart
  if (!build) return
  const data = arrived, root = pageRoot()
  arrived = null
  begin(() => current = new Page(data, root), build, () => { current.end(); root.textContent = "" })
  document.dispatchEvent(new Event("an-show")) // for the switch between light and dark
}

const readData = (from) => JSON.parse(from.getElementById("an-data").textContent)

// ---------- Going to another page ----------

let trip = 0, visit = 0, shownPath = ""
let replaced = false // `asaan dev`: a newer version works in this page now
const scrolls = new Map()

// Without another page to go to, $pages is not there, and the browser opens it.
function open(url, push) {
  return travel(url, push) //? $pages
  push ? location.assign(url.href) : location.reload()
}

// goTo("/shop", page: 2): each value is [name, type, value]. A list is written as tag=red&tag=blue.
export function addressWith(to, values) {
  const [path, end] = to.split(/(?=#)/), all = new URLSearchParams()
  for (const [name, t, v] of values) {
    const sent = t.write(v)
    for (const one of Array.isArray(sent) ? sent : [sent]) if (one !== null && one !== undefined) all.append(name, String(one))
  }
  const text = String(all)
  return path + (text ? (path.includes("?") ? "&" : "?") + text : "") + (end ?? "")
}

export function goTo(to) {
  if (!safeAddress(to) || to[0] !== "/" || new URL(to, location.href).origin !== location.origin) stop("goTo can only open a page of this app, such as goTo(\"/notes\")")
  open(new URL(to, location.href), true)
}

// Pages that were seen come from here at once, and the server is asked behind the visitor's back if they are still right.
// Only a page without `state`, at its own address, and without anything of a signed-in visitor: the server sends those with `no-store`.
const memory = new Map(), MOST_PAGES = 60, MOST_TEXT = 400000
let changes = 0 // how often this page asked the server to change something
const forgetPages = () => { changes++; memory.clear() }

async function askPage(href) {
  const before = changes
  const answer = await fetch(href, { headers: { accept: "text/html" }, credentials: "same-origin" })
  const text = await answer.text(), url = answer.url || href
  const next = new DOMParser().parseFromString(text, "text/html")
  memory.delete(href)
  const may = answer.ok && !answer.redirected && !/no-store/.test(answer.headers.get("cache-control") ?? "no-store") && text.length <= MOST_TEXT && before === changes
  if (may && next.getElementById("an-data") && readData(next).page === 0) {
    memory.set(href, { text, url })
    if (memory.size > MOST_PAGES) memory.delete(memory.keys().next().value) // the one that was not used for the longest time
  }
  return { text, url, next }
}

// The visitor sees the page from the memory. If the server has a newer one, it takes its place.
async function askAgain(key, url, mine, old) {
  let page
  try { page = await askPage(key) } catch { return } // no connection: what is on the screen stays
  if (page.text === old.text || mine !== trip || replaced) return
  const root = document.getElementById("an")
  if ([...root.querySelectorAll(CONTROLS)].some((el) => el === document.activeElement || typedIn(el))) return
  if (page.url !== old.url || !page.next.getElementById("an") || !page.next.getElementById("an-data") || readData(page.next).page !== 0) return travel(url, false)
  document.title = page.next.title
  changeBody(page.next.body, false)
  arrivedAround = readAround(page.next)
  connectAround() //? around
  document.dispatchEvent(new Event("an-show"))
}

// A script of the `layout` with `data-once` runs once, and stays when the visitor goes to another page.
const ownScripts = (d, base) => [...d.querySelectorAll("script[src]")].filter((el) => !el.getAttribute("src").startsWith(base) && !el.getAttribute("src").startsWith("/-asaan/"))
const onceOnly = (d, base) => ownScripts(d, base).map((el) => el.hasAttribute("data-once") && !el.closest("#an") ? el.getAttribute("src") : null)
function scriptsStay(next, base) {
  const now = onceOnly(document, base), then = onceOnly(next, base)
  return !now.includes(null) && !then.includes(null) && now.join() === then.join()
}

async function travel(url, push) {
  const mine = ++trip
  scrolls.set(visit, window.scrollY)
  const key = url.href.split("#")[0], known = memory.get(key)
  if (!known) current?.root.setAttribute("aria-busy", "true")
  let next, answer
  try {
    if (known) {
      memory.delete(key), memory.set(key, known) // used now
      answer = { url: known.url }
      next = new DOMParser().parseFromString(known.text, "text/html")
    } else {
      answer = await askPage(key)
      next = answer.next
    }
    const data = readData(next)
    // Another kind of answer, or the app was updated: let the browser open it.
    if (data.home !== home.pathname || (data.page !== 0 && !pages.has(data.page)) || !next.getElementById("an")) throw new Error("not ours")
    if (mine !== trip) return
    // A page with scripts of its own must start from the beginning.
    if (!scriptsStay(next, data.home)) throw new Error("has scripts")
    await loadStyles(next)
    if (pages.get(data.page) === null) await getPage(data.page) //? apart
    if (mine !== trip) return
    arrived = data
    arrivedAround = readAround(next)
  } catch {
    if (mine === trip) push ? location.assign(url.href) : location.reload()
    return
  }
  if (known) setTimeout(() => { if (mine === trip) askAgain(key, url, mine, known) })
  current?.end()
  for (const [name, { forPage }] of kept) if (forPage) kept.delete(name)
  hideProblem()
  // After a redirect, the address is another one than we asked for.
  const real = new URL(answer.url || url.href)
  if (real.href.split("#")[0] !== url.href.split("#")[0]) url = real
  if (push && url.href !== location.href) history.pushState({ visit: (visit = Date.now()) }, "", url.href)
  else if (url.href !== location.href) history.replaceState(history.state, "", url.href)
  shownPath = location.pathname + location.search
  document.title = next.title
  setLanguage(next.documentElement.getAttribute("lang"), next.documentElement.getAttribute("dir"))
  if (around && arrivedAround?.page !== around.data.page) around.end(), around = null
  changeBody(next.body) // also what a `layout` puts around it
  const root = pageRoot()
  connect()
  const target = url.hash && document.getElementById(url.hash.slice(1))
  if (target) target.scrollIntoView()
  else window.scrollTo({ top: push ? 0 : scrolls.get(visit) ?? 0, behavior: "instant" }) // as when the browser opens a page
  if (!root.contains(document.activeElement)) root.focus({ preventScroll: true }) // so that a screen reader starts here
}

// Makes the page like `now`, and leaves everything that is already right: a menu, a picture, a video that plays.
// What the visitor typed in the page itself goes. In the `layout` around it, it stays.
const NEAR = 40 // how far to look for the same element
const CONTROLS = "input,textarea,select", WHOLE = "script,iframe,video,audio,object,embed,template," + CONTROLS

function changeBody(now, newPage = true) {
  if (newPage) for (const el of document.querySelectorAll("[popover]")) if (el.matches(":popover-open")) el.hidePopover() // the menu of a phone, a dialog
  const scrolled = new Set([...document.querySelectorAll("#an *")].filter((el) => el.scrollTop || el.scrollLeft)), top = []
  changeInside(document.body, now, false, scrolled, top)
  for (const el of top) el.scrollTop = el.scrollLeft = 0
}

// Can `el` become `want`?
function fits(el, want, inPage) {
  const part = el.getAttribute?.("data-an-around") // of the `layout`
  if (part && around) return part === want.getAttribute?.("data-an-around")
  if (el.nodeName !== want.nodeName || el.getAttribute("id") !== want.getAttribute("id") || touched.has(el)) return false
  if (!el.matches(WHOLE)) return true
  return el.isEqualNode(want) && !(inPage && el.matches(CONTROLS) && typedIn(el))
}

function changeInside(el, now, inPage, scrolled, top) {
  let at = el.firstChild
  const near = (node, want) => {
    for (let i = 0; node && i < NEAR; node = node.nextSibling, i++) if (node.isEqualNode(want)) return node
    return null
  }
  for (const want of now.childNodes) {
    let found = null
    if (want.nodeType !== 1) { if (at?.nodeType === want.nodeType) found = at }
    else {
      found = near(at, want)
      if (found && !fits(found, want, inPage)) found = null
      if (!found) {
        let next = at
        while (next && next.nodeType !== 1) next = next.nextSibling
        if (next && fits(next, want, inPage) && !near(want.nextSibling, next)) found = next
      }
    }
    if (!found) { el.insertBefore(document.importNode(want, true), at); continue }
    while (at !== found) { const gone = at; at = at.nextSibling; gone.remove() }
    at = found.nextSibling
    if (want.nodeType === 1) changeElement(found, want, inPage || found.getAttribute("id") === "an", scrolled, top)
    else if (found.data !== want.data) found.data = want.data
  }
  while (at) { const gone = at; at = at.nextSibling; gone.remove() }
}

function changeElement(el, want, inPage, scrolled, top) {
  if (around && el.hasAttribute("data-an-around")) { // it stays, and only the page in it is another one
    const page = want.querySelector(".an-page")
    if (page && around.content) changeInside(around.content, page, false, scrolled, top)
    return
  }
  if (scrolled.has(el) && !el.isEqualNode(want)) top.push(el)
  const stays = el.localName === "details" && el.textContent === want.textContent ? "open" : null // opened by the visitor
  for (const { name } of [...el.attributes]) if (name !== stays && !want.hasAttribute(name)) el.removeAttribute(name)
  for (const { name, value, namespaceURI } of want.attributes) {
    if (name === stays || el.getAttribute(name) === value) continue
    if (name === "style") el.style.cssText = value // setAttribute is not allowed for it
    else if (namespaceURI) el.setAttributeNS(namespaceURI, name, value)
    else el.setAttribute(name, value)
  }
  if (!el.matches(WHOLE)) changeInside(el, want, inPage, scrolled, top)
}

async function loadStyles(next) {
  const links = (from) => [...from.querySelectorAll('link[rel="stylesheet"]')]
  const wanted = links(next).map((l) => l.getAttribute("href")), have = links(document)
  await Promise.all(wanted.filter((href) => !have.some((l) => l.getAttribute("href") === href)).map((href) => new Promise((done) => {
    const l = document.createElement("link")
    l.rel = "stylesheet"
    l.href = href
    l.onload = l.onerror = done
    document.head.appendChild(l)
  })))
  for (const l of have) if (!wanted.includes(l.getAttribute("href"))) l.remove()
}

// ---------- Calling the server ----------

// Gives a function that calls a `server fn`. `inputs` is [name, type] for each input.
// The call is never repeated by itself: after "network", the work may or may not have happened.
export function server(name, inputs, result) {
  return async (...values) => {
    const body = Object.create(null)
    inputs.forEach(([input, t], i) => { body[input] = t.write(values[i]) })
    const text = JSON.stringify(body)
    forgetPages() // it can change any page //? $pages
    const { answer, json } = await post(name, text)
    forgetPages() //? $pages
    if (json !== null && typeof json === "object") {
      if (typeof json.go === "string" && answer.ok) return goTo(json.go), new Promise(() => { }) // the page leaves
      if (Object.hasOwn(json, "ok") && answer.ok) {
        try { return result.read(json.ok) } catch { fail("Something went wrong") }
      }
      const { kind, message } = json.fail ?? {}
      if (Object.hasOwn(failKinds, kind) && typeof message === "string") fail(message, failKinds[kind])
    }
    // Refused before the program saw it: too big, or not correct.
    if (answer && answer.status >= 400 && answer.status < 500 && answer.status !== 408) fail("This could not be sent", "badInput")
    fail("There was no answer from the server. Check your connection, and see if it worked before you try again", "network")
  }
}
const failKinds = { public: "PublicError", server: "Error", badInput: "badInput", signedOut: "signedOut", notAllowed: "notAllowed", oldPage: "oldPage" }
async function post(name, body) {
  let answer, json = null, text = null // null: the answer did not come to its end
  try {
    answer = await fetch(new URL("/_an/call/" + name, home).href, {
      method: "POST",
      headers: { "content-type": "application/json", "x-an-home": home.pathname },
      body,
      credentials: "same-origin",
      cache: "no-store",
      redirect: "error",
      signal: AbortSignal.timeout(60000),
      keepalive: leaving && body.length < 60000, // the browser ends it also when the page is gone
    })
    text = await answer.text()
    json = JSON.parse(text)
  } catch { /* the caller sees it */ }
  return { answer, json, isCut: text === null }
}

// ---------- Changes made without internet ----------
// offline fn save(note: Note) { }: the browser writes the change down first, and forgets it when the server has it.
// Each change has a number, so that the server does it only once: see runtime/offline_fn.h. With a row, the server also gets
// the row as the visitor saw it. When somebody else changed that one, the person chooses.

const UNSENT = "an-unsent", LONGEST = 30 * 86400000 // the server knows the numbers for 40 days
const origins = new WeakMap() // a row in the page: as the server sent it
const ownRows = new Map() // "notes 5": what this visitor saw before their own changes, and the row after them
const callers = new Map() // the calls that still wait for their answer
let sending = Promise.resolve(), sendTimer = 0, sendPause = 0

const unsentChanges = () => { try { return JSON.parse(localStorage.getItem(UNSENT)) ?? [] } catch { return [] } }
function keepAll(all) {
  try { all.length ? localStorage.setItem(UNSENT, JSON.stringify(all)) : localStorage.removeItem(UNSENT); return true } catch { return false }
}
const changeKept = (id, work) => keepAll(unsentChanges().map((c) => { if (c.id === id) work(c); return c }))
const whoNow = () => pageRoot()?.getAttribute("data-who") ?? ""
const isMine = (c) => !c.forUser || c.who === whoNow() // the changes of one person are not for the next one at this computer

export function offline(name, inputs, row, forUser) {
  startSending()
  return async (...values) => {
    const body = Object.create(null)
    inputs.forEach(([input, t], i) => { body[input] = t.write(values[i]) })
    if (forUser && !whoNow()) fail("Please sign in first", "signedOut")
    const one = { id: Array.from(crypto.getRandomValues(new Uint8Array(16)), (n) => n.toString(16).padStart(2, "0")).join(""), name, body, forUser, who: whoNow(), time: Date.now() }
    const seen = row && origins.get(values[row[0]])
    if (seen) {
      one.row = inputs[row[0]][0]
      one.key = row[1] + " " + body[one.row][row[2]]
      const before = unsentChanges().findLast((c) => c.key === one.key && isMine(c)), own = ownRows.get(one.key) ?? { old: new Set() }, text = JSON.stringify(seen)
      if (before) one.after = before.id
      else one.was = own.now && own.old.has(text) ? own.now : seen
      own.old.add(text)
      ownRows.set(one.key, own)
    }
    if (!keepAll([...unsentChanges(), one])) fail("The browser has no place to keep this change", "network")
    const refused = await new Promise((done) => {
      callers.set(one.id, done)
      setTimeout(done, 5000) // a bad connection: the page goes on, and the change is sent later
      sendChanges().then(() => done())
    })
    callers.delete(one.id)
    if (refused) fail(refused.message, refused.kind)
  }
}

function startSending() {
  if (sendPause) return
  sendPause = 5000
  window.addEventListener("online", sendChanges)
  window.addEventListener("storage", (e) => { if (e.key === UNSENT) showUnsent() })
  document.addEventListener("an-show", () => { showUnsent(); sendChanges() }) // also when another person signed in
  document.addEventListener("visibilitychange", () => { if (!document.hidden) sendChanges() })
  setTimeout(() => { showUnsent(); sendChanges() }) // what is left from the last time
}

// One after the other, and only in one tab.
const sendChanges = () => (sending = sending.then(() => navigator.locks ? navigator.locks.request(UNSENT, sendEach) : sendEach()).catch(problem))
async function sendEach() {
  clearTimeout(sendTimer)
  for (const tried = new Set();;) {
    const all = unsentChanges(), one = all.find((c) => !tried.has(c.id) && !c.problem && !c.asks && isMine(c) && !all.some((b) => b.id === c.after))
    if (!one) break
    tried.add(one.id)
    if (Date.now() - one.time > LONGEST) { changeKept(one.id, (c) => { c.problem = "This is too old to be sent" }); continue }
    const { answer, json, isCut } = await post(one.name, JSON.stringify({ ...one.body, "an-offline": { id: one.id, who: one.who, was: one.was ?? null } }))
    // The server may have done it when its answer is cut off. It knows the number, so the change can be sent again.
    if (isCut || (json === null && (answer.ok || answer.status >= 500)) || [408, 429, 503].includes(answer.status)) { // the internet or the server is away
      keepAll(unsentChanges().map((c) => ({ ...c, waits: true }))) // the others behind it wait too
      sendTimer = setTimeout(sendChanges, sendPause)
      sendPause = Math.min(60000, sendPause * 2)
      break
    }
    sendPause = 5000
    if (answer.ok && json && Object.hasOwn(json, "ok")) { endChange(one, json.row ?? one.body[one.row]); continue }
    const kind = json?.fail?.kind, message = json?.fail?.message ?? "This could not be sent", caller = callers.get(one.id)
    if (kind === "conflict") changeKept(one.id, (c) => { c.asks = { now: json.row ?? null } })
    else if (caller) endChange(one, one.was), caller({ message, kind: failKinds[kind] ?? "badInput" }) // the page says it
    else if (kind === "signedOut" || kind === "oldPage") changeKept(one.id, (c) => { c.waits = true })
    else changeKept(one.id, (c) => { c.problem = message })
  }
  showUnsent()
}

// `now`: the row that the next change of the same row starts from
function endChange(one, now) {
  if (one.key && now !== one.was) {
    const own = ownRows.get(one.key) ?? { old: new Set() }
    for (const old of [one.was, own.now]) if (old) own.old.add(JSON.stringify(old))
    own.now = now
    ownRows.set(one.key, own)
  }
  keepAll(unsentChanges().filter((c) => c.id !== one.id).map((c) => { if (c.after === one.id) delete c.after, c.was = now; return c }))
  forgetPages() //? $pages
}

const spoken = (name) => { const s = name.replace(/([a-z])([A-Z0-9])/g, "$1 $2").replace(/-\d+$/, "").toLowerCase(); return s[0].toUpperCase() + s.slice(1) } // saveNote: Save note
const plainText = (v) => (typeof v === "string" ? v : v === null || v === undefined ? "-" : JSON.stringify(v))

// The box with what is not sent yet. It is there only when a change has to wait, or when the person must choose.
function showUnsent() {
  let box = document.querySelector(".an-unsent")
  const all = unsentChanges().filter((c) => isMine(c) && (c.waits || c.problem || c.asks))
  if (!all.length) return box?.remove()
  const make = (name, kind, text, ...inside) => {
    const el = document.createElement(name)
    if (kind) el.className = kind
    if (text) el.textContent = text
    el.append(...inside)
    return el
  }
  const act = (text, work) => {
    const b = make("button", "an-button an-plain", ourWord(text))
    b.type = "button"
    b.addEventListener("click", () => { work(); showUnsent(); sendChanges() })
    return b
  }
  const items = all.filter((c) => c.problem || c.asks).map((c) => {
    const about = Object.values(c.row ? c.body[c.row] : c.body).find((v) => typeof v === "string" && v), head = make("strong", "", spoken(c.name) + (about ? ": " + about.slice(0, 60) : ""))
    if (c.problem) return make("li", "", "", head, make("p", "", c.problem), act("Send again", () => changeKept(c.id, (c) => { delete c.problem })), act("Remove", () => endChange(c, c.was)))
    const { now } = c.asks, mine = c.body[c.row]
    const row = (kind, ...cells) => make("tr", "", "", ...cells.map((s) => make(kind, "", s)))
    const names = now ? Object.keys(mine).filter((k) => JSON.stringify(mine[k]) !== JSON.stringify(now[k])) : []
    return make("li", "", "", head, make("p", "", ourWord(now ? "Somebody else changed this too" : "Somebody else removed this")),
      ...(names.length ? [make("table", "", "", row("th", " ", ourWord("Yours"), ourWord("Now")), ...names.map((k) => row("td", spoken(k), plainText(mine[k]), plainText(now[k]))))] : []),
      act("Keep mine", () => changeKept(c.id, (c) => { c.was = now, delete c.asks })), act(now ? "Keep the other" : "Remove", () => endChange(c, c.was)))
  })
  const count = `${all.length} ${ourWord(all.length === 1 ? "change is not sent yet" : "changes are not sent yet")}`
  if (!box) {
    box = make("section", "an-unsent")
    box.setAttribute("role", "status")
    document.body.appendChild(box)
  }
  box.replaceChildren(make("p", "", count), ...(items.length ? [make("ul", "", "", ...items)] : []))
}

// ---------- A socket ----------

// let chat = connect("/chat", room: "sales", onMessage: ...). Its value is true while it is connected.
// It connects again by itself, and then says which message it got last, so that the server sends what came after it.
class Line extends State {
  constructor(path, inputs, events) {
    super(false)
    this.events = events
    this.turn = 0 // how often it failed, one after the other
    this.waits = [] // what is sent before it is connected
    this.number = 0
    owner?.things.push({ end: () => this.close() })
    const online = () => { if (!this.socket && !this.ended && this.path) this.open() }
    window.addEventListener("online", online)
    this.forget = () => window.removeEventListener("online", online)
    watch(() => addressWith(path, inputs()), (to) => {
      this.path = to
      this.birth = null // another room: nothing was missed there
      this.open()
    })
    queueMicrotask(() => { if (!this.ended) this.path = quietly(() => addressWith(path, inputs())), this.open() })
  }
  open() {
    clearTimeout(this.later)
    this.drop()
    const to = new URL(this.path, home)
    to.protocol = to.protocol === "https:" ? "wss:" : "ws:"
    const again = this.birth ? ["asaan-after-" + this.birth + "-" + this.number] : []
    const s = (this.socket = new WebSocket(to.href, ["asaan-1", ...again]))
    this.ready = false // the messages from before are still coming
    this.seen = new Set()
    s.onmessage = (e) => { if (s === this.socket) this.got(String(e.data)) }
    s.onclose = (e) => {
      if (s !== this.socket) return
      this.socket = null
      this.v = false
      if ([1003, 1007, 1008, 1009].includes(e.code)) { // the server does not want it, so again would not help
        this.end()
        this.run("onClose", e.reason || "The connection was closed")
        return
      }
      const pause = Math.min(30000, 500 * 2 ** this.turn++)
      this.later = setTimeout(() => this.open(), pause * (0.5 + Math.random() / 2)) // not all pages at the same moment
    }
  }
  drop() {
    const s = this.socket
    this.socket = null
    this.v = false
    if (s) s.close()
  }
  async run(name, ...values) {
    const work = this.events[name]
    if (work) try { await work(...values) } catch (e) { problem(e) }
  }
  got(data) {
    const kind = data[0]
    if (kind === "h") {
      this.birth = data.slice(1)
      this.turn = 0
    } else if (kind === "x") this.run("onMissed")
    else if (kind === "d") {
      this.ready = true
      this.number = Math.max(this.number, ...this.seen)
      this.v = true
      for (const text of this.waits.splice(0)) this.socket.send(text)
    } else if (kind === "m") {
      const end = data.indexOf("\n"), number = Number(data.slice(1, end)), text = data.slice(end + 1), t = this.events.gets
      if (number) {
        if (this.seen.has(number)) return
        if (this.ready) this.number = Math.max(this.number, number)
        else this.seen.add(number)
      }
      let value = text
      if (t) try { value = t.read(JSON.parse(text)) } catch { problem(new Error("A message of the socket does not fit onMessage: " + text.slice(0, 200))); return }
      this.run("onMessage", value)
    }
  }
  send(value) {
    if (this.ended) stop("This connection is closed")
    const t = this.events.sends, text = t ? JSON.stringify(t.write(value)) : clean(value)
    if (quietly(() => this.v)) this.socket.send(text)
    else if (this.waits.length < 100) this.waits.push(text)
    else stop("There is no connection, and too many messages wait")
  }
  end() {
    this.ended = true
    clearTimeout(this.later)
    this.forget()
  }
  close() {
    this.end()
    this.drop()
  }
}
const connectLine = (path, inputs, events) => new Line(path, inputs, events)
export { connectLine as connect }

// ---------- Start ----------

if (typeof document !== "undefined" && document.getElementById("an-data")) {
  arrived = readData(document)
  arrivedAround = readAround(document)
  shownPath = location.pathname + location.search
  if (arrived.page === 0) connect()
  //? $pages {
  document.addEventListener("click", (e) => { // a link to a page of this app does not load everything again
    const a = e.target.closest?.("a[href]"), to = a?.getAttribute("href")
    if (replaced || !to || e.defaultPrevented || e.button || e.ctrlKey || e.metaKey || e.shiftKey || e.altKey || a.hasAttribute("target") || a.hasAttribute("download") || !/^\/(?![/\\])/.test(to)) return
    e.preventDefault()
    goTo(to)
  })
  visit = history.state?.visit ?? 0
  window.addEventListener("popstate", () => {
    if (replaced) return
    if (addressBack()) return //? addressState
    if (location.pathname + location.search === shownPath) { // only the part after # changed, and the browser scrolls
      visit = history.state?.visit ?? 0
      if (!visit) history.replaceState({ ...history.state, visit: (visit = Date.now()) }, "")
      return
    }
    travel(new URL(location.href), false)
    visit = history.state?.visit ?? 0
  })
  //? }
}
