# Phone apps

You write the screens of a phone app with `screen`, and see them in a phone on your computer. The buttons and fields are real ones. There is no browser and no web page inside.

This part is new. The phone on your computer works on Windows, and you make the app for a real Android phone there too, see [On a phone, and in the store](phone-store.md). There are no apps for the iPhone yet. Screens can also [ask your server, with a login](phone-backend.md).

```js check
screen Main() {
  title("Counter")
  state count = 0

  heading("Count: {count}")
  button("Add", kind: "main", onClick: () => count += 1)
}
```

![The app with the title Counter, the words Count: 3 and the button Add](../../website/public/phone/counter.webp)

This is the picture of it, in the phone on a computer. All pictures in these pages are made there.

Try it with `asaan run counter.an`. With `asaan dev counter.an` the phone opens again after every change.

The app starts with the screen `Main`. When `count` changes, the screen changes by itself, as in a [page](live-screens.md).

To learn it step by step, start with [Your first phone screens](../tutorials/18-phone-screens.md). Many more follow, up to a complete business with a website, a server and an app.

## The phone on your computer

| Key | What it does |
|---|---|
| Escape | goes back, like the back button of a phone |
| F2 | a larger phone, and small again |
| F3 | turns the phone |
| F4 | changes between light and dark |

The X of the window closes the whole app.

Your computer has no camera, no step sensor and no finger. So the phone shows a button or a question in their place. Movement and some colors are only on a real phone.

## The pages about phone apps

1. [Parts of a phone screen](phone-parts.md): buttons, fields, lists, charts
2. [Moving between screens](phone-screens.md): open, close, tabs
3. [Ready screens](phone-ready.md): sign in, settings, notices, welcome, about
4. [Lists with details and a form](phone-records.md): `records`, from a table
5. [The look of an app](phone-look.md): color, icon, dark, Urdu
6. [Saving on the phone](phone-saving.md): tables without internet
7. [Notifications and reminders](phone-reminders.md)
8. [Camera, photos and sound](phone-camera.md)
9. [Sensors and the phone](phone-sensors.md): steps, compass, place, sharing
10. [A server for your app](phone-backend.md): accounts, your data on every phone
11. [On a phone, and in the store](phone-store.md): .apk, the Play Store

## I want to ...

| I want to | See |
|---|---|
| show a button, a field or a list | [The parts](phone-parts.md#the-parts) |
| draw a chart | [Numbers, charts and messages](phone-parts.md#numbers-charts-and-messages) |
| open another screen, or go back | [More than one screen](phone-screens.md#more-than-one-screen) |
| give something back to the first screen | [Give something back](phone-screens.md#give-something-back) |
| have tabs at the bottom | [Tabs at the bottom](phone-screens.md#tabs-at-the-bottom) |
| have my own color and icon | [Icon, first picture and color](phone-look.md#icon-first-picture-and-color) |
| write in Urdu | [Large letters, and Urdu](phone-look.md#large-letters-and-urdu) |
| show that something loads | [Loading and movement](phone-look.md#loading-and-movement) |
| keep data without internet | [Data on the phone](phone-saving.md#data-on-the-phone) |
| keep settings | [Settings](phone-saving.md#settings) |
| remind a person every day | [Notifications and reminders](phone-reminders.md) |
| take a photo | [Take, choose, record and play](phone-camera.md#take-choose-record-and-play) |
| count steps, or show a compass | [Sensors](phone-sensors.md#sensors) |
| know where the phone is | [Copy, share, print, place and unlock](phone-sensors.md#copy-share-print-place-and-unlock) |
| have accounts and a login | [With a login](phone-backend.md#with-a-login) |
| use my own api or another service | [Other services](phone-backend.md#other-services) |
| put the app on my phone | [On a real phone](phone-store.md#on-a-real-phone) |
| send it to the Play Store | [In the Play Store](phone-store.md#in-the-play-store) |
