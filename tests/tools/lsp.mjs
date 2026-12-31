// Tests `asaan lsp` and the VS Code extension: node lsp.mjs asaan.exe work-folder
import { spawn } from 'node:child_process'
import { createRequire } from 'node:module'
import fs from 'node:fs'
import path from 'node:path'
import { pathToFileURL, fileURLToPath } from 'node:url'
import Module from 'node:module'

const [program, folder] = process.argv.slice(2).map(p => path.resolve(p))
let bad = 0, count = 0
const check = (name, ok, detail) => { count++; if (!ok) { bad++; console.log(`FAIL lsp: ${name}\n     ${JSON.stringify(detail)?.slice(0, 1500)}`) } }

function connect() {
  const p = spawn(program, ['lsp'], { stdio: ['pipe', 'pipe', 'inherit'] })
  const s = { p, seen: [], waiting: new Map(), data: Buffer.alloc(0), id: 1, news: [] }
  s.ended = new Promise(done => p.on('exit', done))
  p.stdin.on('error', () => {})
  p.stdout.on('data', d => {
    s.data = Buffer.concat([s.data, d])
    for (;;) {
      const at = s.data.indexOf('\r\n\r\n')
      if (at < 0) return
      const size = Number(/Content-Length: (\d+)/.exec(s.data.toString('latin1', 0, at))[1])
      if (s.data.length < at + 4 + size) return
      const m = JSON.parse(s.data.toString('utf8', at + 4, at + 4 + size))
      s.data = s.data.subarray(at + 4 + size)
      if (m.id !== undefined && s.waiting.has(m.id)) { s.waiting.get(m.id)(m); s.waiting.delete(m.id) } else s.news.push(m)
    }
  })
  s.raw = b => { b = Buffer.from(b); p.stdin.write(Buffer.concat([Buffer.from(`Content-Length: ${b.length}\r\n\r\n`), b])) }
  s.tell = (method, params) => s.raw(JSON.stringify({ jsonrpc: '2.0', method, params }))
  s.ask = (method, params) => new Promise((done, fail) => {
    const id = s.id++, timer = setTimeout(() => fail(new Error(`no answer to ${method}`)), 20000)
    s.ended.then(code => { clearTimeout(timer); fail(new Error(`ended with ${code} at ${method}`)) })
    s.waiting.set(id, m => { clearTimeout(timer); done(m) })
    s.raw(JSON.stringify({ jsonrpc: '2.0', id, method, params }))
  })
  return s
}

