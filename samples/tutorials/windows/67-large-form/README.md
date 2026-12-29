# 67. A large form

A form with ten fields scares people. And a message "Something is wrong" helps nobody. You make a form in three parts, and it says at each field what to do.

Do [A window with fields](https://asaan.devatstack.com/tutorials/50-window-with-fields) first.

## Step 1: all mistakes at once

```js file customer.an
class Person {
  var name: string = ""
  var birthday: string = ""
  var phone: string = ""
  var email: string = ""
  var street: string = ""
  var city: string = ""
  var married: bool = false
  var partner: string = ""
  var note: string = ""
}

// All mistakes: the name of the field, and what is wrong.
fn mistakes(person: Person): {string: string} {
  var all: {string: string} = {}
  if person.name.trim().length < 2 { all["name"] = "Please write the name" }
  let day = time.parse(person.birthday.trim(), "d.M.yyyy") catch null
  if day == null { all["birthday"] = "Write it like 20.5.1990" }
  else if day > time.now { all["birthday"] = "This day has not come yet" }
  if person.phone.replace(" ", "").length < 7 { all["phone"] = "This number is too short" }
  if person.email.trim() != "" && !person.email.contains("@") { all["email"] = "An email has an @" }
  if person.city.trim() == "" { all["city"] = "Which city?" }
  if person.married && person.partner.trim() == "" { all["partner"] = "Please write the name" }
  return all
}

test "mistakes" {
  expect(mistakes(Person()).keys().length == 4)
  let good = Person("Sara Khan", "20.5.1990", "0300 1234567", "", "", "Lahore")
  expect(mistakes(good).keys().length == 0)
  good.birthday = "31.2.1990"
  expect(mistakes(good)["birthday"] == "Write it like 20.5.1990")
  good.married = true
  expect(mistakes(good)["partner"] != null)
}

view Wrong(all: {string: string}, field: string, shown: bool) {
  if shown && all[field] != null { text(all[field] ?? "", color: "#b42318") }
}

window Main() {
  state person = Person()
  state tried = false
  computed wrong = mistakes(person)

  title("New customer")
  size(460, 640)
  input(label: "Name", bind: person.name)
  Wrong(wrong, field: "name", shown: tried)
  input(label: "Birthday", placeholder: "20.5.1990", bind: person.birthday)
  Wrong(wrong, field: "birthday", shown: tried)
  input(label: "Phone", bind: person.phone)
  Wrong(wrong, field: "phone", shown: tried)
  input(label: "Email", bind: person.email)
  Wrong(wrong, field: "email", shown: tried)
  input(label: "City", bind: person.city)
  Wrong(wrong, field: "city", shown: tried)
  button("Save", kind: "main", onClick: () => tried = true)
}
```

- `mistakes` gives a map: the name of the field, and what is wrong there. An empty map means that all is good.
- It knows nothing about windows. So a `test` can try it without a click.
- `computed wrong` runs again with each letter. When a mistake is repaired, its message goes away at once.
- `tried` is `false` until the first "Save". Nobody wants to see red before they have written anything.
- `time.parse` refuses 31.2.1990. That is better than counting days on your own.

## Step 2: three parts

```js file customer.an
class Person {
  var name: string = ""
  var birthday: string = ""
  var phone: string = ""
  var email: string = ""
  var street: string = ""
  var city: string = ""
  var married: bool = false
  var partner: string = ""
  var note: string = ""
}

// All mistakes: the name of the field, and what is wrong.
fn mistakes(person: Person): {string: string} {
  var all: {string: string} = {}
  if person.name.trim().length < 2 { all["name"] = "Please write the name" }
  let day = time.parse(person.birthday.trim(), "d.M.yyyy") catch null
  if day == null { all["birthday"] = "Write it like 20.5.1990" }
  else if day > time.now { all["birthday"] = "This day has not come yet" }
  if person.phone.replace(" ", "").length < 7 { all["phone"] = "This number is too short" }
  if person.email.trim() != "" && !person.email.contains("@") { all["email"] = "An email has an @" }
  if person.city.trim() == "" { all["city"] = "Which city?" }
  if person.married && person.partner.trim() == "" { all["partner"] = "Please write the name" }
  return all
}

test "mistakes" {
  expect(mistakes(Person()).keys().length == 4)
  let good = Person("Sara Khan", "20.5.1990", "0300 1234567", "", "", "Lahore")
  expect(mistakes(good).keys().length == 0)
  good.birthday = "31.2.1990"
  expect(mistakes(good)["birthday"] == "Write it like 20.5.1990")
  good.married = true
  expect(mistakes(good)["partner"] != null)
}

const pages = ["Person", "Address", "More"]

// On which page is this field?
fn pageOf(field: string): int {
  return match field {
    "name", "birthday" => 0
    "phone", "email", "street", "city" => 1
    else => 2
  }
}

view Wrong(all: {string: string}, field: string, shown: bool) {
  if shown && all[field] != null { text(all[field] ?? "", color: "#b42318") }
}

window Main() {
  state person = Person()
  state tried = false
  computed wrong = mistakes(person)
  state page = 0

  title("New customer")
  size(460, 480)
  heading("{page + 1} of {pages.length}: {pages[page]}", level: 2)
  if page == 0 {
    input(label: "Name", bind: person.name)
    Wrong(wrong, field: "name", shown: tried)
    input(label: "Birthday", placeholder: "20.5.1990", bind: person.birthday)
    Wrong(wrong, field: "birthday", shown: tried)
  }
  if page == 1 {
    input(label: "Phone", bind: person.phone)
    Wrong(wrong, field: "phone", shown: tried)
    input(label: "Email", bind: person.email)
    Wrong(wrong, field: "email", shown: tried)
    input(label: "Street", bind: person.street)
    input(label: "City", bind: person.city)
    Wrong(wrong, field: "city", shown: tried)
  }
  if page == 2 {
    checkbox(label: "Married", bind: person.married)
    if person.married {
      input(label: "Name of the partner", bind: person.partner)
      Wrong(wrong, field: "partner", shown: tried)
    }
    textarea(label: "Note", rows: 5, bind: person.note)
  }
  row {
    button("Back", disabled: page == 0, onClick: () => page -= 1)
    if page < pages.length - 1 { button("Next", kind: "main", onClick: () => page += 1) }
    else { button("Save", kind: "main", onClick: () => tried = true) }
  }
  if tried && wrong.keys().length > 0 { text("{wrong.keys().length} things are missing", color: "#b42318") }
}
```

- All parts use the same `person`. So nothing is lost when somebody goes back.
- The name of the partner is only there after a click on "Married". Ask only what you need.
- `pageOf` says on which part a field is. We use it in the next step.

## Step 3: go to the mistake

```js file customer.an
class Person {
  var name: string = ""
  var birthday: string = ""
  var phone: string = ""
  var email: string = ""
  var street: string = ""
  var city: string = ""
  var married: bool = false
  var partner: string = ""
  var note: string = ""
}

// All mistakes: the name of the field, and what is wrong.
fn mistakes(person: Person): {string: string} {
  var all: {string: string} = {}
  if person.name.trim().length < 2 { all["name"] = "Please write the name" }
  let day = time.parse(person.birthday.trim(), "d.M.yyyy") catch null
  if day == null { all["birthday"] = "Write it like 20.5.1990" }
  else if day > time.now { all["birthday"] = "This day has not come yet" }
  if person.phone.replace(" ", "").length < 7 { all["phone"] = "This number is too short" }
  if person.email.trim() != "" && !person.email.contains("@") { all["email"] = "An email has an @" }
  if person.city.trim() == "" { all["city"] = "Which city?" }
  if person.married && person.partner.trim() == "" { all["partner"] = "Please write the name" }
  return all
}

test "mistakes" {
  expect(mistakes(Person()).keys().length == 4)
  let good = Person("Sara Khan", "20.5.1990", "0300 1234567", "", "", "Lahore")
  expect(mistakes(good).keys().length == 0)
  good.birthday = "31.2.1990"
  expect(mistakes(good)["birthday"] == "Write it like 20.5.1990")
  good.married = true
  expect(mistakes(good)["partner"] != null)
}

const pages = ["Person", "Address", "More"]

// On which page is this field?
fn pageOf(field: string): int {
  return match field {
    "name", "birthday" => 0
    "phone", "email", "street", "city" => 1
    else => 2
  }
}

view Wrong(all: {string: string}, field: string, shown: bool) {
  if shown && all[field] != null { text(all[field] ?? "", color: "#b42318") }
}

window Main() {
  state person = Person()
  state tried = false
  computed wrong = mistakes(person)
  state page = 0

  async fn save() fails {
    tried = true
    let fields = wrong.keys()
    if fields.length > 0 {
      page = fields.map((field) => pageOf(field)).min() ?? 0
      return
    }
    try await file.append("people.txt", "{json.text(person)}\n")
    await message("{person.name} is saved")
    person = Person()
    tried = false
    page = 0
  }

  title("New customer")
  size(460, 480)
  heading("{page + 1} of {pages.length}: {pages[page]}", level: 2)
  if page == 0 {
    input(label: "Name", bind: person.name)
    Wrong(wrong, field: "name", shown: tried)
    input(label: "Birthday", placeholder: "20.5.1990", bind: person.birthday)
    Wrong(wrong, field: "birthday", shown: tried)
  }
  if page == 1 {
    input(label: "Phone", bind: person.phone)
    Wrong(wrong, field: "phone", shown: tried)
    input(label: "Email", bind: person.email)
    Wrong(wrong, field: "email", shown: tried)
    input(label: "Street", bind: person.street)
    input(label: "City", bind: person.city)
    Wrong(wrong, field: "city", shown: tried)
  }
  if page == 2 {
    checkbox(label: "Married", bind: person.married)
    if person.married {
      input(label: "Name of the partner", bind: person.partner)
      Wrong(wrong, field: "partner", shown: tried)
    }
    textarea(label: "Note", rows: 5, bind: person.note)
  }
  row {
    button("Back", disabled: page == 0, onClick: () => page -= 1)
    if page < pages.length - 1 { button("Next", kind: "main", onClick: () => page += 1) }
    else { button("Save", kind: "main", onClick: save) }
  }
  if tried && wrong.keys().length > 0 { text("{wrong.keys().length} things are missing", color: "#b42318") }
}
```

- With a mistake, "Save" jumps to the first part that has one. The person does not have to search.
- `json.text(person)` makes one line out of the whole object, and `file.append` puts it at the end of the file.
- After saving, a new `Person()` empties all fields at once.

## Common mistakes

| What you see | Why |
|---|---|
| only one mistake is shown, then the next | you stop at the first one. Collect all, as `mistakes` does |
| "Save" is gray, and nobody knows why | let people click it, and then say what is missing |

## Try it yourself

- Save into a table and not into a file, as in [An address book](https://asaan.devatstack.com/tutorials/55-address-book).
- Add a field for the postal code, with its check and its test.

## What you learned

Checks in one function, messages at the field, a form in parts, and jumping to the mistake.

Next: [A stopwatch and a timer](https://asaan.devatstack.com/tutorials/68-stopwatch).
