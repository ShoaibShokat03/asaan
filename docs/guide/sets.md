# Sets

A set is a group of values where each value is there only once.

```js check
var tags = Set(["new", "sale", "new"])
print(tags.length)
tags.add("hot")
print(tags.has("sale"))
```

The first line gives a set with 2 values, because `"new"` is there twice. As with a list, `var` is needed when it changes.

| Write | Does |
|---|---|
| `tags.add("hot")` | adds a value. Nothing happens when it is already there |
| `tags.remove("hot")` | removes it |
| `tags.has("hot")` | is it there? |
| `tags.length` | how many values |
| `for tag in tags { }` | goes through all values |

The type is written `Set<string>`:

```js check
fn showAll(tags: Set<string>) {
  for tag in tags { print(tag) }
}
showAll(Set(["new", "sale"]))
```

## Set, list or map?

| Use | When |
|---|---|
| set | you only want to know if something is there. This is fast, also with many values |
| [list](lists.md) | the order matters, or a value can be there more than once |
| [map](maps.md) | each key has a value, such as a price for each name |
