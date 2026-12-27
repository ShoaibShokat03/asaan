# All cores: `parallel`

A processor has two or more cores. A normal program uses one of them. `parallel` gives heavy work to all of them, so it is ready sooner:

```js
fn primesTo(most: int): int {
  var found = 0
  for n in 2..most {
    var good = true
    var i = 2
    while i * i <= n && good {
      if n % i == 0 { good = false }
      i += 1
    }
    if good { found += 1 }
  }
  return found
}

let results = await parallel([1000, 2000, 3000], primesTo)
print(results)
```

```output
[168, 303, 430]
```

- First comes a list, and then the name of your `fn`. It gets one item, and gives one result.
- The results are in the same order as the list.
- `cores: 2` uses only so many: `await parallel(items, work, cores: 2)`. Without it, all cores are used.
- When the function can fail, write `try await parallel(...)`. The first error comes back to you.

## When it helps

Use it for work that **calculates** for a long time: large lists, pictures, reports. Each item should need at least a few milliseconds.

- For small work, it is slower than a loop, because the values must travel to the other cores and back.
- For work that **waits**, such as other websites, use [`await all(...)`](async.md#two-things-at-the-same-time). It needs only one core.
- On a computer with one core nothing breaks. It is only not faster.
- For more visitors of a website, use [`app.start(cores: "all")`](settings.md#all-cores).

## How it works

Asaan starts helpers: copies of your program that wait for work. Each has its own memory, so two of them can never change the same value at the same
time. That is why the function sees only its input and your `const` values, and why it cannot use the database, a login or what you type.

The helpers stay until your program ends. Each one needs a few MB of memory.
