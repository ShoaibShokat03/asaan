# Ready functions

You do not import these. They are part of the language. A wrong name, such as `strlen` or `push`, gives an
error that tells you the right one.

## Text

```
let name = "  Ali Khan "
name.trim()                      // "Ali Khan". Also: trimStart, trimEnd
"hello".length                   // 5. Counts characters, also in Urdu
"hello".upper()                  // also: lower, capitalize
"a,b".split(",")                 // ["a", "b"]
"hello".contains("ell")          // true. Also: startsWith, endsWith
"hello".replace("l", "L")        // "heLLo": all of them
"hello".indexOf("l")             // 2, or null when it is not there. indexOf("l", 3) starts at 3
"hello".slice(1, 3)              // "el". slice(-3) is the last three: "llo"
"7".padStart(3, "0")             // "007". Also: padEnd
"ab".repeat(3)                   // "ababab"
"one\ntwo".lines()               // ["one", "two"]
"Crème Brûlée, 2 kg".slug()      // "creme-brulee-2-kg". Urdu letters stay
"42".toInt() ?? 0                // 42. Gives null when it is no number. Also: toFloat, toDecimal
"a@b.com".isEmail()              // true. Also: isUrl (only http and https)
```

There is no `reverse` for text: it would break letters made of several characters.

### Patterns

```
"AB-123".matches("[A-Z]+-\\d+")          // true. The whole text must match
"a1 b22".findAll("[a-z]\\d+")            // ["a1", "b22"]
"call 0300-123".replacePattern("\\d", "*")  // "call ****-***"
"2026-12".matches("\\d\{4}-\\d\{2}")     // in a text, write { as \{
```

A pattern can have: `.` `[a-z]` `[^a-z]` `\d \w \s \D \W \S` `^ $` `( )` `|` `* + ?` `{3} {2,5} {2,}`. A strange
pattern or a long text cannot make it hang. The new text of `replacePattern` is used as it is.

## Numbers

```
1234567.format()                 // "1,234,567"
1234567.891.format(2)            // "1,234,567.89". 2 decimals when you do not say it
price.money("$")                 // "$1,234.50". money("Rs ", decimals: 0) gives "Rs 1,235"
1.5.toFixed(2)                   // "1.50", without commas
0.256.percent()                  // "26%". percent(1) gives "25.6%"

math.round(2.5)                  // 3
math.round(1.005, 2)             // 1.01
math.floor(1.7)                  // 1. Also: ceil, abs
math.min(3, 2)                   // 2. Also: max
math.pow(2, 10)                  // 1024
math.sqrt(16)                    // 4
```

An exact half is rounded away from zero: 2.5 is 3, and -2.5 is -3. The type stays the same: rounding a
`decimal` gives a `decimal`. A result that is too big stops with an error. It never becomes a wrong number.

## Lists

```
list.first()                     // null when the list is empty. Also: last
list.find((p) => p.price > 50)   // the first one, or null. findIndex gives its position
list.any((n) => n < 0)           // also: all, count
list.sort()                      // a new list. sort(descending: true) starts with the biggest
list.sort((p) => p.price)        // by price. Equal ones keep their order
list.sort((p) => p.price, descending: true)
list.reverse()
list.slice(0, 10)                // the first ten. slice(-3) is the last three
list[1..3]                       // positions 1, 2 and 3
[...list, ...more]               // a new list with both
list.indexOf(item)               // or null
list.unique()                    // or unique((p) => p.kind): the first of each kind
list.groupBy((p) => p.kind)      // a map: {"food": [...], "office": [...]}
list.sum((p) => p.price)         // sum() for a list of numbers. An empty list gives 0
list.min()                       // or null. max((p) => p.price) gives the item with the highest price
[[1, 2], [3]].flat()             // [1, 2, 3]
```

These change the list, so it must be a `var`:

```
list.add(item)
list.insert(0, item)
list.addAll(more)
list.remove(0)
```

Also: `length`, `get`, `map`, `filter`, `contains`, `join`.

## Sets

A set keeps each value once, and finds a value fast.

```js
var tags = Set(["new", "sale", "new"])
tags.add("hot")
print(tags.length)
print(tags.has("sale"))
for tag in tags { print(tag) }
```

Its type is `Set<string>`. An empty one needs the type: `var seen: Set<int> = Set([])`.

## Maps

`length`, `get`, `set`, `has`, `remove`, `keys`, and:

```
ages.values()                    // [30, 25]
ages.merge(others)               // a new map. When both have a key, the value of `others` is used
```

## Time

