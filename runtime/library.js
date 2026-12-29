// The ready functions for the browser: the same as library.h. The names are in the table of src/library.c.
// The compiler calls them with the same inputs as in Asaan, and first the value that they are called on.
// `by` and `test` are functions, or null when none was given. Functions with %s in the table, such as
// an_round_%s, get "int", "float" or "dec" as their last input. A `time` is a number of milliseconds.
import { stop, fail, show, same, compare, length, upper, lower, addInt, addFloat, addDec, subDec, mulInt, mulDec, divideDec, parseInt, parseFloat, parseDec, Failure } from "./browser.js"

// ---------- Text ----------

const TOO_LONG = "This text is too long"
const MOST_TEXT = 1073741824
const spaces = "[ \\t-\\r\\u00a0\\u2000-\\u200a\\u2028\\u2029\\u202f\\u205f\\u3000\\ufeff]+"
const before = new RegExp("^" + spaces), after = new RegExp(spaces + "$")
export const trimStart = (s) => s.replace(before, "")
export const trimEnd = (s) => s.replace(after, "")

const letters = (s) => [...s]
export const capitalize = (s) => {
  const first = letters(s)[0] ?? ""
  return upper(first) + s.slice(first.length)
}
export function textIndex(s, part, from) {
  const all = letters(s)
  if (from > all.length) return null
  const start = all.slice(0, Math.max(0, from)).join("").length, at = s.indexOf(part, start)
  return at < 0 ? null : length(s.slice(0, at))
}
export const textSlice = (s, start, end) => letters(s).slice(start, end ?? undefined).join("")
export const textPart = (s, start, last) => textSlice(s, start, last === -1 ? null : last + 1) // text[1..3]
export function repeat(s, times) {
  if (times < 0) stop("`repeat` cannot use a number below 0")
  return s.length * times > MOST_TEXT ? stop(TOO_LONG) : s.repeat(times)
}
function filling(s, size, fill) {
  const missing = size - length(s), parts = letters(fill)
  if (!fill) stop("The text to fill with cannot be empty")
  if (missing <= 0) return ""
  if (missing > MOST_TEXT) stop(TOO_LONG)
  return fill.repeat(Math.floor(missing / parts.length)) + parts.slice(0, missing % parts.length).join("")
}
export const padStart = (s, size, fill) => filling(s, size, fill) + s
export const padEnd = (s, size, fill) => s + filling(s, size, fill)
export function lines(s) {
  const all = s.split(/\r\n|\r|\n/)
  if (all.at(-1) === "") all.pop()
  return all
}

