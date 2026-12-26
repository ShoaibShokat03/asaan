# TCP and UDP

Most programs need only [`http`](http.md) and [sockets](sockets.md). Use this page for other kinds of servers and devices: a printer, a game, a sensor.

## A server and a visitor: TCP

```js
import { connect, listen, Connection } from "asaan/net"

// One visitor: gives each line back
async fn talk(visitor: Connection) fails {
  while true {
    let line = try await visitor.readLine()
    if line == null { return }
    try await visitor.write("You said {line}\n")
  }
}

async fn ask(port: int, text: string): string? fails {
  let server = try await connect("localhost", port)
  defer server.close()
  try await server.write("{text}\n")
  return try await server.readLine(seconds: 5)
}

async fn visit(port: int, end: fn()) fails {
  print(try await ask(port, "hello") ?? "nothing")
  end()
}

let server = try listen(0)
try await all(server.serve(talk), visit(server.port, () => server.close()))
```

```output
You said hello
```

- `listen(4000)` opens a port. Port 0 takes a free one, and `server.port` says which.
- Only this computer can reach it. For all others, write `listen(4000, address: "0.0.0.0")`.
- `await server.serve(talk)` calls your function for each visitor, up to 200 at the same time. For more: `most: 1000`. An error in one visit is printed, and
  the others go on. After your function, the connection is closed.
- `await server.accept()` gives only the next visitor. Then you close it yourself.

| On a connection | |
|---|---|
| `try await c.write("text")` | send text. `writeBytes(data)` sends [bytes](files.md) |
| `try await c.readLine()` | one line, or `null` when the other side has ended |
| `try await c.readAll()` | all, until the other side ends |
| `try await c.readBytes()` | what is there now. Its `length` is 0 when the other side has ended |
| `c.address` | who it is |
| `c.close()` | end it |

Each `read` waits as long as needed. `seconds: 10` fails when nothing comes in that time.

**The text is not encrypted.** Do not send passwords over TCP to another computer. For websites, `http` does this for you.

## Short messages: UDP

UDP sends one message, without a connection. It is fast, but a message can get lost, and nobody tells you.

```js
import { openUdp } from "asaan/net"

let sender = try openUdp()
let receiver = try openUdp()
try await sender.send("127.0.0.1", receiver.port, "21 degrees")
let message = try await receiver.receive(seconds: 5)
print("{try message.text()} from {message.host}")
sender.close()
receiver.close()
```

```output
21 degrees from 127.0.0.1
```

`openUdp(5000)` uses a fixed port. To hear other computers, write `openUdp(5000, address: "0.0.0.0")`. UDP uses only addresses such as `192.168.1.5` (IPv4).
