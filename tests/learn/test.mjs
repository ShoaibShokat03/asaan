// Makes the pages of `asaan learn --to` in build/learn, and checks every link and that no Markdown is left over.
// Then starts the website with `asaan learn`. Its pages are checked by website/test.mjs. Opens no browser.
import fs from 'fs'; import path from 'path'; import http from 'http'; import { execFileSync, spawn, spawnSync } from 'child_process'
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
if (new Function(fs.readFileSync(path.join(dir, 'pages.js'), 'utf8') + ';return PAGES.length')() !== Object.keys(page).length - 2) say('pages.js does not have all pages')
fs.mkdirSync(path.join(dir, 'local'))
if (spawnSync(asaan, ['learn', 'nosuchpagehere'], { env: { ...process.env, LOCALAPPDATA: path.join(dir, 'local'), HOME: dir } }).status !== 1) say('a wrong word must be an error')
// The example on the first page is no part of the guide, so it is checked here.
const letters = { '&quot;': '"', '&gt;': '>', '&lt;': '<', '&amp;': '&' }
fs.writeFileSync(path.join(dir, 'hello.an'), page['index.html'].match(/<pre data-asaan>([^]*?)<\/pre>/)[1].replace(/&\w+;/g, s => letters[s]))
const hello = spawnSync(asaan, ['check', path.join(dir, 'hello.an')], { encoding: 'utf8' })
if (hello.status) say('the example on the first page has a mistake: ' + hello.stderr + hello.stdout)

// The website, only for this computer. The settings are meant for other websites, so they must change nothing.
const env = { ...process.env, ASAAN_NO_BROWSER: '1', PORT: '1', HOST: '0.0.0.0', SITE_URL: 'https://example.com', HTTPS_CERT: 'none' }
const start = (...words) => new Promise(done => { // gives the address, and the program while it runs
  const p = spawn(asaan, ['learn', ...words], { env }); let out = ''
  p.stdout.on('data', d => { out += d; if (/Ctrl/.test(out)) done({ p, out, port: +out.match(/localhost:(\d+)/)[1] }) })
  p.stderr.on('data', d => out += d)
  p.on('exit', code => done({ code, out }))
})
const get = (port, url, more = {}) => new Promise(done => http.request({ host: '127.0.0.1', port, path: url, agent: false, ...more }, r => { let text = ''; r.setEncoding('utf8'); r.on('data', d => text += d); r.on('end', () => done({ status: r.statusCode, text, type: r.headers['content-type'] })) }).on('error', e => done({ status: String(e) })).end())
const port = 27391, first = await start('loops', '--port', port)
if (first.port !== port || !first.out.includes(`http://localhost:${port}/guide/loops`)) say('the website did not start: ' + first.out)
else {
  for (const [url, part] of [['/', 'Everything is inside'], ['/guide/loops', '<h1'], ['/tutorials', 'Windows app'], ['/search?q=parallel', 'value="parallel"'], ['/asaan-learn', 'asaan-learn ']]) {
    const got = await get(port, url)
    if (got.status !== 200 || !got.text.includes(part)) say(`${url} is ${got.status}, without "${part}"`)
  }
  const many = await Promise.all(Array.from({ length: 30 }, () => get(port, '/')))
  if (many.some(r => r.status !== 200)) say('30 visits at once: ' + many.map(r => r.status))
  for (const url of ['/nothing.html', '/guide/nothing', '/guide/..%2f..%2f..%2fREADME', '/more/..%2f..%2fsrc%2fmain']) { const got = await get(port, url); if (got.status !== 404 && got.status !== 400) say(`${url} must not be found, but is ${got.status}`) }
  // Other computers must not reach it.
  const own = Object.values((await import('os')).networkInterfaces()).flat().find(a => a.family === 'IPv4' && !a.internal)?.address
  if (own && (await get(port, '/', { host: own, timeout: 2000 })).status === 200) say('another computer can open the website')
  for (const [words, page] of [[[], '/'], [['maps'], '/guide/maps'], [['calculator'], '/tutorials/2-calculator']]) {
    const again = await start(...words, '--port', port)
    if (again.code !== 0 || !/already runs/.test(again.out) || !again.out.includes(`:${port}${page}\n`.replace('\n', again.out.includes('\r') ? '\r\n' : '\n'))) say(`a second start with "${words}": ${again.out}`)
  }
  const all = spawnSync(process.execPath, [path.join(root, 'website/test.mjs'), `http://localhost:${port}`], { encoding: 'utf8' }) // every page and link
  if (all.status) say('the pages of the website: ' + all.stdout + all.stderr)
  first.p.kill()
  await new Promise(r => first.p.on('exit', r))
  let left = 200
  for (let i = 0; i < 40 && left === 200; i++) { left = (await get(port, '/')).status; await new Promise(r => setTimeout(r, 50)) }
  if (left === 200) say('the website still runs after asaan learn has ended')
}
const taken = http.createServer((q, r) => r.end('other')).listen(port + 1, '127.0.0.1'); await new Promise(r => taken.on('listening', r))
const refused = await start('--port', port + 1); taken.close()
if (!refused.code || !/Another program/.test(refused.out)) say('a port that is taken: ' + refused.out)
for (const wrong of [['--port', 'abc'], ['--port', '80'], ['--port', '70000']]) { const got = await start(...wrong); if (!got.code || !/from 1024/.test(got.out)) say(wrong + ': ' + got.out) }

console.log(`learn: ${Object.keys(page).length} pages, ${links} links, ${bad} bad`)
process.exit(bad ? 1 : 0)
