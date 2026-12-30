// `asaan parts`: the page with all own and ready parts. node tests/parts-page/test.mjs [compiler]
import { spawn, spawnSync } from 'node:child_process'
import path from 'node:path'
const windows = process.platform === 'win32', compiler = path.resolve(process.argv[2] ?? (windows ? 'build/asaan.exe' : 'build/asaan')), here = path.resolve('tests/parts-page')
let good = 0, bad = 0
const is = (name, got, want) => { if (got === want) good++; else bad++, console.log(`FAIL ${name}\n  got  ${got}\n  want ${want}`) }

async function open(args, work) {
  const p = spawn(compiler, ['parts', ...args], { cwd: here, env: { ...process.env, ASAAN_NO_BROWSER: '1' } })
  let text = '', ended = false
  p.stdout.on('data', d => text += d), p.stderr.on('data', d => text += d), p.on('exit', () => ended = true)
  for (let i = 0; i < 900 && !ended && !/ready: http/.test(text); i++) await new Promise(r => setTimeout(r, 100))
  const site = text.match(/http:\/\/localhost:\d+/)?.[0]
  try { is(`${args[0] ?? 'no file'} opens\n${text}`, !!site, true); if (site) await work(a => fetch(site + a), () => text) } finally {
    if (windows) spawnSync('taskkill', ['/pid', p.pid, '/t', '/f']); else p.kill('SIGINT')
  }
}
const names = html => [...html.matchAll(/<hr id='part-(\w+)'>/g)].map(m => m[1])

await open(['shop.an'], async (get, said) => {
  const reply = await get('/'), html = await reply.text()
  is('the page', reply.status, 200)
  is('own parts first', names(html).slice(0, 8).join(' '), 'Price Panel Show Wrong Count Work Remove Label')
  is('the code of a part', html.includes('Panel(title: &quot;A title&quot;) {\n  text('), true)
  is('an object', html.includes('Show(product: Product(id: 1, name: &quot;Sara Khan&quot;, price: 2.5), sizes: [Size.small, Size.small], day: time.now())'), true)
  is('no value for bytes', html.includes('Asaan cannot make up a value for one of its inputs'), true)
  is('words to choose', html.includes('small, big'), true)
  is('without the layout', html.includes('THE LAYOUT'), false)
  const own = async n => { const r = await get(`/own/${n}`); return `${r.status} ${(await r.text()).replace(/[\s\S]*<main[^>]*>|<\/main>[\s\S]*/g, '').replace(/<[^>]+>/g, ' ').replace(/\s+/g, ' ').trim()}` }
  is('Price', await own(1), '200 Sara Khan 12 rupees')
  is('Panel', await own(2), '200 A title What you write between the brackets')
  is('Show', await own(3), `200 Sara Khan 2.5 2 ${new Date().getFullYear()}`)
  is('Wrong', (await own(4)).slice(0, 3), '500')
  is('Count', await own(5), '200 Clicked 12')
  is('Work is not shown', (await own(6)).slice(0, 3), '404')
  is("Remove", await own(7), "200 Remove Sara Khan")
  is("Label", await own(8), "200 A label")
  is('the program did not run', /must not run|MY LOGIN/.test(said() + await (await get('/login')).text()), false)
})
await open(['lib/more.an'], async get => is('a file with parts only', names(await (await get('/')).text()).slice(0, 4).join(' '), 'Badge2 Unused Hidden column'))
await open([], async get => {
  const list = names(await (await get('/')).text())
  is('only the ready parts', `${list[0]} ${list.includes('dateRange')} ${list.includes('shelf')} ${list.at(-1)}`, 'column true false language')
})
const wrong = spawnSync(compiler, ['parts', '../errors/image-usage.an'], { cwd: here, encoding: 'utf8' })
is('a mistake in the program', wrong.status + ' ' + wrong.stderr.includes('is not used correctly'), '1 true')
console.log(`${good} good, ${bad} bad`)
process.exit(bad ? 1 : 0)
