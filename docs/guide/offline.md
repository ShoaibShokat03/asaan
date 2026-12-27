# On a phone, and without internet

## Install the website on a phone

People can keep your website on their phone like an app, with its own picture and without the bar of the browser. Put a square picture, best 512 x 512, in the folder `public`:

```js
app.start(name: "My shop", install: "icon.png")
```

On Android, Chrome then offers to install it. On an iPhone, people choose **Share** and then **Add to Home Screen**. It needs [`https`](online.md). For an iPhone, the picture must be a `.png`.
This is still your website, not an app from a store.

## A page that opens without internet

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