`time` is a type, also for class fields, tables and inputs of a page. It is one moment, the same everywhere.
Printed it looks like `2026-01-31T09:05:00.000Z`.

```
let now = time.now               // also: time.today, time.tomorrow, time.yesterday
let start = time.of(2026, 1, 31, hour: 9, minute: 5)
let day = try time.parse("2026-12-31")
let other = try time.parse("31/12/2026", "dd/MM/yyyy")

start.addDays(7)                 // also: addSeconds, addMinutes, addHours, addMonths, addYears
start.addMonths(1)               // 28 February, because there is no 31 February
start.daysUntil(end)             // also: secondsUntil, minutesUntil, hoursUntil. Below 0 when `end` is before
start < end                      // times can be compared and sorted
start.year                       // also: month, day, hour, minute, second, dayName, monthName, date, clock and more
start.year(2027)                 // sets it, and gives a new time. Also: month, day, hour, minute, second, date, clock
start.startOfDay
start.toMilliseconds()           // and time.fromMilliseconds(n)
start.format("dd MMM yyyy, HH:mm")   // "31 Jan 2026, 09:05"
```

All parts are in docs/guide/time.md. Everything is UTC when you say nothing (a phone app: the clock of the phone). `app.zone("+05:00")` chooses once. Give a zone for another clock: `"local"` (the computer that runs the
program, so on a website the server), or a difference such as `"+05:00"`:

```
start.format("h:mm a", zone: "+05:00")       // "2:05 PM"
time.of(2026, 1, 31, zone: "local")
```

Patterns: `yyyy`, `M MM MMM MMMM`, `d dd`, `EEE EEEE` (weekday), `H HH`, `h hh` with `a` (AM/PM), `mm`, `ss`,
`SSS`. Put other words between `'`.

## Random, hashes and codes

```
random.int(1, 6)                 // 1 to 6
random.float()                   // 0 up to 1
random.text(20)                  // letters and digits, good for a secret link
random.uuid()
random.pick(list)                // null when the list is empty
random.shuffle(list)             // a new list

hash.sha256(text)
hash.hmac(text, key)
hash.same(a, b)                  // compares two secrets safely

base64.encode(text)              // and: try base64.decode(text)
url.encode("a b&c")              // "a%20b%26c", for one part of an address. And: try url.decode(text)
```

All random numbers are safe for secrets. Do not use `hash.sha256` to save passwords: it is too fast for that.

## CSV

```
let rows = try csv.read("name,age\nAli,30")     // [["name", "age"], ["Ali", "30"]]
csv.write([["name", "note"], ["Ali", "a, b"]])   // puts quotes where they are needed
csv.read(text, separator: ";")
```

`csv.write` puts a `'` before a value that a table program would run as a formula, such as `=1+1`.

## ZIP, Excel and Word

```
let small = text.compress()                      // bytes, as in .gz files. And: try small.expand(max: "50 mb")
try await zip.make("all.zip", ["photos", "a.txt"])
try await zip.list("all.zip")                    // ["photos/cat.jpg", "a.txt"]
try await zip.read("all.zip", "a.txt")           // bytes
try await zip.open("all.zip", to: "copy", max: "500 mb", maxFiles: 10000)
try await excel.read<Product>("a.xlsx", sheet: "Prices")   // or excel.from<Product>(bytes)
try await excel.rows("a.xlsx")                   // [["Name"], ["Pen"]]. And excel.sheets(path)
try await excel.write("a.xlsx", products)        // more sheets: products: products, orders: orders. Or excel.toBytes(products)
try await word.read("letter.docx")
try await word.fill("letter.docx", {"name": "Ali"}, to: "ali.docx")
```

`try await pdf.read("bill.pdf")` and `pdf.from(bytes)` give the text of a PDF file: a list with one text for each page, a tab between columns.

No file comes outside the folder of `to`. Sizes are counted while the data is opened, so a small file cannot fill the memory.

## Log

```
log.info("Order saved", order: 15, total: 99.5)
log.warn("Slow page", milliseconds: 1500)
log.error("Mail was not sent")
```

It writes one line of JSON to the error output. A field with a name such as `password`, `token`, `secret` or
`cookie` shows `[hidden]`, never its value.

## In live screens

Most ready functions also work in `state`, events and other code that runs in the browser. `log`, `random` and `hash` and others that
need the server give an error there. In a `let` of a page, `time.now` is the time of the server when the page was made.

Joined, but not tested yet: a page with a `state` list that uses `sort`, `insert`, `sum`, `format` and a `time`, compared with the server.
