// Prints what library.js gives, for the same values as same.an.
import * as an from "../../runtime/browser.js"
import * as lib from "../../runtime/library.js"
const { show } = an, dec = (s) => an.parseDec(s), or = (work) => { try { return work() } catch (e) { an.caught(e); return "wrong" } }
const out = [], print = (x) => out.push(show(x)), t2 = (t) => lib.timeText(t)

const texts = ["", "hello", "  Ünï  cödé \u{a0}", "سلام دنیا، یہ ہے", "a😀b\r\nc\n\nd\r", "Crème Brûlée, 2 kg! ÆŒß þ", "Don't -- stop\u{2014}now 🚀", " 42 ", "-1.50", "1e5", "a@b.co", "x..y@b.co", "https://a.com:80/x?y#z", "http://a.com:0", "aGVsbG8=", "aGVsbG9=", "2LPZhNin2YU", "%C3%A9%20", "%zz", "/w==", "a+b!'()*"]
for (const s of texts) {
  print([lib.trimStart(s), lib.trimEnd(s), lib.capitalize(s), lib.slug(s), lib.textSlice(s, 1, 4), lib.textSlice(s, -3, null), lib.textSlice(s, 2, -1), lib.padStart(s, 7, "ab"), lib.padEnd(s, 6, " "), lib.repeat(s, 2)])
  print([lib.textIndex(s, "l", 0), lib.textIndex(s, "l", 3), lib.textIndex(s, "b", 0), lib.textIndex(s, "", 0), lib.textIndex(s, "", 100), lib.toInt(s)])
  print(`${show(lib.lines(s))} ${lib.toFloat(s) ?? 0} ${show(lib.toDecimal(s) ?? 0n)} ${lib.isEmail(s)} ${lib.isUrl(s)}`)
  print([lib.base64Encode(s), or(() => lib.base64Decode(s)), lib.urlEncode(s), or(() => lib.urlDecode(s))])
}
for (const s of texts) print(`${show([lib.firstLetter(s), lib.lastLetter(s)])} ${show(lib.words(s))} ${lib.isEmpty(s)} ${lib.isNumber(s)}`)
for (const x of [0, 0.5, 1.5, -2.5, 1.005, -0.001, 1234567.891, 999.995, 0.000001234, 123456789012345680, 1, 1e24]) {
  for (let n = 0; n <= 4; n++) print([lib.formatFloat(x, n), lib.fixedFloat(x, n), lib.percentFloat(x, n), lib.moneyFloat(x, "Rs ", n), show(lib.round(x, n, "float"))])
  print([lib.floor(x, "float"), lib.ceil(x, "float"), lib.abs(x, "float"), lib.min(x, 1), lib.max(x, 1), lib.pow(x, 2, "float"), lib.sqrt(lib.abs(x, "float"))])
}
const decimals = ["0", "0.5", "-2.5", "1.005", "1234567.891", "-0.000000000001", "99999999999999.999999999999"].map(dec), one = dec("1")
for (const x of decimals) {
  for (let n = 0; n <= 13; n++) print([lib.formatDec(x, n), lib.fixedDec(x, n), lib.percentDec(x, n), lib.moneyDec(x, "$", n), show(lib.round(x, n, "dec"))])
  print([lib.floor(x, "dec"), lib.ceil(x, "dec"), lib.abs(x, "dec"), lib.min(x, one), lib.max(x, one), lib.pow(x, one, "dec"), lib.pow(x, 0n, "dec")])
}
const rate = dec("1.05")
print([lib.pow(rate, dec("10"), "dec"), lib.pow(rate, dec("-3"), "dec"), lib.pow(rate, dec("100"), "dec")])
for (const x of [0, 7, -12, 1234567, 9007199254740991]) print([lib.formatInt(x, 0), lib.formatInt(x, 2), lib.moneyInt(x, "$", 2), lib.fixedInt(x, 1), `${lib.round(x, 0, "int")} ${lib.abs(x, "int")} ${lib.pow(x, 1, "int")} ${lib.max(x, 5)}`])
print([[2, 52], [-1, 7], [-3, 3], [0, 0], [0, 5]].map(([a, b]) => lib.pow(a, b, "int")))

const numbers = [5, 3, 9, 3, -1], words = ["b", "é", "a", "😀", "\u{ffff}", "ab", "a"]
print([lib.first(numbers), lib.last(numbers), lib.find(numbers, (n) => n > 5), lib.find(numbers, (n) => n > 50), lib.findIndex(numbers, (n) => n === 3), lib.listIndex(numbers, 9), lib.listIndex(numbers, 8), lib.least(numbers, null), lib.most(numbers, null), lib.least(numbers, (n) => -n)])
print(`${lib.any(numbers, (n) => n < 0)} ${lib.all(numbers, (n) => n < 0)} ${lib.count(numbers, (n) => n === 3)} ${lib.sum(numbers, null, "int")} ${lib.sum(numbers, () => 0.5, "float")} ${show(lib.sum(decimals, null, "dec"))}`)
print([lib.sort(numbers, null, false), lib.sort(numbers, null, true), lib.sort(numbers, (n) => n % 3, false), lib.sort(numbers, (n) => n % 3, true), lib.reverse(numbers), lib.listSlice(numbers, 1, 3), lib.listSlice(numbers, -2, null), lib.listSlice(numbers, 3, 1), lib.unique(numbers, null), lib.unique(numbers, (n) => n % 2)])
print([lib.sort(words, null, false), lib.sort(words, null, true), lib.unique(words, null), lib.reverse(words)])
print(lib.unique([[1, 2], [2, 1], [1, 2]], null))
print(lib.flat([[1], [], [2, 3]]))
print(lib.groupBy(numbers, (n) => n % 2))
print(`${lib.average(numbers, null, "float")} ${lib.average(numbers, () => 0.5, "float")} ${show(lib.average(decimals, null, "dec"))} ${lib.isEmpty(numbers)}`)
print(lib.addAll(lib.insert(lib.insert(["a"], 0, "x"), 2, "y"), ["1", "2"]))
const map = new Map([["a", 1], ["b", 2]])
print(`${show(lib.values(map))} ${show(lib.merge(map, new Map([["b", 3], ["c", 4]])))} ${show(map)}`)

