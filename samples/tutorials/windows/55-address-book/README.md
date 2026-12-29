# 55. An address book with a second window

One window for the list, one to change a contact: most programs in an office work like that. You learn to give an object to another window, to check what people write, and to save a list for Excel.

Do [A to-do list that stays](https://asaan.devatstack.com/tutorials/54-to-do-list) first.

## Step 1: add and show

```js file contacts.an
class Contact {
  id: int
  var name: string
  var phone: string
  var email: string
  var city: string
}

table contacts of Contact {
  id: auto
  name: max 80
  phone: max 30
  email: max 255
  city: max 60
}

async fn allContacts(): [Contact] fails { return try await db.all<Contact>(sort: "name") }

window Main() {
  load contacts = allContacts()
  state name = ""
  state phone = ""

  async fn add() fails {
    try await db.insert<Contact>(name: name.trim(), phone: phone.trim(), email: "", city: "")
    name = ""
    phone = ""
    contacts = try await allContacts()
  }

  title("Address book")
  size(620, 460)
  row {
    input(label: "Name", bind: name)
    input(label: "Phone", bind: phone)
    button("Add", kind: "main", disabled: name.trim() == "", onClick: add)
  }
  table(["Name", "Phone"], contacts, row: (one) => [one.name, one.phone], label: "Contacts")
}
```

## Step 2: a window to change a contact

```js file contacts.an
class Contact {
  id: int
  var name: string
  var phone: string
  var email: string
  var city: string
}

table contacts of Contact {
  id: auto
  name: max 80
  phone: max 30
  email: max 255
  city: max 60
}

async fn allContacts(): [Contact] fails { return try await db.all<Contact>(sort: "name") }

// What is wrong with this contact, or null.
fn problem(contact: Contact): string? {
  if contact.name.trim().length < 2 { return "Please write a name" }
  if contact.phone.trim() == "" && contact.email.trim() == "" { return "Write a phone number or an email" }
  if contact.email.trim() != "" && !contact.email.contains("@") { return "This is not an email address" }
  return null
}

test "problem" {
  expect(problem(Contact(0, "Ali", "0300", "", "")) == null)
  expect(problem(Contact(0, "Ali", "", "ali", "")) == "This is not an email address")
}

// All windows look at this one object.
class Book {
  var contacts: [Contact]
  async fn read() fails { this.contacts = try await allContacts() }
}

window Main() {
  load first = allContacts()
  state book = Book(first)
  state chosen: Contact? = null
  title("Address book")
  size(620, 460)
  table(["Name", "Phone", "Email", "City"], book.contacts,
    row: (one) => [one.name, one.phone, one.email, one.city],
    bind: chosen,
    onOpen: (one) => Edit(book, one).open(),
    label: "Contacts")
  row {
    button("New", key: "Ctrl+N", onClick: () => Edit(book, Contact(0, "", "", "", "")).open())
    button("Change", disabled: chosen == null, onClick: () => { if chosen != null { Edit(book, chosen).open() } })
  }
}

window Edit(book: Book, contact: Contact) {
  // A copy: "Cancel" must leave the contact as it was.
  state now = Contact(contact.id, contact.name, contact.phone, contact.email, contact.city)
  state tried = false
  computed wrong = problem(now)

  async fn save() fails {
    tried = true
    if wrong != null { return }
    if now.id == 0 { try await db.insert<Contact>(name: now.name.trim(), phone: now.phone.trim(), email: now.email.trim(), city: now.city.trim()) }
    else { try await db.update<Contact>(now.id, name: now.name.trim(), phone: now.phone.trim(), email: now.email.trim(), city: now.city.trim()) }
    try await book.read()
    close()
  }
  async fn remove() fails {
    if !(await confirm("Delete {contact.name}?")) { return }
    try await db.delete<Contact>(contact.id)
    try await book.read()
    close()
  }

  title(if contact.id == 0 { "New contact" } else { contact.name })
  size(420, 400)
  input(label: "Name", bind: now.name)
  input(label: "Phone", bind: now.phone)
  input(label: "Email", bind: now.email)
  input(label: "City", bind: now.city)
  if tried && wrong != null { text(wrong, color: "#b42318") }
  row {
    button("Save", kind: "main", onClick: save)
    button("Cancel", onClick: () => close())
    if contact.id != 0 { button("Delete", onClick: remove) }
  }
}
```

Click "New", and press "Save" at once. The window says what is missing.

- `Edit(book, one).open()` opens a second window, and gives it two things: the book, and the contact.
- `class Book` holds the list. Both windows have the **same** object. When the second window reads the list again, the first one shows it. The field must be `var`.
- `now` is a copy of the contact. The person writes into the copy. So "Cancel" needs to do nothing: the old contact was never touched.
- `problem` is a normal function, and it has a test. It gives the first mistake, or `null`.
- `tried` is false until the first "Save". A window that shows a red text before you have written anything is rude.
- One window does two jobs: a new contact has the `id` 0.

## Step 3: search, and save for Excel

```js file contacts.an
class Contact {
  id: int
  var name: string
  var phone: string
  var email: string
  var city: string
}

table contacts of Contact {
  id: auto
  name: max 80
  phone: max 30
  email: max 255
  city: max 60
}

async fn allContacts(): [Contact] fails { return try await db.all<Contact>(sort: "name") }

// What is wrong with this contact, or null.
fn problem(contact: Contact): string? {
  if contact.name.trim().length < 2 { return "Please write a name" }
  if contact.phone.trim() == "" && contact.email.trim() == "" { return "Write a phone number or an email" }
  if contact.email.trim() != "" && !contact.email.contains("@") { return "This is not an email address" }
  return null
}

test "problem" {
  expect(problem(Contact(0, "Ali", "0300", "", "")) == null)
  expect(problem(Contact(0, "Ali", "", "ali", "")) == "This is not an email address")
}

// All windows look at this one object.
class Book {
  var contacts: [Contact]
  async fn read() fails { this.contacts = try await allContacts() }
}

window Main() {
  load first = allContacts()
  state book = Book(first)
  state chosen: Contact? = null
  state word = ""
  computed found = book.contacts.filter((one) => "{one.name} {one.phone} {one.email} {one.city}".lower().contains(word.trim().lower()))

  async fn save() fails {
    let path = await chooseSaveFile("contacts.csv")
    if path == null { return }
    let rows = book.contacts.map((one) => [one.name, one.phone, one.email, one.city])
    try await file.write(path, csv.write([["Name", "Phone", "Email", "City"], ...rows]))
    await message("{rows.length} contacts are saved")
  }

  title("Address book")
  size(620, 460)
  input(label: "Search", placeholder: "A name, a number or a city", bind: word)
  table(["Name", "Phone", "Email", "City"], found,
    row: (one) => [one.name, one.phone, one.email, one.city],
    bind: chosen,
    onOpen: (one) => Edit(book, one).open(),
    label: "Contacts")
  row {
    button("New", key: "Ctrl+N", onClick: () => Edit(book, Contact(0, "", "", "", "")).open())
    button("Change", disabled: chosen == null, onClick: () => { if chosen != null { Edit(book, chosen).open() } })
    button("Save as CSV", disabled: book.contacts.length == 0, onClick: save)
  }
}

window Edit(book: Book, contact: Contact) {
  // A copy: "Cancel" must leave the contact as it was.
  state now = Contact(contact.id, contact.name, contact.phone, contact.email, contact.city)
  state tried = false
  computed wrong = problem(now)

  async fn save() fails {
    tried = true
    if wrong != null { return }
    if now.id == 0 { try await db.insert<Contact>(name: now.name.trim(), phone: now.phone.trim(), email: now.email.trim(), city: now.city.trim()) }
    else { try await db.update<Contact>(now.id, name: now.name.trim(), phone: now.phone.trim(), email: now.email.trim(), city: now.city.trim()) }
    try await book.read()
    close()
  }
  async fn remove() fails {
    if !(await confirm("Delete {contact.name}?")) { return }
    try await db.delete<Contact>(contact.id)
    try await book.read()
    close()
  }

  title(if contact.id == 0 { "New contact" } else { contact.name })
  size(420, 400)
  input(label: "Name", bind: now.name)
  input(label: "Phone", bind: now.phone)
  input(label: "Email", bind: now.email)
  input(label: "City", bind: now.city)
  if tried && wrong != null { text(wrong, color: "#b42318") }
  row {
    button("Save", kind: "main", onClick: save)
    button("Cancel", onClick: () => close())
    if contact.id != 0 { button("Delete", onClick: remove) }
  }
}
```

- The search joins all fields to one text, and looks for the word in it.
- `chooseSaveFile` only asks where. `file.write` writes.
- `csv.write` makes the text of the file. It puts quotes around a name like `Khan, Sara`, so that the comma does not make a new column.

## Common mistakes

| What you see | Why |
|---|---|
| "Cancel" does not take the change back | the fields were bound to the contact itself, and not to a copy |
| the first window shows the old name | read the list again after saving, into the object that both windows have |
| `contacts` does not exist in a class | inside a class, write `this.contacts` |

## Try it yourself

- Read a CSV file back in, with `chooseFile("csv")` and `csv.read`.
- Show how many contacts live in each city.

## What you learned

More than one window, an object for both, a copy for "Cancel", checks with a good message, and CSV.

Next: [A cash book](https://asaan.devatstack.com/tutorials/56-cash-book).
