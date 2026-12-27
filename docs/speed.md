# Asaan and other languages

Measured on 27 December 2026 with `tests/speed/run.ps1`, on Windows 10 with an old laptop processor (Intel i7-5600U, 2 cores): Asaan 0.9.0,
gcc 16.2, Rust 1.100, Go 1.27, Node.js 24 and PHP 8.5. C# (.NET 11) and Python 3.15 were measured one day earlier, on the same computer. Every program gives the
same answer. Each number is the middle of 5 runs (for the start: 20 runs). A difference below 15% means nothing.

## Work without the web

Milliseconds for the whole program, with its start. Less is better.

| Work | C | C++ | Rust | Go | C# | **Asaan** | Node.js | PHP | PHP with JIT | Python |
|---|---|---|---|---|---|---|---|---|---|---|
| Start, and print one line | 36 | 36 | 39 | 39 | 115 | **36** | 110 | 153 | - | 70 |
| Whole numbers in loops | 285 | 292 | 148 | 311 | 355 | **163** | 235 | 1,797 | 436 | 2,464 |
| Fractions in loops | 134 | 132 | 140 | 159 | 228 | **158** | 257 | 4,015 | 1,368 | 3,620 |
| Text, and counting words | 193 | 140 | 139 | 159 | 319 | **163** | 630 | 600 | 466 | 801 |
| Sorting a million numbers | 188 | 129 | 96 | 159 | 218 | **87** | 788 | 705 | 620 | 1,149 |
| Many small objects | 163 | 182 | 196 | 89 | 145 | **91** | 153 | 894 | 550 | 584 |
| JSON, writing and reading | - | - | - | 305 | 634 | **218** | 289 | 504 | 521 | 519 |

C, C++ and Rust have no JSON built in. Asaan checks each calculation and stops when a number does not fit. C, C++, Rust (with `-O`), Go and C# do not do that here.

## Websites

Answers in one second, with 100 visitors at the same time. More is better. C, C++ and Rust have no web server built in.

| Answer | Go | C# | **Asaan** | Node.js | PHP | Python |
|---|---|---|---|---|---|---|
| A small page | 35,112 | 59,966 | **45,629** | 16,730 | 2,243 | 6,550 |
| JSON | 45,744 | 61,428 | **71,446** | 20,712 | 2,856 | 6,051 |
| A page with 20 rows from SQLite | - | - | **16,753** | 7,842 | 629 | 1,820 |
| 99% of the pages are faster than | 17 ms | 9 ms | **4 ms** | 26 ms | 57 ms | 346 ms |
| Most memory of the server | 19 MB | 79 MB | **7 MB** | 76 MB | 27 MB | 36 MB |

- Go and C# answer on all cores. Asaan and Node.js are measured on one here, so on a big server Go and C# get much further ahead. See below for Asaan on more cores.
- PHP and Python are measured with their own small test servers. Real websites use others, which are faster.
- PHP's test server ran out of connections in many rounds, and Go in one. Those rounds are not counted.
- The numbers of websites change from round to round, some by more than 25%. So look only at big differences.
- Go and C# have no SQLite built in.
- The program that asks runs on the same computer and takes a part of its cores.

## Asaan on two cores

The same answers with [`app.cores(2)`](guide/settings.md#all-cores), also with 100 visitors and the middle of 5 runs. The two columns were measured one after the other, and not together with the table above, so the numbers differ a little.

| Answer | One core | Two cores |
|---|---|---|
| A small page | 41,467 | 67,707 |
| JSON | 74,509 | 87,039 |
| A page with 20 rows from SQLite | 19,235 | 24,872 |

This computer has only 2 cores, and the program that asks uses them too. More than 2 cores are not measured.
