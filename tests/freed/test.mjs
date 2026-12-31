// Is memory used after it was given back? Only on Windows; Linux has the strict check for this (-fsanitize=address).
// node tests/freed/test.mjs [compiler]
// For any other test: set ASAAN_CC to the full path of build/freed/cc.exe. Tests with a limit of memory cannot run with it.
import { spawn, spawnSync } from 'node:child_process'
import fs from 'node:fs'
import path from 'node:path'
if (process.platform !== 'win32') { console.log('freed: not run, because this is only for Windows'); process.exit(0) }
if (spawnSync('gcc', ['--version']).status !== 0) { console.log('freed: not run, because there is no gcc in PATH'); process.exit(0) }
const compiler = path.resolve(process.argv[2] ?? 'build\\asaan.exe'), folder = path.resolve('build/freed'), slash = p => p.replaceAll('\\', '/')
let bad = 0, count = 0
const check = (name, ok, more) => { count++; if (!ok) { bad++; console.log(`FAIL freed: ${name}`, more ?? '') } }
fs.mkdirSync(folder, { recursive: true })
const cc = folder + '\\cc.exe', made = spawnSync('gcc', ['-o', cc, `-DDEAD="${slash(path.resolve('tests/freed/dead.h'))}"`, 'tests/freed/cc.c'], { encoding: 'utf8' })
if (made.status) { console.log('FAIL freed: build', made.stderr); process.exit(1) }

// Does it find a mistake at all?
fs.writeFileSync(folder + '/wrong.c', '#include <stdio.h>\nint main(void) { char *a = malloc(8); a[0] = 1; free(a); printf("%d", a[0]); return 0; }\n')
const wrong = spawnSync(cc, ['-w', '-o', folder + '\\wrong.exe', folder + '\\wrong.c'], { encoding: 'utf8' })
check('the detector builds', wrong.status === 0, wrong.stderr)
check('the detector finds a mistake', spawnSync(folder + '\\wrong.exe').status !== 0)

const run = file => new Promise(done => {
  let text = ''
  const p = spawn(compiler, ['test', file], { env: { ...process.env, ASAAN_CC: slash(cc), ASAAN_CHECK_MEMORY: '1' } })
  p.stdout.on('data', x => text += x); p.stderr.on('data', x => text += x)
  p.on('exit', code => { check(file, code === 0 && / passed, 0 failed/.test(text), text.slice(-1500)); done() })
})
for (const file of ['tests/members/members.an', 'tests/features/user-language.an']) await run(file)
console.log(`freed: ${count - bad} of ${count} good`)
process.exit(bad ? 1 : 0)
