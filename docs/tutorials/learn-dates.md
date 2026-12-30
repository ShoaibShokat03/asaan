# Dates: when was it, and is it late?

When was it paid? How old is the person? Is the bill late? For this there is the type `time`.

## Make a date

```js
let start = time.of(2026, 3, 14)
print(start.date)
print(start.dayName)
print("{start.year} {start.month} {start.day}")

let meeting = time.of(2026, 3, 14, hour: 15, minute: 30)
print(meeting.clock)
```

```output
14 Mar 2026
Saturday
2026 3 14
15:30
```

`time.now` is this moment, and `time.today` is today at midnight. In these examples we use fixed dates, so that you see the same as the page.

## Show it as you like

```js
let day = time.of(2026, 3, 5, hour: 15, minute: 30)
print(day.format("dd/MM/yyyy"))
print(day.format("EEEE, d MMMM yyyy"))
print(day.format("h:mm a"))
```

```output
05/03/2026
Thursday, 5 March 2026
3:30 PM
```

## Read a date from text

```js
let day = try time.parse("25/12/2026", "dd/MM/yyyy")
print(day.date)
let wrong = time.parse("31/02/2026", "dd/MM/yyyy") catch err {
  print(err.message)
  return
}
print(wrong.date)
```

```output
25 Dec 2026
"31/02/2026" is not a date in this pattern
```

There is no 31 February, and Asaan knows it.

## Calculate

```js
let order = time.of(2026, 1, 28)
print(order.addDays(7).date)
print(order.addMonths(1).date)

let birthday = time.of(1995, 8, 20)
let today = time.of(2026, 3, 14)
print("{birthday.yearsUntil(today)} years old")
print("{today.daysUntil(time.of(2026, 3, 20))} days until Friday")
print(order < today)
```

```output
4 Feb 2026
28 Feb 2026
30 years old
6 days until Friday
true
```

Do not calculate with 30 days for a month. `addMonths` knows how long each month is.

## Real example: which books are late?

A library lends a book for 14 days. After that, each day costs 20, but never more than 500:

```js
class Loan {
  book: string
  reader: string
  taken: time
}

const days = 14
const perDay = 20
const most = 500

fn check(loan: Loan, today: time) {
  let due = loan.taken.addDays(days)
  let late = due.daysUntil(today)
  let text = if late > 0 {
    "{late} days late, pay {math.min(late * perDay, most)}"
  } else if late == 0 {
    "must come back today"
  } else {
    "{-late} days left"
  }
  print("{loan.book.padEnd(14)} {loan.reader.padEnd(6)} {due.format("EEE dd MMM")}  {text}")
}

let today = time.of(2026, 3, 14)
let loans = [
  Loan("Raja Gidh", "Ali", time.of(2026, 3, 10)),
  Loan("Udaas Naslain", "Sara", time.of(2026, 2, 28)),
  Loan("Aangan", "Zain", time.of(2026, 2, 20)),
  Loan("Basti", "Hina", time.of(2025, 12, 1)),
]
for loan in loans.sort((loan) => loan.taken.daysUntil(today), descending: true) { check(loan, today) }
```

```output
Basti          Hina   Mon 15 Dec  89 days late, pay 500
Aangan         Zain   Fri 06 Mar  8 days late, pay 160
Udaas Naslain  Sara   Sat 14 Mar  must come back today
Raja Gidh      Ali    Tue 24 Mar  10 days left
```

`check` gets `today` as an input. So you can test it with any day. In the real program you call it with `time.today`.

## Common mistakes

| You wrote | Write this |
|---|---|
| a date as text, such as `"14-3-2026"` | a `time`. Text cannot be compared or calculated |
| `day.addDays(1)` alone on a line | `let next = day.addDays(1)`. It gives a new time |
| `time.now()` | `time.now` |

## Try it yourself

On which day of the week was Pakistan born, 14 August 1947? One answer:

```js
print(time.of(1947, 8, 14).dayName)
```

```output
Thursday
```

**Next:** [Functions as values](learn-short-functions.md). More about this: [Dates and time](../guide/time.md)
