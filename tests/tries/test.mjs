// Tests with random values: finds mistakes that were put in on purpose, and shows small values. Run: node tests/tries/test.mjs
import { spawnSync } from 'child_process'
const run = (...more) => spawnSync('build/asaan.exe', ['test', 'tests/tries/wrong.an', ...more], { encoding: 'utf8' }).stdout.replace(/\r/g, '')
let bad = 0
const check = (name, ok, text) => { if (!ok) bad++, console.log('BAD', name, '\n' + text) }
for (let i = 0; i < 5; i++) {
  const out = run(), list = out.split(/^(?=  line )/m)
  check('the smallest number', /n: 777\n/.test(out), out)
  check('an empty list', /list: \[\]\n/.test(out), out)
  check('one order', /orders: \[\{"count":-?1,"price":-?1,"percent":0,"note":null,"kind":"small","tags":\{\}\}\]\n/.test(out), out)
  check('good ones', /ok    good, with 100 random cases/.test(out) && /ok    normal\n/.test(out) && /2 passed, 4 failed/.test(out), out)
  check('print is quiet', out.split('noise').length === 2, out)
  const again = /n: 777\n.*--again (\d+)/.exec(out)
  check('the same again', again && /n: 777\n/.test(run('--again', again[1])), out)
}
console.log(bad ? `${bad} bad` : 'all good')
process.exit(bad ? 1 : 0)
