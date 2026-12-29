# Ready functions

These are part of the language. You do not import them. If you write a name from another language, such as `strlen` or `push`, the error tells you the
name in Asaan.

They work on the server. Most of them also work in the parts of a page that change in the browser. `log`, `random`, `hash` and others that need the server
give an error there. See [Live screens](live-screens.md#what-goes-to-the-browser).

## Text

More about text is on the page [Text](text.md).

```js
let name = "  Ali Khan "
print(name.trim())
print("lahore".capitalize())
print("hello".slice(1, 3))
print("hello".slice(-3))
print("7".padStart(3, "0"))
print("ab".repeat(3))
print("one\ntwo".lines())
print("Crème Brûlée, 2 kg".slug())
```

```output
Ali Khan
Lahore
el
llo
007
ababab
["one", "two"]
creme-brulee-2-kg
```

| | |
|---|---|
| `trim`, `trimStart`, `trimEnd` | without spaces at the ends |
| `upper`, `lower`, `capitalize` | big and small letters |
| `slice(1, 3)` | the part from position 1 up to, but not with, position 3. The first letter is 0 |
| `slice(-3)` | the last three letters |
| `indexOf("l")` | the position, or `null` when it is not there |
| `padStart(3, "0")`, `padEnd(3)` | makes a text longer |
| `slug()` | a text for an address, such as `red-shoes` |
| `toInt()`, `toFloat()`, `toDecimal()` | the number, or `null` when the text is no number |
| `isEmail()`, `isUrl()` | `true` or `false`. It only looks at the form. The address may not exist |

```js
print("42".toInt() ?? 0)
print("abc".toInt() ?? 0)
print("ali@example.com".isEmail())
print("hello".indexOf("z") ?? -1)
```

```output
42
0
true
-1
```

### Short words for text

```js
let name = "Ali Khan"
print(name.isEmpty())
print(name.first())
print(name.last())
print(name.words())
print("12.5".isNumber())
print("wrong".toTime() == null)
```

```output
false
A
n
["Ali", "Khan"]
true
true
```

`words()` gives no empty words. `toTime()` gives a time from text such as `2026-12-31`, or `null`. **This needs the next version of Asaan, after 0.9.2.** Until then, use `text == ""`, `text.slice(0, 1)` and `text.split(" ")`.

### Patterns

A pattern describes how a text looks. In other languages it is called a regular expression.

```js
print("AB-123".matches("[A-Z]+-\\d+"))
print("a1 b22".findAll("[a-z]\\d+"))
print("call 0300-123".replacePattern("\\d", "*"))
```

```output
true
["a1", "b22"]
call ****-***
```

- `matches` looks at the **whole** text.
- Write `\` two times in a normal text, and `{` as `\{`: `"\\d\{4}"` means four digits.
- You can use `.`, `[a-z]`, `[^a-z]`, `\d`, `\w`, `\s` and their big letters, `^`, `$`, `( )`, `|`, `*`, `+`, `?` and `{2,5}`.

## Numbers

```js
let price: decimal = 1234.5
print(1234567.format())
print(price.money("$"))
print(price.money("Rs ", decimals: 0))
print(price.toFixed(2))
print(0.256.percent(1))
```

```output
1,234,567
$1,234.50
Rs 1,235
1234.50
25.6%
```

These give **text** to show. Do not calculate with them.

```js
print(math.round(2.5))
print(math.floor(1.7))
print(math.ceil(1.2))
print(math.max(3, 2))
print(math.pow(2, 10))
print(math.abs(-5))
```

```output
3
1
2
3
1024
5
```

There are also `math.min` and `math.sqrt`. `math.round(price, 2)` keeps two digits after the point. A half goes away from zero: 2.5 becomes 3, and -2.5 becomes
-3.

### Short names: `round`, `abs`, `min` and `max`

```js
print(round(2.456, 2))
print(abs(-4))
print(min(3, 9))
print(max(3, 9))
```

```output
2.46
4
3
9
```

They are the same as `math.round` and the others. Your own function with such a name goes first. **This needs the next version of Asaan, after 0.9.2.** Until then, use `math.round`.

## Lists

More about lists is on the page [Lists](lists.md).

```js
class Product {
  name: string
  kind: string
  price: int
}
let products = [Product("Tea", "food", 40), Product("Pen", "office", 20), Product("Rice", "food", 300)]

print(products.first()?.name ?? "none")
print(products.find((p) => p.price > 100)?.name ?? "none")
print(products.any((p) => p.price > 1000))
print(products.count((p) => p.kind == "food"))
print(products.sum((p) => p.price))
print(products.sort((p) => p.price, descending: true).map((p) => p.name))
for kind, group in products.groupBy((p) => p.kind) { print("{kind}: {group.length}") }
```

```output
Tea
Rice
false
2
360
["Rice", "Tea", "Pen"]
food: 2
office: 1
```

| Gives a new value | |
|---|---|
| `first()`, `last()` | one item, or `null` for an empty list |
| `find(...)`, `findIndex(...)` | the first item that fits, or its position. `null` when there is none |
| `any(...)`, `all(...)`, `count(...)` | does one fit, do all fit, how many fit |
| `sort()`, `sort(descending: true)`, `reverse()` | another order |
| `slice(0, 10)` | the first ten |
| `indexOf(item)` | the position, or `null` |
| `unique()` | without the same item two times |
| `groupBy(...)` | a map with a list for each group |
| `sum()`, `min()`, `max()` | for numbers. With a function, for objects: `max((p) => p.price)` gives the object |
| `flat()` | one list from a list of lists |

| Changes the list, so it must be a `var` | |
|---|---|
| `add(item)`, `addAll(more)` | at the end |
| `insert(0, item)` | at a position |
| `remove(0)` | removes the item at a position |

### `isEmpty`, `average` and `random`

```js
let marks = [70, 80, 95]
print(marks.isEmpty())
print(round(marks.average() ?? 0.0, 1))
let lucky = marks.random()
print(lucky != null)
```

```output
false
81.7
true
```

An empty list has no average and no random item, so both can be `null`. `products.average((p) => p.price)` works like `sum`. `isEmpty()` is also for maps and sets. **This needs the next version of Asaan, after 0.9.2.** Until then, use `length == 0`, `sum()` and `random.pick(list)`.

## Maps

`values()` gives a list of the values. `a.merge(b)` gives a new map with both. When both have the same key, `b` wins. The rest is on the page
[Maps](maps.md).

## Random

| | |
|---|---|
| `random.int(1, 6)` | a whole number from 1 to 6 |
| `random.float()` | from 0 up to 1 |
| `random.text(20)` | letters and digits, good for a secret link |
| `random.uuid()` | an id that nobody else has |
| `random.pick(list)` | one item, or `null` for an empty list |
| `random.shuffle(list)` | a new list in another order |

Nobody can guess the next one, so they are also good for secrets.

## Codes and hashes

| | |
|---|---|
| `url.encode("a b&c")` | `a%20b%26c`, for one part of an address. `try url.decode(text)` turns it back |
| `base64.encode(text)` | and `try base64.decode(text)` |
| `hash.sha256(text)` | a short text that belongs to a long one |
| `hash.hmac(text, key)` | the same with a key, for messages between servers |
| `hash.sha256Bytes(data)`, `hash.hmacBytes(data, key)` | the same for [`bytes`](bytes.md). From the next version, after 0.9.2 |
| `hash.signRsa(data, key)` | signs with a private key in PEM (RS256). From the next version, after 0.9.2 |
| `hash.same(a, b)` | compares two secrets safely |

Do not use `hash.sha256` for passwords. It is too fast, so a thief can try many. Use [`auth.hash`](logins.md).

## CSV

CSV is a simple file for tables. Excel can open it.

```js
let rows = try csv.read("name,age\nAli,30")
print(rows)
print(csv.write([["name", "note"], ["Ali", "a, b"]]))
```

```output
[["name", "age"], ["Ali", "30"]]
name,note
Ali,"a, b"
```

In some countries Excel uses `;`. Then write `csv.read(text, separator: ";")`. To send a list to a visitor as a file, see
[`sendCsv`](server.md#other-answers). For real Excel files, see [ZIP, Excel and Word files](zip-and-excel.md).

## Log

A log is for you, not for the visitor. It says what happened in your program:

```js check
log.info("Order saved", order: 15, total: 99.5)
log.warn("Slow page", milliseconds: 1500)
log.error("The other server did not answer")
```

Each call writes one line of JSON. Fields with a name such as `password`, `token`, `secret` or `cookie` show `[hidden]`.

## Dates

`time.year`, `time.dayName`, `start.addDays(7)` and many others have [their own page](time.md).
