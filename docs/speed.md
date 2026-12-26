# Asaan and other languages

Measured on 26 December 2026 with `tests/speed/run.ps1`, on Windows 10 with an old laptop processor (Intel i7-5600U, 2 cores): Asaan 0.8.5, gcc 16.2, Rust 1.100,
Go 1.27, .NET 11, Node.js 24, PHP 8.5 and Python 3.15. Every program gives the same answer. Each number is the middle of 5 runs (for the start: 20 runs).
A difference below 15% means nothing.

## Work without the web

Milliseconds for the whole program, with its start. Less is better.

| Work | C | C++ | Rust | Go | C# | **Asaan** | Node.js | PHP | PHP with JIT | Python |
|---|---|---|---|---|---|---|---|---|---|---|
| Start, and print one line | 37 | 37 | 40 | 41 | 115 | **36** | 109 | 154 | - | 70 |
| Whole numbers in loops | 278 | 284 | 154 | 302 | 355 | **292** | 231 | 1,669 | 427 | 2,464 |
| Fractions in loops | 132 | 135 | 138 | 149 | 228 | **264** | 246 | 3,341 | 1,129 | 3,620 |
| Text, and counting words | 209 | 135 | 135 | 159 | 319 | **307** | 616 | 574 | 451 | 801 |
| Sorting a million numbers | 255 | 119 | 98 | 156 | 218 | **199** | 743 | 700 | 599 | 1,149 |
| Many small objects | 170 | 180 | 182 | 81 | 145 | **173** | 148 | 827 | 495 | 584 |
| JSON, writing and reading | - | - | - | 302 | 634 | **232** | 281 | 499 | 492 | 519 |

C, C++ and Rust have no JSON built in. Asaan checks each calculation and stops when a number does not fit. C, C++, Rust (with `-O`), Go and C# do not do that here.

## Websites

Answers in one second, with 100 visitors at the same time. More is better. C, C++ and Rust have no web server built in.

| Answer | Go | C# | **Asaan** | Node.js | PHP | Python |
|---|---|---|---|---|---|---|
| A small page | 34,895 | 59,966 | **30,945** | 15,319 | 2,034 | 6,550 |
| JSON | 43,298 | 61,428 | **56,986** | 16,645 | 2,621 | 6,051 |
| A page with 20 rows from SQLite | - | - | **7,168** | 7,508 | 612 | 1,820 |
| 99% of the pages are faster than | 18 ms | 9 ms | **6 ms** | 33 ms | 60 ms | 346 ms |
| Most memory of the server | 18 MB | 79 MB | **8 MB** | 75 MB | 28 MB | 36 MB |

- Go and C# answer on all cores. Asaan and Node.js are measured on one here, so on a big server Go and C# get much further ahead. See below for Asaan on more cores.
- PHP and Python are measured with their own small test servers. Real websites use others, which are faster.
- Go and C# have no SQLite built in.
- The program that asks runs on the same computer and takes a part of its cores.

## The next version

Measured on the same computer, but only Asaan before and after. The tables above are not measured again yet.

| Work | 0.8.5 | Next version |
|---|---|---|
| Sorting a million numbers, best of 7 runs | 154 ms | 82 ms |
| Fractions in loops, best of 7 runs | 231 ms | 201 ms |

Answers in one second with 100 visitors, the middle of 3 runs:

| Answer | One core | [`app.cores(2)`](guide/settings.md#all-cores) |
|---|---|---|
| A small page | 29,673 | 51,097 |
| JSON | 52,866 | 80,413 |
| A page with 20 rows from SQLite | 7,423 | 14,516 |

This computer has only 2 cores, and the program that asks uses them too. More than 2 cores are not measured.
