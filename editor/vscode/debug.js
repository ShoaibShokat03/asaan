// The debugger: speaks the Debug Adapter Protocol with the editor, and simple lines with the program (runtime/debug.h).
// Nothing here needs VS Code itself, so it can be tested alone.
const net = require('net')
const path = require('path')
const crypto = require('crypto')
const { spawn } = require('child_process')

class Debugger {
  // `send` gets each message for the editor
  constructor(program, send) {
    this.program = program
    this.tell = send
    this.seq = 1
    this.wanted = new Map() // file -> lines
    this.answers = []
    this.refs = new Map()
    this.next = 1
    this.stopped = false
    this.reverse = new Map()
  }
  send(message) { this.tell({ seq: this.seq++, ...message }) }
  event(event, body) { this.send({ type: 'event', event, body }) }

  handle(message) {
    if (message.type === 'response') {
      this.reverse.get(message.request_seq)?.(message)
      this.reverse.delete(message.request_seq)
      return
    }
    if (message.type !== 'request') return
    const answer = (body, problem) => this.send({ type: 'response', request_seq: message.seq, command: message.command, success: !problem, message: problem, body })
    const run = this['on_' + message.command]
    if (!run) return answer(undefined, `\`${message.command}\` is not possible`)
    Promise.resolve(run.call(this, message.arguments || {})).then(body => {
      answer(body)
      if (message.command === 'disconnect' || message.command === 'terminate') this.end()
    }, e => answer(undefined, e.message))
  }

  // ---------- Start and end ----------

  on_initialize() { return { supportsConfigurationDoneRequest: true, supportsTerminateRequest: true, supportsEvaluateForHovers: true, exceptionBreakpointFilters: [] } }

  async on_launch(args) {
    const file = path.resolve(args.cwd || path.dirname(args.program), args.program)
    this.folder = args.cwd || path.dirname(file)
    this.atStart = !!args.stopOnEntry
    const secret = crypto.randomBytes(24).toString('hex')
    this.door = net.createServer(socket => this.meet(socket, secret))
    await new Promise((done, bad) => this.door.on('error', bad).listen(0, '127.0.0.1', done))
    const env = { ASAAN_DEBUG: `${this.door.address().port} ${secret}` }
    const words = ['debug', file, ...(args.args || []).map(String)]
    if (args.console === 'internalConsole') {
      this.child = spawn(this.program, words, { cwd: this.folder, env: { ...process.env, ...args.env, ...env }, windowsHide: true, stdio: ['ignore', 'pipe', 'pipe'] })
      for (const category of ['stdout', 'stderr']) this.child[category].setEncoding('utf8').on('data', output => this.event('output', { category, output }))
      this.child.on('error', e => { this.event('output', { category: 'stderr', output: `Asaan could not start: ${e.message}\n` }); this.end() })
      this.child.on('close', code => { this.event('exited', { exitCode: code ?? 1 }); this.end() })
      return
    }
    const request = { type: 'request', command: 'runInTerminal', arguments: { kind: 'integrated', title: 'Asaan', cwd: this.folder, args: [this.program, ...words], env: { ...args.env, ...env } } }
    const said = await new Promise(done => { this.reverse.set(this.seq, done); this.send(request) })
    if (!said.success) throw new Error(said.message || 'The terminal could not start')
    // In a terminal nobody says when there was a mistake in the code. Then the program never calls.
    const id = said.body?.shellProcessId || said.body?.processId
    this.watch = setInterval(() => {
      try { if (id && !this.socket) process.kill(id, 0) } catch { this.end() }
    }, 1000)
  }

  end() {
    if (this.over) return
    this.over = true
    clearInterval(this.watch)
    for (const done of this.answers.splice(0)) done([])
    this.socket?.destroy() // the program ends when this is closed
    this.door?.close()
    if (this.child && this.child.exitCode === null && !this.socket) this.child.kill()
    this.event('terminated')
  }
  on_disconnect() {}
  on_terminate() {}

  // ---------- The program ----------

