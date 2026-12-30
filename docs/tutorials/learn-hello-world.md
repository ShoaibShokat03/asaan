# Hello world: your first line

In this lesson you write one line, run it, and then print the bill of a small shop. You need to know nothing before.

## Your first line

Make a file `hello.an` with this line. Notepad or VS Code are both fine:

```js
print("Hello world")
```

Open the terminal in the same folder, and run it:

```text
asaan run hello.an
```

You see:

```output
Hello world
```

`print` shows something. What it shows stands between `(` and `)`. Text always stands between `"` and `"`.

Is Asaan not on your computer yet? See [Install and start](../../GUIDE.md).

## Many lines

A program runs from top to bottom, one line after the other:

```js
print("Good morning")
print("The shop is open")
print("Tea is ready")
```

```output
Good morning
The shop is open
Tea is ready
```

There is no `;` at the end of a line. A new line is enough.

## Notes for people: comments

Asaan does not read what stands after `//`. Use it to explain something to yourself, or to others:

```js
// This program says hello.
print("Hello") // it can also stand after code
/* This is a
   longer note. */
```

```output
Hello
```

## Empty lines and long text

`print("")` shows an empty line. For many lines at once, use three quotes:

```js
print("Menu")
print("")
print("""
  Tea      50
  Coffee   120
  Samosa   40
  """)
```

```output
Menu

Tea      50
Coffee   120
Samosa   40
```

## Real example: the bill of a tea shop

This is what a small receipt printer shows. It uses only `print`:

```js
// The bill for table 4
print("==========================")
print("       ASAAN TEA SHOP     ")
print("       Main Road, Lahore  ")
print("==========================")
print("2 x Tea              100")
print("1 x Samosa            40")
print("--------------------------")
print("Total                140")
print("")
print("Thank you. Come again!")
```

```output
==========================
       ASAAN TEA SHOP
       Main Road, Lahore
==========================
2 x Tea              100
1 x Samosa            40
--------------------------
Total                140

Thank you. Come again!
```

Here you wrote the total yourself. In the lesson about [numbers](learn-numbers.md), the program calculates it.

## When you make a mistake

Leave out the last `"` on purpose:

```js
print("Hello world)
```

```error
Error: This text has no closing quote
  in hello.an, line 1, column 7

    1 | print("Hello world)
      |       ^

  Help: Add " at the end. For many lines of text, start and end with """
```

Asaan shows the line and the place, and says what to do. Nothing was run. Repair the line, and run it again.

## Try it yourself

Print a card with your name, your city and your work, with a line of `=` above and below it. One answer:

```js
print("====================")
print("Sara Khan")
print("Teacher, Karachi")
print("====================")
```

```output
====================
Sara Khan
Teacher, Karachi
====================
```

**Next:** [Variables](learn-variables.md)
