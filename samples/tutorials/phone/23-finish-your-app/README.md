# 23. Finish your app

Your app works in the phone on your computer. Now it gets its own icon and color, goes onto a real Android phone, and you make the file for the Play Store. You need a computer with Windows, and a phone with Android 8 or newer.

## Step 1: a name, an icon and a color

Make a new folder with a picture `logo.png`, best 512 by 512, and a file `water.an`:

```js file water.an
app.name("Water")
app.icon("logo.png")
app.color("#0a5c4c")
app.version("1.0.0")

screen Main() {
  state cups = 0

  title("Water")
  card("Today") {
    heading("{cups} of 8 cups")
    progress(float(cups), label: "Your goal", max: 8)
    button("Drink a cup", kind: "main", icon: "cup", onClick: () => {
      cups += 1
      if cups == 8 { celebrate() }
    })
  }
}
```

- `app.name` is the name below the icon on the phone.
- Asaan makes the round icon from your picture, and also the first picture that is shown while the app starts. Leave some space around your logo, because the corners are cut off.
- `app.color` is the color of buttons, switches and the first picture.

Try it with `asaan run water.an`. Press F2, F3 and F4: a larger phone, a turned one, and the dark look. Everything must be easy to read in all of them.

## Step 2: onto your phone

Get the tools for Android once. They are about 180 MB:

```text
asaan install android
```

Then make the app:

```text
asaan build apk water.an
```

This makes `water.apk`. Send it to your phone, for example with a USB cable, open it there, and tap **Install**. Android asks once if you allow apps from this place.

To give the app to friends, send them the same file. For a new version, write a higher number in `app.version`, make the file again, and install it over the old one. The data on the phone stays.

## Step 3: look at it on the phone

Some things you see only on a real phone. Try these before you give it to others:

- Turn the phone, and use the dark look.
- Make the letters larger in the settings of the phone.
- Turn off the internet, when your app has a server.
- Go back with the back button from each screen.
- Close the app and open it again. Is the data still there?

## Step 4: the file for the Play Store

The Play Store wants an id for your app, a key, and another kind of file. Write the id at the top of your program:

```js file water.an
app.id("com.myname.water")
app.name("Water")
app.icon("logo.png")
app.color("#0a5c4c")
app.version("1.0.0")

screen Main() {
  state cups = 0

  title("Water")
  card("Today") {
    heading("{cups} of 8 cups")
    progress(float(cups), label: "Your goal", max: 8)
    button("Drink a cup", kind: "main", icon: "cup", onClick: () => {
      cups += 1
      if cups == 8 { celebrate() }
    })
  }
}
```

**Choose the id well.** It can never change, and no other app in the world may have it. Best is the name of your own website turned around: `myname.com` gives `com.myname.water`.

Now make your key. You do this once in your life:

```text
asaan key
```

**Keep this key safe.** It is in the folder `.asaan/play-store` in your user folder. Copy the folder to a USB stick, and give it to nobody. With this key the Play Store knows that a new version is really from you.

Then make the file:

```text
asaan build aab water.an
```

This makes `water.aab`.

## Step 5: send it

You need an account at [play.google.com/console](https://play.google.com/console), which costs money once. Google asks for these things there:

- the file `water.aab`
- a name, a short text, and pictures of your app
- a page about privacy: what your app knows about a person, and who gets it. A `page` on your own website is enough
- some questions about the content, and for whom the app is

Google looks at each app before others can get it. A new account may have to try the app with some people first. The rules change, so read them there.

The makers of Asaan did not send an app to the Play Store yet. The file is made in the way that Google describes, but you may be the first one. When something does not work, [tell us](https://github.com/ShoaibShokat03/asaan/issues).

There are no apps for the iPhone yet.

## What you learned

| | |
|---|---|
| `app.name`, `app.icon`, `app.color` | how the app looks on the phone |
| `asaan build apk water.an` | an app for your phone and your friends |
| `app.id`, `asaan key` | who you are for the Play Store |
| `asaan build aab water.an` | the file for the Play Store |

More is in the guide: [Phone apps](https://asaan.devatstack.com/guide/phone-apps). Next: [A step counter](https://asaan.devatstack.com/tutorials/24-step-counter).
