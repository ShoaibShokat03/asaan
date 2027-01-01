// Visits every page of the running website, and checks each link, each #part and the text of every code box.
//   node website/test.mjs http://localhost:8080      (run it in the folder that has `docs`)
import fs from 'fs'
import os from 'os'
import path from 'path'
import { spawnSync } from 'child_process'
const site = (process.argv[2] ?? 'http://localhost:8080').replace(/\/$/, ''), pages = new Map(), wait = ['/'], bad = []
const plain = s => s.replace(/<[^>]*>/g, '').replace(/&lt;/g, '<').replace(/&gt;/g, '>').replace(/&quot;/g, '"').replace(/&#39;/g, "'").replace(/&amp;/g, '&')
while (wait.length) await Promise.all(wait.splice(0, 8).map(async at => {
  if (pages.has(at)) return
  pages.set(at, null)
  const answer = await fetch(site + at), html = await answer.text()
  pages.set(at, { status: answer.status, ids: new Set([...html.matchAll(/ id=["']([^"']*)["']/g)].map(m => decodeURI(plain(m[1])))), html })
  if (answer.status !== 200) return bad.push(`${at}: ${answer.status}`)
  if (!/<h1/.test(html) && at !== '/search') bad.push(`${at}: no h1`)
  for (const [, link] of html.matchAll(/ href=["'](\/[^"'#?]*)/g)) if (!/^\/_an|\.\w+$/.test(link) && !pages.has(link)) wait.push(link)
}))
let links = 0
for (const [at, page] of pages) for (const [, link] of page.html.matchAll(/ href=["']([^"']*)["']/g)) {
  const [to, id] = plain(link).split('#'), other = pages.get(to || at); links++
  const file = to.match(/\/asaan\/blob\/main\/(.*)/)?.[1]
  if (file && !fs.existsSync(file)) bad.push(`${at}: no file ${file}`)
  if (id && (!to || to[0] === '/') && !other?.ids.has(decodeURI(id))) bad.push(`${at}: no part ${link}`)
}
let boxes = 0 // the code on the page must be the same as in the file
for (const folder of ['guide', 'tutorials']) for (const name of fs.readdirSync(`docs/${folder}`).filter(n => n !== 'README.md')) {
  const page = pages.get(`/${folder}/${name.slice(0, -3)}`)
  if (!page) { bad.push(`not reached: ${folder}/${name}`); continue }
  const want = [...fs.readFileSync(`docs/${folder}/${name}`, 'utf8').replace(/\r/g, '').matchAll(/^```.*\n([\s\S]*?)^```$/gm)].map(m => m[1].replace(/\n$/, ''))
  const have = [...page.html.matchAll(/<pre>([\s\S]*?)<\/pre>/g)].map(m => plain(m[1])); boxes += want.length
  want.forEach((w, i) => { if (w !== have[i]) bad.push(`${folder}/${name}: code box ${i + 1} is different`) })
}
// The code on the first page must be a whole program without a mistake, because people copy it.
const asaan = ['build/asaan.exe', 'build/asaan'].find(f => fs.existsSync(f)); let whole = 0
if (!asaan) bad.push('/: the code is not checked, because build/asaan is not there')
else for (const [, code] of pages.get('/').html.matchAll(/<pre class=["']code["'][^>]*>([\s\S]*?)<\/pre>/g)) {
  const folder = fs.mkdtempSync(path.join(os.tmpdir(), 'asaan-home-')), file = path.join(folder, 'app.an')
  fs.writeFileSync(file, plain(code) + '\n'); whole++
  const r = spawnSync(asaan, ['check', file], { encoding: 'utf8' }); fs.rmSync(folder, { recursive: true })
  if (r.status !== 0) bad.push(`/: example ${whole} has a mistake: ${r.stdout}${r.stderr}`)
}
if (asaan && whole < 6) bad.push(`/: only ${whole} examples found`)
for (const at of ['/guide/none', '/guide/..%2f..%2f.env', '/about/..%5cx', '/none']) { const { status } = await fetch(site + at); if (status !== 404 && status !== 400) bad.push(`${at}: ${status}, not 404`) }
console.log([...new Set(bad)].slice(0, 40).join('\n')); console.log(`website: ${pages.size} pages, ${links} links, ${boxes} code boxes, ${whole} examples of the first page, ${bad.length} bad`); process.exit(bad.length ? 1 : 0)
