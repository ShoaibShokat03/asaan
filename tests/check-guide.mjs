// Checks every program in the guide with `asaan check`, and every link between the pages. Runs no program.
//   node tests/check-guide.mjs [words in the file name] [--list file]
// A block that starts with ```js check later uses a part that is not joined yet: it is only written in the list.
import fs from 'fs'; import path from 'path'; import { spawn } from 'child_process'
const root = path.resolve(import.meta.dirname, '..'), asaan = path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
const args = process.argv.slice(2), listAt = args.indexOf('--list'), list = listAt < 0 ? null : args.splice(listAt, 2)[1], only = args[0]
const work = path.join(root, 'build', 'check-guide'); fs.rmSync(work, { recursive: true, force: true })
const pages = ['GUIDE.md', 'AI-GUIDE.md', 'README.md', ...['docs/guide', 'docs/tutorials'].flatMap(d => fs.readdirSync(path.join(root, d)).filter(f => f.endsWith('.md')).map(f => `${d}/${f}`))]
const read = f => fs.readFileSync(path.join(root, f), 'utf8').replace(/\r/g, '')
const bare = t => t.replace(/^```.*?^```/gms, '').replace(/`[^`\n]+\]\([^`\n]*`/g, '')
const anchors = t => [...bare(t).matchAll(/^#+ (.*)$/gm)].map(m => m[1].toLowerCase().replace(/[^\p{L}\p{N}_\- ]/gu, '').replace(/ /g, '-'))
let bad = 0, count = 0, elsewhere = 0; const later = [], jobs = []
const say = (page, line, text) => { bad++; console.log(`BAD ${page}, line ${line}: ${text}`) }
for (const page of pages) {
  if (only && !page.match(only)) continue
  const text = read(page), dir = path.dirname(page)
  if (/[\u2013\u2014]/.test(text)) say(page, 1, 'a long dash')
  for (const m of bare(text).matchAll(/\]\(([^)#:\s]*)(?:#([^)]*))?\)/g)) {
    const to = m[1] ? path.join(dir, m[1]) : page
    if (!fs.existsSync(path.join(root, to))) say(page, 0, `link to nothing: ${m[0]}`)
    else if (m[2] && !anchors(read(to)).includes(m[2])) say(page, 0, `no such heading: ${m[0]}`)
  }
  const folder = path.join(work, page.replace(/\.md$/, '').replace(/\//g, '-')); fs.mkdirSync(folder, { recursive: true })
  const blocks = [...text.matchAll(/^```([^\n]*)\n(.*?)^```[ \t]*$/gms)], steps = []
  blocks.forEach((b, i) => {
    const kind = b[1].trim(), line = text.slice(0, b.index).split('\n').length, name = (kind.match(/ file (\S+)$/) || [])[1]
    const js = /^js\b/.test(kind)
    if (!js && !name) return
    let after = null, warned = false
    for (let k = i + 1; k < blocks.length && !after; k++) { const n = blocks[k][1].trim(); if (/^js\b/.test(n) || / file /.test(n)) break; if (n === 'check') warned = blocks[k][2]; if (n === 'error') after = blocks[k][2]; else if (/^(output|check|tests|visit)$/.test(n)) break }
    if (/ later/.test(kind)) later.push(`${page}, line ${line}`)
    steps.push({ line, js, file: name || 'hello.an', code: b[2], error: after, warned, later: / later/.test(kind) })
  })
  jobs.push({ page, folder, steps })
}
const run = (cwd, file) => new Promise(done => { let out = ''; const p = spawn(asaan, ['check', file], { cwd }); p.stdout.on('data', d => out += d); p.stderr.on('data', d => out += d); p.on('close', code => done({ code, out: out.replace(/\r/g, '').trim() })) })
const clean = t => t.replace(/\n+More: asaan guide A.*\s*$/, '').trim().split('\n').map(l => l.trimEnd()).join('\n')
async function worker() {
  for (let job; (job = jobs.shift());) for (const s of job.steps) {
    if (s.code.includes('cover("garden.jpg"')) for (const name of s.code.match(/[a-z]+\.(jpg|mp3)/g)) fs.copyFileSync(name.endsWith('jpg') ? 'tests/window/green.jpg' : 'tests/window/tone.wav', path.join(job.folder, name))
    if (s.code.includes('app.icon("logo.png")')) fs.writeFileSync(path.join(job.folder, 'logo.png'), '') // the page tells people to have one
    if (s.code.includes('install: "icon.png"')) { fs.mkdirSync(path.join(job.folder, 'public'), { recursive: true }); fs.copyFileSync('tests/features/public/icon.png', path.join(job.folder, 'public', 'icon.png')) }
    const file = path.join(job.folder, s.file); fs.mkdirSync(path.dirname(file), { recursive: true }); fs.writeFileSync(file, s.code)
    if (!s.js) continue
    count++
    const r = await run(job.folder, s.file)
    if (process.platform !== 'win32' && r.code && /on Windows for now$|is a library of Windows$/.test(r.out.split('\n')[0].trim())) { elsewhere++; continue }
    if (s.later && r.code) { later[later.indexOf(`${job.page}, line ${s.line}`)] += `: ${r.out.split('\n')[0]}`; continue }
    if (s.later) { later[later.indexOf(`${job.page}, line ${s.line}`)] += ': passes now'; continue }
    if (s.warned) { if (clean(r.out) !== clean(s.warned)) say(job.page, s.line, `another text than the page says:\n${r.out.slice(0, 700)}`) }
    else if (s.error === null) { if (r.code || /Warning/.test(r.out)) say(job.page, s.line, r.out.slice(0, 700)) }
    else if (r.code && clean(r.out) !== clean(s.error)) say(job.page, s.line, `another error than the page says:\n${r.out.slice(0, 700)}`)
  }
}
await Promise.all([worker(), worker()])
if (list) fs.writeFileSync(list, later.join('\n') + '\n')
console.log(`${count} programs checked, ${bad} bad, ${later.length} for later${elsewhere ? `, ${elsewhere} only for Windows` : ''}`)
process.exit(bad ? 1 : 0)
