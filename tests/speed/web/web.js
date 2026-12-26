const { createServer } = require('node:http')
const { readFileSync } = require('node:fs')
let find = null
try {
  const { DatabaseSync } = require('node:sqlite')
  find = new DatabaseSync(process.env.DB, { readOnly: true }).prepare('select id, text from notes order by id limit 20')
} catch (e) { console.error('no SQLite: ' + e.message) }

const head = readFileSync(process.env.HEAD_FILE, 'utf8')
const signs = { '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }
const safe = text => String(text).replace(/[&<>"']/g, c => signs[c])

function send(res, type, body) {
  res.writeHead(200, { 'Content-Type': `${type}; charset=utf-8`, 'Content-Length': Buffer.byteLength(body) })
  res.end(body)
}
function page(res, title, lines) {
  let body = head + `<h1 class="an-heading">${safe(title)}</h1>\n`
  for (const line of lines) body += `<p class="an-text">${safe(line)}</p>\n`
  send(res, 'text/html', body + '</main>\n</body>\n</html>\n')
}

createServer((req, res) => {
  if (req.url === '/') {
    const lines = []
    for (let i = 1; i <= 5; i++) lines.push(`Line ${i}: 1 < 2 & more`)
    page(res, 'Hello', lines)
  } else if (req.url === '/json') {
    send(res, 'application/json', JSON.stringify({ name: 'Asaan', numbers: [1, 2, 3, 4, 5], ok: true }))
  } else if (req.url === '/rows' && find) {
    page(res, 'Notes', find.all().map(note => `${note.id}: ${note.text}`))
  } else {
    res.writeHead(404)
    res.end()
  }
}).listen(Number(process.env.PORT), '127.0.0.1')
