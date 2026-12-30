// Connects VS Code with `asaan lsp`. Plain JavaScript, without other packages.
const vscode = require('vscode')
const { spawn } = require('child_process')
const fs = require('fs')
const path = require('path')
const { Debugger } = require('./debug')

let server = null, errors = null, stopped = false, restarts = 0

// Only full paths from PATH: a project from someone else could have its own asaan.exe.
function findProgram() {
  const chosen = vscode.workspace.getConfiguration('asaan').get('path')
  if (chosen) return path.isAbsolute(chosen) ? chosen : null
  const name = process.platform === 'win32' ? 'asaan.exe' : 'asaan'
  for (const part of (process.env.PATH || '').split(path.delimiter)) {
    const folder = part.replace(/^"(.*)"$/, '$1')
    if (path.isAbsolute(folder) && fs.existsSync(path.join(folder, name))) return path.join(folder, name)
  }
  return null
}

class Server {
  constructor(program) {
    this.waiting = new Map()
    this.next = 1
    this.data = Buffer.alloc(0)
    this.process = spawn(program, ['lsp'], { cwd: path.dirname(program), windowsHide: true, stdio: ['pipe', 'pipe', 'ignore'] })
    this.process.stdout.on('data', part => this.read(part))
    this.process.stdin.on('error', () => {})
    this.process.on('error', () => this.end())
    this.process.on('exit', () => this.end())
    this.request('initialize', { processId: process.pid, rootUri: null, capabilities: {} })
    this.tell('initialized', {})
  }
  end() {
    for (const done of this.waiting.values()) done(null)
    this.waiting.clear()
    if (server !== this) return
    server = null
    if (!stopped && restarts++ < 5) setTimeout(start, 1000)
  }
  send(message) {
    const body = Buffer.from(JSON.stringify({ jsonrpc: '2.0', ...message }))
    if (this.process.stdin.writable) this.process.stdin.write(Buffer.concat([Buffer.from(`Content-Length: ${body.length}\r\n\r\n`), body]))
  }
  tell(method, params) { this.send({ method, params }) }
  request(method, params) {
    const id = this.next++
    return new Promise(done => { this.waiting.set(id, done); this.send({ id, method, params }) })
  }
  read(part) {
    this.data = Buffer.concat([this.data, part])
    for (;;) {
      const at = this.data.indexOf('\r\n\r\n')
      if (at < 0) return
      const size = Number(/content-length: *(\d+)/i.exec(this.data.toString('latin1', 0, at))?.[1])
      if (!Number.isInteger(size)) return this.process.kill()
      if (this.data.length < at + 4 + size) return
      const message = JSON.parse(this.data.toString('utf8', at + 4, at + 4 + size))
      this.data = this.data.subarray(at + 4 + size)
      if (message.method === 'textDocument/publishDiagnostics') showErrors(message.params)
      else if (this.waiting.has(message.id)) {
        this.waiting.get(message.id)(message.error ? null : message.result)
        this.waiting.delete(message.id)
      }
    }
  }
}

const range = r => new vscode.Range(r.start.line, r.start.character, r.end.line, r.end.character)

function showErrors({ uri, diagnostics }) {
  errors.set(vscode.Uri.parse(uri), diagnostics.map(d => {
    const error = new vscode.Diagnostic(range(d.range), d.message, vscode.DiagnosticSeverity.Error)
    error.source = d.source
    return error
  }))
}

const isOurs = doc => doc.languageId === 'asaan'
const place = (doc, position) => ({ textDocument: { uri: doc.uri.toString() }, position: { line: position.line, character: position.character } })
const open = doc => server?.tell('textDocument/didOpen', { textDocument: { uri: doc.uri.toString(), languageId: 'asaan', version: doc.version, text: doc.getText() } })

function start() {
  if (server || stopped) return
  const program = findProgram()
  if (!program) {
    vscode.window.showWarningMessage('Asaan was not found, so only colors work. Install Asaan, or set asaan.path to the full path of asaan.exe.')
    return
  }
  server = new Server(program)
  vscode.workspace.textDocuments.filter(isOurs).forEach(open)
}

