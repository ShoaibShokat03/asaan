// Makes the pages of `asaan learn` in build/learn, and checks every link and that no Markdown is left over. Opens no browser.
import fs from 'fs'; import path from 'path'; import { execFileSync, spawnSync } from 'child_process'
const root = path.resolve(import.meta.dirname, '../..'), dir = path.join(root, 'build', 'learn'), asaan = process.argv[2] || path.join(root, 'build', process.platform === 'win32' ? 'asaan.exe' : 'asaan')
fs.rmSync(dir, { recursive: true, force: true })
execFileSync(asaan, ['learn', '--to', dir])
const page = {}; let links = 0, bad = 0
const say = text => { bad++; console.log('FAIL learn:', text) }
for (const f of fs.readdirSync(dir)) if (f.endsWith('.html')) page[f] = fs.readFileSync(path.join(dir, f), 'utf8')
for (const [part, start] of [['guide', 'guide-'], ['tutorials', 'tutorial-']])
  for (const f of fs.readdirSync(path.join(root, 'docs', part))) if (f !== 'README.md' && !page[start + f.replace('.md', '.html')]) say(`docs/${part}/${f} has no page, so no other page has a link to it`)
for (const [f, text] of Object.entries(page)) {
  for (const [, to] of text.matchAll(/href="([^"]*)"/g)) {
    if (/^https?:/.test(to) || to.endsWith('.css')) continue
    links++
    const [name, id] = to.split('#'), other = page[name || f]
    if (!other || (id && !other.includes(`id="${id}"`))) say(`${f} has a link to nothing: ${to}`)
  }
  const plain = (text.match(/<article>([^]*)<\/article>/)?.[1] ?? '').replace(/<pre[^]*?<\/pre>|<code>[^]*?<\/code>/g, '').replace(/<[^>]*>/g, '')
  for (const [left] of plain.matchAll(/.{0,25}(?:\*\*|```|\]\(|(?:^|\n)\|).{0,25}/g)) say(`${f} still has Markdown: ${JSON.stringify(left)}`)
}
if (new Function(fs.readFileSync(path.join(dir, 'pages.js'), 'utf8') + ';return PAGES.length')() !== Object.keys(page).length - 1) say('pages.js does not have all pages')
fs.mkdirSync(path.join(dir, 'local'))
if (spawnSync(asaan, ['learn', 'nosuchpagehere'], { env: { ...process.env, LOCALAPPDATA: path.join(dir, 'local'), HOME: dir } }).status !== 1) say('a wrong word must be an error')
console.log(`learn: ${Object.keys(page).length} pages, ${links} links, ${bad} bad`)
process.exit(bad ? 1 : 0)
