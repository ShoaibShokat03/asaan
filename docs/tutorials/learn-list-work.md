# Work with lists: choose, change, sort, add up

You often do the same things with a list: take only some items, change each one, put them in order. Asaan has a short way for each.

## Choose: `filter`

```js
let prices = [120, 40, 300, 75]
print(prices.filter((price) => price < 100))
```

```output
[40, 75]
```

`(price) => price < 100` is a **short function**. Read it as: for each `price`, is it below 100? Only those with yes stay.

## Change each one: `map`

```js
let prices = [120, 40, 300]
print(prices.map((price) => price * 2))
print(prices.map((price) => "Rs {price}"))
```

```output
[240, 80, 600]
["Rs 120", "Rs 40", "Rs 300"]
```

## In order: `sort`

```js
let names = ["Zain", "Ali", "Sara"]
print(names.sort())
print([5, 1, 9].sort(descending: true))
print(names)
```

```output
["Ali", "Sara", "Zain"]
[9, 5, 1]
["Zain", "Ali", "Sara"]
```

`names` itself did not change. All these give a **new** list.

## One answer from many values

```js
let marks = [70, 85, 60, 95]
print(marks.sum())
print(marks.max() ?? 0)
print(marks.min() ?? 0)
print(marks.average() ?? 0.0)
print(marks.count((mark) => mark >= 80))
print(marks.any((mark) => mark < 50))
print(marks.all((mark) => mark >= 50))
print(marks.find((mark) => mark > 80) ?? 0)
```

```output
310
95
60
77.5
2
false
true
85
```

An empty list has no biggest value. So `max`, `min`, `average` and `find` can give nothing, and `??` says what to take then.

## One after the other

Each gives a list, so you can go on with the next one:

```js
let names = ["zain", "", "ali", "sara", "ali"]
let clean = names.filter((name) => name != "").map((name) => name.capitalize()).unique().sort()
print(clean.join(", "))
```

```output
Ali, Sara, Zain
```

## Real example: the result of a class

The teacher has a list of students with their marks, and wants to know who is best, who failed, and how the class is:

```js
class Student {
  name: string
  marks: [int]
}

fn average(student: Student): float {
  return math.round(student.marks.average() ?? 0.0, 1)
}

let students = [
  Student("Ali", [72, 65, 80]),
  Student("Sara", [91, 88, 95]),
  Student("Zain", [35, 42, 30]),
  Student("Hina", [78, 84, 69]),
]

print("Place  Name    Average")
let sorted = students.sort((student) => average(student), descending: true)
for i, student in sorted {
  print("{i + 1}      {student.name.padEnd(6)}  {average(student)}")
}

let failed = students.filter((student) => average(student) < 40)
print("Failed: {failed.map((student) => student.name).join(", ")}")
print("Best mark of all: {students.map((student) => student.marks.max() ?? 0).max() ?? 0}")
print("Average of the class: {math.round(students.average((student) => average(student)) ?? 0.0, 1)}")
```

```output
Place  Name    Average
1      Sara    91.3
2      Hina    77
3      Ali     72.3
4      Zain    35.7
Failed: Zain
Best mark of all: 95
Average of the class: 69.1
```

## `for` or these?

Both are right. Use `map`, `filter` and the others when you want a new list or one answer. Use `for` when you want to do something, such as printing.

## Try it yourself

From `[3, 8, 12, 5, 20]`, take the even numbers, and add them up. One answer:

```js
print([3, 8, 12, 5, 20].filter((n) => n % 2 == 0).sum())
```

```output
40
```

**Next:** [Maps](learn-maps.md). More about this: [Ready functions for lists](../guide/ready-functions.md#lists)
