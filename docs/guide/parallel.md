# All cores: `parallel`, `background` and `shared`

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
- A short function works too, and it can use the names around it: `await parallel(prices, (price) => price * tax)`.
- The results are in the same order as the list.
- `cores: 2` uses only so many: `await parallel(items, work, cores: 2)`. Without it, all cores are used.
- When the function can fail, write `try await parallel(...)`. The first error comes back to you.

## When it helps

Use it for work that **calculates** for a long time: large lists, pictures, reports. Each item should need at least a few milliseconds.

- For small work, it is slower than a loop, because the results must travel back.
- A large list of numbers or texts is no problem. It is there once, and all cores read it.
- For work that **waits**, such as other websites, use [`await all(...)`](async.md#two-things-at-the-same-time). It needs only one core.
- On a computer with one core nothing breaks. It is only not faster.
- For more visitors of a website, use [`app.start(cores: "all")`](settings.md#all-cores).

## One job in the background: `background`

`background` starts one heavy job on another core. Your program, window or website goes on at once:

```js
fn sumTo(most: int): int {
  var sum = 0
  for i in 1..most { sum += i }
  return sum
}

let job = background(() => sumTo(1000000))
print("Working...")
print(await job)
```

```output
Working...
500000500000
```

- `await job` waits for the result. If the job is done already, it is there at once.
- When the work can fail, write `try await job`, or `await job catch ...`.
- `job.isDone` says if it is done. `job.stop()` ends it.
- Keep the job in a name. When nothing keeps it any more, it is stopped. It also stops when your program ends.
- The first job needs a moment to start, about as long as your program itself.

## One value for all cores: `shared`

Each core has its own copy of your values. For one value that all of them change, use `shared`:

```js
let total = shared(0)
await parallel([10, 20, 30], (n) => {
  total.change((sum) => sum + n)
})
print(total.value)
```

```output
60
```

- `total.value` reads it. `total.change(...)` gets the old value and gives the new one.
- Only one core at a time can change it, so no change is ever lost. The others wait, so keep the work in `change` short.
- It can be a number, text, a list, a map, or a class with these. It can have up to 64 MB.
- `change` cannot use a shared value inside it. So two cores can never wait for each other forever.
- To give it to a function of yours, its type is `Shared<int>`: `fn count(total: Shared<int>) { }`.

With it, a job can also say how far it is:

```js
let done = shared(0)
let job = background(() => {
  for part in 1..100 { done.change((n) => part) }
  return "ready"
})
print(await job)
print("{done.value}%")
```

```output
ready
100%
```

## What the other cores can see

The work gets a copy of the values that it uses. What it changes in them would be lost, so the compiler does not allow it:

```js
class Counter { var count: int }
let counter = Counter(0)
await parallel([1, 2], (n) => {
  counter.count += n
})
```

```error
Error: Another core gets a copy of `counter`, which has `var` fields, so what it changes there would be lost
  in hello.an, line 3, column 24

    3 | await parallel([1, 2], (n) => {
      |                        ^^^^^^

  Help: To let several cores change one value, write: let total = shared(0). To only read it, put what you need in a `let` first.
```

Give back a result, or use `shared`. The work cannot use the database, a login, the `state` of a window, or what you type.

## How it works

Asaan starts helpers: copies of your program that wait for work. Two of them can never change the same value at the same time, because each has its own
memory. What they need lies in one place that all of them can read, and only `shared` values can be changed there. When one helper stops by a mistake, the
others are not damaged.

The helpers stay until your program ends. Each one needs a few MB of memory.

## How much memory? `app.memory`

Does a program work with a lot of data? Say how much memory it needs, and how much it may take:

```js check
app.memory(needs: "2 gb", most: "4 gb")

fn main() { print("Ready") }
```

- `needs`: when the computer has less free, the program asks before it starts. So it does not stop in the middle of the work.
- `most`: the program never takes more than this, and other programs keep running.

### Very large files, lists and texts

**This needs the next version of Asaan, after 0.9.4.** Asaan looks before it takes a large piece of memory:

- A file that does not fit gives an error that you can catch: "The file `all.csv` has 210 MB, and only 90 MB of memory is free". Your program goes on.
- A long list normally gets twice as much room when it is full. When there is not enough memory for that, it gets a quarter more.
- For anything else, the program stops and says how much it needed: "This needs 3 GB of memory at once, and only 1.2 GB is free". On Linux, the system ended such a program before, without a word. In a container or a service with a limit, Asaan looks at that limit.

Only pieces from 64 MB are looked at, so small programs lose no time. A Mac makes room by itself, so there Asaan refuses only a piece that is more than twice as large as the whole memory of the computer.