const gone = /['\u0300-\u036f\u064b-\u065f\u0670\u06d6-\u06ed\u200c\u200d\u2018\u2019\ufe00-\ufe0f]/gu
const splits = /[\0-/:-`{-\u00bf\u00d7\u00f7\u060c\u060d\u061b-\u061f\u066a-\u066d\u06d4\u0964\u0965\u2000-\u2bff\u3000-\u3004\u3008-\u3020\ufe10-\ufe6f\uff00-\uff0f\u{1f000}-\u{1ffff}]+/gu
const firstPlain = "aaaaaa1ceeeeiiiidnooooo-ouuuuy2y" // from U+00E0
const secondPlain = "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkkllllllllllnnnnnnnnnoooooo33rrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs" // from U+0100
export const slug = (s) => lower(s).replace(gone, "").replace(splits, "-").replace(/^-|-$/g, "").replace(/[\u00df-\u017f]/g, (letter) => {
  const c = letter.charCodeAt(0)
  if (c === 0xdf) return "ss"
  const plain = c < 0x100 ? firstPlain[c - 0xe0] : secondPlain[c - 0x100]
  return { 1: "ae", 2: "th", 3: "oe" }[plain] ?? plain
})

const orNull = (read) => (s) => {
  try { return read(trimEnd(trimStart(s))) } catch (e) {
    if (e instanceof Failure) return null
    throw e
  }
}
export const toInt = orNull(parseInt), toFloat = orNull(parseFloat), toDecimal = orNull(parseDec)
export const isNumber = (s) => toFloat(s) !== null
export const isEmpty = (x) => !(x.length ?? x.size) // of a text, a list, a map or a set
export const firstLetter = (s) => letters(s)[0] ?? ""
export const lastLetter = (s) => letters(s).at(-1) ?? ""
export const words = (s) => s.split(new RegExp(spaces)).filter((w) => w !== "")

const isHost = (s, needsDot) => s.length <= 253 && (!needsDot || s.includes(".")) && s.split(".").every((p) => /^[a-z0-9]([a-z0-9-]{0,61}[a-z0-9])?$/i.test(p))
export function isEmail(s) {
  const at = s.indexOf("@"), name = s.slice(0, at)
  return at > 0 && s.length <= 254 && at <= 64 && /^[a-z0-9!#$%&'*+/=?^_`{|}~-]+$/i.test(name.replace(/\./g, "")) && !/^\.|\.$|\.\./.test(name) && isHost(s.slice(at + 1), true)
}
export function isUrl(s) {
  const found = /^https?:\/\/([^/?#:]*)(:[0-9]+)?(?=[/?#]|$)/i.exec(s)
  if (!found || new TextEncoder().encode(s).length > 2048 || /[\0-\x20\x7f"<>\\^`{|}]/.test(s) || !isHost(found[1], false)) return false
  const port = Number(found[2]?.slice(1) ?? 1)
  return port > 0 && port < 65536
}

// ---------- Numbers as text ----------
// Rounding looks at the digits that are shown. An exact half goes away from zero.

const size = (d) => (d < 0n ? -d : d)
function digitsOf(x) { // [below zero, digits, how many of them are before the point]
  if (typeof x === "bigint") {
    const d = size(x).toString().padStart(13, "0")
    return [x < 0n, d, d.length - 12]
  }
  const [digits, power] = Math.abs(x).toExponential().replace(".", "").split("e")
  return [x < 0, digits, Number(power) + 1]
}
const checkDecimals = (n) => (n < 0 || n > 20 ? stop("The number of decimals must be from 0 to 20") : n)
// The digits as one whole number, with `decimals` of them after the point.
function rounded([minus, digits, point], decimals) {
  const keep = point + checkDecimals(decimals)
  let n = keep < 0 ? 0n : BigInt("0" + digits.slice(0, keep).padEnd(keep, "0"))
  if (keep >= 0 && digits[keep] >= "5") n++
  return [minus && n > 0n, n]
}
function shown(number, sign, decimals, groups, end = "") {
  const [minus, n] = rounded(number, decimals), all = n.toString().padStart(decimals + 1, "0"), point = all.length - decimals
  let whole = all.slice(0, point)
  if (groups) whole = whole.replace(/\B(?=(\d{3})+$)/g, ",")
  return (minus ? "-" : "") + sign + whole + (decimals ? "." : "") + all.slice(point) + end
}
const format = (x, decimals) => shown(digitsOf(x), "", decimals, true)
const fixed = (x, decimals) => shown(digitsOf(x), "", decimals, false)
const money = (x, sign, decimals) => shown(digitsOf(x), sign, decimals, true)
const percent = (x, decimals) => {
  const [minus, digits, point] = digitsOf(x)
  return shown([minus, digits, point + 2], "", decimals, true, "%")
}
export { format as formatInt, format as formatFloat, format as formatDec, fixed as fixedInt, fixed as fixedFloat, fixed as fixedDec }
export { money as moneyInt, money as moneyFloat, money as moneyDec, percent as percentFloat, percent as percentDec }

// ---------- Maths ----------

const ONE = 1000000000000n
export function round(x, decimals, type) {
  checkDecimals(decimals)
  if (type === "int") return x
  if (type === "float") {
    const [minus, n] = rounded(digitsOf(x), decimals)
    return addFloat(Number(`${minus ? "-" : ""}${n}e-${decimals}`), 0)
  }
  const unit = 10n ** BigInt(Math.max(0, 12 - decimals)), n = ((size(x) + unit / 2n) / unit) * unit
  return addDec(x < 0n ? -n : n, 0n)
}
const wholePart = (x) => x - (x % ONE)
export const floor = (x, type) => (type !== "dec" ? Math.floor(x) + 0 : x % ONE < 0n ? subDec(wholePart(x), ONE) : wholePart(x))
export const ceil = (x, type) => (type !== "dec" ? Math.ceil(x) + 0 : x % ONE > 0n ? addDec(wholePart(x), ONE) : wholePart(x))
export const abs = (x, type) => (type === "dec" ? (x < 0n ? subDec(0n, x) : x) : Math.abs(x))
export const min = (a, b) => (b < a ? b : a)
export const max = (a, b) => (b > a ? b : a)
export function pow(x, power, type) {
  if (type === "float") {
    if (x === 0 && power < 0) stop("Cannot divide by zero")
    if (x < 0 && Math.floor(power) !== power) stop("This power has no answer, because the number is below 0")
    return addFloat(x ** power, 0)
  }
  const isDec = type === "dec", one = isDec ? ONE : 1, times = isDec ? mulDec : mulInt
  if (!isDec && power < 0) stop("A power of an `int` cannot be below 0. Use a float, like: math.pow(2.0, -1.0)")
  if (isDec && power % ONE) stop("A power of a `decimal` must be a whole number. Use float(...) for others")
  let n = isDec ? size(power) / ONE : BigInt(power), result = one
  const under = isDec && power < 0n
  if (x === one || !n) return one
  if (x === -one) return n & 1n ? x : one
  if (!x) return under ? divideDec(ONE, 0n) : x
  while (n) {
    if (n & 1n) result = times(result, x)
    if ((n >>= 1n)) x = times(x, x)
    if (isDec && !x && !under) return 0n
  }
  return under ? divideDec(ONE, result) : result
}
export const sqrt = (x) => (x < 0 ? stop("A number below 0 has no square root") : Math.sqrt(x))

// ---------- Lists and maps ----------
// Lists are never changed in place: insert and addAll give the new list, as `add` in browser.js does.

export const first = (list) => list[0] ?? null
export const last = (list) => list.at(-1) ?? null
export const find = (list, test) => list.find((x) => test(x)) ?? null
export const findIndex = (list, test) => { const at = list.findIndex((x) => test(x)); return at < 0 ? null : at }
export const any = (list, test) => list.some((x) => test(x))
export const all = (list, test) => list.every((x) => test(x))
export const count = (list, test) => list.reduce((n, x) => n + (test(x) ? 1 : 0), 0)
const withKeys = (list, by) => list.map((item) => [by ? by(item) : item, item])
export const sort = (list, by, descending) => withKeys(list, by).sort((a, b) => (descending ? compare(b[0], a[0]) : compare(a[0], b[0]))).map((pair) => pair[1])
export const reverse = (list) => list.toReversed?.() ?? [...list].reverse()
export const listSlice = (list, start, end) => list.slice(start, end ?? undefined)
export const listPart = (list, start, last) => listSlice(list, start, last === -1 ? null : last + 1) // items[1..3]
export const listIndex = (list, item) => { const at = list.findIndex((x) => same(x, item)); return at < 0 ? null : at }
export function unique(list, by) {
  const seen = new Map() // the text of a key finds the few keys that can be equal
  return withKeys(list, by).filter(([key]) => {
    const text = key instanceof Map || key instanceof Set ? "map" + key.size : typeof key === "object" ? show(key) : key
    const group = seen.get(text)
    if (group?.some((x) => same(x, key))) return false
    if (group) group.push(key)
    else seen.set(text, [key])
    return true
  }).map((pair) => pair[1])
}
export function groupBy(list, by) {
  const groups = new Map()
  for (const item of list) {
    const key = by(item), group = groups.get(key)
    if (group) group.push(item)
    else groups.set(key, [item])
  }
  return groups
}
const plus = { int: addInt, float: addFloat, dec: addDec }
export const sum = (list, by, type) => list.reduce((n, x) => plus[type](n, by ? by(x) : x), type === "dec" ? 0n : 0)
const best = (list, by, sign) => withKeys(list, by).reduce((a, b) => (a && compare(b[0], a[0]) * sign <= 0 ? a : b), null)?.[1] ?? null
export const average = (list, by, type) => (!list.length ? null : type === "dec" ? divideDec(sum(list, by, type), BigInt(list.length) * 1000000000000n) : sum(list, by, type) / list.length)
export const least = (list, by) => best(list, by, -1)
export const most = (list, by) => best(list, by, 1)
export const flat = (list) => list.flat()
export function insert(list, at, item) {
  if (at < 0 || at > list.length) stop(`Position ${at} is not in this list. Here, \`insert\` can use 0 to ${list.length}`)
  return [...list.slice(0, at), item, ...list.slice(at)]
}
export const addAll = (list, items) => list.concat(items)
export const values = (map) => [...map.values()]
export const merge = (map, other) => new Map([...map, ...other])
export const setList = (set) => [...set]
export const setJoined = (set, other) => new Set([...set, ...other])
export const setCommon = (set, other) => new Set([...set].filter((x) => other.has(x)))
export const setWithout = (set, other) => new Set([...set].filter((x) => !other.has(x)))

// ---------- Time ----------

const FIRST = -62135596800000, LAST = 253402300799999, DAY = 86400000
const inRange = (t) => (t >= FIRST && t <= LAST ? t : stop("This time is out of range. A time can be in the years 1 to 9999"))
const two = (n, size = 2) => String(n).padStart(size, "0")
const steps = (unit) => (t, count) => inRange(t + count * unit)
const until = (unit) => (t, other) => Math.trunc((other - t) / unit) + 0
export const now = () => Date.now()
export const timeText = (t) => new Date(t).toISOString() // what `print` and "{time}" show
export const timeFromMs = (n) => inRange(n)
export const timeMs = (t) => t
export const addSeconds = steps(1000), addMinutes = steps(60000), addHours = steps(3600000)
export const secondsUntil = until(1000), minutesUntil = until(60000), hoursUntil = until(3600000), daysUntil = until(DAY)

// Dates of JavaScript read the years 0 to 99 as 1900 to 1999, so the year is set apart.
function utc(year, month, day, hour = 0, minute = 0, second = 0, ms = 0) {
  const d = new Date(0)
  d.setUTCFullYear(year, month - 1, day)
  d.setUTCHours(hour, minute, second, ms)
  return d
}
function plusMonths(t, count) {
  const d = new Date(t), months = d.getUTCFullYear() * 12 + d.getUTCMonth() + count, year = Math.floor(months / 12), month = months - year * 12
  if (!(year >= 1 && year <= 9999)) inRange(NaN)
  const lastDay = utc(year, month + 2, 0).getUTCDate()
  return utc(year, month + 1, Math.min(d.getUTCDate(), lastDay), d.getUTCHours(), d.getUTCMinutes(), d.getUTCSeconds(), d.getUTCMilliseconds()).getTime()
}

// Minutes that the zone is ahead of UTC. In the browser, "local" is the clock of the visitor.
function zoneOf(zone, t, isLocal) {
  if (zone === "utc") return 0
  if (zone === "local") {
    if (!isLocal) return -Math.round(new Date(t).getTimezoneOffset())
    const d = new Date(t), here = new Date(0)
    here.setFullYear(d.getUTCFullYear(), d.getUTCMonth(), d.getUTCDate())
    here.setHours(d.getUTCHours(), d.getUTCMinutes(), d.getUTCSeconds())
    return -Math.round(here.getTimezoneOffset())
  }
  const [, sign, hours, minutes] = /^([+-])(\d\d):([0-5]\d)$/.exec(zone) ?? [], n = Number(hours) * 60 + Number(minutes)
  return n <= 840 ? (sign === "-" ? -n : n) : stop('A time zone is "utc", "local", or a difference such as "+05:00"')
}
const shifted = (t, zone) => new Date(inRange(t + zoneOf(zone, t, false) * 60000))
const back = (d, zone) => inRange(d.getTime() - zoneOf(zone, d.getTime(), true) * 60000)
export function timeOf(year, month, day, hour, minute, second, zone) {
  const d = utc(year, month, day, hour, minute, second)
  const ok = year >= 1 && year <= 9999 && d.getUTCFullYear() === year && d.getUTCMonth() === month - 1 && d.getUTCDate() === day && hour >= 0 && hour < 24 && minute >= 0 && minute < 60 && second >= 0 && second < 60
  return ok ? back(d, zone) : stop(`There is no such date: year ${year}, month ${month}, day ${day}, ${two(hour)}:${two(minute)}:${two(second)}`)
}
export const timeYear = (t, zone) => shifted(t, zone).getUTCFullYear()
export const timeMonth = (t, zone) => shifted(t, zone).getUTCMonth() + 1
export const timeDay = (t, zone) => shifted(t, zone).getUTCDate()
export const timeHour = (t, zone) => shifted(t, zone).getUTCHours()
export const timeMinute = (t, zone) => shifted(t, zone).getUTCMinutes()
export const timeSecond = (t, zone) => shifted(t, zone).getUTCSeconds()
export const timeWeekday = (t, zone) => shifted(t, zone).getUTCDay() || 7
export function startOfDay(t, zone) {
  const d = shifted(t, zone)
  d.setUTCHours(0, 0, 0, 0)
  return back(d, zone)
}
// Days, months and years move on the clock of the zone.
const onClock = (move) => (t, count, zone) => back(new Date(move(shifted(t, zone).getTime(), count)), zone)
export const addDays = onClock(steps(DAY)), addWeeks = (t, count, zone) => addDays(t, count * 7, zone)
export const addMonths = onClock(plusMonths), addYears = (t, count, zone) => addMonths(t, count * 12, zone)
export const today = (zone) => startOfDay(now(), zone), tomorrow = (zone) => addDays(today(zone), 1, zone), yesterday = (zone) => addDays(today(zone), -1, zone)
export const startOfWeek = (t, zone) => addDays(startOfDay(t, zone), 1 - timeWeekday(t, zone), zone)
export const startOfMonth = (t, zone) => back(utc(timeYear(t, zone), timeMonth(t, zone), 1), zone)
export const startOfYear = (t, zone) => back(utc(timeYear(t, zone), 1, 1), zone)
export function endOfDay(t, zone) {
  const d = shifted(t, zone)
  d.setUTCHours(23, 59, 59, 999)
  return back(d, zone)
}
export const endOfWeek = (t, zone) => endOfDay(addDays(startOfWeek(t, zone), 6, zone), zone)
export const endOfMonth = (t, zone) => back(utc(timeYear(t, zone), timeMonth(t, zone), daysInMonth(t, zone), 23, 59, 59, 999), zone)
export const endOfYear = (t, zone) => back(utc(timeYear(t, zone), 12, 31, 23, 59, 59, 999), zone)
export const timeMillisecond = (t, zone) => shifted(t, zone).getUTCMilliseconds()
export const timeQuarter = (t, zone) => Math.ceil(timeMonth(t, zone) / 3)
const lastDay = (year, month) => utc(year, month + 1, 0).getUTCDate()
export const daysInMonth = (t, zone) => lastDay(timeYear(t, zone), timeMonth(t, zone))
const dayNumber = (t, zone) => Math.floor(shifted(t, zone).getTime() / DAY)
export const dayOfYear = (t, zone) => dayNumber(t, zone) - utc(timeYear(t, zone), 1, 1).getTime() / DAY + 1
export function weekOfYear(t, zone) { // the week with the first Thursday is week 1
  const thursday = new Date((dayNumber(t, zone) + 4 - timeWeekday(t, zone)) * DAY)
  return Math.floor((thursday - utc(thursday.getUTCFullYear(), 1, 1)) / DAY / 7) + 1
}
export const isLeapYear = (t, zone) => lastDay(timeYear(t, zone), 2) === 29
export const isWeekend = (t, zone) => timeWeekday(t, zone) > 5
export const isSameDay = (t, other, zone) => dayNumber(t, zone) === dayNumber(other, zone)
export const isToday = (t, zone) => isSameDay(t, now(), zone)
export const isTomorrow = (t, zone) => dayNumber(t, zone) === dayNumber(now(), zone) + 1
export const isYesterday = (t, zone) => dayNumber(t, zone) === dayNumber(now(), zone) - 1
export const isPast = (t) => t < now(), isFuture = (t) => t > now()
export function monthsUntil(t, other, zone) {
  if (other < t) return -monthsUntil(other, t, zone) + 0
  const count = (timeYear(other, zone) - timeYear(t, zone)) * 12 + timeMonth(other, zone) - timeMonth(t, zone)
  return count > 0 && addMonths(t, count, zone) > other ? count - 1 : count
}
export const yearsUntil = (t, other, zone) => Math.trunc(monthsUntil(t, other, zone) / 12) + 0
export const dayNameText = (t, zone) => timeFormat(t, "EEEE", zone)
export const shortDayText = (t, zone) => timeFormat(t, "EEE", zone)
export const monthNameText = (t, zone) => timeFormat(t, "MMMM", zone)
export const shortMonthText = (t, zone) => timeFormat(t, "MMM", zone)
export const dateText = (t, zone) => timeFormat(t, "d MMM yyyy", zone)
export const clockText = (t, zone) => timeFormat(t, "HH:mm", zone)
export function timeAgo(t) {
  const from = now() - t, seconds = Math.trunc(Math.abs(from) / 1000)
  for (const [size, name] of [[31536000, "year"], [2592000, "month"], [86400, "day"], [3600, "hour"], [60, "minute"]]) {
    const n = Math.floor(seconds / size), words = `${n} ${name}${n === 1 ? "" : "s"}`
    if (n) return from < 0 ? "in " + words : words + " ago"
  }
  return "just now"
}
// start with { day: 1, hour: 9 }
export function timeWith(t, year, month, day, hour, minute, second, zone) {
  const d = shifted(t, zone), or = (given, now) => (given === Number.MAX_SAFE_INTEGER ? now : given)
  const y = or(year, d.getUTCFullYear()), m = or(month, d.getUTCMonth() + 1), most = m >= 1 && m <= 12 ? lastDay(y, m) : 31, ms = or(second, null) === null ? d.getUTCMilliseconds() : 0
  return timeOf(y, m, or(day, Math.min(d.getUTCDate(), most)), or(hour, d.getUTCHours()), or(minute, d.getUTCMinutes()), or(second, d.getUTCSeconds()), zone) + ms
}
const months = ["January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"]
const days = ["Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"]
export function timeFormat(t, pattern, zone) {
  const d = shifted(t, zone), hour = d.getUTCHours(), month = months[d.getUTCMonth()], day = days[d.getUTCDay()]
  const parts = {
    yyyy: () => two(d.getUTCFullYear(), 4), yy: () => two(d.getUTCFullYear() % 100), M: () => d.getUTCMonth() + 1, MM: () => two(d.getUTCMonth() + 1), MMM: () => month.slice(0, 3), MMMM: () => month,
    d: () => d.getUTCDate(), dd: () => two(d.getUTCDate()), EEE: () => day.slice(0, 3), EEEE: () => day, H: () => hour, HH: () => two(hour), h: () => hour % 12 || 12, hh: () => two(hour % 12 || 12),
    mm: () => two(d.getUTCMinutes()), ss: () => two(d.getUTCSeconds()), SSS: () => two(d.getUTCMilliseconds(), 3), a: () => (hour < 12 ? "AM" : "PM"),
  }
  const wrong = () => stop(`The date pattern \`${pattern}\` is not correct. Example: dd MMM yyyy, HH:mm`)
  return pattern.replace(/'([^']*)'|'|([a-z])\2*/gi, (all, quoted) => (quoted !== undefined ? quoted || "'" : Object.hasOwn(parts, all) ? parts[all]() : wrong()))
}

// ---------- Base64 and web addresses ----------

const strict = new TextDecoder("utf-8", { fatal: true, ignoreBOM: true })
export const base64Encode = (s) => btoa(Array.from(new TextEncoder().encode(s), (b) => String.fromCharCode(b)).join(""))
export function base64Decode(s) {
  const wrong = () => fail("This is not correct base64 of a text")
  const data = s.replace(/={1,2}$/, "")
  if (!/^[A-Za-z0-9+/_-]*$/.test(data) || data.length % 4 === 1 || (data !== s && s.length % 4)) wrong()
  const plain = data.replace(/-/g, "+").replace(/_/g, "/")
  let bytes
  try { bytes = atob(plain) } catch { wrong() }
  if (btoa(bytes).replace(/=+$/, "") !== plain) wrong() // bits that are left must be 0
  try { return strict.decode(Uint8Array.from(bytes, (c) => c.charCodeAt(0))) } catch { return wrong() }
}
export const urlEncode = (s) => encodeURIComponent(s.toWellFormed?.() ?? s).replace(/[!'()*]/g, (c) => "%" + c.charCodeAt(0).toString(16).toUpperCase())
export function urlDecode(s) {
  try { return decodeURIComponent(s) } catch { return fail("This is not a correct part of a web address") }
}
