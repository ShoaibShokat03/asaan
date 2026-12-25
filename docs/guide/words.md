# PHP and JavaScript words, side by side

A quick list for people who know PHP or JavaScript. For JavaScript with examples, see [Coming from JavaScript](from-javascript.md).

## The language

| PHP | JavaScript | Asaan |
|---|---|---|
| `echo $x;` | `console.log(x)` | `print(x)` |
| `$x = 5;` | `let x = 5` | `var x = 5` |
| `const X = 5;` | `const x = 5` | `let x = 5`. Outside functions also `const x = 5` |
| `"Hi $name"` | `` `Hi ${name}` `` | `"Hi {name}"` |
| `$a . $b` | `a + b` for text | `"{a}{b}"` |
| `strlen($t)` | `t.length` | `t.length` |
| `strtoupper($t)` | `t.toUpperCase()` | `t.upper()` |
| `trim($t)` | `t.trim()` | `t.trim()` |
| `str_replace("a", "b", $t)` | `t.replaceAll("a", "b")` | `t.replace("a", "b")` |
| `str_contains($t, "a")` | `t.includes("a")` | `t.contains("a")` |
| `explode(",", $t)` | `t.split(",")` | `t.split(",")` |
| `implode(",", $list)` | `list.join(",")` | `list.join(",")` |
| `(int) $t` | `parseInt(t)` | `int.parse(t) catch 0` |
| `intdiv(7, 2)` | `Math.trunc(7 / 2)` | `div(7, 2)` |
| `$i++` | `i++` | `i++` |
| `===`, `!==` | `===`, `!==` | `==`, `!=` |
| `$a ? $b : $c` | `a ? b : c` | `a ? b : c` |
| `elseif` | `else if` | `else if` |
| `switch`, `match` | `switch` | `match` |
| `for ($i = 1; $i <= 3; $i++)` | `for (let i = 1; i <= 3; i++)` | the same as JavaScript, or `for i in 1..3` |
| `foreach ($list as $x)` | `for (const x of list)` | `foreach (list as x)`, or `for x in list` |
| `foreach ($map as $k => $v)` | `Object.entries(map)` | `foreach (map as k => v)`, or `for k, v in map` |

## Lists, maps and objects

| PHP | JavaScript | Asaan |
|---|---|---|
| `[1, 2]` | `[1, 2]` | `[1, 2]` |
| `["a" => 1]` | `{ a: 1 }` | `{ "a": 1 }` |
| `$list[] = 5;` | `list.push(5)` | `list.add(5)` |
| `count($list)` | `list.length` | `list.length` |
| `in_array(5, $list)` | `list.includes(5)` | `list.contains(5)` |
| `array_map(fn($x) => $x * 2, $list)` | `list.map((x) => x * 2)` | `list.map((x) => x * 2)` |
| `array_filter(...)` | `list.filter(...)` | `list.filter((x) => x > 2)` |
| `sort($list)` | `list.sort()` | `list = list.sort()` |
| `isset($map["a"])` | `"a" in map` | `map.has("a")` |
| `unset($map["a"])` | `delete map.a` | `map.remove("a")` |
| `$map["a"] ?? 0` | `map.a ?? 0` | `map["a"] ?? 0` |
| `array_merge($a, $b)` | `[...a, ...b]` | `[...a, ...b]` |
| `array_unique($list)` | `new Set(list)` | `list.unique()`, or `Set(list)` |
| `array_keys($map)` | `Object.keys(map)` | `map.keys()` |

## Functions and classes

