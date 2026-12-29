// C libraries with struct, out, var, callbacks and handles that close by themselves. Used by test.mjs
import fs from 'fs'
import path from 'path'

const library = lines => `unsafe library "./lib/parts.dll" {\n${lines}\n}\n`
const point = 'struct Point { x: int32, y: int32 }\n', doc = 'handle Doc closed by doc_close\nfn doc_open(name: string): Doc?\nfn doc_close(doc: Doc)\nfn doc_name(doc: Doc): string\n'

// What the compiler says about a mistake: [the lines of the library, the program, the message]
const mistakes = [
  ['struct point { x: int32 }\nfn layout(): int32', '', 'must start with a capital letter'],
  ['struct Point { }\nfn layout(): int32', '', 'has no fields'],
  ['struct Point { x: int32, x: int32 }\nfn layout(): int32', '', 'two fields called `x`'],
  ['struct Point { x: int }\nfn layout(): int32', '', 'The size of this number must be known'],
  ['struct Point { data: bytes }\nfn layout(): int32', '', 'The size of this `bytes` must be known'],
  ['struct Point { m: [float32] }\nfn layout(): int32', '', 'like: m: [float32](16)'],
  ['struct Point { m: [string](4) }\nfn layout(): int32', '', 'A list for C cannot hold'],
  ['struct Point { f: fn(int32) }\nfn layout(): int32', '', 'A function cannot be used here'],
  ['struct Point { name: string(0) }\nfn layout(): int32', '', 'This size cannot be used'],
  ['fn f(p: Point): int32', '', 'struct Point { }'],
  ['fn f(out data: bytes): int32', '', 'out data: bytes(100)'],
  ['fn f(out data: bytes(length)): int32', '', 'There is no input called `length`'],
  ['fn f(out data: bytes(length), out length: int32): int32', '', 'only known after the call'],
  ['fn f(out data: bytes(name), name: string): int32', '', '`name` is not a size'],
  ['fn f(data: bytes(5)): int32', '', 'This input needs no size'],
  ['fn f(): bytes', '', 'C does not say how long this `bytes` is'],
  ['fn f(in name: string): int32', '', 'needs no `in`'],
  ['fn f(var name: string): int32', '', '`var` cannot be used with `string`'],
  [point + 'fn f(p: Point?): int32', '', 'cannot be empty'],
  ['fn f(width: *int32): int32', '', 'out width: int32'],
  ['fn f(out a: int32, out b: int32, out c: int32, out d: int32, out e: int32): int32', '', 'at most 5 values'],
  ['fn f(each: fn(a: int32): string): int32', '', 'after your function ended'],
  ['fn f(each: fn(out a: int32)): int32', '', '`out` cannot be used in a function that C calls'],
  ['fn f(each: fn(a: int32) fails): int32', '', 'cannot use `fails`'],
  ['handle Doc closed by doc_shut\nfn doc_open(name: string): Doc?', '', 'There is no function `doc_shut`'],
  ['handle Doc closed by doc_close\nfn doc_close(doc: Doc, more: int32)', '', 'cannot close it'],
  ['fn count_up(var value: int32): int32', 'let n = 4\nprint(unsafe count_up(n))', 'Use `var` instead of `let`'],
  ['fn count_up(var value: int32): int32', 'print(unsafe count_up(4))', 'C changes `value`'],
  ['fn count_up(var value: int32): int32', 'var n: int? = 4\nif n != null { print(unsafe count_up(n)) }', 'C changes `value`'],
  ['fn each_number(count: int32, each: fn(number: int32, name: string?, user: int64): bool, user: int64): int32', 'print(unsafe each_number(1, (n, name, user) => n, 0))', 'bool'],
]

