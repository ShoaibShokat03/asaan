// Does the browser get all that a page uses, and no more? Start: node --expose-internals tests/small-files/test.mjs
import { execFileSync } from 'node:child_process'
import fs from 'node:fs'
import zlib from 'node:zlib'
import { check, crowded } from './names.mjs'
process.chdir(new URL('../..', import.meta.url).pathname.replace(/^\/([A-Za-z]:)/, '$1'))
const asaan = process.platform === 'win32' ? 'build\\asaan.exe' : 'build/asaan'
let good = 0, bad = 0
const test = (ok, what) => { if (ok) good++; else bad++, console.log('  BAD', what) }

const letters = { n: '\n', t: '\t', r: '\r' }
const text = (c) => Buffer.from(c.replace(/\\([0-7]{1,3}|.)/gs, (_, x) => /^[0-7]/.test(x) ? String.fromCharCode(parseInt(x, 8)) : letters[x] ?? x), 'latin1').toString('utf8')
function filesOf(program) {
  const c = execFileSync(asaan, ['show-c', program], { maxBuffer: 1e9, stdio: ['ignore', 'pipe', 'inherit'] }).toString('latin1'), files = {}
  for (const m of c.matchAll(/\{"[0-9a-f]{16}\/((?:browser|library|app|page-\d+)\.js)", \d+, ((?:"(?:[^"\\]|\\.)*"\s*)+)/g)) files[m[1]] = text(m[2].replace(/"\s+"/g, '').trim().slice(1, -1))
  return files
}
const small = (files) => Object.values(files).reduce((sum, t) => sum + zlib.gzipSync(t).length, 0)

for (const program of ['clicks/site', 'features/site', 'live-data/shared', 'live-data/shop', 'look/own', 'memory/site', 'screens/app', 'screens/docs', 'screens/layout', 'sockets/site', 'types/site', 'checks/layout-state', 'small-files/button', 'small-files/pages']) {
  const files = filesOf(`tests/${program}.an`)
  test(files['browser.js'], `${program}: no browser.js`)
  for (const wrong of check(files)) test(false, `${program}: ${wrong}`)
  good++
}
// The compiler looks only at the start of a line
const whole = fs.readFileSync('runtime/browser.js', 'utf8').replace(/\r/g, '')
for (const { name, key } of crowded(whole)) test(false, `browser.js: ${name} needs a line of its own for ${key}`)
test(whole.split('//= pieces').length === 3, 'the lists in browser.js')

const button = filesOf('tests/small-files/button.an')
test(small(button) < 10000, `a page with one button gets ${small(button)} bytes`)
test(!/WebSocket|an-dialog|history\.pushState/.test(button['browser.js']), 'a page with one button gets too much')

const pages = filesOf('tests/small-files/pages.an')
test(pages['page-2.js']?.includes('onlySecond') && !pages['app.js'].includes('onlySecond'), 'the function of one page is not in its own file')
test(pages['app.js'].includes('function both('), 'the function of two pages is not in app.js')
test(!Object.keys(pages).includes('page-1.js'), 'a small page has a file of its own')

// The page file comes with the page, and is named in the page before the browser asks.
const server = await import('node:child_process').then(({ spawn }) => spawn(asaan, ['run', 'tests/small-files/pages.an'], { env: { ...process.env, PORT: '3437' }, stdio: 'ignore' }))
try {
  let html = ''
  for (let i = 0; i < 100 && !html; i++) html = await fetch('http://localhost:3437/second').then((a) => a.text(), () => new Promise((done) => setTimeout(() => done(''), 200)))
  const own = html.match(/<link rel="modulepreload" href="([^"]+page-2\.js)">/)?.[1]
  test(own, 'the page does not name its file')
  if (own) test((await fetch('http://localhost:3437' + own)).status === 200, 'page-2.js cannot be read')
  test(!(await (await fetch('http://localhost:3437/')).text()).includes('page-2.js'), 'another page names page-2.js')
} finally {
  if (process.platform === 'win32') execFileSync('taskkill', ['/pid', String(server.pid), '/t', '/f'], { stdio: 'ignore' }); else server.kill()
}
console.log(`small files: ${good} good${bad ? `, ${bad} BAD` : ''}`)
process.exit(bad ? 1 : 0)
