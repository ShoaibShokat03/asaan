// The score: does an AI write good Asaan? Each file in `tasks` is a task, an answer that is right, and tests that the AI does not see.
//   node tests/score/run.mjs                         with a practice AI. It costs nothing and only tests this program
//   node tests/score/run.mjs --model claude-opus-5-6 --price 4,20 --limit 2 --yes      with a real AI. It costs money
//   --only 05,13   only these tasks      --ways plain,guide,tools   what the AI gets      --tries 4      --save result.json
// plain: only the task. guide: also the rules of `asaan ai setup` and the list of topics. tools: also the messages of
// `asaan check` and `asaan test`, and it can try again.
// A real AI writes programs that then run here. Use a computer without anything private. No setting with a key is given to them.
import fs from 'node:fs'; import path from 'node:path'; import { spawn, spawnSync } from 'node:child_process'

const here = import.meta.dirname, root = path.resolve(here, '../..'), asaan = path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
const given = name => { const i = process.argv.indexOf('--' + name); return i < 0 ? null : process.argv[i + 1] ?? '' }, stop = t => { console.error(t); process.exit(2) }
const model = given('model'), tries = Math.min(Number(given('tries') || 4), 10), ways = (given('ways') || 'plain,guide,tools').split(','), only = given('only')?.split(',')
const price = (given('price') || '').split(',').map(Number), limit = Number(given('limit') || 0), address = process.env.ANTHROPIC_BASE_URL || 'https://api.anthropic.com'
if (ways.some(w => !['plain', 'guide', 'tools'].includes(w))) stop('--ways has plain, guide and tools')
if (model) {
  if (!process.argv.includes('--yes')) stop('A real AI costs money. When the owner has said yes, add --yes')
  if (!(limit > 0) || price.length !== 2 || !price.every(p => p > 0)) stop('Give the most dollars that it may cost, and the price of a million tokens in and out: --limit 2 --price 4,20')
  if (!process.env.ANTHROPIC_API_KEY) stop('The setting ANTHROPIC_API_KEY is missing')
}
const tasks = fs.readdirSync(path.join(here, 'tasks')).filter(f => f.endsWith('.md') && (!only || only.includes(f.slice(0, 2)))).sort().map(f => {
  const text = fs.readFileSync(path.join(here, 'tasks', f), 'utf8').replaceAll('\r', ''), parts = text.split(/^## (?:Answer|Tests)\n/m), code = t => t.match(/```js\n(.*?)```/s)[1]
  return { name: f.slice(0, -3), number: Number(f.slice(0, 2)), ask: parts[0].trim(), answer: code(parts[1]), tests: code(parts[2]) }
})
const work = path.join(root, 'build', 'score'); fs.rmSync(work, { recursive: true, force: true }); fs.mkdirSync(work, { recursive: true })

// ---------- Is a program right? ----------
const env = Object.fromEntries(Object.entries(process.env).filter(([k]) => !/key|token|secret|pass|anthropic|openai/i.test(k)))
const run = (folder, ...args) => new Promise(done => {
  const p = spawn(asaan, args, { cwd: folder, env, stdio: ['ignore', 'pipe', 'pipe'] }); let out = '', late = false
  const add = d => { if (out.length < 20000) out += d }
  p.stdout.on('data', add); p.stderr.on('data', add)
  const clock = setTimeout(() => { late = true; if (process.platform === 'win32') spawnSync('taskkill', ['/T', '/F', '/PID', String(p.pid)]); else p.kill('SIGKILL') }, 90000)
  p.on('close', code => { clearTimeout(clock); done({ good: code === 0 && !late, out: (late ? 'It did not end after 90 seconds\n' : '') + out.replaceAll('\r', '') }) })
})
async function judge(task, way, turn, code) { // the message, or null when it is right
  const folder = path.join(work, `${way}-${task.name}-${turn}`); fs.mkdirSync(folder)
  if (!code) return 'There was no code in the answer. Give the whole file in one ```js block.'
  fs.writeFileSync(path.join(folder, 'main.an'), code)
  const own = await run(folder, 'check', 'main.an')
  if (!own.good) return own.out
  fs.writeFileSync(path.join(folder, 'main.an'), `${code}\n${task.tests}`) // the AI never sees these
  const all = await run(folder, 'test', 'main.an')
  return all.good ? null : all.out
}

// ---------- Who answers ----------
let spent = 0, held = 0
async function real(system, messages) {
  const most = 8000, body = JSON.stringify({ model, max_tokens: most, system, messages }), worst = (body.length / 2 * price[0] + most * price[1]) / 1e6
  if (spent + held + worst > limit) return { stop: 'the limit' }
  held += worst
  try {
    for (let turn = 1; ; turn++) {
      const r = await fetch(address + '/v1/messages', { method: 'POST', headers: { 'content-type': 'application/json', 'x-api-key': process.env.ANTHROPIC_API_KEY, 'anthropic-version': '2026-10-21' }, body })
      if (r.status !== 200 && turn < 3 && (r.status === 429 || r.status >= 500)) { await new Promise(d => setTimeout(d, turn * 2000)); continue }
      const data = await r.json()
      if (r.status !== 200) return { stop: `status ${r.status}: ${String(data?.error?.message ?? '').slice(0, 200)}` }
      const u = data.usage ?? {}, into = (u.input_tokens ?? 0) + (u.cache_creation_input_tokens ?? 0) + (u.cache_read_input_tokens ?? 0), out = u.output_tokens ?? 0
      spent += (into * price[0] + out * price[1]) / 1e6
      return { text: (data.content ?? []).filter(c => c.type === 'text').map(c => c.text).join(''), into, out }
    }
  } catch (e) { spent += worst; return { stop: `no answer: ${e.message}` } } finally { held -= worst } // it may have been worked on
}
// Knows the answers, and makes the same mistakes each time: every fourth task has one at the first try, and number 20 is never right.
function practice(task, turn) {
  const wrong = task.number === 20 || (task.number % 4 === 1 && turn === 1)
  const text = '```js\n' + (wrong ? task.answer.replace(/^(class|fn|async fn|page|enum|error) /m, 'function $1 ') : task.answer) + '```'
  return { text, into: 0, out: Math.ceil(text.length / 4) }
}

// ---------- All tasks ----------
const agents = fs.readFileSync(path.join(root, 'templates', 'agents.md'), 'utf8'), topics = (await run(work, 'guide')).out
const system = way => 'You write programs in the language Asaan. Answer with the whole file in one ```js block, and nothing else.' + (way === 'plain' ? '' : `\n\n${agents}\n\n${topics}`)
const jobs = ways.flatMap(way => tasks.map(task => ({ way, task }))), results = [], mistakes = new Map()
async function solve({ way, task }) {
  const r = { way, task: task.name, first: false, good: false, tries: 0, tokens: 0, seconds: 0 }, messages = [{ role: 'user', content: task.ask }], start = Date.now()
  for (let turn = 1; turn <= (way === 'tools' ? tries : 1); turn++) {
    const a = model ? await real(system(way), messages) : practice(task, turn)
    if (a.stop) { r.stopped = a.stop; break }
    r.tries = turn, r.tokens += a.into + a.out
    const code = a.text.match(/```(?:js|javascript|asaan|an)?\s*\n(.*?)```/s)?.[1], problem = await judge(task, way, turn, code)
    if (!problem) { r.good = true, r.first = turn === 1; break }
    for (const m of problem.matchAll(/^Error: (.*)$/gm)) { const kind = m[1].replace(/`[^`]*`/g, '`...`'); mistakes.set(kind, (mistakes.get(kind) ?? 0) + 1) }
    messages.push({ role: 'assistant', content: a.text }, { role: 'user', content: `The tools say:\n\n${problem.slice(0, 6000)}\n\nRepair it, and give the whole file again.` })
  }
  r.seconds = (Date.now() - start) / 1000
  results.push(r)
}
await Promise.all([1, 2].map(async () => { for (let j; (j = jobs.shift());) await solve(j) }))

// ---------- The numbers ----------
const say = [`The score with ${model ?? 'the practice AI. It only shows that this program works, and says nothing about a real AI'}`, '', 'way     tasks  first try  at the end  tries  tokens  seconds']
for (const way of ways) {
  const all = results.filter(r => r.way === way && !r.stopped), n = all.length || 1, sum = f => all.reduce((s, r) => s + f(r), 0)
  say.push(`${way.padEnd(7)} ${String(all.length).padStart(5)}  ${String(sum(r => r.first)).padStart(9)}  ${String(sum(r => r.good)).padStart(10)}  ${(sum(r => r.tries) / n).toFixed(1).padStart(5)}  ${String(Math.round(sum(r => r.tokens) / n)).padStart(6)}  ${(sum(r => r.seconds) / n).toFixed(1).padStart(7)}`)
}
const left = results.filter(r => !r.good), top = [...mistakes].sort((a, b) => b[1] - a[1]).slice(0, 10)
if (left.length) say.push('', 'Not right at the end: ' + left.map(r => `${r.way} ${r.task}${r.stopped ? ` (${r.stopped})` : ''}`).sort().join(', '))
if (top.length) say.push('', 'The most common mistakes. They say which message or page must get better:', ...top.map(([t, n]) => `${String(n).padStart(4)}  ${t}`))
if (model) say.push('', `It cost about ${spent.toFixed(3)} dollars`)
console.log(say.join('\n'))
if (given('save')) fs.writeFileSync(given('save'), JSON.stringify({ model: model ?? 'practice', results, mistakes: [...mistakes], dollars: spent }, null, 1))
process.exit(results.some(r => r.stopped) ? 1 : 0)