| PHP | JavaScript | Asaan |
|---|---|---|
| `function f(int $a): int { }` | `function f(a) { }` | `fn f(a: int): int { }` |
| `fn($x) => $x * 2` | `(x) => x * 2` | `(x) => x * 2` |
| `new User("Ali")` | `new User("Ali")` | `User("Ali")` |
| `$this->name` | `this.name` | `this.name` |
| `$user->name` | `user.name` | `user.name` |
| `__construct` | `constructor` | not needed |
| `public` | | leave it out |
| `private` | `#name` | `private` |
| `instanceof` | `instanceof` | `is` |
| `static function` | `static` | `static fn` |
| `clone $user` with a change | `{ ...user, age: 31 }` | `user with { age: 31 }` |
| `parent::show()` | `super.show()` | `super.show()` |
| `?string` | | `string?` |
| `throw new Exception("x")` | `throw new Error("x")` | `fail "x"` |
| `try { f(); } catch (Exception $e) { }` | `try { f() } catch (e) { }` | `try { f() } catch err { }`, or `f() catch err { }` |
| `require "shop.php";` | `import { a } from "./shop.js"` | `import { a } from "./shop.an"` |

## Files and the web

| PHP | JavaScript (Node) | Asaan |
|---|---|---|
| `file_get_contents("a.txt")` | `await fs.readFile("a.txt")` | `try await file.read("a.txt")` |
| `file_put_contents("a.txt", $t)` | `await fs.writeFile("a.txt", t)` | `try await file.write("a.txt", t)` |
| `json_encode($x)` | `JSON.stringify(x)` | `json.text(x)` |
| `json_decode($t)` | `JSON.parse(t)` | `try json.parse<Type>(t)` |
| `getenv("KEY")` | `process.env.KEY` | `env("KEY")` |
| `$_GET["id"]` | `req.query.id` | an input of the page: `(id: int)` |
| `$_POST["name"]` | `req.body.name` | an input of the api: `(name: string)` |
| `header("Location: /"); exit;` | `res.redirect("/")` | `goTo("/")` |
| `htmlspecialchars($t)` | | not needed. `text(t)` and `html"{t}"` are safe |
| `$pdo->prepare("... where id = ?")` | `db.query("... where id = ?", [id])` | `sql"... where id = {id}"` |
| Apache, Nginx, XAMPP | Express | not needed. The server is inside |
| `$_SESSION` | sessions | [logins](logins.md): `auth.signIn(user, goTo: "/")` and `user` |
| `setcookie`, `$_COOKIE` | `res.cookie`, `req.cookies` | `cookie.set("a", "1")`, `cookie.get("a")` |
| `$_FILES` | multer | an input with the type [`Upload`](uploads.md) |
| `curl_exec` | `fetch` | `try await http.get(url)` |
| `password_hash`, `password_verify` | bcrypt | `auth.hash`, `auth.check` |
| `mail(...)` | nodemailer | [`email.send(...)`](email.md) |
| cron | node-cron, Bull | [`job`](jobs.md), `every "1 day"` |
| Laravel Reverb | `ws`, Socket.IO | [`socket`](sockets.md) |
| `Cache::remember` | Redis | [`cache.get(...)`](cache.md) |

## A PHP page and the same in Asaan

```php
<?php
$pdo = new PDO("sqlite:app.db");
$search = $_GET["search"] ?? "";
$rows = $pdo->prepare("select * from notes where text like ?");
$rows->execute(["%$search%"]);
?>
<h1>Notes</h1>
<?php foreach ($rows as $row): ?>
  <p><?= htmlspecialchars($row["text"]) ?></p>
<?php endforeach; ?>
```

```js website
class Note {
  id: int
  text: string
}
table notes of Note { id: auto }

page "/" (search: string = "") allow public {
  heading("Notes")
  let like = "%{search}%"
  for note in try await db.all<Note>(sql"select * from notes where text like {like}") {
    text(note.text)
  }
}
```

```visit
GET /?search=milk
200 text/html
<h1>Notes</h1>
```

## Five things that surprise people

1. **`let` cannot change.** Use `var` for that.
2. **Nothing is changed to `true` or `false` by itself.** Write `if count != 0`, not `if count`.
3. **`/` with two whole numbers gives a `float`:** `7 / 2` is `3.5`. Use `div` for whole numbers.
4. **A function does not see names outside it.** Give them as inputs.
5. **Errors must be handled.** Each call that can fail needs `try` or `catch`.
