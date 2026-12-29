# The database page

`asaan db` shows the tables of your program in the browser. You can look at the rows, change them, and write your own SQL.

```
asaan db site.an
```

It uses the same settings as your program: `Database(...)`, `db.connect` and the file `.env`. So you type no password. Your program can
run at the same time.

Run your program once before, because the program makes the tables. The page never makes or changes a table: that is the work of
your [class](database.md#when-you-change-a-class).

## What you see

- On the left: every [database](databases.md) of the program, its tables, and how many rows they have. On a phone, this list is behind the button at the top.
- **Rows**: 50 rows on a page. Click the name of a column to sort. The search looks in all columns.
- **Columns**: the type of each column and its rules, such as `unique`, `max` and `references`.
- A value with `references` is a link to that row.
- Tables with a name that starts with `asaan_` belong to Asaan, for example for [jobs](jobs.md). You can only read them.

## Change rows

Click a row to open it, or use **Add row**. Each field fits its type: a switch for `bool`, a list for an enum, a date for `time`.
The rules of your class are checked, and a mistake is shown next to its field.

- **Delete** shows the row and asks first. A row that others still point to is not deleted, and you see which table points to it. In a table with a [trash](trash.md), the row goes there.
- If somebody else changed the row meanwhile, nothing is saved. You see a message, and can look at the new values.
- `time` is shown in the time of your computer.

## Write SQL

**Write SQL** runs one command, with **Ctrl+Enter** or the button. `select` shows the rows, at most the first 500.

They are not possible here for a table with a [trash](trash.md) or a [history](history.md): change its rows in the table itself. `insert`, `update` and `delete` are tried first and taken back. You see how many rows would change, and nothing is saved until you
press **Save the change**. Commands that change tables, such as `drop table`, are not possible here.

## CSV files, for Excel

**Export CSV** saves the table as a file for Excel. After a search, only the rows that were found are in it.

**Import CSV** reads such a file. The first line has the names of the columns:

```
id,name,price
7,Tea,3.50
,Coffee,4.25
```

- A line with an `id` changes that row. A line without an `id` adds a row. Columns that are not in the file stay as they are.
- First the file is only checked. You see how many rows are new and how many change, and then you press **Import**.
- If one line is wrong, nothing is imported, and you see the number of the line.
- Times are in UTC, such as `2026-12-26T14:30:00.000Z`.
- A text that starts with `=`, `+`, `-` or `@` gets a `'` in front, because Excel would run it as a formula. The import takes it away again.
- Excel rounds numbers with more than 15 digits. Do not save such a file from Excel.

## Move to another database

Your website began with a SQLite file, and now it uses MySQL or PostgreSQL? First change the settings to the new, empty database. Then run this once:

```text
asaan db site.an --copy-from data.db
```

It makes the tables, and copies all rows of the old file with their numbers. Only empty tables are filled. When something goes wrong, nothing is changed in the new
database. The old file always stays as it is. Stop the website before you copy.

## Safe

- The page is only for this computer. Its address has a secret key, and each start makes a new one.
- It is never in a program that you make with `asaan build`.
- [`secret`](logins.md) fields are only shown as dots. You cannot change, search, sort or export them, and you cannot name them in SQL. If a secret field must have a value, only your program can add rows to that table.
- A database on **another computer** opens only for reading. To change it, start the page like this. Then a red line at the top reminds you:

```
asaan db site.an --edit
```

## Good to know

- The first free port from 27236 is used. The address is in the window where you started it.
- It runs until you press **Ctrl+C** or close the window.
- With SQLite, only one program can write at a time. If your program is writing, saving can wait up to 5 seconds.
- A database in memory (`sqlite::memory:`) exists only inside the program that uses it, so it cannot be shown.
