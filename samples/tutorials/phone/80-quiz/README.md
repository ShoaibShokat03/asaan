# 80. A quiz

Questions, answers, points, and "one more time": you make a small game. You learn how one screen can show different things, one after the other.

Do [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens) first.

## Step 1: questions as data

```js file quiz.an
class Question {
  text: string
  answers: [string]
  right: int
}

fn questions(): [Question] {
  return [
    Question("Which city is the largest?", ["Lahore", "Karachi", "Multan"], 1),
    Question("How many days has a leap year?", ["364", "365", "366"], 2),
    Question("Which planet is nearest to the sun?", ["Mercury", "Venus", "Mars"], 0)
  ]
}

screen Main() {
  state all = questions()
  state now = 0
  state points = 0
  computed over = now >= all.length

  fn answer(i: int) {
    if i == all[now].right { points += 1 }
    now += 1
  }

  title("Quiz")
  if over {
    done("{points} of {all.length} right")
    button("Again", kind: "main", onClick: () => {
      now = 0
      points = 0
    })
  } else {
    text("Question {now + 1} of {all.length}")
    heading(all[now].text)
    for i, one in all[now].answers {
      button(one, onClick: () => answer(i))
    }
  }
}
```

- The questions are a list of objects. The screen does not know them. So you can write a hundred, and the code stays the same.
- `right` is the place of the right answer in the list. The first place is 0.
- `now` says which question it is. When it is as large as the list, the quiz is over. `computed over` gives this a name.
- One screen shows two things: the question, or the end. That is only an `if`.

## Step 2: right or wrong?

A person wants to know at once. So a tap does not go on. It shows the answer first:

```js file quiz.an
class Question {
  text: string
  answers: [string]
  right: int
}

fn questions(): [Question] {
  return [
    Question("Which city is the largest?", ["Lahore", "Karachi", "Multan"], 1),
    Question("How many days has a leap year?", ["364", "365", "366"], 2),
    Question("Which planet is nearest to the sun?", ["Mercury", "Venus", "Mars"], 0)
  ]
}

screen Main() {
  state all = questions()
  state now = 0
  state points = 0
  state picked = -1
  computed over = now >= all.length

  fn next() {
    if picked == all[now].right { points += 1 }
    picked = -1
    now += 1
    if now == all.length && points == all.length { celebrate() }
  }

  title("Quiz")
  if over {
    done("{points} of {all.length} right")
    button("Again", kind: "main", onClick: () => {
      now = 0
      points = 0
    })
  } else {
    progress(float(now), max: float(all.length), label: "Question {now + 1} of {all.length}")
    heading(all[now].text)
    for i, one in all[now].answers {
      if picked < 0 { button(one, onClick: () => picked = i) }
      else if i == all[now].right { alert("{one} is right", kind: "good") }
      else if i == picked { alert("{one} is wrong", kind: "bad") }
    }
    if picked >= 0 { button("Next", kind: "main", onClick: next) }
  }
}
```

- `picked` is the answer that was tapped, and -1 means: none yet.
- After the tap, the buttons are gone. So nobody can answer twice.
- The right answer is always shown, also when the person was wrong. That is how people learn.
- `progress` shows how far it is.

Look at `next`: the points are counted there, and only there. When two places change the same number, sooner or later one of them is wrong.

## Step 3: the best result

```js file quiz.an
class Question {
  text: string
  answers: [string]
  right: int
}

fn questions(): [Question] {
  return [
    Question("Which city is the largest?", ["Lahore", "Karachi", "Multan"], 1),
    Question("How many days has a leap year?", ["364", "365", "366"], 2),
    Question("Which planet is nearest to the sun?", ["Mercury", "Venus", "Mars"], 0)
  ]
}

class Result {
  id: int
  points: int
  at: time
}

table results of Result on phone {
  id: auto
  at: now
}

screen Main() {
  state all = questions()
  state now = 0
  state points = 0
  state picked = -1
  state best = (try await db.all<Result>(sort: "-points", take: 1)).first()?.points
  computed over = now >= all.length

  async fn next() fails {
    if picked == all[now].right { points += 1 }
    picked = -1
    now += 1
    if now == all.length && points == all.length { celebrate() }
    if now == all.length {
      try await db.insert<Result>(points: points)
      best = math.max(best ?? 0, points)
    }
  }

  title("Quiz")
  if over {
    done("{points} of {all.length} right")
    if best != null { text("Your best: {best}") }
    button("Again", kind: "main", onClick: () => {
      now = 0
      points = 0
    })
  } else {
    progress(float(now), max: float(all.length), label: "Question {now + 1} of {all.length}")
    heading(all[now].text)
    for i, one in all[now].answers {
      if picked < 0 { button(one, onClick: () => picked = i) }
      else if i == all[now].right { alert("{one} is right", kind: "good") }
      else if i == picked { alert("{one} is wrong", kind: "bad") }
    }
    if picked >= 0 { button("Next", kind: "main", onClick: next) }
  }
}
```

- Each finished quiz is a row in a table on the phone.
- `sort: "-points", take: 1` asks for the best one. The list can be empty, so `first()?.points` can be `null`.

## Common mistakes

| What you see | Why |
|---|---|
| the app stops at the last question | `all[now]` was used when `now` was too large. Look at `over` first |
| always the first answer is right | mix them when you write the questions |

## Try it yourself

- Mix the questions with `random.shuffle(list)`. See [ready functions](https://asaan.devatstack.com/guide/ready-functions).
- Give each question a subject, and let the person choose one.
- With `timer`, give 20 seconds for each question. [A level and a compass](https://asaan.devatstack.com/tutorials/25-level-and-compass) shows `timer`.

## What you learned

Data apart from the screen, a value that says where the person is, `progress`, `celebrate`, and a best result.

Next: [Beads, and days in a row](https://asaan.devatstack.com/tutorials/81-habit-counter).