  meet(socket, secret) {
    let text = '', known = false
    socket.setEncoding('utf8')
    socket.setNoDelay(true)
    socket.on('error', () => {})
    socket.on('close', () => { if (known && !this.child) this.end() })
    socket.on('data', part => {
      text += part
      for (let at; (at = text.indexOf('\n')) >= 0;) {
        const line = JSON.parse(text.slice(0, at))
        text = text.slice(at + 1)
        if (!known) {
          if (line.secret !== secret || this.socket) return socket.destroy()
          known = true
          this.door.close()
          this.socket = socket
          this.files = line.files.map(f => path.resolve(this.folder, f))
          this.places = [...new Set(line.places)].sort((a, b) => a - b)
          this.event('initialized')
        } else if (line.stopped) {
          this.stopped = true
          this.refs.clear()
          const why = line.stopped === 'exception' ? { reason: 'exception', description: 'Stopped with an error', text: line.message } : { reason: line.stopped }
          this.event('stopped', { ...why, threadId: 1, allThreadsStopped: true })
        } else this.answers.shift()?.(line)
      }
    })
  }
  say(line) { this.socket?.write(line + '\n') }
  ask(line) {
    if (!this.stopped) return Promise.resolve([])
    return new Promise(done => { this.answers.push(done); this.say(line) })
  }

  on_configurationDone() { this.say(this.atStart ? 'in' : 'go') }

  // ---------- Breakpoints ----------

  same(a, b) { return process.platform === 'win32' ? a.toLowerCase() === b.toLowerCase() : a === b }

  // A line without code: the next line that has some
  placeOf(file, line) {
    const n = this.files.findIndex(f => this.same(f, path.resolve(file)))
    return n < 0 ? undefined : this.places.find(p => p >> 21 === n && (p & 0x1fffff) >= line)
  }

  on_setBreakpoints({ source, breakpoints }) {
    const found = (breakpoints || []).map(b => this.placeOf(source.path, b.line))
    this.wanted.set(path.resolve(source.path), found.filter(p => p !== undefined))
    this.say('break ' + [...this.wanted.values()].flat().join(' '))
    return { breakpoints: found.map((p, i) => p === undefined ? { verified: false, line: breakpoints[i].line, message: 'There is no code for the server here' } : { verified: true, line: p & 0x1fffff }) }
  }
  on_setExceptionBreakpoints() {}
  on_threads() { return { threads: [{ id: 1, name: 'Asaan' }] } }

  // ---------- Going on ----------

  go(word) {
    if (!this.stopped) return
    this.stopped = false
    this.say(word)
  }
  on_continue() { this.go('go'); return { allThreadsContinued: true } }
  on_next() { this.go('over') }
  on_stepIn() { this.go('in') }
  on_stepOut() { this.go('out') }
  on_pause() { if (!this.stopped) this.say('pause') }

  // ---------- Values ----------

  async on_stackTrace({ startFrame = 0, levels = 0 }) {
    const frames = await this.ask('stack')
    const shown = frames.slice(startFrame, levels ? startFrame + levels : undefined)
    return {
      totalFrames: frames.length,
      stackFrames: shown.map((f, i) => {
        const file = this.files[f.place >> 21]
        return { id: startFrame + i + 1, name: f.name, line: f.place & 0x1fffff, column: 1, source: { name: path.basename(file), path: file } }
      })
    }
  }
  keep(order) {
    this.refs.set(this.next, order)
    return this.next++
  }
  on_scopes({ frameId }) { return { scopes: [{ name: 'Values', variablesReference: this.keep(`vars ${frameId - 1}`), expensive: false }] } }
  show(v) { return { name: v.name, value: v.value, type: v.type, variablesReference: v.ref ? this.keep(`open ${v.ref}`) : 0 } }
  async on_variables({ variablesReference }) {
    const order = this.refs.get(variablesReference)
    return { variables: order ? (await this.ask(order)).map(v => this.show(v)) : [] }
  }

  // Names and what is in them: user.name, list[2]. Not other code.
  async on_evaluate({ expression, frameId }) {
    const parts = expression.trim().replace(/\[\s*("?)([^\]"]*)\1\s*\]/g, '.$2').split('.')
    let found
    for (let i = 0; i < parts.length; i++) {
      const list = await this.ask(i ? `open ${found.ref}` : `vars ${(frameId || 1) - 1}`)
      found = list.find(v => v.name === parts[i])
      if (!found || (i + 1 < parts.length && !found.ref)) throw new Error(`There is no value for \`${expression}\` here`)
    }
    const { value, type, variablesReference } = this.show(found)
    return { result: value, type, variablesReference }
  }
}

module.exports = { Debugger }
