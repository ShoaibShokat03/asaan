# The fair speed test

20 small programs, each written in C, C++, Rust, Go, C# and Asaan. All six do the same work and must print the same answer.

```text
powershell -ExecutionPolicy Bypass -File tests\speed\fair\run.ps1
```

The table goes to `build\fair\result.md`. Close other programs first: one program runs at a time, and nothing else should be busy.

| Write | Does |
|---|---|
| `-Only 'map\|sort'` | only the tests with such a name |
| `-Times 9` | 9 runs for each program. Without it: 5. The middle one counts |
| `-Cores 2` | how many cores all languages use in `all-cores`. Without it: 4 |
| `-BuildOnly` | only builds |

It looks for `gcc`, `g++`, `rustc`, `go` and `dotnet`, and leaves out what is not there. Asaan comes from `build\asaan.exe`. Three tests (`text-build`, `large-data`, `picture`) need a newer Asaan than 0.9.2.

## The tests

| Test | Work |
|---|---|
| `whole-numbers` | dividing and multiplying in two loops (Collatz) |
| `fractions` | the Mandelbrot picture |
| `float-arrays` | `a[i] = b[i] * 0.5 + c[i]`, which a processor can do for several items at once |
| `int-arrays` | the edit distance of two lists |
| `matrix` | multiplies two tables of 800 x 800 |
| `recursion` | a function that calls itself (Fibonacci) |
| `text-build` | one text from 2 million lines |
| `text-search` | searches and splits 400,000 lines |
| `sort-numbers` | sorts 3 million numbers |
| `sort-objects` | sorts 400,000 people by a number and by a name |
| `small-objects` | makes 10 million small objects |
| `tree` | a sorted tree of 300,000 objects |
| `map-int` | a map with numbers as keys |
| `map-text` | a map with texts as keys |
| `large-data` | 40 million small numbers, one byte each |
| `file-parse` | writes a file of a million lines, reads it and splits it |
| `log-search` | writes a log of 800,000 lines, reads it, looks for two words and counts the errors of each service |
| `json-filter` | makes JSON from 200,000 orders, reads it, keeps some of them and makes JSON again |
| `picture` | makes a picture gray and blurs it |
| `all-cores` | prime numbers on several cores |

## What is the same

- The same steps, the same sizes and the same start numbers. Whole numbers have 64 bits, fractions too.
- The random numbers come from the same line of code in every language. They never get too big for 64 bits.
- Only the standard library. C has no map and no fast sort, so its programs bring a small one.
- The usual fast settings, for every normal 64-bit PC: `-O3` for C and C++, `opt-level=3` for Rust, `Release` for C#. No settings for only this processor, and no less exact fractions.
- Plain loops everywhere. Nobody writes special processor instructions by hand.
- When there is an `answer.txt`, it was worked out in another way, without these programs. Without it, the languages are compared with each other.

## What is not the same

- **Asaan checks more.** It stops the program when a whole number does not fit in 64 bits, or when a fraction gets too big. C, C++, Rust with these settings, Go and C# go on with a wrong number. Asaan does this check in every test, and it costs time.
- A wrong position in a list stops Asaan, Rust, Go and C#. In C and C++ nobody checks it.
- Asaan starts lists empty and adds to them. The others ask for the full size at once, where that is normal for them.
- Asaan builds long text from a list of parts with `join`. The others add to one text that grows.
- Asaan and C# keep a list of objects as a list of places in memory. C, C++, Rust and Go keep small objects in the list itself in `sort-objects`. In `small-objects` and `tree`, all make each object on its own.
- C and C++ look at parts of a text without a copy, and so do Rust and Go. C# and Asaan make new texts.
- C# text has two bytes for each letter, so it needs more memory for text.
- C, C++ and Rust have no JSON in their standard library. In `json-filter` they use a small reader for just this kind of record, which is less work than a general one.
- Maps are the normal ones of each language. The map of Rust is safe against attacks with chosen keys, which makes it slower. The map of Asaan also remembers the order.
- `sort` of Asaan keeps equal items in their order and gives a new list. The sorts of the others here do not.
- In `all-cores`, Asaan starts helper programs, and the others start threads. The time to start them counts.
- Go and C# can use a second core to free memory, in all tests. The table with the processor time shows it.
- The time has the start of the program in it. C# starts slowest, because it makes its fast code while it runs.

## How to read it

Differences below 15% mean nothing. Small programs show how fast a language can be at one kind of work, and not how fast a real program is.

## Still to do

- Web tests: a small page, JSON, many visitors. Until then, see `tests/speed/run.ps1 -Part web`.
- Database tests: reading and writing rows.
