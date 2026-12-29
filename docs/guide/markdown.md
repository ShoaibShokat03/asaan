# Pages from text files: `markdown`

**This needs the next version of Asaan, after 0.9.2.**

Markdown is text with a few simple signs, such as `**bold**`. It is good for a blog, for help pages, and for comments of visitors.

```text file posts/first.md
---
date: 2026-05-31
author: Sara
---
# My first post

Hello **you**. Read [more](/about).

- one
- two
```

```text file posts/second.md
---
title: The second post
date: 2026-06-10
---
Shorter.
```

A blog is a folder with such files, and this program:

```js website
page "/" () allow public {
  for post in try await markdown.all("posts") {
    link(post.title, to: "/blog/{post.name}")
  }
}

page "/blog/{name}" (name: string) allow public {
  let post = try await markdown.read("posts/{name}.md")
  title(post.title)
  heading(post.title)
  text("By {post.values["author"] ?? "nobody"}")
  raw(post.html)
}
```

```visit
GET /
200 text/html
<a href="/blog/second">The second post</a>
<a href="/blog/first">My first post</a>

GET /blog/first
200 text/html
<h1>My first post</h1>
<p>By Sara</p>
<p>Hello <strong>you</strong>. Read <a href="/about">more</a>.</p>
<li>one

GET /blog/nothing
404 text/html
<p>This page does not exist</p>
```

- `markdown.read(path)` reads one file. If it does not exist, the visitor gets the page for 404.
- `markdown.all(folder)` gives all `.md` files of a folder. The newest `date` is first, and files without a date are last.

| Part | What it is |
|---|---|
| `post.name` | the name of the file, without `.md` |
| `post.title` | `title:` at the top of the file. Else the first line, if it starts with `# `. Else the name |
| `post.date` | `date:` at the top, as a [time](time.md), or `null` |
| `post.values["author"]` | any other value at the top, as text, or `null` |
| `post.html` | the text as HTML, for `raw(...)`. The title is not in it |
| `post.text` | the text as it was written |

## The signs

| Write | Gives |
|---|---|
| `## A heading` | a heading. `#` is the biggest, `######` the smallest |
| `**bold**`, `*italic*`, `~~old~~` | **bold**, *italic*, and text with a line through it |
| `[text](/shop)`, `https://asaan.dev` | a link |
| `[text](#a-heading)` | a link to a heading on the same page |
| `![A cat](/cat.png)` | a picture. The text is for people who cannot see it |
| `- one` or `1. one` | a list. With two spaces before it, it is a list inside the list |
| `- [x] done`, `- [ ] not done` | a list with boxes |
| `> text` | something that another person said |
| `` `code` `` | code in a line |
| ` ``` ` before and after some lines | a block of code. With a language, such as ` ```js `, it gets colours |
| `---` on a line of its own | a line across the page |

An empty line starts a new paragraph. A `\` before a sign shows the sign itself: `\*`.

A table:

```text
| Name | Price |
|------|------:|
| Tea  | 2.50  |
| Rice | 9     |
```

The second line is needed. `:` on the right puts the column on the right, and on both sides in the middle.

## Text of visitors

`markdown.toHtml(text)` is for text that is not in a file, such as a comment:

```js website
page "/say" (text: string max 2000) allow public {
  raw(markdown.toHtml(text))
}
```

```visit
GET /say?text=**Hi**%20%3Cscript%3Ealert(1)%3C/script%3E
200 text/html
<p><strong>Hi</strong> &lt;script&gt;alert(1)&lt;/script&gt;</p>
```

It is safe. HTML and scripts in the text are never run, they are only shown as text. A link can only go to `http`, `https`, `mailto`, `tel` or
your own pages. Save the text as it was written, and make the HTML when you show it.

## Good to know

- The path starts from the folder where you run the program, as with [files](files.md). A name from a visitor can never open a file outside your folder: `..`, `\`, `:` and names that start with a dot are refused.
- The files are not inside a finished program. Put the folder next to it on the server.
- Each visit reads the file again. If many people come, use a [`static page`](pages.md#a-page-that-is-made-once-static-page): `static page "/blog/{name}" (name: string) allow public every "10 minutes" { ... }`.
