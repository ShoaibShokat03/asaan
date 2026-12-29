# 58. Students and marks

One student has many marks. In almost every program, one thing has many others: a customer has orders, a car has repairs. You learn how to save this, and how to show it.

Do [An address book](https://asaan.devatstack.com/tutorials/55-address-book) first.

## Step 1: the students

```js file marks.an
class Student {
  id: int
  name: string
  group: string
}

table students of Student {
  id: auto
  name: max 80
  group: index, max 20
}

window Main() {
  load students = db.all<Student>(sort: "name")
  state name = ""
  state group = "7A"

  async fn add() fails {
    try await db.insert<Student>(name: name.trim(), group: group.trim())
    name = ""
    students = try await db.all<Student>(sort: "name")
  }

  title("Marks")
  size(560, 480)
  row {
    input(label: "Name", bind: name)
    input(label: "Class", bind: group)
    button("Add", kind: "main", disabled: name.trim() == "" || group.trim() == "", onClick: add)
  }
  table(["Name", "Class"], students, row: (one) => [one.name, one.group], label: "Students")
}
```

## Step 2: marks for each student

```js file marks.an
class Student {
  id: int
  name: string
  group: string
}

class Mark {
  id: int
  studentId: int
  subject: string
  points: int
}

table students of Student {
  id: auto
  name: max 80
  group: index, max 20
}

table marks of Mark {
  id: auto
  studentId: references students, delete together
  subject: max 40
}

// A student with all marks. Only for reading.
class StudentView extends Student {
  marks: [Mark]
}
class School {
  var students: [StudentView]
  async fn read() fails { this.students = try await db.all<StudentView>(sort: "name") }
}

window Main() {
  load first = db.all<StudentView>(sort: "name")
  state school = School(first)
  state name = ""
  state group = "7A"

  async fn add() fails {
    try await db.insert<Student>(name: name.trim(), group: group.trim())
    name = ""
    try await school.read()
  }

  title("Marks")
  size(560, 480)
  row {
    input(label: "Name", bind: name)
    input(label: "Class", bind: group)
    button("Add", kind: "main", disabled: name.trim() == "" || group.trim() == "", onClick: add)
  }
  table(["Name", "Class", "Marks"], school.students, row: (one) => [one.name, one.group, "{one.marks.length}"], onOpen: (one) => Card(school, one).open(), label: "Students")
  text("Double click a name to write marks")
}

window Card(school: School, student: StudentView) {
  load marks = db.all<Mark>((mark) => mark.studentId == student.id, sort: "subject")
  state subject = "Math"
  state typed = ""
  computed points = int.parse(typed.trim()) catch -1

  async fn add() fails {
    try await db.insert<Mark>(studentId: student.id, subject: subject, points: points)
    typed = ""
    marks = try await db.all<Mark>((mark) => mark.studentId == student.id, sort: "subject")
    try await school.read()
  }

  title(student.name)
  size(420, 420)
  row {
    select(label: "Subject", options: ["Math", "Urdu", "English", "Science"], bind: subject)
    input(label: "Points, 0 to 100", bind: typed)
    button("Add", kind: "main", disabled: points < 0 || points > 100, onClick: add)
  }
  table(["Subject", "Points"], marks, row: (mark) => [mark.subject, "{mark.points}"], label: "Marks")
}
```

Double click a student. A window opens, and you can add marks.

- `studentId: references students` ties a mark to a student. The database refuses a mark without one.
- `delete together` deletes the marks with their student.
- `StudentView` is a student with a list `marks`. Asaan fills it by itself, for all students at once. You read with this class, and you save with `Student`.
- `School` is the object that both windows have, as in the address book.

## Step 3: average and grade

```js file marks.an
class Student {
  id: int
  name: string
  group: string
}

class Mark {
  id: int
  studentId: int
  subject: string
  points: int
}

table students of Student {
  id: auto
  name: max 80
  group: index, max 20
}

table marks of Mark {
  id: auto
  studentId: references students, delete together
  subject: max 40
}

// A student with all marks. Only for reading.
class StudentView extends Student {
  marks: [Mark]
}

fn average(marks: [Mark]): float? {
  if marks.length == 0 { return null }
  return math.round(float(marks.sum((mark) => mark.points)) / float(marks.length), 1)
}

fn grade(points: float): string {
  return if points >= 80.0 { "A" } else if points >= 60.0 { "B" } else if points >= 40.0 { "C" } else { "F" }
}

test "average and grade" {
  expect(average([]) == null)
  expect(average([Mark(1, 1, "Math", 70), Mark(2, 1, "Urdu", 91)]) == 80.5)
  expect(grade(80.5) == "A")
  expect(grade(39.9) == "F")
}

class School {
  var students: [StudentView]
  async fn read() fails { this.students = try await db.all<StudentView>(sort: "name") }
}

window Main() {
  load first = db.all<StudentView>(sort: "name")
  state school = School(first)
  state name = ""
  state group = "7A"
  state shown = "All"
  computed groups = school.students.map((one) => one.group).unique().sort()
  computed list = school.students.filter((one) => shown == "All" || one.group == shown)

  async fn add() fails {
    try await db.insert<Student>(name: name.trim(), group: group.trim())
    name = ""
    try await school.read()
  }

  title("Marks")
  size(560, 480)
  row {
    input(label: "Name", bind: name)
    input(label: "Class", bind: group)
    button("Add", kind: "main", disabled: name.trim() == "" || group.trim() == "", onClick: add)
  }
  select(label: "Show", options: ["All", ...groups], bind: shown)
  table(["Name", "Class", "Average", "Grade"], list,
    row: (one) => {
      let points = average(one.marks)
      return [one.name, one.group, if points == null { "" } else { "{points}" }, if points == null { "" } else { grade(points) }]
    },
    onOpen: (one) => Card(school, one).open(), label: "Students")
  text("Double click a name to write marks")
}

window Card(school: School, student: StudentView) {
  load marks = db.all<Mark>((mark) => mark.studentId == student.id, sort: "subject")
  state subject = "Math"
  state typed = ""
  computed points = int.parse(typed.trim()) catch -1

  async fn add() fails {
    try await db.insert<Mark>(studentId: student.id, subject: subject, points: points)
    typed = ""
    marks = try await db.all<Mark>((mark) => mark.studentId == student.id, sort: "subject")
    try await school.read()
  }

  title(student.name)
  size(420, 420)
  row {
    select(label: "Subject", options: ["Math", "Urdu", "English", "Science"], bind: subject)
    input(label: "Points, 0 to 100", bind: typed)
    button("Add", kind: "main", disabled: points < 0 || points > 100, onClick: add)
  }
  table(["Subject", "Points"], marks, row: (mark) => [mark.subject, "{mark.points}"], label: "Marks")
}
```

- `average` gives `null` when there are no marks. 0 would be a lie: this student did not fail, there is just nothing yet.
- `float(...) / float(...)` keeps the part after the point.
- The average is worked out, and never saved. A saved average is wrong after the next mark.
- `groups` comes from the students: every class once, in order. `["All", ...groups]` puts "All" before them.

Run the tests with `asaan test marks.an`. They check the limits: 39.9 is not enough, and 80.5 is an A.

## Common mistakes

| What you see | Why |
|---|---|
| the average in the first window is old | read the school again after a new mark |
| the row with a new student has no grade | that is right: no marks, no grade |

## Try it yourself

- Let an exam count twice: give a mark a field `weight`.
- Show the best student of each class.

## What you learned

One thing with many others, `references`, `delete together`, a class for reading, and what `null` is good for.

Next: [A text editor](https://asaan.devatstack.com/tutorials/59-text-editor).