exports.activate = context => {
  stopped = false
  restarts = 0
  errors = vscode.languages.createDiagnosticCollection('asaan')
  start()
  const on = { language: 'asaan' }
  context.subscriptions.push(
    errors,
    vscode.workspace.onDidOpenTextDocument(doc => { if (isOurs(doc)) open(doc) }),
    vscode.workspace.onDidChangeTextDocument(e => {
      if (isOurs(e.document)) server?.tell('textDocument/didChange', { textDocument: { uri: e.document.uri.toString(), version: e.document.version }, contentChanges: [{ text: e.document.getText() }] })
    }),
    vscode.workspace.onDidSaveTextDocument(doc => { if (isOurs(doc)) server?.tell('textDocument/didSave', { textDocument: { uri: doc.uri.toString() } }) }),
    vscode.workspace.onDidCloseTextDocument(doc => {
      if (!isOurs(doc)) return
      server?.tell('textDocument/didClose', { textDocument: { uri: doc.uri.toString() } })
      errors.delete(doc.uri)
    }),
    vscode.debug.registerDebugConfigurationProvider('asaan', {
      resolveDebugConfiguration(folder, config) { // F5 without a launch.json
        if (!config.type && !config.request && vscode.window.activeTextEditor && isOurs(vscode.window.activeTextEditor.document))
          Object.assign(config, { type: 'asaan', name: 'Run this file', request: 'launch', program: '${file}' })
        if (!config.program) return vscode.window.showErrorMessage('Open an .an file first, and then press F5.').then(() => undefined)
        return config
      }
    }),
    vscode.debug.registerDebugAdapterDescriptorFactory('asaan', {
      createDebugAdapterDescriptor() {
        const program = findProgram()
        if (!program) throw new Error('Asaan was not found. Install it, or set asaan.path to the full path of asaan.exe.')
        const said = new vscode.EventEmitter(), one = new Debugger(program, m => said.fire(m))
        return new vscode.DebugAdapterInlineImplementation({ onDidSendMessage: said.event, handleMessage: m => one.handle(m), dispose: () => one.end() })
      }
    }),
    vscode.languages.registerHoverProvider(on, {
      async provideHover(doc, position) {
        const r = await server?.request('textDocument/hover', place(doc, position))
        return r ? new vscode.Hover(new vscode.MarkdownString(r.contents.value), range(r.range)) : null
      }
    }),
    vscode.languages.registerDefinitionProvider(on, {
      async provideDefinition(doc, position) {
        const r = await server?.request('textDocument/definition', place(doc, position))
        return r ? new vscode.Location(vscode.Uri.parse(r.uri), range(r.range)) : null
      }
    }),
    vscode.languages.registerCompletionItemProvider(on, {
      async provideCompletionItems(doc, position) {
        const list = await server?.request('textDocument/completion', place(doc, position))
        return (list || []).map(i => {
          const item = new vscode.CompletionItem(i.label, i.kind - 1) // VS Code counts from 0
          item.detail = i.detail
          return item
        })
      }
    }, '.'),
    vscode.languages.registerCodeActionsProvider(on, { // the light bulb: repairs of simple mistakes
      async provideCodeActions(doc, where) {
        const list = await server?.request('textDocument/codeAction', { textDocument: { uri: doc.uri.toString() }, range: { start: where.start, end: where.end }, context: { diagnostics: [] } }).catch(() => []) // an older asaan does not know it
        return (list || []).map(a => {
          const action = new vscode.CodeAction(a.title, vscode.CodeActionKind.QuickFix)
          action.isPreferred = a.isPreferred
          action.edit = new vscode.WorkspaceEdit()
          for (const [uri, edits] of Object.entries(a.edit.changes)) action.edit.set(vscode.Uri.parse(uri), edits.map(e => new vscode.TextEdit(range(e.range), e.newText)))
          return action
        })
      }
    }),
    vscode.languages.registerDocumentFormattingEditProvider(on, {
      async provideDocumentFormattingEdits(doc) {
        const list = await server?.request('textDocument/formatting', { textDocument: { uri: doc.uri.toString() }, options: {} })
        return (list || []).map(e => new vscode.TextEdit(range(e.range), e.newText))
      }
    })
  )
}

exports.deactivate = async () => {
  stopped = true
  const old = server
  if (!old) return
  await Promise.race([old.request('shutdown'), new Promise(done => setTimeout(done, 1000))])
  old.tell('exit')
}
