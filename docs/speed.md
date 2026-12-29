# Asaan and eight other languages

The same small programs, written in nine languages and measured on the same old laptop (Intel i7-5600U, 2 cores, Windows 10). Every program must give the same answer.

Measured on 29 December 2026: Asaan 0.9.2 with later changes, gcc 16.2, Rust 1.100, Go 1.27, Node.js 24 and PHP 8.5. **C# (.NET 11) and Python 3.15 have old numbers**, from 26 December: they are not on this laptop now.

## Programs

Time for the whole program, in milliseconds, with its start. Less is better.

| Work | C | C++ | Rust | Go | C# (old) | **Asaan** | Node.js | PHP | PHP with JIT | Python (old) |
|---|---|---|---|---|---|---|---|---|---|---|
| Start, and print one line | 36 | 35 | 39 | 38 | 115 | **36** | 111 | 117 | - | 70 |
| Whole numbers in loops | 308 | 301 | 161 | 325 | 355 | **171** | 250 | 1,356 | 427 | 2,464 |
| Fractions in loops | 149 | 142 | 155 | 157 | 228 | **166** | 253 | 2,562 | 1,010 | 3,620 |
| Text, and counting words | 210 | 155 | 140 | 163 | 319 | **166** | 656 | 551 | 448 | 801 |
| Sorting a million numbers | 207 | 126 | 103 | 164 | 218 | **86** | 851 | 632 | 576 | 1,149 |
| Many small objects | 171 | 191 | 195 | 88 | 145 | **94** | 151 | 723 | 466 | 584 |
| JSON, writing and reading | - | - | - | 320 | 634 | **212** | 288 | 508 | 510 | 519 |

## Websites

Answers in one second, with 100 visitors at the same time. More is better.

| Answer | Go | C# (old) | **Asaan** | Node.js | PHP | Python (old) |
|---|---|---|---|---|---|---|
| A small page | 33,081 | 59,966 | **35,966** | 11,422 | 1,984 | 6,550 |
| JSON | 31,304 | 61,428 | **56,442** | 13,199 | 2,491 | 6,051 |
| A page with 20 rows from SQLite | - | - | **14,661** | 6,088 | 600 | 1,820 |
| 99% of the small pages are faster than | 20 ms | 9 ms | **6 ms** | 50 ms | 59 ms | 346 ms |
| Most memory of the server | 20 MB | 79 MB | **7 MB** | 81 MB | 27 MB | 36 MB |

## Asaan on two cores

Answers in one second, with 100 visitors. Asaan uses one core, until you write [`app.cores(2)`](guide/settings.md#all-cores). More is better.

| Answer | One core | Two cores |
|---|---|---|
| A small page | 36,398 | 62,449 |
| JSON | 60,753 | 69,317 |
| A page with 20 rows from SQLite | 16,206 | 24,618 |

## How to read this

- Look only at big differences. For programs, less than 15% means nothing. For websites, less than 30% means nothing.
- Each number is the middle one of 5 runs. For the start, it is the middle one of 20 runs.
- Asaan stops when a whole number gets too big. The programs in C, C++, Rust, Go and C# do not check that here.
- C, C++ and Rust have no JSON and no web server built in. Go and C# have no SQLite built in. So they are not in those tests.
- In the table of websites, Go and C# use all cores, but Asaan and Node.js use one. On a computer with many cores, Go and C# would be further ahead.
- PHP and Python answer with their own small test servers. Real websites use other servers, which are faster.
- PHP's test server ran out of connections in some rounds. Rounds with such an error are not counted.
- C# and Python were measured when the laptop had less other work. So for websites, their numbers are a little too good next to the others.
- The program that plays the visitors runs on the same laptop, and takes a part of its power.
