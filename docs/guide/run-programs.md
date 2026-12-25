# Running other programs

Your program can start another program, such as `git` or `ffmpeg`, and read what it writes. This works on Windows only, for now.

```js check
let result = try await program.run("git", ["log", "-1"])
print(result.text)
```

The first input is the name of the program. The second is a list of words for it, each word as its own text. You can leave out the list.

## What comes back

| Part | What it is |
|---|---|
| `result.code` | the number that the program gave at its end. 0 mostly means: all was fine |
| `result.text` | everything that it wrote |
| `result.errors` | everything that it wrote as errors |

A code that is not 0 is a normal answer, and not an error. So look at it yourself:

```js check
let result = try await program.run("git", ["status"])
if result.code == 0 {
  print(result.text)
} else {
  print("Git says: {result.errors}")
}
```

In your own functions, the type of the result is `ProgramResult`. It cannot go to a visitor. Send the parts that you need, like `result.text`.

## Folder and time

```js check
let result = try await program.run("git", ["log", "-1"], folder: "site", timeoutMs: 10000)
print(result.text)
```

- `folder` is where the program works. Without it, that is the folder of your own program.
- `timeoutMs` is how long it can take, in milliseconds. Without it, that is 30 seconds. Then the program is stopped, with all that it started.

While you wait, your website goes on for the other visitors.

## When it fails

`program.run` can fail, so it needs `try` or `catch`. It fails when:

- the program is not there, or cannot start
- the `folder` is not there
- it takes too long
- it writes more than 10 MB

```js check
let result = await program.run("git", ["log", "-1"]) catch err {
  print("Git did not work: {err.message}")
  return
}
print(result.text)
```

## Where the program is found

- `"git"` is looked for in the folders of `PATH`, as in your terminal. The folder where you are now is never used, so a strange file there cannot take its place.
- `"./tools/convert.exe"` is your own file. The path starts from the folder where you run your program.

You can leave out `.exe`.

## Text from a visitor

There is no command line that is read as commands. Every text in the list stays **one word**, also when it has spaces, quotes or `&`. So a visitor cannot
add a second command.

```js website
class User {
  id: int
  email: string
  secret passwordHash: string
  role: string = "user"
}
table users of User { id: auto }

api GET "/log" (branch: string): string fails allow role("admin") {
  if branch.startsWith("-") { fail PublicError("This name is not correct") }
  let result = try await program.run("git", ["log", "-1", branch])
  return result.text
}
```

Three things are still your work:

- **A word that starts with `-` can be an option** of the other program. Refuse it, as above. Many programs also know `"--"`: all words after it are not options.
- **Do not let everybody start programs.** Each one needs memory and time. Use `allow user` or `allow role`, and a [`limit`](server.md#not-too-many-requests-limit).
- **Do not start `cmd` or `powershell` with text of a visitor.** They read their words as commands. Asaan warns you when you start one.

The name of the program must be written in your code. It can be a `const`, but never a value that a visitor sends.

## Common mistakes

```js
let result = try await program.run("git log -1")
print(result.text)
```

```error
Error: The name of the program cannot have a space
  in hello.an, line 1, column 36

    1 | let result = try await program.run("git log -1")
      |                                    ^^^^^^^^^^^^

  Help: Put each word after the name in the list, like: program.run("git", ["log", "-1"])
```

| You wrote | Write this |
|---|---|
| `program.run("git", "log")` | `program.run("git", ["log"])` |
| `program.run("tool.bat")` | the `.exe` that this file starts. `.bat` and `.cmd` files are refused, because Windows reads their words as commands |
| `program.run("dir")` | [`file.list(".")`](files.md). `dir` and `echo` are not programs, but parts of the terminal |
| `exec(...)`, `shell_exec(...)`, `child_process` | `program.run(...)` |

It runs on the server only, never in the browser. In a [live screen](live-screens.md), put it in a `server fn`.
