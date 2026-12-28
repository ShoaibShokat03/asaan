# 17. Give your app to other people

Your [shopping list](https://asaan.devatstack.com/tutorials/16-windows-app) works on your computer. Now it gets its own icon and name, and a setup that other people can open. They do not need Asaan.

## Step 1: an icon

Make a square picture, for example in Paint: 256 pixels wide and 256 pixels high. Save it as `logo.png`, in the same folder as `shopping.an`.

## Step 2: a name and a version

Write these four lines at the top of `shopping.an`, above `class Item`. Everything below them stays as it is.

```js file top.an
app.name("Shopping list")
app.version("1.0.0")
app.icon("logo.png")
app.maker("Sara Khan")

window Main() { heading("Here is your own window") }
```

Put your own name in `app.maker`. Windows shows these texts in its list of apps.

## Step 3: a finished program

```text
asaan build shopping.an
```

This makes `shopping.exe`, with your icon. Start it with a double click. The picture is inside, so this one file is enough.

## Step 4: a setup

```text
asaan build shopping.an --installer
```

Now there is also `shopping-setup.exe`. This is the only file that you give to other people. Try it yourself first:

1. Open `shopping-setup.exe`, and install.
2. Find **Shopping list** in the start menu, and open it. Add something.
3. Open **Settings**, then **Apps**. Your app is in the list, and people can remove it there.

The installed app has its own folder, so it starts with an empty list. The file `shopping.json` stays when somebody removes the app.

## Step 5: a new version

Change something in your program, such as the text of a button. Then write a higher number:

```js file top.an
app.name("Shopping list")
app.version("1.1.0")
app.icon("logo.png")
app.maker("Sara Khan")

window Main() { heading("Here is your own window") }
```

Make the setup again, and open it. It replaces the old program, and your list is still there.

Never change `app.name` or the name of the `.exe` later. Windows would see another app, and people would have two.

## What people see

Windows shows a warning when somebody downloads your setup, because it is not signed. Tell people that you made it. A certificate that takes the warning away costs money.

## You learned

| | |
|---|---|
| `app.name`, `app.version`, `app.icon`, `app.maker` | how Windows shows your app |
| `asaan build shopping.an` | one finished program |
| `asaan build shopping.an --installer` | a setup for other people |

More is in the guide: [Windows apps](https://asaan.devatstack.com/guide/windows-apps#a-setup-for-other-people). Next: [Your first phone screens](https://asaan.devatstack.com/tutorials/18-phone-screens).
