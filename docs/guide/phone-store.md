# On a phone, and in the store

## On a real phone

First get the tools for Android apps. You do this only once:

```text
asaan install android
```

It downloads about 180 MB and needs 460 MB on the disk. Asaan sets everything up by itself. It asks if you agree to the [license of Google](https://developer.android.com/studio/terms). When the internet stops in the middle, run it again: what is ready stays ready.

Then make the app:

```text
asaan build apk counter.an
```

This makes `counter.apk`, an app for phones with Android 8 or newer and a 64-bit ARM processor. Most phones have one. Copy the file to the phone and open it there. Android asks once if you allow apps from this place.

### With one command

**This needs the next version of Asaan, after 0.9.4.**

With the phone at a USB cable, one command makes the app, puts it on the phone, opens it, and shows what it prints:

```text
asaan phone counter.an
```

Run it again after a change. The app keeps its data. `asaan phone check` says what is there and what to do next:

```text
Android tools:  C:/Users/Sara/AppData/Local/Asaan/android
adb:            C:/Users/Sara/AppData/Local/Asaan/android/platform-tools/adb.exe
Phone:          SM_A057F, Android 14

Everything is ready. Put your app on the phone with: asaan phone main.an
```

What it needs, once:

1. **The tool `adb`.** Download the [SDK Platform-Tools for Windows](https://developer.android.com/tools/releases/platform-tools) from Google, and put the folder `platform-tools` into `%LOCALAPPDATA%\Asaan\android`. Asaan also finds it when you have Android Studio.
2. **The phone allows it.** In the settings of the phone: "About phone", tap 7 times on "Build number". Then "Developer options", and turn on "USB debugging".
3. **The cable.** It must carry data, not only power. The phone asks once if it trusts this computer: tap "Allow".

Turn "USB debugging" off again when you are done with trying: with it, a computer that the phone trusts can do much on the phone.

### What every app has

All the parts above work on it, and tables with `on phone`, and calls to your server. Asaan tells you when your app uses something that is missing.

You write nothing for these things. Every app has them:

- **Safe areas.** Your parts stay away from the camera, the round corners, the bars of the phone and the keyboard. The field where a person writes stays visible.
- **The right keyboard** for `type: "email"`, `"number"`, `"tel"`, `"url"` and `"password"`.
- **Light or dark**, like the phone, and letters as big as the person chose.
- **Loading and mistakes.** When a new screen needs longer to open, the app shows grey shapes. When it cannot open, the app says why, with a button "Try again".
- **Long lists are fast**, because only the rows that can be seen are made.
- **Tablets:** the parts do not get wider than is good to read.
- **Few permissions:** the app asks for nothing. It can use the internet only when a screen calls your server, the microphone only with `record()`, the place only with `phone.place()`, and the steps only with `sensor("steps", ...)`.
- **Buttons and fields** are big enough for a finger and have names for people who cannot see the screen.

The first app with a table takes one or two minutes longer. The tools are in `%LOCALAPPDATA%\Asaan\android`. To remove them, delete this folder. If you have the tools in another folder, write that folder in the setting `ASAAN_ANDROID`.

- `app.name("Counter")` is the name below the icon. For a new version of your app, make `app.version("1.0.1")` higher.
- What the app prints is in the log of the phone. `asaan phone` shows it.
- An `.apk` is signed with a key for trying, in `.asaan` in your user folder. It is not for the Play Store.

## In the Play Store

The Play Store wants another file, an `.aab`. First give your app its own id, at the top of your file:

```js
app.id("com.myshop.app")
app.name("My shop")
app.version("1.0.0")

screen Main() { title("Welcome") }
```

Then make your key, only once in your life, and the file:

```text
asaan key
asaan build aab shop.an
```

This makes `shop.aab`. Send it at [play.google.com/console](https://play.google.com/console). You need an account there, which costs money once.

- **The id** can never change after the first time, and no other app in the world may have it. Best is the name of your website turned around. With `app.id`, the `.apk` has this id too.
- **The key** is in the folder `.asaan/play-store` in your user folder: `key.jks`, and its password in `password.txt`. Copy the folder to a safe place, like a USB stick. Do not give it to anyone.
- **For each new version**, write a higher number in `app.version`. The Play Store refuses the same number twice.
- The address in `app.server` must start with `https://`.
- **Reminders** can come some minutes late, because the Play Store allows exact times only for alarm clocks and calendars. A person can allow it in the settings of the phone.
- To try your app before you send it, use `asaan build apk`.

## When something does not work

| What you see | What to do |
|---|---|
| "No phone was found", "The phone does not trust this computer yet" | `asaan phone check` says what to do |
| "The tools for Android apps are not on this computer yet" | `asaan install android`, only once |
| "This app calls a `server fn`, so it must know the address of your server" | write `app.server("https://...")` at the top of your file |
| "An app in the Play Store needs its own id" | write `app.id("com.myshop.app")` |
| "You have no key for the Play Store yet" | `asaan key`, only once |
| "`confirm` does not work on a real phone yet", or `message` | take a `sheet` with a button for a question, and `toast` for a short text |
| the phone refuses to install the new version | it has the same app with another key, or a newer version. Delete the old app on the phone. Its data is deleted too |
| the app says there is no connection, but your computer has internet | the phone must reach the address in `app.server`. `localhost` does not work on a phone |
| it works on the computer, but not on the phone | look at the log of the phone, or [tell us](https://github.com/ShoaibShokat03/asaan/issues) |

## Tell people about a new version

**This needs the next version of Asaan, after 0.9.4.**

In the Play Store, new versions come by themselves. When you give the `.apk` file to people yourself, the app can say that there is a new one:

```js check
app.version("1.2")
app.update("https://myshop.com/app.json")

screen Main() {
  title("My shop")
  text("Welcome")
}
```

Put this file on your website, at that address:

```json
{
  "version": "1.3",
  "url": "https://myshop.com/myshop.apk",
  "text": "Orders are faster now."
}
```

- When the app opens, it reads the file. If the version there is higher than its own, it shows your text and the button "Get it". That opens the address in the browser. **The person installs the new version, the app never does it by itself.**
- It asks at most once a day for the same version.
- Without internet, or when the file is wrong, nothing happens.
- Both addresses must start with `https://`.
- Put the new `.apk` on your website first, then change `app.json`.
- `asaan build aab` says an error: an app in the Play Store may not do this. Leave the line out there.

## Before you give it to others

- Try it on a real phone, also turned, in the dark look, and with large letters.
- Try it without internet.
- Close it, and open it again. Is everything still there?
- Look at each button that deletes something. Does it ask first?
- Write a higher `app.version` for each new version.

**Step by step:** [Finish your app](../tutorials/23-finish-your-app.md)
