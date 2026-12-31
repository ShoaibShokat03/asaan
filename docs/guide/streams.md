# Streams: a long answer in pieces

Normally an `api` makes the whole answer, and then sends it. With `stream`, you send it piece by piece:

```js website check
api GET "/numbers" (): stream allow public {
  for i in 1..1000 { await send("{i}\n") }
}
```

- `await send(text)` sends one piece. It waits when the visitor is slow.
- The visitor sees the first piece at once.
- The whole answer is never in the memory. So it can be very long.
- A mistake in the middle can only break the connection, because the first piece is already sent. So check everything before the first `send`.

Use it for a big list, or for work that shows its progress.

| You want | Use |
|---|---|
| a normal answer | an [`api`](api.md) with a type |
| a list as a file for Excel | [`sendCsv`](server.md#other-answers) |
| a file from the disk | [`sendFile`](uploads.md#show-the-files). It already sends in pieces |
| many files as one ZIP file | [`sendZip`](zip-and-excel.md#send-many-files-as-one-zip-file). It makes the file while it sends it |
| messages when something happens | [live messages](server.md#live-messages) or a [socket](sockets.md) |
