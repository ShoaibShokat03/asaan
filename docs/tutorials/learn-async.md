# Work that waits: `async` and `await`

Most work takes no time. But a file, a database or another website lets you wait. While one task waits, others can go on. For this there are two words.

## `await`: wait here

```js
print("Put the kettle on")
await sleep(200)
print("Tea is ready")
```

```output
Put the kettle on
Tea is ready
```

`sleep(200)` waits 200 milliseconds. 1000 are one second.

## `async`: this function waits

A function that uses `await` says `async` in front:

```js
async fn makeTea(name: string): string {
  await sleep(100)
  return "Tea for {name}"
}
print(await makeTea("Ali"))
```

```output
Tea for Ali
```

With a function that can also fail, the order is always `try await`. You know it from [files](learn-files.md).

## You cannot forget it

```js
async fn makeTea(): string {
  await sleep(100)
  return "Tea"
}
print(makeTea())
```

```error
Error: `makeTea` takes time, so it needs `await`
  in hello.an, line 5, column 7

    5 | print(makeTea())
      |       ^^^^^^^^^

  Help: Write: await makeTea(...)
```

## Two things at the same time: `all`

One after the other, these need 200 + 300 milliseconds. Together, they need only 300:

```js
async fn cook(what: string, time: int): string {
  await sleep(time)
  print("{what} is ready")
  return what
}

let (first, second) = await all(cook("Rice", 300), cook("Salad", 100))
print("Serve {first} with {second}")
```

```output
Salad is ready
Rice is ready
Serve Rice with Salad
```

The salad was ready first, but `first` is still the rice. The results have the order in which you wrote the calls.

## Real example: ask three shops for the price

Three shops answer at different speeds, and one of them is broken. The customer should not wait for one after the other, and one broken shop must not stop everything:

```js
class Offer {
  shop: string
  price: decimal
}

// In a real program, http.get asks the other website here.
async fn ask(shop: string, wait: int, price: decimal): Offer fails {
  await sleep(wait)
  if price == 0 { fail "{shop} does not answer" }
  return Offer(shop, price)
}

async fn askSafely(shop: string, wait: int, price: decimal): Offer? {
  return await ask(shop, wait, price) catch err {
    print("  ({err.message})")
    return null
  }
}

let (a, b, c) = await all(
  askSafely("Karim Store", 150, 340),
  askSafely("City Mart", 50, 0),
  askSafely("Asaan Shop", 100, 325),
)

var offers: [Offer] = []
for offer in [a, b, c] { if offer != null { offers.add(offer) } }

for offer in offers.sort((offer) => offer.price) { print("{offer.shop}: {offer.price}") }
print("Best: {offers.min((offer) => offer.price)?.shop ?? "nobody"}")
```

```output
  (City Mart does not answer)
Asaan Shop: 325
Karim Store: 340
Best: Asaan Shop
```

How to ask a real website is on the page [Other servers](../guide/http.md).

## Common mistakes

| You wrote | Write this |
|---|---|
| `await try f()` | `try await f()` |
| `await f(1)` and then `await f(2)`, when they do not need each other | `await all(f(1), f(2))` |
| `async` on a function that never waits | leave it out |

`await` is for work that **waits**. For work that **calculates** for a long time, see [All cores](learn-parallel.md).

## Try it yourself

Count down from 3 with one tenth of a second between the numbers. One answer:

```js
for i in 3..1 step -1 {
  print(i)
  await sleep(100)
}
print("Go!")
```

```output
3
2
1
Go!
```

**Next:** [Values one by one](learn-yield.md). More about this: [Async](../guide/async.md)