fs.mkdirSync(path.join(folder, 'parts'), { recursive: true })
const main = path.join(folder, 'main.an'), shop = path.join(folder, 'parts', 'shop.an')
fs.writeFileSync(shop, '// Adds the tax.\nexport fn withTax(price: decimal): decimal { return price * 1.2 }\n')
const uri = pathToFileURL(main).href.replace(/^file:\/\/\/([A-Za-z]):/, (_, d) => `file:///${d.toLowerCase()}%3A`) // as VS Code writes it
const text = `import { withTax } from "./parts/shop.an"

// Somebody who buys.
class Buyer {
  name: string
  private pin: int = 0
  var visits: int = 1
  fn hello(): string { return "Hi {this.name}" }
}
enum Kind {
  small
  big
}

fn show(buyer: Buyer, times: int) {
  let greeting = "سلام 😀 {buyer.name}"
  for i in 1..times {
    print("{greeting} {i}")
  }
  print(withTax(2.5))
}

fn main() {
  let first = Buyer("Ali")
  show(first, times: 2)
  let kind = Kind.big
  print(kind)
  print("a".shout())
}

// Makes it loud.
fn string.shout(times: int = 1): string { return this.repeat(times) }
`
const s = connect()
const doc = { textDocument: { uri } }
const at = (word, skip = 0, inText = text) => {
  const i = inText.indexOf(word) + skip, before = inText.slice(0, i).split('\n')
  return { ...doc, position: { line: before.length - 1, character: before.at(-1).length } }
}
const errorsNow = async () => { await s.ask('textDocument/formatting', doc); return s.news.filter(m => m.method === 'textDocument/publishDiagnostics' && m.params.uri === uri).at(-1)?.params.diagnostics }
const change = t => s.tell('textDocument/didChange', { textDocument: { uri }, contentChanges: [{ text: t }] })
try {
  const start = await s.ask('initialize', { capabilities: {} })
  check('initialize', start.result.capabilities.hoverProvider, start)
  s.tell('initialized', {})
  s.tell('textDocument/didOpen', { textDocument: { uri, languageId: 'asaan', version: 1, text } })
  let e = await errorsNow()
  check('no errors', e?.length === 0, e)
  const hover = async (word, skip, want) => { const r = await s.ask('textDocument/hover', at(word, skip)); check(`hover ${word}`, r.result?.contents.value.includes(want), r) }
  await hover('greeting} {i', 2, 'let greeting: string')
  await hover('buyer.name}', 7, 'Buyer.name: string')
  await hover('Buyer("Ali', 1, 'Somebody who buys.')
  await hover('show(first', 1, 'fn show(buyer: Buyer, times: int)')
  await hover('withTax(2', 1, 'Adds the tax.')
  await hover('times: 2', 1, 'times: int')
  await hover('big\n  print', 1, 'Kind.big')
  await hover('shout())', 1, 'Makes it loud.')
  await hover('shout(times', 1, 'fn string.shout(times: int = ...): string')
  await hover('Buyer, times', 1, 'class Buyer')
  await hover('name}"\n', 1, 'Buyer.name')
  const go = async (word, skip, line, character, file = main) => {
    const r = (await s.ask('textDocument/definition', at(word, skip))).result
    check(`definition ${word}`, r?.range.start.line === line && r.range.start.character === character && fileURLToPath(r.uri).toLowerCase() === file.toLowerCase(), r)
  }
  await go('buyer.name}', 1, 14, 8)
  await go('buyer.name}', 7, 4, 2)
  await go('first, times', 1, 23, 6)
  await go('withTax(2', 1, 1, 10, shop)
  await go('Kind.big', 1, 9, 5)
  await go('shout())', 1, 31, 10)
  // After emoji and Urdu letters, places are counted as editors do.
  const place = (await s.ask('textDocument/hover', at('buyer.name}', 7))).result.range.start
  check('utf-16 place', place.character === at('buyer.name}', 6).position.character, place)
  const complete = async (name, before, want, never = []) => {
    const t = text.replace('  let kind = Kind.big\n', `  ${before.replace('|', '')}\n  let kind = Kind.big\n`) + (/<Sale>|db\.sa|sale\./.test(before) ? 'class Sale {\n  id: int\n  name: string\n  visits: int\n}\ntable sales of Sale { }\n' : '')
    change(t)
    const r = await s.ask('textDocument/completion', at(`\n  ${before.replace('|', '')}\n`, 3 + before.indexOf('|'), t)), names = (r.result ?? []).map(i => i.label)
    check(`suggest ${name}`, want.every(w => names.includes(w)) && !never.some(w => names.includes(w)), names)
  }
  await complete('fields', 'first.|', ['name', 'visits', 'hello'], ['pin', 'let'])
  await complete('fields after letters', 'first.vis|', ['visits'])
  await complete('fields in a call', 'print(first.|', ['name'])
  await complete('fields in an if', 'if first.|', ['name'])
  await complete('text', '"a".|', ['trim', 'length', 'shout'], ['add'])
  await complete('list', '[1, 2].|', ['map', 'filter', 'sort', 'groupBy'], ['trim', 'shout'])
  await complete('number', '(1.5).|', ['format', 'money'], ['trim'])
  await complete('ready functions', 'math.|', ['round', 'max'], ['now'])
  await complete('log', 'log.|', ['info', 'error'])
  await complete('enum', 'print(Kind.|)', ['small', 'big'], ['name'])
  await complete('db', 'try await db.|', ['all', 'insert'])
  await complete('tables', 'try await db.sa|', ['sales', 'all'])
  await complete('calls of a table', 'try await db.sales.|', ['all', 'count', 'with'], ['name'])
  await complete('fields of a row', 'let rows = await db.all<Sale>((b) => b.|) catch []', ['name', 'visits'], ['trim'])
  await complete('fields of a row, later', 'let rows = await db.count<Sale>((b) => b.visits > 2 && b.name == first.|) catch 0', ['name', 'visits'], ['trim'])
  await complete('text of a row', 'let rows = await db.count<Sale>((b) => b.name.|) catch 0', ['contains', 'lower'], ['visits'])
  await complete('names', 'fi|', ['first', 'show', 'withTax', 'Buyer', 'print', 'return'], ['greeting', 'kind'])
  await complete('cookie', 'cookie.|', ['get', 'set', 'remove'])
  await complete('server functions', 'send|', ['sendFile', 'sendText'])
  await complete('names in a call', 'show(|', ['first'])
  await complete('nothing after a range', 'for i in 1..|', ['first'])
  change(text.replace('first, times', 'frist, times'))
  e = await errorsNow()
  check('error', e?.length === 1 && e[0].message.includes('Did you mean `first`') && e[0].range.start.line === 24 && e[0].range.start.character === 7 && e[0].range.end.character === 12, e)
  s.tell('textDocument/didOpen', { textDocument: { uri: pathToFileURL(shop).href, text: 'export fn withTax(price: decimal): decimal { return prise }\n' } })
  change(text)
  e = await errorsNow()
  const sameDrive = e?.length === 1 && e[0].message.includes('In parts/shop.an, line 1') && e[0].range.start.line === 0
  check('error in an open import', sameDrive, e)
  s.tell('textDocument/didClose', { textDocument: { uri: pathToFileURL(shop).href } })
  const shopErrors = () => s.news.filter(m => m.method === 'textDocument/publishDiagnostics' && m.params.uri.toLowerCase().endsWith('shop.an')).at(-1)?.params.diagnostics
  await errorsNow()
  check('the good file on the disk is used after closing', shopErrors()?.length === 0 && (await errorsNow()).length === 0, shopErrors())
  const goodShop = fs.readFileSync(shop, 'utf8')
  fs.writeFileSync(shop, '\n' + goodShop.replace('price *', 'prise *'))
  change(text)
  await errorsNow()
  check('error in the file that is not open', shopErrors()?.length === 1 && shopErrors()[0].range.start.line === 2 && shopErrors()[0].message.startsWith('`prise`'), shopErrors())
  fs.writeFileSync(shop, goodShop)
  change(text)
  await errorsNow()
  check('and it goes away', shopErrors()?.length === 0, shopErrors())
  const login = fs.readFileSync('samples/12-private-notes.an', 'utf8')
  change(login)
  e = await errorsNow()
  check('logins have no errors', e?.length === 0, e)
  const say = async (word, skip) => (await s.ask('textDocument/hover', at(word, skip, login))).result?.contents.value
  check('hover user', (await say('user.email}")', 1))?.includes('user: User'), await say('user.email}")', 1))
  check('hover auth', (await say('auth.check', 6))?.includes('login: email') && (await say('auth.check', 6)).includes('gives bool'), await say('auth.check', 6))
  check('hover secret', (await say('passwordHash: string', 1))?.includes('secret User.passwordHash'), await say('passwordHash: string', 1))
  for (const [write, want] of [['auth.', ['hash', 'check', 'signIn', 'signOut', 'user', 'resetCode', 'userOfCode']], ['user.', ['email', 'role']], ['us', ['user']]]) {
    const t = login.replace('  heading("Notes of', `  ${write}\n  heading("Notes of`)
    change(t)
    const names = (await s.ask('textDocument/completion', at(`  ${write}\n`, 2 + write.length, t))).result.map(i => i.label)
    check(`suggest ${write}`, want.every(w => names.includes(w)), names)
  }
  change('let one = 1\nprint(2)\n')
  e = await errorsNow()
  check('a warning', e?.length === 1 && e[0].severity === 2 && e[0].range.start.line === 0 && e[0].range.start.character === 4, e)
  change('let one = 1\nprint(two)\n')
  e = await errorsNow()
  check('no warnings next to an error', e?.length === 1 && e[0].severity === 1, e)
  // ---------- ...numbers, several values, and `as` ----------
  const more = `import { withTax as taxed } from "./parts/shop.an"

fn sum(...numbers: int): int { return numbers.length }
fn ends(list: [int]): (int, string) { return (list[0], "end") }

fn main() {
  let (low, word) = ends([1])
  print("{low} {word} {sum(1, 2)} {taxed(1)}")
  fn inner(...all: string): int { return all.length }
  print(inner("a"))
}
`
  change(more)
  e = await errorsNow()
  check('no errors in the new syntax', e?.length === 0, e)
  const about = async (word, skip, want) => { const r = await s.ask('textDocument/hover', at(word, skip, more)); check(`hover ${want}`, r.result?.contents.value.includes(want), r) }
  await about('sum(1', 1, 'fn sum(...numbers: int): int')
  await about('ends([1]', 1, 'fn ends(list: [int]): (int, string)')
  await about('low, word', 1, 'let low: int')
  await about('word) =', 1, 'let word: string')
  await about('word} {sum', 1, 'let word: string')
  await about('taxed(1)', 1, 'Adds the tax.')
  await about('taxed }', 1, 'Adds the tax.')
  await about('withTax as', 1, 'Adds the tax.')
  await about('inner("a")', 1, 'fn inner(...all: string): int')
  const from = (await s.ask('textDocument/definition', at('taxed(1)', 1, more))).result
  check('definition of a new name', from?.range.start.line === 1 && fileURLToPath(from.uri).toLowerCase() === shop.toLowerCase(), from)
  {
    const groups = 'group admin "/admin" allow public\ngroup admin {\n  page "/" () { title("Hello") }\n}\n'
    change(groups)
    const r = await s.ask('textDocument/hover', at('admin {', 1, groups)), to = (await s.ask('textDocument/definition', at('admin {', 1, groups))).result
    check('a group with a name', r.result?.contents.value.includes('group admin "/admin"') && to?.range.start.line === 0, [r, to])
    change(more)
  }
  {
    const t = more.replace('  fn inner', '  ta\n  fn inner')
    change(t)
    const names = (await s.ask('textDocument/completion', at('  ta\n', 4, t))).result.map(i => i.label)
    check('suggest the new name', names.includes('taxed') && names.includes('low') && names.includes('sum') && !names.includes('withTax') && !names.some(n => n.startsWith('(')), names)
  }
  const ugly = 'fn main( ){\nprint( "a" )\n}'
  change(ugly)
  const edits = (await s.ask('textDocument/formatting', doc)).result
  check('format', edits?.length === 1 && edits[0].newText === 'fn main() {\n  print("a")\n}\n' && edits[0].range.end.line === 2 && edits[0].range.end.character === 1, edits)
  change('// é😀\nprnt("😀"); let a = 1')
  const fixes = (await s.ask('textDocument/codeAction', { ...doc, range: { start: { line: 1, character: 0 }, end: { line: 1, character: 20 } } })).result
  check('light bulb', fixes?.length === 1 && fixes[0].title === 'Remove `;`' && fixes[0].kind === 'quickfix' && fixes[0].isPreferred === false && fixes[0].edit.changes[uri][0].range.start.character === 10 && fixes[0].edit.changes[uri][0].newText === '', fixes)
  check('no light bulb on another line', (await s.ask('textDocument/codeAction', { ...doc, range: { start: { line: 0, character: 0 }, end: { line: 0, character: 1 } } })).result?.length === 0)
  change('fn main( {')
  check('format with a mistake', (await s.ask('textDocument/formatting', doc)).result?.length === 0)

  // ---------- Hostile input ----------
  // Many checks in one program: nothing of the check before may be used again, also when it stopped in the middle.
  const tables = 'class User { id: int, name: string }\nclass Order { id: int, userId: int }\ntable users of User { id: auto }\ntable orders of Order { id: auto, userId: references User }\n'
  for (let i = 0; i < 12; i++) {
    change(tables + 'fn n' + i + '(user: User) fails { for o in try await user.orders() { print(o.id) } }\n')
    await errorsNow()
    change('server fn save(name: string) fails allow public { }\npage "/" () allow public {\n  form(save) { rows("a") { input(label: "N", name: }\n')
    await errorsNow()
  }
  const alive = async name => { const r = await s.ask('textDocument/hover', at('x', 0, 'x')).catch(e => e.message); check(`alive after ${name}`, typeof r === 'object', r) }
  for (const b of ['', 'null', '[]', '{', '"', '"\\', '{"a":}', '{"method":5}', '{"id":1}', '{"method":"textDocument/didOpen"}', '{"method":"textDocument/didOpen","params":{"textDocument":[]}}',
    '{"method":"textDocument/didOpen","params":{"textDocument":{"uri":"file:///%","text":"import { a } from \\"./b.an\\""}}}', '{"method":"textDocument/didOpen","params":{"textDocument":{"uri":"file://other-pc/share/a.an","text":"import { a } from \\"./b.an\\""}}}',
    '{"method":"textDocument/didOpen","params":{"textDocument":{"uri":"x\\u0000y","text":""}}}', '{"method":"textDocument/didChange","params":{"contentChanges":[{"text":"a"}]}}',
    '['.repeat(100000), '{"a":'.repeat(100000), '1e999', '-', '"\\ud800"', Buffer.from([0xff, 0xfe, 0]), Buffer.alloc(1000)]) s.raw(b)
  await alive('wrong JSON')
  for (const position of [{ line: -1, character: 0 }, { line: 1e300, character: 1e300 }, { line: 'a' }, null, { line: 0.5, character: 0.5 }]) {
    for (const m of ['hover', 'definition', 'completion']) await s.ask(`textDocument/${m}`, { ...doc, position })
  }
  await alive('wrong places')
  for (const t of ['\0', 'x\0y', '\ud800', '('.repeat(50000), '{'.repeat(50000), '"{'.repeat(5000), '/*', 'let x = "'.repeat(1000), 'a.'.repeat(30000), '-'.repeat(50000), 'if a { } else '.repeat(20000), 'x\n'.repeat(100000), '\r\n\r\n', '[1,'.repeat(20000), 'import { a } from "./main.an"', 'import { a } from "./CON.an"', 'é'.repeat(1000)]) {
    change(t)
    const end = { line: 0, character: t.length }
    for (const m of ['hover', 'definition', 'completion', 'formatting']) await s.ask(`textDocument/${m}`, { ...doc, position: end })
  }
  await alive('wrong programs')
  // Random damage, with a fixed start so that a failure can be repeated.
  let seed = 42
  const pick = n => (seed = (seed * 1103515245 + 12345) & 0x7fffffff) % n
  for (let i = 0; i < 400; i++) {
    let t = text
    for (let k = 0; k < 3; k++) { const p = pick(t.length); t = t.slice(0, p) + ['', '(', '{', '"', '.', 'x', '\n', '}', '"""', '?'][pick(10)] + t.slice(p + pick(6)) }
    change(t)
    const position = { line: pick(30), character: pick(40) }
    await Promise.all(['hover', 'definition', 'completion'].map(m => s.ask(`textDocument/${m}`, { ...doc, position })))
  }
  await alive('random damage')
  const wrong = await s.ask('nothing/here', {})
  check('unknown request', wrong.error?.code === -32601, wrong)
  await s.ask('shutdown')
  s.tell('exit')
  check('exit code', await s.ended === 0)
} catch (error) { check('server', false, error.stack) }
for (const [name, b] of [['a wrong size', 'Content-Length: 99999999999\r\n\r\n'], ['a minus size', 'Content-Length: -5\r\n\r\n'], ['no size', 'Hello: x\r\n\r\n'], ['a long line', 'x'.repeat(5000)], ['half a message', 'Content-Length: 50\r\n\r\n{']]) {
  const t = connect()
  t.p.stdin.end(b)
  check(`ends after ${name}`, await t.ended === 1)
}

