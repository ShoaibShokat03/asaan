# Sockets: talking both ways

With a normal `api`, the browser asks and the server answers. With a **socket**, the line stays open, and both can speak at any time. You need this for a chat or a
game.

```js check
class User {
  id: int
  name: string
  email: string
  secret passwordHash: string
}
table users of User {
  id: auto
  email: unique, max 255
}

socket "/chat" (message: string) allow user {
  open { send("Welcome {user.name}") }
  message { sendAll("{user.name}: {message}") }
  close { log.info("Left") }
}
```

| Part | When it runs |
|---|---|
| `open { }` | somebody connects |
| `message { }` | a message comes in. It is in the input, here `message` |
| `close { }` | the line is closed |

| Write | Does |
|---|---|
| `send(text)` | sends to this visitor |
| `sendAll(text)` | sends to everybody who is connected to this socket |

`allow` works as in an `api`: `allow public`, `allow user`, `allow role("admin")` or `allow token`.

## In the browser

```js website
page "/" () allow public {
  heading("Chat")
  raw(html"""
<div id="all"></div>
<input id="text" aria-label="Message">
<button id="send">Send</button>
<script>
  const line = new WebSocket(location.origin.replace("http", "ws") + "/chat")
  line.onmessage = (event) => {
    const p = document.createElement("p")
    p.textContent = event.data
    document.getElementById("all").append(p)
  }
  document.getElementById("send").onclick = () => {
    const box = document.getElementById("text")
    line.send(box.value)
    box.value = ""
  }
</script>
    """)
}
```

Use `textContent` and never `innerHTML` for a message. Then nobody can send code to the others.

## Good to know

- Messages are not kept. Save them in the [database](database.md) when people should see old ones.
- A message that breaks a rule of the socket, such as `message: string max 500`, ends the connection. To answer kindly instead, leave out the rule and use `if`.
- Check a message before you send it on, for example its length.
- The connection can break, for example on a phone. Then the browser must connect again.
- Do you only send from the server to the browser? Then [live messages](server.md#live-messages) are simpler.

**Step by step:** [A chat](../tutorials/12-chat.md)
