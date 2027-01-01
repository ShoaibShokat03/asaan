// app.update("https://.../app.json"): asks once a day when there is a higher version, and nothing else. Uses the port 8125.
import http from 'http'
import fs from 'fs'
import path from 'path'
export async function testUpdate({ run, asaan, driver, work, say }) {
  const folder = path.join(work, 'update'), exe = path.join(folder, 'update.exe')
  fs.mkdirSync(folder)
  fs.writeFileSync(path.join(folder, 'update.an'), 'app.update("http://127.0.0.1:8125/app.json")\napp.version("1.9")\n\nscreen Main() {\n  title("News")\n  text("Hello")\n}\n')
  const made = await run(asaan, ['build', 'update.an', '-o', 'update.exe'], undefined, folder)
  if (made.code) return say('update: build', false, made.text)
  const seen = () => { try { return fs.readFileSync(path.join(folder, 'asaan-update.txt'), 'utf8').split(' ')[0] } catch { return undefined } } // the version that it asked for
  let answer = '', asked = 0
  const server = http.createServer((q, r) => { asked++, answer ? r.end(answer) : r.writeHead(404).end('no') })
  await new Promise((r) => server.listen(8125, '127.0.0.1', r))
  const say2 = (version, url = 'https://example.com/a.apk') => JSON.stringify({ version, url, text: 'Faster lists' })
  const quiet = 'window News\nwait 700\nnoMessage\nclose\nends 0\n', asks = (word) => `window News\nmessage\nclick ${word}\nwindow News\nclose\nends 0\n`
  for (const [name, text, steps, words] of [
    ['no file', '', quiet], ['the same version', say2('1.9'), quiet], ['an older one', say2('1.8.7'), quiet], ['not a version', say2('new'), quiet], ['not JSON', '{"version":', quiet],
    ['an address that is not safe', say2('1.10', 'file:///C:/a.exe'), quiet], ['a higher one', say2('1.10'), asks('&Yes'), '1.10'], ['only once a day', say2('1.10'), quiet, '1.10'], ['the next one', say2('2.0'), asks('&No'), '2.0']]) {
    answer = text
    const before = asked, r = await run(driver, [exe], steps, folder)
    say(`update: ${name}`, !r.code && asked === before + 1 && seen() === words, `${r.text}\nasked ${asked - before}`)
  }
  server.close()
  const none = await run(driver, [exe], quiet, folder)
  say('update: without a server', !none.code, none.text)
}
