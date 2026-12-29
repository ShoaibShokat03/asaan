# How is my website doing? `/-numbers`

**This needs the next version of Asaan, after 0.9.2.**

Asaan can show the numbers of a running website: visits, slow pages, errors and memory. Write a long random text in [`.env`](env.md), with at least 20 characters:

```text
NUMBERS_KEY=write-a-long-text-that-nobody-can-guess
```

Now open `/-numbers` in the browser. It asks for a name and a password. The name can be anything, and the password is the key.

Without `NUMBERS_KEY`, the page does not exist.

Programs such as Prometheus and Grafana can read the same address. They send the key like this:

```text
Authorization: Bearer write-a-long-text-that-nobody-can-guess
```

- With several cores, the page counts all of them together.
- The numbers start again at 0 when the program starts again.
- Use it only over [`https`](https.md), so that nobody can read the key on the way.
