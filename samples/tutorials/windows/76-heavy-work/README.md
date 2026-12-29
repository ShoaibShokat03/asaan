# 76. Heavy work

How many primes are there up to 10 million? That is real work for a computer. You see how a window freezes, and then you make it fast, with a bar and a "Stop".

You need to know [windows](https://asaan.devatstack.com/tutorials/16-windows-app) and functions.

## Step 1: a frozen window

```js file primes.an
// How many primes are there from `start` on, in a piece of 20,000 numbers?
fn primesIn(start: int): int {
  var found = 0
  for n in start..(start + 19999) {
    if n < 2 { continue }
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

test "primesIn" { expect(primesIn(0) == 2262) }

window Main() {
  state found = 0
  state busy = false
  let pieces = 500 // 10 million numbers

  async fn count() fails {
    busy = true
    found = 0
    for i in 0..(pieces - 1) { found += primesIn(i * 20000) }
    busy = false
  }

  title("Primes")
  size(400, 260)
  heading("{found} primes")
  button(if busy { "Counting..." } else { "Count up to 10 million" }, kind: "main", disabled: busy, onClick: count)
}
```

Click, and try to move the window. For some seconds, nothing works. Windows may even write "Not responding".

A window does one thing at a time: it calculates, or it answers you. The loop does not let go.

## Step 2: give the work to all cores

```js file primes.an
// How many primes are there from `start` on, in a piece of 20,000 numbers?
fn primesIn(start: int): int {
  var found = 0
  for n in start..(start + 19999) {
    if n < 2 { continue }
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

test "primesIn" { expect(primesIn(0) == 2262) }

window Main() {
  state found = 0
  state busy = false
  state done = 0
  let pieces = 500 // 10 million numbers

  async fn count() fails {
    busy = true
    found = 0
    done = 0
    while done < pieces {
      var part: [int] = []
      for i in done..math.min(done + 9, pieces - 1) { part.add(i * 20000) }
      let results = await parallel(part, primesIn)
      found += results.sum()
      done += part.length
    }
    busy = false
  }

  title("Primes")
  size(400, 260)
  heading("{found} primes")
  button(if busy { "Counting..." } else { "Count up to 10 million" }, kind: "main", disabled: busy, onClick: count)
  if busy { text("{div(done * 100, pieces)} of 100") }
}
```

- `parallel` gives the pieces to helpers. Your computer has several cores, and all of them work.
- While `await` waits for them, the window is free. It draws, and it can be moved.
- We take ten pieces at a time. After each ten, the window shows how far it is.
- The work must be in **pieces that do not need each other**. `primesIn(40000)` does not care about the other ones.

On the computer of this tutorial, with only two cores, one core needed 8.5 seconds, and `parallel` 4. With eight cores, it is faster still.

## Step 3: how long, and stop

```js file primes.an
// How many primes are there from `start` on, in a piece of 20,000 numbers?
fn primesIn(start: int): int {
  var found = 0
  for n in start..(start + 19999) {
    if n < 2 { continue }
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

test "primesIn" { expect(primesIn(0) == 2262) }

window Main() {
  state found = 0
  state busy = false
  state done = 0
  state stop = false
  state started = time.now
  let pieces = 500 // 10 million numbers

  async fn count() fails {
    busy = true
    found = 0
    done = 0
    stop = false
    started = time.now
    while done < pieces && !stop {
      var part: [int] = []
      for i in done..math.min(done + 9, pieces - 1) { part.add(i * 20000) }
      let results = await parallel(part, primesIn)
      found += results.sum()
      done += part.length
    }
    busy = false
  }

  title("Primes")
  size(400, 260)
  heading("{found} primes")
  button(if busy { "Counting..." } else { "Count up to 10 million" }, kind: "main", disabled: busy, onClick: count)
  if busy {
    let seconds = started.secondsUntil(time.now)
    text("{"#".repeat(div(done * 30, pieces))}{".".repeat(30 - div(done * 30, pieces))}  {div(done * 100, pieces)} of 100")
    if done > 0 { text("Seconds left: about {div(seconds * (pieces - done), done)}") }
    button("Stop", onClick: () => stop = true)
  }
}
```

- "Stop" sets `stop`. The loop looks at it after each ten pieces. So it takes a moment.
- The time that is left is only a guess: as fast as until now. Larger numbers need longer, so it is a little wrong at the beginning.
- The bar is a text, made with `repeat`.

## When does it help?

| Work | |
|---|---|
| calculating for seconds | `parallel` |
| waiting for the internet or the disk | only `await`. There is nothing to calculate |
| small work, less than a few thousandths of a second | a normal loop. The way to the helpers would take longer |

First look if there is a better way to calculate. A good idea is often worth more than eight cores.

## Common mistakes

| What you see | Why |
|---|---|
| the function cannot use the database | the helpers have their own memory. Read the data first, and give it to them |
| it is slower than before | the pieces are too small |

## Try it yourself

- Take 2 pieces at a time, and then 100. What changes for the bar, and what for the time?
- Write down for each piece how many it found, and show the best one.

## What you learned

Why a window freezes, `parallel`, work in pieces, a bar, and "Stop".

Next: [A whole shop desk](https://asaan.devatstack.com/tutorials/77-shop-desk).
