# Pictures, CSS and JavaScript files

Your website can have its own files: a logo, a video, a CSS file, a script.

## The folder `public`

Make a folder with the name `public` next to your main file:

```text
shop.an
public\logo.png
public\site.css
public\app.js
```

`public\logo.png` is now `/logo.png` on your website:

```js website
page "/" () allow public {
  stylesheet("/site.css")
  script("/app.js")
  heading("My shop")
  image("/logo.png", label: "The logo of my shop")
}
```

- Files in other folders are never sent. So your code, `.env` and the database stay private.
- These are never sent, also when they are in `public`: names that start with a dot, code (`.an`), databases, keys, `.log`, `.ini` and `.bak`.
- Capital letters must be the same: `Logo.png` is not `/logo.png`.
- One file can have at most 100 MB.
- Files from visitors do not belong here. See [Uploads](uploads.md).

## Fast pictures

With `image(...)`, Asaan does these things by itself:

- It writes the width and height of a picture in `public` (PNG, JPEG, GIF or WebP). So the browser keeps its place free, and the page does not jump.
- A phone gets a small copy of a large JPEG, PNG or WebP in `public`, and not the whole photo. A browser that knows WebP gets the copy as WebP, because that is smaller. Asaan makes each copy once and keeps it in memory. Up to 0.9.4, only on Windows. Linux and Mac need [two small libraries](images.md#good-to-know) for jpg and png.
- The first picture of a page comes at once. The others wait until the visitor is near them.

Is another picture the big one at the top? Say it:

```js website
page "/" () allow public {
  image("/logo.png", label: "The logo of my shop")
  image("/bread.jpg", label: "Fresh bread", first: true)
}
```

- For an upload, say where the file is: [`from: "uploads"`](uploads.md#the-right-size-for-each-screen). For a picture from another website, Asaan does not know the size. Give its shape: `image(photo, label: "Tea", ratio: "4:3")`.
- With a `class` or a `height`, Asaan writes no size, because your own look decides.
- Does your own CSS set only the height of all pictures? Then also write there `width: auto`.
- In `html"..."` you write the size yourself. [`asaan check --web --fix`](commands.md#is-my-website-easy-to-use---web) can do it for you.

## The icon of the website

Put `icon.svg`, `icon.png` or `favicon.ico` in `public`. Asaan uses it by itself. You do not need a `<link>`.

## In the finished program

`asaan build shop.an` puts the whole folder `public` inside `shop.exe`. You copy only that one file to the server.

`asaan run` and `asaan dev` read the folder itself. So you see a change when you load the page again. With `asaan dev`, the open page takes it by itself.

## CSS and JavaScript in your code

For a few lines you do not need a file. Paste them as they are:

```js website
page "/" (color: string = "red") allow public {
  heading("Press this")
  stylesheet(css"""
    h1 { color: {{color}}; cursor: pointer }
    """)
  script(js"""
    document.querySelector('h1').onclick = () => alert('Hello')
    """)
}
```

- `{ }` is normal here. A value from Asaan has **two** brackets: `{{color}}`.
- In JavaScript a value brings its own quotes: `const a = {{name}}`, not `'{{name}}'`.
- Text from a visitor can never become code this way.
- Every rule of your own CSS is stronger than the simple look of Asaan.

More about this: [Coming from CSS](from-css.md) and [Coming from JavaScript](from-javascript.md#raw-javascript).

## Files from other websites

`<script src="https://...">` from another website is blocked. Save the file in `public`, and use your own copy. Then your website also works when the other one is
down, and nobody else can change your code.
