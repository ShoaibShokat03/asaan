# 53. Tip and bill: who pays what?

Five friends eat together, and one of them pays. You make a window that divides the bill, and knows who still has to pay. You learn to calculate with money without mistakes.

Do [A window with fields and buttons](https://asaan.devatstack.com/tutorials/50-window-with-fields) first.

## Step 1: divide the bill

```js file bill.an
fn money(value: decimal): string { return value.money("Rs ") }

window Main() {
  state typed = ""
  state tip = "10"
  state people = "2"
  computed bill = decimal.parse(typed.trim()) catch null
  computed extra = (bill ?? 0) * (decimal.parse(tip) catch 0) / 100
  computed total = (bill ?? 0) + extra
  computed count = math.max(int.parse(people.trim()) catch 1, 1)
  computed each = math.round(total / decimal(count), 2)
  title("Who pays what?")
  size(440, 300)
  row {
    input(label: "The bill", placeholder: "2400", bind: typed)
    select(label: "Tip in percent", options: ["0", "5", "10", "15"], bind: tip)
    input(label: "People", bind: people)
  }
  if bill == null { text(if typed == "" { "Write the bill first" } else { "This is not a number" }) }
  else {
    text("Tip: {money(extra)}. Together: {money(total)}")
    heading("Each: {money(each)}", level: 2)
  }
}
```

- Money is `decimal`, never `float`. A `float` is a little wrong: `0.1 + 0.2` gives `0.30000000000000004`. A `decimal` is exact.
- `math.round(..., 2)` keeps two digits. Round at the end, once.
- `value.money("Rs ")` writes `Rs 2,640.00`.
- `math.max(..., 1)` makes at least one person. So the program never divides by 0.
- The computed values stand on each other: `extra` needs `bill`, and `total` needs both. Write them in this order.

## Step 2: who was there?

```js file bill.an
class Person {
  name: string
  var paid: bool = false
}

fn money(value: decimal): string { return value.money("Rs ") }

window Main() {
  state typed = ""
  state tip = "10"
  state friends: [Person] = []
  state name = ""
  computed bill = decimal.parse(typed.trim()) catch null
  computed extra = (bill ?? 0) * (decimal.parse(tip) catch 0) / 100
  computed total = (bill ?? 0) + extra
  computed count = math.max(friends.length, 1)
  computed each = math.round(total / decimal(count), 2)
  computed open = friends.filter((one) => !one.paid)

  fn add() {
    friends.add(Person(name.trim()))
    name = ""
  }

  title("Who pays what?")
  size(440, 520)
  row {
    input(label: "The bill", placeholder: "2400", bind: typed)
    select(label: "Tip in percent", options: ["0", "5", "10", "15"], bind: tip)
  }
  row {
    input(label: "Who was there?", bind: name)
    button("Add", kind: "main", disabled: name.trim() == "", onClick: add)
  }
  for friend in friends { checkbox(label: "{friend.name} has paid", bind: friend.paid) }
  if bill == null { text(if typed == "" { "Write the bill first" } else { "This is not a number" }) }
  else {
    text("Tip: {money(extra)}. Together: {money(total)}")
    heading("Each: {money(each)}", level: 2)
    if friends.length > 0 { text(if open.length == 0 { "All have paid" } else { "Still open: {money(each * decimal(open.length))}, from {open.map((one) => one.name).join(", ")}" }) }
  }
}
```

- The window has a list now. `for friend in friends` makes one box for each person.
- `bind: friend.paid` joins the box with this person. So there is no list with "who has paid" beside the list of names.
- `open` is a list, and it is computed too. The last line uses it for the sum and for the names.
- The number of people comes from the list. One field less, and one mistake less.

**A small truth about dividing.** 100 rupees for three people are 33.33 each, and together 99.99. One paisa is missing. In a real cash book, one person pays the rest.

## Common mistakes

| What you see | Why |
|---|---|
| `decimal` and `int` do not go together | write `decimal(count)` |
| the window shows Rs 0.00 for "24oo" | the text is no number. Look for `null`, and say it |

## Try it yourself

- Let a person pay a part: a field in place of the box.
- Add a button that asks with `confirm`, and removes all people.

## What you learned

`decimal`, rounding, `money`, computed values in a chain, and a list with `bind` in each row.

Next: [A to-do list that stays](https://asaan.devatstack.com/tutorials/54-to-do-list).
