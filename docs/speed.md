# Asaan and other languages

Measured on 29 December 2026 with `tests/speed/run.ps1`, on Windows 10 with an old laptop processor (Intel i7-5600U, 2 cores): Asaan 0.9.2 with the changes after it,
gcc 16.2, Rust 1.100, Go 1.27, Node.js 24 and PHP 8.5. **C# (.NET 11) and Python 3.15 are not new:** they were measured on 26 December on the same computer, which was quieter then. Every program gives the
same answer. Each number is the middle of 5 runs (for the start: 20 runs). A difference below 15% means nothing.

## Work without the web

Milliseconds for the whole program, with its start. Less is better.

| Work | C | C++ | Rust | Go | C# (26 Dec) | **Asaan** | Node.js | PHP | PHP with JIT | Python (26 Dec) |
|---|---|---|---|---|---|---|---|---|---|---|
| Start, and print one line | 36 | 35 | 39 | 38 | 115 | **36** | 111 | 117 | - | 70 |
| Whole numbers in loops | 308 | 301 | 161 | 325 | 355 | **171** | 250 | 1,356 | 427 | 2,464 |
| Fractions in loops | 149 | 142 | 155 | 157 | 228 | **166** | 253 | 2,562 | 1,010 | 3,620 |
| Text, and counting words | 210 | 155 | 140 | 163 | 319 | **166** | 656 | 551 | 448 | 801 |
| Sorting a million numbers | 207 | 126 | 103 | 164 | 218 | **86** | 851 | 632 | 576 | 1,149 |
| Many small objects | 171 | 191 | 195 | 88 | 145 | **94** | 151 | 723 | 466 | 584 |
| JSON, writing and reading | - | - | - | 320 | 634 | **212** | 288 | 508 | 510 | 519 |

C, C++ and Rust have no JSON built in. Asaan checks each calculation and stops when a number does not fit. C, C++, Rust (with `-O`), Go and C# do not do that here.

## Websites

Answers in one second, with 100 visitors at the same time. More is better. C, C++ and Rust have no web server built in.

| Answer | Go | C# (26 Dec) | **Asaan** | Node.js | PHP | Python (26 Dec) |
|---|---|---|---|---|---|---|
| A small page | 33,081 | 59,966 | **35,966** | 11,422 | 1,984 | 6,550 |
| JSON | 31,304 | 61,428 | **56,442** | 13,199 | 2,491 | 6,051 |
| A page with 20 rows from SQLite | - | - | **14,661** | 6,088 | 600 | 1,820 |
| 99% of the pages are faster than | 20 ms | 9 ms | **6 ms** | 50 ms | 59 ms | 346 ms |
| Most memory of the server | 20 MB | 79 MB | **7 MB** | 81 MB | 27 MB | 36 MB |

- Go and C# answer on all cores. Asaan and Node.js are measured on one here, so on a big server Go and C# get much further ahead. See below for Asaan on more cores.
- PHP and Python are measured with their own small test servers. Real websites use others, which are faster.
- PHP's test server ran out of connections in many rounds, and Asaan in one. Those rounds are not counted.
- The computer was also used for other work this time. So the websites of all languages gave fewer answers than on 27 December, and C# and Python look better here than they would now.
- The numbers of websites change from round to round, some by more than 25%. So look only at big differences.
- Go and C# have no SQLite built in.
- The program that asks runs on the same computer and takes a part of its cores.

## Asaan on two cores

The same answers with [`app.cores(2)`](guide/settings.md#all-cores), also with 100 visitors and the middle of 5 runs. The two columns were measured one after the other, and not together with the table above, so the numbers differ a little.

| Answer | One core | Two cores |
|---|---|---|
| A small page | 36,398 | 62,449 |
| JSON | 60,753 | 69,317 |
| A page with 20 rows from SQLite | 16,206 | 24,618 |

This computer has only 2 cores, and the program that asks uses them too. More than 2 cores are not measured.
