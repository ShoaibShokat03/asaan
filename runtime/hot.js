
// ---------- Only with `asaan dev`: keeping `state` in a new version. This comes after browser.js ----------

const hotAll = new Set() // { key, s, t, first } for every `state` on the screen
const hotBound = new WeakSet() // the inputs with `bind`
let hotNumbers = new Map()
function hotKeep(key, s, t) {
  for (const one of hotAll) if (one.s === s) return s
  const text = (v) => JSON.stringify(t.write(v)), number = hotNumbers.get(key) ?? 0, name = key + " " + number
  let first
  try { first = text(s.value) } catch { return s }
  hotNumbers.set(key, number + 1)
  const one = { key, s, first, text }
  hotAll.add(one)
  owner?.things.push({ end() { hotAll.delete(one) } })
  const old = globalThis.asaanKept?.get(name)
  // Another first value: the program was changed there, so this one starts again.
  if (old && old.first === first && old.now !== first) queueMicrotask(() => { // after the page is connected
    if (!hotAll.has(one)) return
    try { s.v = t.read(JSON.parse(old.now)) } catch { /* its type is another one now */ }
  })
  return s
}
export const hotState = (key, t, value) => hotKeep(key, state(value), t)
export function hotShared(name, t, make, forPage) {
  const s = shared(name, make, null, forPage), before = owner
  owner = null // it does not end with the page
  try { return hotKeep("shared " + name, s, t) } finally { owner = before }
}
Page.prototype.load = function (name, t) { return hotKeep("load " + name, new State(this.get(name, t)), t) }
const hotStart = Page.prototype.start, hotBind = Place.prototype.bind
Page.prototype.start = function (build, found) {
  hotNumbers = new Map()
  for (const { key } of hotAll) hotNumbers.set(key, (hotNumbers.get(key) ?? 0) + 1)
  return hotStart.call(this, build, found)
}
Place.prototype.bind = function (name, el, how) {
  for (const one of el.querySelectorAll("input,textarea,select")) hotBound.add(one)
  return hotBind.call(this, name, el, how)
}
globalThis.asaanPage = {
  isBound: (el) => hotBound.has(el),
  save() {
    const all = new Map(), numbers = new Map()
    for (const { key, s, first, text } of hotAll) {
      const number = numbers.get(key) ?? 0
      numbers.set(key, number + 1)
      try { all.set(key + " " + number, { first, now: text(s.value) }) } catch { /* it cannot be kept */ }
    }
    return all
  },
  end() { trip++; replaced = true; current?.end(); around?.end(); around = null },
  start() { replaced = false; arrived = readData(document); arrivedAround = readAround(document); connect() },
}
