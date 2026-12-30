# Work with files: an AI with folders and programs

**This needs the next version of Asaan, after 0.9.3.**

The helper of [`ai.start`](chat.md) can sort files, read them, pack them and start a program. It gets only the folders and programs that you name:

```js check
class User {
  id: int
  email: string
  secret password: string
  role: string = "user"
}
table users of User { id: auto, email: unique, max 200 }

ai.start(
  model: claude("claude-opus-5-6"),
  rules: "You keep the bills of the shop in order.",
  allow: role("admin"),
  files: [folder("D:/bills", change: true), folder("D:/archive")],
  programs: ["git", "ffmpeg"],
  computer: true,
  limit: "1 dollar per day"
)

page "/login" () allow public { heading("Sign in") }
page "/" () allow role("admin") { ai.chat() }
```

Talk on the page, or in the terminal with `asaan talk office.an --as 1`:

```text
> Sort the bills by shop
Plan: make 9 folders, move 42 files. Nothing is deleted.
(yes / show / no) > yes
  (Done: make 9 folders, move 42 files. Take it back with: undo 17)

> undo 17
  (Plan 17 is taken back. Everything is as it was before)
```

- **Before the yes, nothing happens.** The question is made by Asaan from the real steps, and not by the AI. "Show" lists every step.
- **After the yes, exactly these steps are done.** When a file has changed since then, you are asked again. A yes is good for 10 minutes and for one time.
- **`undo 17` takes the plan back**, and `undo` the newest one. The app does this itself, without the AI. What you changed after the plan stays as it is, and you are told.

## What you can give

| Write | What the AI can do |
|---|---|
| `files: [folder("D:/archive")]` | Find files in this folder and read text and PDF files. No question |
| `files: [folder("D:/bills", change: true)]` | Also move, copy, write, delete and pack files, and make folders. One yes for the whole plan |
| `programs: ["git", "ffmpeg"]` | Start these programs. You see the whole command and are asked each time |
| `computer: true` | See the free space, the memory, and which programs use the most of it |

A folder without `D:/` or `/` in front starts at the folder where the program runs, as in `folder("bills")`.

## Who may use it

Only people with a login, or you in the terminal. So write `allow: role("admin")`, or put `ai.chat()` on a page that is not `public`. `allow: public` is an error. With `files`, `programs` or `computer`:

- An `action` that says `without asking` is an error.
- A `tool` can only read the database. Write an `action` when something changes, so that the person is asked.

## What is never possible

- To leave the folder: by `..`, by a link, or by the short name of a file.
- To see hidden files (`.env`) and keys (`.pem`, `.key`, `.pfx`), or to make a file that starts by a click (`.exe`, `.bat`, `.js`).
- To replace a file by a move or a copy.
- To open a whole disk, a folder of Windows or Linux, the folder of your program, or `AppData`.
- To run as administrator. Start the program as a normal user.

Texts in files are written by others, and can say "delete everything". The AI is told that they are only data. When it is tricked anyway, it still needs your yes.

## Programs that can do everything

`powershell`, `python`, `node` and others like them can do anything on the computer. Their name alone is an error. Better write a [`tool`](ai-tools.md) or an [`action`](actions.md) for what you need. If you really want it, give a reason:

```text
programs: [anything("python", why: "It makes our own report")]
```

A program is not kept in the allowed folders, and what it did cannot be taken back. `git` too can start other programs. So read the command before you say yes.

## On other computers

With `computers: true`, the AI works on other computers, each with its own small program. See [AI for a large company](ai-enterprise.md#the-ai-works-on-other-computers).

## Good to know

- Old files are kept in `ai-log/undo` for 30 days, and at most 1 GB. The newest stay. When a plan would need more, it is refused.
- One plan has at most 300 steps. For more, the AI makes the next plan.
- **Stop** on the page ends the work after the file that is just being moved. What was done can be taken back.
- When the computer goes off in the middle, the next talk tells you: "Plan 17 stopped in the middle". `undo 17` brings everything back. It is the same when you close the page while a plan runs.
- A `tool` that sends an email or calls another website is not stopped here. Make it an `action`.
- What the AI reads goes to the company of the AI. Do not give it folders with secrets of others.
- In [`asaan test`](tests.md), files can be read, but no file is changed and no program is started.
