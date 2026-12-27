# Asaan and other languages

Measured on 27 December 2026 with `tests/speed/run.ps1`, on Windows 10 with an old laptop processor (Intel i7-5600U, 2 cores): the next version of Asaan after 0.8.9,
gcc 16.2, Rust 1.100, Go 1.27, Node.js 24 and PHP 8.5. C# (.NET 11) and Python 3.15 were measured one day earlier, on the same computer. Every program gives the
same answer. Each number is the middle of 5 runs (for the start: 20 runs). A difference below 15% means nothing.

## Work without the web

Milliseconds for the whole program, with its start. Less is better.

| Work | C | C++ | Rust | Go | C# | **Asaan** | Node.js | PHP | PHP with JIT | Python |
|---|---|---|---|---|---|---|---|---|---|---|
| Start, and print one line | 36 | 36 | 39 | 39 | 115 | **36** | 110 | 153 | - | 70 |
| Whole numbers in loops | 280 | 280 | 150 | 300 | 355 | **294** | 229 | 1,717 | 424 | 2,464 |
| Fractions in loops | 132 | 128 | 140 | 147 | 228 | **168** | 239 | 3,327 | 1,208 | 3,620 |
| Text, and counting words | 192 | 136 | 138 | 155 | 319 | **203** | 613 | 590 | 460 | 801 |
| Sorting a million numbers | 190 | 119 | 91 | 155 | 218 | **116** | 745 | 691 | 598 | 1,149 |
| Many small objects | 159 | 180 | 185 | 81 | 145 | **86** | 148 | 861 | 482 | 584 |
| JSON, writing and reading | - | - | - | 306 | 634 | **210** | 290 | 504 | 508 | 519 |

C, C++ and Rust have no JSON built in. Asaan checks each calculation and stops when a number does not fit. C, C++, Rust (with `-O`), Go and C# do not do that here.

## Websites

Answers in one second, with 100 visitors at the same time. More is better. C, C++ and Rust have no web server built in.

| Answer | Go | C# | **Asaan** | Node.js | PHP | Python |
|---|---|---|---|---|---|---|
| A small page | 32,788 | 59,966 | **36,900** | 12,035 | 2,182 | 6,550 |
| JSON | 43,845 | 61,428 | **70,833** | 14,181 | 2,727 | 6,051 |
| A page with 20 rows from SQLite | - | - | **7,495** | 6,090 | 649 | 1,820 |
| 99% of the pages are faster than | 18 ms | 9 ms | **4 ms** | 47 ms | 48 ms | 346 ms |
| Most memory of the server | 57 MB | 79 MB | **9 MB** | 80 MB | 27 MB | 36 MB |

- Go and C# answer on all cores. Asaan and Node.js are measured on one here, so on a big server Go and C# get much further ahead. See below for Asaan on more cores.
- PHP and Python are measured with their own small test servers. Real websites use others, which are faster.
- PHP's test server ran out of connections in some rounds. Those rounds are not counted.
- Go and C# have no SQLite built in.
- The program that asks runs on the same computer and takes a part of its cores.

## Asaan on two cores

The same answers with [`app.cores(2)`](guide/settings.md#all-cores), also with 100 visitors and the middle of 5 runs. The two columns were measured one after the other, not together.

| Answer | One core | Two cores |
|---|---|---|
| A small page | 36,900 | 83,186 |
| JSON | 70,833 | 85,301 |
| A page with 20 rows from SQLite | 7,495 | 17,100 |

This computer has only 2 cores, and the program that asks uses them too. More than 2 cores are not measured.
