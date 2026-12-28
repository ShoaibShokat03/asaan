# 3. A program that saves notes in a file

Until now, a program forgot everything when it ended. This one remembers. You learn to use classes, lists, files and JSON.

## Step 1: what is a note?

A note has a text, and it can be done or not. Such a thing with fields is a class. Make a file `notes.an`:

```js file notes.an
class Note {
  text: string
  var done: bool = false
}

let note = Note("Buy milk")
print(note.text)
print(note.done)
```

```output
Buy milk
false
```

`Note("Buy milk")` makes one note. `done` has a default value, so you can leave it out. It says `var`, because it will change later.

## Step 2: a list of notes

```js file notes.an
class Note {
  text: string
  var done: bool = false
}

fn show(notes: [Note]) {
  for i, note in notes {
    let mark = if note.done { "x" } else { " " }
    print("{i + 1}. [{mark}] {note.text}")
  }
}

var notes: [Note] = []
notes.add(Note("Buy milk"))
notes.add(Note("Call Sara"))
notes[0].done = true
show(notes)
```

```output
1. [x] Buy milk
2. [ ] Call Sara
```

- `[Note]` means: a list of notes. An empty list needs its type.
- The first item of a list has the number 0, so `notes[0]` is the first note. For people we show `i + 1`.

## Step 3: save them

A file holds text. `json.text` makes text from the list, and `file.write` saves it. JSON is a common way to write data as text.

```js file notes.an
class Note {
  text: string
  var done: bool = false
}

async fn save(notes: [Note]) fails {
  try await file.write("notes.json", json.text(notes))
}

let notes = [Note("Buy milk"), Note("Call Sara", done: true)]
try await save(notes)
print(try await file.read("notes.json"))
```

```output
[{"text":"Buy milk","done":false},{"text":"Call Sara","done":true}]
```

Look in your folder. There is a new file, `notes.json`. You can open it with Notepad.

- Work with files takes time, so it needs `await`. A function with `await` inside is an `async fn`.
- The disk can be full, so it can also fail. `try` passes the error on.

## Step 4: read them again

The first time, there is no file yet. Then the program starts with an empty list. Delete `notes.json` now, to see the first time:

```text
del notes.json
```

```js file notes.an
class Note {
  text: string
  var done: bool = false
}

async fn load(): [Note] fails {
  if !(await file.exists("notes2.json")) { return [] }
  return try json.parse<[Note]>(try await file.read("notes2.json"))
}

async fn save(notes: [Note]) fails {
  try await file.write("notes2.json", json.text(notes))
}

var notes = try await load()
notes.add(Note("Note number {notes.length + 1}"))
try await save(notes)

for note in notes { print(note.text) }
```

This program uses the file `notes2.json`. Run it:

```output
Note number 1
```

Run it again. It remembers:

```output
Note number 1
Note number 2
```

`json.parse<[Note]>` reads the text, and gives a list of notes. It checks every field. If somebody wrote something wrong in the file, you get a clear message.

## Step 5: a list of things to do

A program can ask you with [`input`](https://asaan.devatstack.com/guide/keyboard). Here we use a second file, `todo.txt`, as the place where you write. Each line is one command:

```text file todo.txt
add Buy milk
add Call Sara
done 1
add Learn Asaan
done 9
jump
```

The program reads the commands, changes the notes, and saves them:

```js file notes.an
class Note {
  text: string
  var done: bool = false
}

async fn load(): [Note] fails {
  if !(await file.exists("my-notes.json")) { return [] }
  return try json.parse<[Note]>(try await file.read("my-notes.json"))
}

async fn save(notes: [Note]) fails {
  try await file.write("my-notes.json", json.text(notes))
}

fn show(notes: [Note]) {
  for i, note in notes {
    let mark = if note.done { "x" } else { " " }
    print("{i + 1}. [{mark}] {note.text}")
  }
}

// Gives the list after this command.
fn follow(notes: [Note], line: string): [Note] fails {
  var result = notes
  if line.startsWith("add ") {
    result.add(Note(line.replace("add ", "").trim()))
    return result
  }
  if line.startsWith("done ") {
    let number = try int.parse(line.replace("done ", "").trim())
    let note = result.get(number - 1)
    if note == null { fail "There is no note {number}" }
    note.done = true
    return result
  }
  fail "I do not know this: {line}"
}

fn main() {
  var notes = await load() catch err {
    print("The notes could not be read: {err.message}")
    return
  }
  let text = await file.read("todo.txt") catch ""
  for line in text.replace("\r", "").split("\n") {
    if line == "" { continue }
    notes = follow(notes, line) catch err {
      print(err.message)
      continue
    }
  }
  await save(notes) catch err { print("The notes could not be saved: {err.message}") }
  show(notes)
}

test "add and done" {
  var notes = try follow([], "add Buy milk")
  expect(notes.length == 1)
  notes = try follow(notes, "done 1")
  expect(notes[0].done)
}

test "a wrong number" {
  var message = ""
  follow([], "done 1") catch err { message = err.message }
  expect(message == "There is no note 1")
}
```

```output
There is no note 9
I do not know this: jump
1. [x] Buy milk
2. [ ] Call Sara
3. [ ] Learn Asaan
```

- `get` gives the note, or `null` when there is no such number. After the check with `if note == null`, the program can use it.
- `follow` does not touch any file. So the tests can try it without changing your notes: `asaan test notes.an`.
- A bigger program is easier to read with `fn main()`. There the program starts.

```tests
ok    add and done
ok    a wrong number

2 passed, 0 failed
```

After a run, empty `todo.txt`. Otherwise the next run adds the same notes again.

## Try it yourself

- Ask for the next command with [`input`](https://asaan.devatstack.com/guide/keyboard), and not from a file.
- Add a command `remove 2`. `list.remove(position)` removes an item. Check first if the position is there.
- Let the program empty `todo.txt` at the end, with `file.write("todo.txt", "")`.

## What you know now

Classes, lists of objects, `async fn` and `await`, saving and reading with JSON, `null`, and `main`.

**Next:** [Your first website](https://asaan.devatstack.com/tutorials/4-first-website)
