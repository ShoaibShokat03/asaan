// For the pages that `asaan learn` makes: colours in the code, the search, and light or dark.
const $ = (what, from = document) => from.querySelector(what), all = (what, from = document) => [...from.querySelectorAll(what)]

const words = 'let var fn if else while do for foreach in break continue return class interface enum extends implements match try catch fail fails async await import export from as const error type static get private override secret table of page api view state computed load watch server style theme test job webhook socket group layout allow public user role token step yield each with is defer unsafe library handle saved every timer limit true false null this super'
const parts = new RegExp([
  '(//.*|/\\*[^]*?\\*/)', '("""[^]*?"""|"(?:\\\\.|[^"\\\\\\n])*")', '(?<![.\\w])(' + words.split(' ').join('|') + ')(?![\\w(:])',
  '\\b(0x[\\da-fA-F_]+|0b[01_]+|\\d[\\d_]*(?:\\.\\d+)?)\\b', '\\b(int|float|decimal|bool|string|bytes|html|json|time|[A-Z]\\w*)\\b(?!\\s*:)'].join('|'), 'g')
for (const pre of all('pre[data-asaan]')) {
  const text = pre.textContent, out = []
  let at = 0
  for (const m of text.matchAll(parts)) {
    const kind = m[1] ? 'c' : m[2] ? 's' : m[3] ? 'k' : m[4] ? 'n' : 't', span = document.createElement('span')
    span.className = kind
    span.textContent = m[0]
    out.push(text.slice(at, m.index), span)
    at = m.index + m[0].length
  }
  pre.replaceChildren(...out, text.slice(at))
  const copy = document.createElement('button')
  copy.className = 'copy'
  copy.type = 'button'
  copy.textContent = 'Copy'
  copy.onclick = async () => {
    try { await navigator.clipboard.writeText(text) } catch {
      const box = document.createElement('textarea') // a page from a file cannot always use the clipboard
      box.value = text
      document.body.append(box)
      box.select()
      document.execCommand('copy')
      box.remove()
    }
    copy.textContent = 'Copied'
    setTimeout(() => copy.textContent = 'Copy', 1500)
  }
  pre.parentNode.append(copy)
}

const root = document.documentElement
$('.theme').onclick = () => {
  const dark = root.dataset.theme ? root.dataset.theme === 'dark' : matchMedia('(prefers-color-scheme: dark)').matches
  root.dataset.theme = dark ? 'light' : 'dark'
  try { localStorage.setItem('asaan-theme', root.dataset.theme) } catch { }
}

const input = $('.find input'), found = $('.found')
let chosen = 0
function search() {
  const asked = input.value.trim().toLowerCase().split(/\s+/).filter(Boolean), list = []
  if (asked.length) for (const [url, title, main, heads] of PAGES) {
    const score = text => {
      const low = text.toLowerCase()
      if (!asked.every(w => low.includes(w))) return 0
      return (low === asked.join(' ') ? 9 : low.startsWith(asked[0]) ? 6 : low.split(/\W+/).some(w => w.startsWith(asked[0])) ? 4 : 2) + main * 2
    }
    const own = score(title) || (asked.every(w => url.includes(w)) ? 3 : 0)
    if (own) list.push([own + 5, url, title, ''])
    for (const [id, text] of heads) { const s = score(text); if (s) list.push([s, url + '#' + id, text, title]) }
  }
  list.sort((a, b) => b[0] - a[0])
  chosen = 0
  found.replaceChildren(...list.slice(0, 12).map(([, url, text, page], i) => {
    const a = document.createElement('a')
    a.href = url
    a.textContent = text
    if (!i) a.className = 'on'
    if (page) a.append(Object.assign(document.createElement('small'), { textContent: page }))
    a.onclick = () => found.hidden = true
    return a
  }))
  if (!list.length) found.append(Object.assign(document.createElement('p'), { textContent: 'Nothing found. Try one other word.' }))
  found.hidden = !asked.length
}
input.oninput = input.onfocus = search
input.onkeydown = e => {
  const links = all('a', found)
  if (e.key === 'Escape') { found.hidden = true; input.blur() }
  else if (e.key === 'Enter' && links[chosen]) links[chosen].click()
  else if ((e.key === 'ArrowDown' || e.key === 'ArrowUp') && links.length) {
    e.preventDefault()
    links[chosen].className = ''
    chosen = (chosen + (e.key === 'ArrowDown' ? 1 : links.length - 1)) % links.length
    links[chosen].className = 'on'
    links[chosen].scrollIntoView({ block: 'nearest' })
  }
}
document.addEventListener('click', e => { if (!e.target.closest('.find')) found.hidden = true })
document.addEventListener('keydown', e => { if (e.key === '/' && !e.target.closest('input, textarea')) { e.preventDefault(); input.focus() } })

const side = $('.side')
if (side) {
  if (matchMedia('(max-width: 760px)').matches) side.open = false
  else { const now = $('[aria-current]', side); if (now) side.scrollTop = now.offsetTop - side.clientHeight / 2 }
}
const inside = all('.inside a')
if (inside.length) {
  const heads = inside.map(a => document.getElementById(decodeURIComponent(a.hash.slice(1))))
  const mark = () => {
    let now = 0
    heads.forEach((h, i) => { if (h && h.getBoundingClientRect().top < 120) now = i })
    if (innerHeight + scrollY > document.body.scrollHeight - 4) now = heads.length - 1
    inside.forEach((a, i) => a.classList.toggle('on', i === now))
  }
  addEventListener('scroll', mark, { passive: true })
  mark()
}
