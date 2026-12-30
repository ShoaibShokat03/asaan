// asaan check --web, its --fix, and the sizes of pictures: node tests/web-check/test.mjs
import fs from 'fs'
import { spawn, spawnSync } from 'child_process'
const win = process.platform === 'win32', asaan = process.cwd() + (win ? '/build/asaan.exe' : '/build/asaan'), dir = process.cwd() + '/build/web-check', port = 23000 + Math.floor(Math.random() * 5000)
fs.rmSync(dir, { recursive: true, force: true, maxRetries: 5 }); fs.cpSync('tests/web-check', dir, { recursive: true })
let bad = 0, count = 0
const check = (name, ok, got) => { count++; if (!ok) bad++, console.log('FAIL web-check:', name, '\n  ', got) }
const run = (...all) => { const r = spawnSync(asaan, all, { cwd: dir, encoding: 'utf8' }); return { code: r.status, text: (r.stdout + r.stderr).replace(/\r/g, '') } }
const found = (text) => [...text.matchAll(/^Warning: (.*)\n.*line (\d+)/gm)].map((m) => m[2] + ' ' + m[1])
const want = ['6 The picture /b.jpg has no `alt`', '6 The page jumps when the picture /b.jpg comes, because it has no size', '6 A link in this html has no name, so nobody hears what it does',
  '5 This page has no title', '5 This page has no description', '2 This heading has level 4, but the one before it has level 2', '17 The page jumps when the picture /a.png comes, because it has no size',
  '17 The page jumps when the picture /b.jpg comes, because it has no size', '17 A button in this html has no name, so nobody hears what it does', '17 The input `bad` has no label, so nobody hears what to write there',
  '22 This page has more than one main heading', '9 This page has no description']
let r = run('check', 'site.an', '--web')
check('what it finds', r.code === 0 && found(r.text).join('\n') === want.join('\n') && r.text.includes('12 things to make better'), r.text)
r = run('check', 'site.an', '--web', '--fix')
const text = fs.readFileSync(dir + '/site.an', 'utf8')
check('--fix', r.text.includes('site.an: 3 pictures got a size') && text.includes(`<img src='/b.jpg' width='640' height='427'>`) && text.split('<img src="/a.png" width="256" height="256"').length === 3 && text.includes('<img src="/b.jpg" alt="" class="x">'), r.text)
r = run('check', 'site.an', '--web', '--fix')
check('--fix again changes nothing', fs.readFileSync(dir + '/site.an', 'utf8') === text && found(r.text).length === 10, r.text)
check('--fix alone is for mistakes, not for pictures', run('check', 'site.an', '--fix').code === 0 && fs.readFileSync(dir + '/site.an', 'utf8') === text, '')
fs.writeFileSync(dir + '/layout.an', 'layout (content: html, title: string) {\n  title("{title} - Shop")\n  description("Bread")\n  raw(html"<main>{content}</main>")\n}\npage "/" () allow public { text("Hello") }\n')
check('a title from the layout', run('check', 'layout.an', '--web').text.startsWith('No problems found'), run('check', 'layout.an', '--web').text)
fs.writeFileSync(dir + '/plain.an', 'print("hello")\n')
check('not a website', run('check', 'plain.an', '--web').text.includes('This program has no pages'), '')

const sizes = ['/b.jpg|640|427|high|B', '/a.png?v=2|256|256||A', '/c.gif|640|427||C', '/turned.jpg|427|640||T', '/none.png||||N', 'https://example.com/x.png||||X', '/a.png||||H', '/a.png||||K', '/a.png|256|256|high|F', '/a.png||||Sara', '/b.jpg||||Tea']
spawnSync(asaan, ['build', 'pictures.an', '-o', 'pictures.exe'], { cwd: dir })
for (const [kind, name, all] of [['run', asaan, ['run', 'pictures.an']], ['finished program', dir + '/pictures.exe', []]]) {
  const server = spawn(name, all, { cwd: dir, env: { ...process.env, PORT: port, ASAAN_CHECK_MEMORY: '1' } })
  let page = '', err = ''
  server.stderr.on('data', (d) => { err += d })
  for (let i = 0; i < 100 && !page; i++) { await new Promise((r) => setTimeout(r, 100)); page = await fetch(`http://localhost:${port}/`).then((r) => r.text()).catch(() => '') }
  const get = (tag, a) => tag.match(new RegExp(` ${a}="([^"]*)"`))?.[1] ?? ''
  const got = (page.match(/<img[^>]*>/g) ?? []).map((t) => ['src', 'width', 'height', 'fetchpriority', 'alt'].map((a) => get(t, a)).join('|') + (t.includes('loading="lazy"') === t.includes('fetchpriority') ? ' wrong' : ''))
  check('pictures: ' + kind, got.join('\n') === sizes.join('\n') && !err, got.join('\n') + err)
  win ? spawnSync('taskkill', ['/T', '/F', '/PID', String(server.pid)]) : server.kill()
  await new Promise((r) => setTimeout(r, 500))
}
console.log(`web-check: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