const u = "utc", at = (y, mo, d, h = 0, mi = 0, s = 0, z = u) => lib.timeOf(y, mo, d, h, mi, s, z)
const times = [at(2026, 1, 31, 9, 5, 7), at(1, 1, 1), at(9997, 12, 31, 23, 59, 59), at(1969, 12, 31, 12), at(2024, 2, 29), at(50, 6, 1)]
for (const t of times) {
  print([t, lib.addDays(t, 30, u), lib.addHours(t, 5), lib.addMinutes(t, 61), lib.addSeconds(t, 3601), lib.addMonths(t, 1, u), lib.addMonths(t, 13, u), lib.addYears(t, 1, u)].map(t2).join(" "))
  print([lib.timeMs(t), lib.daysUntil(t, times[0]), lib.hoursUntil(t, times[0]), lib.minutesUntil(t, times[0]), lib.secondsUntil(t, times[0])])
  print([lib.timeYear(t, u), lib.timeMonth(t, u), lib.timeDay(t, u), lib.timeHour(t, "+05:30"), lib.timeMinute(t, "+05:30"), lib.timeSecond(t, u), lib.timeWeekday(t, u), lib.timeWeekday(t, "+14:00")])
  print(`${t2(lib.startOfDay(t, u))} ${t2(lib.startOfDay(lib.addDays(t, 2, u), "+05:00"))} ${lib.timeFormat(t, "yyyy yy/M/d MM dd MMM MMMM EEE EEEE H HH h hh:mm:ss.SSS a 'at' ''", u)}`)
}
const no = Number.MAX_SAFE_INTEGER, all = (list) => list.map(t2).join(" ")
for (const t of [...times, at(2021, 1, 3), at(2020, 12, 31, 22), at(2024, 12, 30), at(2027, 1, 1), at(2000, 3, 1), 1769850307123]) {
  for (const z of ["utc", "+05:00", "-09:30"]) {
    if (lib.timeYear(t, u) === 1 || lib.timeYear(t, u) > 9000) continue
    print([lib.timeYear, lib.timeMonth, lib.timeDay, lib.timeWeekday, lib.dayOfYear, lib.weekOfYear, lib.daysInMonth, lib.timeQuarter, lib.timeMillisecond].map((f) => f(t, z)))
    print([lib.dayNameText, lib.shortDayText, lib.monthNameText, lib.shortMonthText, lib.dateText, lib.clockText, lib.isLeapYear, lib.isWeekend].map((f) => f(t, z)).join(" ") + " " + lib.isSameDay(t, lib.addHours(t, 6), z))
    print(all([lib.startOfWeek, lib.startOfMonth, lib.startOfYear, lib.endOfDay, lib.endOfWeek, lib.endOfMonth, lib.endOfYear].map((f) => f(t, z))))
    print(all([lib.addDays(t, -40, z), lib.addWeeks(t, 3, z), lib.addMonths(t, 1, z), lib.addMonths(t, -13, z), lib.addYears(t, 2, z)]))
    print([lib.monthsUntil(t, times[0], z), lib.yearsUntil(t, times[0], z), lib.monthsUntil(times[4], t, z), lib.monthsUntil(t, lib.addMonths(t, 1, z), z)])
    print(all([lib.timeWith(t, 2023, no, no, no, no, no, z), lib.timeWith(t, no, 2, no, no, no, no, z), lib.timeWith(t, no, no, 1, 0, no, no, z), lib.timeWith(t, no, no, no, no, 7, 8, z)]))
  }
}
print([lib.isToday(lib.today(u), u), lib.isTomorrow(lib.tomorrow(u), u), lib.isYesterday(lib.yesterday(u), u), lib.isPast(lib.yesterday(u)), lib.isFuture(lib.tomorrow(u)), lib.timeHour(lib.today(u), u)].join(" "))
for (const n of [0, 59, 61, 7300, 90000, 5000000, 90000000]) print(lib.timeAgo(lib.addSeconds(lib.now(), -n)) + " " + lib.timeAgo(lib.addSeconds(lib.now(), n + 5)))
print(t2(at(2026, 7, 1, 10, 0, 0, "-03:30")))
print(t2(lib.timeFromMs(-1)))
process.stdout.write(out.join("\n") + "\n")