// What stops the program: [the lines of the library, the program, the message]
const stops = [
  [doc, 'let d = unsafe doc_open("a")\nif d != null {\n  unsafe doc_close(d)\n  unsafe doc_close(d)\n}', 'This `Doc` is closed already'],
  [doc, 'let d = unsafe doc_open("a")\nif d != null {\n  unsafe doc_close(d)\n  print(unsafe doc_name(d))\n}', 'This `Doc` is closed already'],
  ['fn doc_open(name: string): Doc'.replace(/^/, 'handle Doc\n'), 'let d = unsafe doc_open("")', 'gave nothing back'],
  [point + 'fn point_size(in p: Point): int32', 'print(unsafe point_size(Point(3000000000, 1)))', 'The value of `x` must be from -2147483648 to 2147483647'],
  ['struct Item { name: string(8) }\nfn item_weight(in item: Item): float64', 'print(unsafe item_weight(Item("much too long")))', 'is too long for the struct'],
  ['fn name_of(number: int32, out name: string(room), room: int32): int32', 'let (_, name) = unsafe name_of(1, -1)\nprint(name)', 'it must be from 0 to 1073741824'],
  ['fn doubled(var numbers: [int32], count: int32)', 'var n = [1, 5000000000]\nunsafe doubled(n, 2)', 'The value of `numbers` must be'],
  ['fn sum_points(count: int32, of: fn(a: int64): int32): int32', 'print(unsafe sum_points(1, (a) => 5000000000))', 'The value of `of` must be'],
  ['fn each_number(count: int32, each: fn(number: int32, name: string?, user: int64): bool, user: int64): int32\nfn call_late(): int32', 'unsafe each_number(0, (n, name, user) => true, 0)\nprint(unsafe call_late())', 'after the C function `each_number` ended'],
]

export function cLibraries({ asaan, work, env, windows, compile, run, same, has, spawnSync }) {
  same('make the second library', compile('parts'), 0)
  same('struct, out, var, callbacks', run('parts.an'), fs.readFileSync(path.join(work, 'parts.out'), 'utf8').replaceAll('\r', ''))
  const one = (kind, [lines, code, message], i) => {
    const file = `${kind}${i}.an`
    fs.writeFileSync(path.join(work, file), library(lines) + (code || 'print(1)') + '\n')
    const said = run(file)
    has(`${kind} ${i}: ${message}`, said, message)
  }
  mistakes.forEach((m, i) => one('mistake', m, i))
  stops.forEach((m, i) => one('stop', m, i))

  const r = spawnSync(asaan, ['c-header', 'parts.h'], { cwd: work, encoding: 'utf8', env }), text = (r.stdout + r.stderr).replaceAll('\r', '')
  for (const line of ['const PARTS_MOST = 64', 'const PARTS_MASK = 16', 'const RED = 0', 'const BLUE = 6', 'unsafe library "./lib/parts.dll" {', 'handle Doc closed by doc_close', 'struct Point {', '    at: [float32](3)', '    name: string(8)', '    id: bytes(4)', '    note: string?',
    'fn point_add(a: Point, b: Point): Point', 'fn point_size(in p: Point): int32', 'fn point_move(var p: Point, by: int32)', 'fn divide(a: int32, b: int32, out rest: int32): int32', 'fn sum_floats(numbers: [float32], count: int32): float32',
    'fn each_number(count: int32, each: fn(number: int32, name: string?, user: int64): bool, user: int64): int32', 'fn sum_points(count: int32, of: fn(in p: Point?): int32): int32', '(var item: Item, number: int32): bool', 'fn doc_open(name: string): Doc?', 'fn doc_make(name: string, out doc: Doc?): int32',
    '// raw_data: it gives an address back', '// log_line: it takes any number of inputs']) has(`c-header: ${line}`, text, line)
  if (!windows) return
  // What it writes must be right for the compiler too.
  fs.writeFileSync(path.join(work, 'made.an'), text + '\nlet sum = unsafe point_add(Point(1, 2), Point(3, 4))\nprint("{sum.x} {sum.y}")\n')
  same('c-header: the lines work', run('made.an'), '4 6\n')
}
