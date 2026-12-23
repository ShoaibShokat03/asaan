# Dates and time

`time` is a type for one moment: a date with a clock time. You can use it in classes, in [tables](database.md) and as an input of a page.

## Make one

```js
let start = time.of(2026, 1, 31, hour: 9, minute: 5)
print(start)
let day = try time.parse("2026-12-31")
print(day.year())
let other = try time.parse("31/12/2026", "dd/MM/yyyy")
print(day == other)
```

```output
2026-01-31T09:05:00.000Z
2026
true
```

`time.now()` is this moment. `time.parse` can fail, for example for 31 February, so it needs [`try` or `catch`](errors.md).

## Show one

```js
let start = time.of(2026, 1, 31, hour: 9, minute: 5)
print(start.format("dd MMM yyyy, HH:mm"))
print(start.format("d/M/yy"))
print(start.format("h:mm a", zone: "+05:00"))
```

```output
31 Jan 2026, 09:05
31/1/26
2:05 PM
```

| Pattern | |
|---|---|
| `yyyy` | 2026 |
| `M`, `MM`, `MMM`, `MMMM` | 1, 01, Jan, January |
| `d`, `dd` | 5, 05 |
| `EEE`, `EEEE` | Sat, Saturday |
| `H`, `HH` | the hour from 0 to 23 |
| `h`, `hh` with `a` | the hour from 1 to 12, with AM or PM |
| `mm`, `ss`, `SSS` | minutes, seconds, thousandths |

Put other words between `'`: `"d MMMM 'at' HH:mm"`.

## Calculate

```js
let start = time.of(2026, 1, 31)
let end = start.addDays(7)
print(start.daysUntil(end))
print(start < end)
print(start.addMonths(1).format("dd MMM"))
```

```output
7
true
28 Feb
```

There are `addSeconds`, `addMinutes`, `addHours`, `addDays`, `addMonths` and `addYears`. A minus number goes back. There are also `secondsUntil`, `minutesUntil`,
`hoursUntil` and `daysUntil`. You cannot write `start + 7`, because nobody could see if you mean days or hours.

The parts are `year()`, `month()`, `day()`, `hour()`, `minute()`, `second()` and `weekday()`. Monday is 1. `startOfDay()` gives midnight.

## Which clock?

It is 9 o'clock in London when it is 2 in the afternoon in Lahore. Asaan saves the moment, and uses **UTC** when you say nothing. UTC is the clock that computers
use everywhere. For another clock, give a `zone`:

| | |
|---|---|
| nothing | UTC |
| `zone: "+05:00"` | five hours later than UTC, as in Pakistan |
| `zone: "local"` | the clock of the computer that runs the program. On a website that is the **server**, not the visitor |

```text
let opens = time.of(2026, 1, 31, hour: 9, zone: "+05:00")
```

A name such as `"Europe/London"` does not work. So in a country with summer time, you must choose the right number yourself.

## In a table

```text
class Order {
  id: int
  createdAt: time
}
table orders of Order {
  id: auto
  createdAt: now
}
```

`now` fills in the moment when the row is saved.
