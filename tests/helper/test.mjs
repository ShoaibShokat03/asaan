// Tests asaan check --fix, the repair in check --json, asaan guide and asaan ai setup: node tests/helper/test.mjs
import fs from 'node:fs'
import path from 'node:path'
import { spawnSync } from 'node:child_process'

const root = path.resolve(import.meta.dirname, '../..'), asaan = path.join(root, 'build', `asaan${process.platform === 'win32' ? '.exe' : ''}`)
const work = path.join(root, 'build', 'helper test')
fs.rmSync(work, { recursive: true, force: true }); fs.mkdirSync(work, { recursive: true })
let bad = 0, count = 0
const check = (name, ok, detail) => { count++; if (!ok) { bad++; console.log(`FAIL helper: ${name}\n     ${JSON.stringify(detail)?.slice(0, 900)}`) } }
const run = (...args) => { const p = spawnSync(asaan, args, { cwd: work, encoding: 'utf8', input: '' }); return { code: p.status, out: (p.stdout + p.stderr).replace(/\r/g, '') } }
const put = (name, text) => { fs.mkdirSync(path.dirname(path.join(work, name)), { recursive: true }); fs.writeFileSync(path.join(work, name), text) }
const read = name => fs.readFileSync(path.join(work, name), 'utf8')

// ---------- Repaired, and good after it ----------
const good = [
  ['a wrong letter', 'prnt("a")\n', 'print("a")\n'], ['two letters that changed places', 'pirnt("a")\n', 'print("a")\n'],
  ['a member', 'print([1].lenght)\n', 'print([1].length)\n'], ['semicolons', 'let a = 1; // one\nprint(a);\n', 'let a = 1 // one\nprint(a)\n'],
  ['single quotes', "print('a {b}')\n", 'print("a \\{b\\}")\n'], ['back quotes', 'let n = 1\nprint(`a ${n}`)\n', 'let n = 1\nprint("a {n}")\n'],
  ['const', 'fn f() {\n  const x = 5\n  print(x)\n}\nf()\n', 'fn f() {\n  let x = 5\n  print(x)\n}\nf()\n'], ['a type', 'let a: String = "x"\nprint(a)\n', 'let a: string = "x"\nprint(a)\n'],
  ['True', 'if True { print("a") }\n', 'if true { print("a") }\n'], ['function', 'function f(a: Integer) -> str { return "{a}" }\nprint(f(1))\n', 'fn f(a: int): string { return "{a}" }\nprint(f(1))\n'],
  ['===', 'if 1 === 1 { print("a") }\n', 'if 1 == 1 { print("a") }\n'], ['!==', 'if 1 !== 2 { print("a") }\n', 'if 1 != 2 { print("a") }\n'],
  ['and, or', 'if true and (true or false) { print("a") }\n', 'if true && (true || false) { print("a") }\n'], ['elif', 'let a = 1\nif a == 2 { print("a") } elif a == 1 { print("b") }\n', 'let a = 1\nif a == 2 { print("a") } else if a == 1 { print("b") }\n'],
  ['new', 'class A { n: int }\nlet a = new A(1)\nprint(a.n)\n', 'class A { n: int }\nlet a = A(1)\nprint(a.n)\n'], ['console.log', 'console.log("a")\n', 'print("a")\n'], ['println', 'println("a")\n', 'print("a")\n'],
  ['#', '# hello\nprint("a")\n', '// hello\nprint("a")\n'], ['$', '$a = 1\n', null], ['push', 'var l = [1]\nl.push(2)\nprint(l.size())\n', 'var l = [1]\nl.add(2)\nprint(l.length)\n'],
  ['toUpperCase', 'print("x".toUpperCase())\n', 'print("x".upper())\n'], ['await', 'print("{file.exists("a")}")\n', 'print("{await file.exists("a")}")\n'],
  ['await, and more after it', 'print("{(file.read("a") catch "")}")\nlet n = try file.read("a").length\n', null],
  ['throw', 'fn f() fails { throw new Error("No tea") }\nf() catch err { print("a") }\n', 'fn f() fails { fail "No tea" }\nf() catch err { print("a") }\n'],
  ['Windows line ends', 'let a = 1;\r\nprnt(a)\r\n', 'let a = 1\r\nprint(a)\r\n'],
]
for (const [name, from, to] of good) {
  put('a.an', from); const r = run('check', '--fix', 'a.an')
  if (to) check(name, r.code === 0 && read('a.an') === to && r.out.includes('repaired') && r.out.includes('No errors found'), { r, now: read('a.an') })
}
// ---------- Not sure, so nothing is changed ----------
const left = [
  ['two names are as close', 'let tota1 = 1\nlet tota2 = 2\nprint(tota3 + tota1 + tota2)\n'], ['one and many', 'let item = 1\nprint(items)\nprint(item)\n'], ['a short name', 'let ab = 1\nprint(ac)\nprint(ab)\n'],
  ['let that changes', 'let a = 1\na = 2\nprint(a)\n'], ['a missing catch', 'fn f(): int fails { fail "x" }\nprint(f())\n'], ['a page without allow', 'page "/" () { text("a") }\n'],
  ['quotes in quotes', "print('say \"a\"')\n"], ['substr counts in another way', 'print("abc".substr(1, 1))\n'], ['number', 'fn f(a: number) { print(a) }\nf(1)\n'], ['the word in a text', 'print("console.log;")\nprint(x1)\n'],
]
for (const [name, from] of left) { put('a.an', from); const r = run('check', '--fix', 'a.an'); check(name, r.code === 1 && read('a.an') === from && r.out.includes('left:'), { r, now: read('a.an') }) }

