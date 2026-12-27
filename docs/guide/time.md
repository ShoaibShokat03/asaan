# Dates and time

`time` is a type for one moment: a date with a clock time. You can use it in classes, in [tables](database.md) and as an input of a page.

## Now and today

```js check
print(time.now)
print(time.year)
print(time.monthName)
print(time.dayName)
print(time.clock)
```

This prints this moment, and then for example `2026`, `December`, `Sunday` and `14:05`. `time.year` is short for `time.now.year`.

| | |
|---|---|
| `time.now` | this moment |
| `time.today` | today at midnight |
| `time.tomorrow`, `time.yesterday` | the day after and the day before, at midnight |

## Make one

```js
let start = time.of(2026, 1, 31, hour: 9, minute: 5)
print(start)
let day = try time.parse("2026-12-31")
print(day.year)
let other = try time.parse("31/12/2026", "dd/MM/yyyy")
print(day == other)
```

```output
2026-01-31T09:05:00.000Z
2026
true
```

`time.parse` can fail, for example for 31 February, so it needs [`try` or `catch`](errors.md).

## Get a part

Write the name of the part. It needs no brackets:

```js
let start = time.of(2026, 1, 31, hour: 9, minute: 5)
print(start.year)
print(start.month)
print(start.monthName)
print(start.day)
print(start.dayName)
print(start.daysInMonth)
```

```output
2026
1
January
31
Saturday
31
```

| Part | For 31 January 2026, 09:05 |
|---|---|
| `year`, `month`, `day` | 2026, 1, 31 |
| `hour`, `minute`, `second`, `millisecond` | 9, 5, 0, 0 |
| `dayName`, `shortDay` | Saturday, Sat |
| `monthName`, `shortMonth` | January, Jan |
| `date`, `clock` | 31 Jan 2026, 09:05 |
| `weekday` | 6. Monday is 1 and Sunday is 7 |
| `dayOfYear` | 31 |
| `weekOfYear` | 5. The week with the first Thursday of the year is week 1 |
| `daysInMonth` | 31 |
| `quarter` | 1 |

All of them also work on `time` for this moment, such as `time.weekOfYear`.

## Set a part

Put the new number in brackets:

```js
let start = time.of(2026, 1, 31, hour: 9, minute: 5)
print(start.year(2027))
print(start.day(1).hour(20))
print(start.date(2026, 12, 25))
print(start.clock(18, 30))
```

```output
2027-01-31T09:05:00.000Z
2026-01-01T20:05:00.000Z
2026-12-25T09:05:00.000Z
2026-01-31T18:30:00.000Z
```

You can set `year`, `month`, `day`, `hour`, `minute`, `second`, `date(year, month, day)` and `clock(hour, minute, second)`. In `clock`, only the hour is needed.

It gives a new time, and the old one stays as it is. So save it:

```js
var start = time.of(2026, 1, 31)
start = start.month(2)
print(start.date)
```

```output
28 Feb 2026
```

There is no 31 February, so `month` and `year` take the last day of that month. But `start.day(31)` in February stops the program.

To set many parts at once, you can also use [`with`](copies.md): `start with { day: 1, hour: 9 }`.

## Show one

```js
let start = time.of(2026, 1, 31, hour: 9, minute: 5)
print(start.date)
print(start.clock)
print(start.format("dd MMM yyyy, HH:mm"))
print(start.format("d/M/yy"))
print(start.format("h:mm a", zone: "+05:00"))
```

```output
31 Jan 2026
09:05
31 Jan 2026, 09:05
31/1/26
2:05 PM
```

| Pattern | |
|---|---|
| `yyyy`, `yy` | 2026, 26. `time.parse` needs `yyyy` |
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
let end = start.addWeeks(1)
print(start.daysUntil(end))
print(start < end)
print(start.addMonths(1).date)
let birthday = time.of(1990, 5, 20)
print(birthday.yearsUntil(start))
```

```output
7
true
28 Feb 2026
35
```

There are `addSeconds`, `addMinutes`, `addHours`, `addDays`, `addWeeks`, `addMonths` and `addYears`. A minus number goes back. There are also
`secondsUntil`, `minutesUntil`, `hoursUntil`, `daysUntil`, `monthsUntil` and `yearsUntil`. They count whole ones, and are below 0 when the other time is before.
An age is `birthday.yearsUntil(time.now)`.

You cannot write `start + 7`, because nobody could see if you mean days or hours.

## Start and end

```js
let start = time.of(2026, 1, 31, hour: 9)
print(start.startOfMonth)
print(start.endOfDay)
```

```output
2026-01-01T00:00:00.000Z
2026-01-31T23:59:59.999Z
```

There are `startOfDay`, `startOfWeek`, `startOfMonth` and `startOfYear`, and `endOfDay`, `endOfWeek`, `endOfMonth` and `endOfYear`. A week starts on Monday.

## Ask about a day

```js
let start = time.of(2026, 1, 31, hour: 9)
print(start.isWeekend)
print(start.isSameDay(time.of(2026, 1, 31, hour: 20)))
print(time.tomorrow.isTomorrow)
```

```output
true
true
true
```

There are `isToday`, `isTomorrow`, `isYesterday`, `isPast`, `isFuture`, `isWeekend` (Saturday and Sunday), `isLeapYear` and `isSameDay(other)`.

## In words: 5 minutes ago

```js
print(time.addMinutes(-5).ago)
print(time.now.ago)
```

```output
5 minutes ago
just now
```

For a time that comes later, it is `in 3 days`. A month counts as 30 days here, and a year as 365.

## Which clock?

It is 9 o'clock in London when it is 2 in the afternoon in Lahore. Asaan saves the moment. To show it, choose your clock once, at the top of your program:

```js
app.zone("+05:00")

fn main() {
  let start = time.of(2026, 1, 31, hour: 9)
  print(start.clock)
  print(start.clock("utc"))
}
```

```output
09:00
04:00
```

A website can also write it in `app.start(port: 3000, zone: "+05:00")`.

| | |
|---|---|
| `"+05:00"` | five hours later than UTC, as in Pakistan |
| `"utc"` | the clock that computers use everywhere |
| `"local"` | the clock of the computer or phone that runs the program. On a website that is the **server**, not the visitor |

Without `app.zone`, a phone app uses the clock of the phone, and all other programs use **UTC**. Then `time.today` starts at 5 in the morning in Pakistan. So a website
for one country needs `app.zone`.

For another clock in one place, give a `zone`: `start.hour("+01:00")`, `start.hour(9, zone: "+01:00")` or `time.of(2026, 1, 31, hour: 9, zone: "+01:00")`.
`print(start)` always shows UTC, with a `Z` at the end.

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
