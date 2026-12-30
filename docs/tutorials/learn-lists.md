# Lists: many values in one name

Other languages call a list an **array**. It holds many values of one type, in order.

## Make one and read it

```js
let fruits = ["apple", "mango", "banana"]
print(fruits)
print(fruits[0])
print(fruits[2])
print(fruits.length)
```

```output
["apple", "mango", "banana"]
apple
banana
3
```

**The first one has the number 0.** With three items, the last one has the number 2.

## Change it

For this the name must be a `var`:

```js
var fruits = ["apple", "mango"]
fruits.add("banana")
fruits.insert(0, "orange")
fruits[1] = "green apple"
fruits.remove(2)
print(fruits)
```

```output
["orange", "green apple", "banana"]
```

| Write | Does |
|---|---|
| `list.add(x)` | puts it at the end |
| `list.insert(0, x)` | puts it at this position |
| `list[1] = x` | changes one that is there |
| `list.remove(2)` | takes away the one at this **position** |

## An empty list needs its type

```js
var names: [string] = []
print(names.isEmpty())
names.add("Sara")
print(names)
```

```output
true
["Sara"]
```

`[string]` means: a list of text. A list of numbers is `[int]`.

## Look for something

```js
let fruits = ["apple", "mango", "banana"]
print(fruits.contains("mango"))
print(fruits.indexOf("banana") ?? -1)
print(fruits.first() ?? "none")
print(fruits.last() ?? "none")
```

```output
true
2
apple
banana
```

An empty list has no first item. That is why `??` says what to take then. More in [Null](learn-null.md).

## A position that is not there

```js
let fruits = ["apple", "mango"]
print(fruits[2])
```

```error
Error: Position 2 is not in this list. Its positions are 0 to 1
  in hello.an, line 2
```

When you are not sure, write `fruits.get(2) ?? "nothing"`. Then the program goes on.

## A list is copied

```js
var morning = ["tea", "bread"]
var evening = morning
evening.add("soup")
print(morning)
print(evening)
```

```output
["tea", "bread"]
["tea", "bread", "soup"]
```

## Real example: the queue of a doctor

People come, wait, are called, and sometimes go home. The list always shows who is next:

```js
var queue: [string] = []

fn show(queue: [string]) {
  if queue.isEmpty() {
    print("  Nobody is waiting")
    return
  }
  print("  Waiting ({queue.length}): {queue.join(", ")}")
}

print("The doors open")
for name in ["Ali", "Sara", "Zain", "Hina"] { queue.add(name) }
show(queue)

print("A child with high fever comes, and goes first")
queue.insert(0, "Bilal")
show(queue)

print("The doctor calls {queue[0]}")
queue.remove(0)
show(queue)

print("Zain goes home")
let place = queue.indexOf("Zain")
if place != null { queue.remove(place) }
show(queue)

for i, name in queue { print("  {name} waits about {i * 10} minutes") }
```

```output
The doors open
  Waiting (4): Ali, Sara, Zain, Hina
A child with high fever comes, and goes first
  Waiting (5): Bilal, Ali, Sara, Zain, Hina
The doctor calls Bilal
  Waiting (4): Ali, Sara, Zain, Hina
Zain goes home
  Waiting (3): Ali, Sara, Hina
  Ali waits about 0 minutes
  Sara waits about 10 minutes
  Hina waits about 20 minutes
```

## Common mistakes

| You wrote | Write this |
|---|---|
| `list.push(x)` | `list.add(x)` |
| `list[1]` for the first one | `list[0]` |
| `[1, "two"]` | One type in each list. For different things, a [class](learn-classes.md) |
| `let` for a list that grows | `var` |

## Try it yourself

Make a list with three cities, add one, and show each with its number. One answer:

```js
var cities = ["Lahore", "Karachi", "Multan"]
cities.add("Quetta")
for i, city in cities { print("{i + 1}. {city}") }
```

```output
1. Lahore
2. Karachi
3. Multan
4. Quetta
```

**Next:** [Work with lists](learn-list-work.md). More about this: [Lists](../guide/lists.md)