put('a.an', 'import { add } from "./b.an"\nprnt(add(1))\nprint(x1)\n'); put('b.an', 'export fn add(a: int): int { return a + 1; }\n')
let r = run('check', '--fix', 'a.an')
check('two files, and one mistake left', r.code === 1 && read('a.an').includes('print(add(1))') && read('b.an') === 'export fn add(a: int): int { return a + 1 }\n' && r.out.includes('2 mistakes repaired') && r.out.includes('1 left:') && r.out.includes('b.an, line 1: ; removed') && r.out.includes('a.an, line 2: prnt -> print'), r)
put('a.an', 'print("a")\n'); r = run('check', 'a.an', '--fix'); check('nothing to repair', r.code === 0 && r.out.includes('There is nothing to repair'), r)

// ---------- Codes: each has its words and its page, and every error has one ----------
{
  const rows = [...fs.readFileSync('src/repair.c', 'utf8').matchAll(/\{"(A\d\d\d)", "((?:[^"\\]|\\.)*)", "([^"]*)", "((?:[^"\\]|\\.)*)"\}/g)], seen = new Map()
  for (const [, code, part, topic, why] of rows) { if (topic && why) { check(`${code} stands there two times`, !seen.has(code), code); seen.set(code, topic) } else check(`${code} has no words`, seen.has(code), part) }
  for (const [code, topic] of seen) check(`the page of ${code}`, fs.existsSync(`docs/guide/${topic}.md`), topic)
  check('the general one is the last', rows.at(-1)[1] === 'A199' && rows.at(-1)[2] === '', rows.at(-1))
  for (const code of ['A104', 'a129', 'A155', 'A199']) { const r = run('guide', code); check(`guide ${code}`, r.code === 0 && r.out.startsWith(code.toUpperCase()) && r.out.includes('More: asaan guide '), r) }
  put('a.an', 'fn a() {}\nfn a() {}\nprnt(1)\nprnt(2)\n'); const r = run('check', 'a.an'); check('the codes after the errors', /More: asaan guide A129, asaan guide A102\s*$|More: asaan guide A102, asaan guide A129\s*$|More: asaan guide A\d+\s*$/.test(r.out), r)
}

// ---------- JSON ----------
put('a.an', 'prnt("a")\n'); let j = JSON.parse(run('check', '--json', 'a.an').out).errors[0]
check('repair in JSON', j.code === 'A102' && JSON.stringify(j.repair) === '{"line":1,"column":1,"endLine":1,"endColumn":5,"old":"prnt","new":"print","sure":true}', j)
put('a.an', 'let a = 1\na = 2\n'); j = JSON.parse(run('check', '--json', 'a.an').out).errors[0]
check('a repair that is not sure', j.code === 'A104' && j.repair.new === 'var' && j.repair.line === 1 && j.repair.sure === false, j)

// ---------- Guide ----------
r = run('guide'); check('all topics, at most 1,500 tokens', r.code === 0 && r.out.length < 6000 && r.out.includes('forms') && r.out.includes('chat'), r.out.length)
const pages = fs.readdirSync(path.join(root, 'docs/guide')).filter(f => f.endsWith('.md') && f !== 'README.md' && f !== 'whats-new.md').map(f => f.slice(0, -3))
for (const p of pages) { const r = run('guide', p); check(`topic ${p}`, r.code === 0 && r.out.startsWith('# ') && r.out.length < 11000, r.out.length) }
r = run('guide', 'list'); check('list is lists', r.out.startsWith('# Lists'), r); r = run('guide', 'lists', '--all'); check('--all', r.out.length > run('guide', 'lists').out.length && r.out.includes('```output'), r)
r = run('guide', 'lists', 'an empty list'); check('one part', r.out.startsWith('## An empty list') && !r.out.includes('Change a list'), r)
r = run('guide', 'send email'); check('search', r.code === 0 && r.out.includes('email.send') && r.out.includes('Also:'), r)
r = run('guide', 'upload a photo'); check('search 2', r.out.includes('request.file') || r.out.includes('upload'), r)
r = run('guide', 'xyzzy'); check('nothing found', r.code === 1 && r.out.includes('nothing about "xyzzy"'), r)
for (let i = 101; i <= 128; i++) { const r = run('guide', `A${i}`), topic = /guide (\S+)\n$/.exec(r.out)?.[1]; check(`code A${i}`, r.code === 0 && pages.includes(topic), r) }

// ---------- AGENTS.md ----------
r = run('ai', 'setup'); check('setup', r.code === 0 && read('AGENTS.md').includes('asaan guide') && read('CLAUDE.md') === '@AGENTS.md\n', r)
r = run('ai', 'setup'); check('again', r.code === 0 && r.out.includes('already right'), r)
const mine = read('AGENTS.md').replace('typed language', 'nice language'); put('AGENTS.md', mine); put('CLAUDE.md', 'mine\n')
r = run('ai', 'setup'); check('a changed file stays', r.code === 1 && read('AGENTS.md') === mine && read('CLAUDE.md') === 'mine\n' && r.out.includes('your own'), r)
for (const kind of ['website', 'program', 'package', 'api', 'login', 'app']) { r = run('new', `my-${kind}`, kind); check(`new ${kind}`, r.code === 0 && read(`my-${kind}/AGENTS.md`).includes('asaan guide') && read(`my-${kind}/CLAUDE.md`) === '@AGENTS.md\n', r) }

if (!bad) fs.rmSync(work, { recursive: true, force: true })
console.log(bad ? `${bad} of ${count} bad` : `ok    helper: ${count} checks`)
process.exit(bad ? 1 : 0)