// ---------- The VS Code extension, with a small stand-in for VS Code ----------
const events = {}, providers = {}, shown = new Map(), warnings = []
const on = name => f => { events[name] = f; return {} }
class Range { constructor(a, b, c, d) { this.start = { line: a, character: b }; this.end = { line: c, character: d } } }
const extensionDoc = { languageId: 'asaan', version: 1, uri: { toString: () => uri }, body: text, getText() { return this.body } }
const vscode = {
  debug: { registerDebugConfigurationProvider: (_, p) => providers.debugConfig = p, registerDebugAdapterDescriptorFactory: (_, p) => providers.debug = p },
  EventEmitter: class { fire() {} }, DebugAdapterInlineImplementation: class { constructor(a) { this.adapter = a } },
  Range, Hover: class { constructor(c, r) { this.contents = c; this.range = r } }, MarkdownString: class { constructor(v) { this.value = v } },
  Location: class { constructor(u, r) { this.uri = u; this.range = r } }, CompletionItem: class { constructor(l, k) { this.label = l; this.kind = k } },
  TextEdit: class { constructor(r, t) { this.range = r; this.newText = t } }, Diagnostic: class { constructor(r, m) { this.range = r; this.message = m } },
  CodeAction: class { constructor(t, k) { this.title = t; this.kind = k } }, CodeActionKind: { QuickFix: 'quickfix' }, WorkspaceEdit: class { set(u, e) { this.uri = u; this.edits = e } },
  DiagnosticSeverity: { Error: 0 }, Uri: { parse: u => ({ toString: () => u }) }, window: { showWarningMessage: m => warnings.push(m) },
  workspace: { getConfiguration: () => ({ get: () => program }), textDocuments: [extensionDoc], onDidOpenTextDocument: on('open'), onDidChangeTextDocument: on('change'), onDidSaveTextDocument: on('save'), onDidCloseTextDocument: on('close') },
  languages: {
    createDiagnosticCollection: () => ({ set: (u, d) => shown.set(u.toString(), d), delete: u => shown.delete(u.toString()) }),
    registerHoverProvider: (_, p) => providers.hover = p, registerDefinitionProvider: (_, p) => providers.definition = p,
    registerCompletionItemProvider: (_, p) => providers.completion = p, registerDocumentFormattingEditProvider: (_, p) => providers.format = p, registerCodeActionsProvider: (_, p) => providers.actions = p
  }
}
const load = Module._load
Module._load = (name, ...rest) => name === 'vscode' ? vscode : load(name, ...rest)
const extension = createRequire(import.meta.url)(path.resolve(path.dirname(fileURLToPath(import.meta.url)), '../../editor/vscode/extension.js'))
try {
  extension.activate({ subscriptions: [] })
  const h = await providers.hover.provideHover(extensionDoc, at('show(first', 1).position)
  check('extension debugger', typeof providers.debug.createDebugAdapterDescriptor().adapter.handleMessage === 'function', '')
  check('extension hover', h?.contents.value.includes('fn show'), h)
  check('extension definition', (await providers.definition.provideDefinition(extensionDoc, at('first, times', 1).position))?.range.start.line === 23)
  extensionDoc.body = text.replace('print(kind)', 'print(first.)')
  events.change({ document: extensionDoc })
  const items = await providers.completion.provideCompletionItems(extensionDoc, at('first.)', 6, extensionDoc.body).position)
  check('extension suggestions', items.some(i => i.label === 'visits' && i.kind === 4), items)
  check('extension errors', shown.get(uri)?.length >= 1, [...shown])
  extensionDoc.body = 'prnt(1)'
  events.change({ document: extensionDoc })
  const bulb = await providers.actions.provideCodeActions(extensionDoc, { start: { line: 0, character: 1 }, end: { line: 0, character: 1 } })
  check('extension light bulb', bulb.length === 1 && bulb[0].title === 'Write `print`' && bulb[0].isPreferred && bulb[0].edit.edits[0].newText === 'print', bulb)
  extensionDoc.body = 'print( 1 )'
  events.change({ document: extensionDoc })
  check('extension format', (await providers.format.provideDocumentFormattingEdits(extensionDoc))[0]?.newText === 'print(1)\n')
  await extension.deactivate()
  check('extension has no warnings', warnings.length === 0, warnings)
} catch (error) { check('extension', false, error.stack) }
console.log(`lsp: ${count} checks, ${bad} failed`)
setTimeout(() => process.exit(bad ? 1 : 0), 200)
