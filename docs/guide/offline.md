# A page that opens without internet

On a train or in the mountains, the internet can be gone. Choose the pages that must open anyway:

```js website check
offline "/notes"

page "/notes" () allow public {
  heading("Phone numbers for help")
  text("Doctor: 1122")
}
```

- The visitor must open your website once with internet. The browser then keeps the page.
- With internet, the visitor gets the new page. Without it, they see the last one.
- It only works for pages with `allow public`. A private page would stay on the computer, also after the user signs out.
- A form cannot send anything without internet. A call to a `server fn` fails with `network`, so use `catch`.
- It needs [`https`](online.md), or `localhost`.
