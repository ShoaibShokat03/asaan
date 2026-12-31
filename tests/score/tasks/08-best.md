Write a class `Player` with the fields name and points (whole number), and a function `best` that takes a list of players and a number n, and gives the names of the n players with the most points, the best first.

## Answer

```js
class Player {
  name: string
  points: int
}
fn best(players: [Player], n: int): [string] {
  return players.sort((p) => -p.points).slice(0, n).map((p) => p.name)
}
```

## Tests

```js
test "the best first" {
  let all = [Player("Ali", 5), Player("Sara", 9), Player("Umar", 7)]
  expect(best(all, 2).join(",") == "Sara,Umar")
  expect(best(all, 9).length == 3)
}
```
