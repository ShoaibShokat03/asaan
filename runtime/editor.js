// The text editor of asaan/editor. The text is Markdown, before and after: so no HTML of a visitor is ever saved or shown.
// Without JavaScript, the visitor sees the normal text field with the same Markdown.

const make = (name, ...inside) => { const e = document.createElement(name); e.append(...inside); return e }
const safe = to => /^(https?:\/\/|mailto:|tel:|\/(?!\/)|#)/i.test(to)

// ---------- Markdown to elements ----------

function putInline(to, s) {
  let plain = ''
  const flush = () => { if (plain) to.append(plain); plain = '' }
  const around = (name, inside) => { flush(); const e = make(name); putInline(e, inside); to.append(e) }
  for (let i = 0; i < s.length;) {
    const rest = s.slice(i), before = s[i - 1] ?? ' '
    let m
    if ((m = /^(?:\\| {2,})\n/.exec(rest))) flush(), to.append(make('br')), i += m[0].length
    else if (rest[0] === '\n') plain += ' ', i++
    else if ((m = /^\\([!-/:-@[-`{-~])/.exec(rest))) plain += m[1], i += 2
    else if ((m = /^(`+)([^`]|[^`][\s\S]*?[^`])\1(?!`)/.exec(rest))) flush(), to.append(make('code', /^ .*\S.* $/.test(m[2]) ? m[2].slice(1, -1) : m[2])), i += m[0].length
    else if ((m = /^(\*\*|__)(?=\S)((?:\\[\s\S]|[\s\S])*?[^\s\\])\1(?!\*)/.exec(rest)) && (m[1] === '**' || !/\w/.test(before))) around('b', m[2]), i += m[0].length
    else if ((m = /^~~(?=\S)([\s\S]*?\S)~~/.exec(rest))) around('s', m[1]), i += m[0].length
    else if ((m = /^\*(?=[^\s*])((?:\\[\s\S]|\*\*[\s\S]+?\*\*|[^*\\])*?)\*(?!\*)/.exec(rest)) || (!/\w/.test(before) && (m = /^_(?=[^\s_])((?:\\[\s\S]|[^_\\]|_(?=\w))*?)_(?!\w)/.exec(rest)))) around('i', m[1]), i += m[0].length
    else if ((m = /^\[((?:\\[\s\S]|[^\]\\])+)\]\(([^\s()]*(?:\([^\s()]*\)[^\s()]*)*)\)/.exec(rest)) && before !== '!' && safe(m[2])) { around('a', m[1]); to.lastChild.setAttribute('href', m[2]); i += m[0].length }
    else plain += s[i++]
  }
  flush()
}

const isItem = /^( *)([-*+]|\d{1,9}[.)]) +(.*)$/
// What the editor has no button for stays as it was written: tables, pictures and lists with boxes
const isOther = (line, next) => /!\[|^ *\|/.test(line) || /^ *([-*+]|\d+[.)]) +\[[ xX]\] /.test(line) || (line.includes('|') && /^[ |:-]*-[ |:-]*$/.test(next ?? '') && (next ?? '').includes('|'))

function putBlocks(to, lines) {
  for (let i = 0; i < lines.length;) {
    const line = lines[i]
    let m
    if (!line.trim()) i++
    else if ((m = /^ {0,3}(```+|~~~+) *(\S*)/.exec(line))) {
      const inside = []
      for (i++; i < lines.length && !lines[i].trim().startsWith(m[1]); i++) inside.push(lines[i])
      i++
      const code = make('pre', inside.join('\n'))
      if (m[2]) code.dataset.language = m[2]
      to.append(code)
    } else if (isOther(line, lines[i + 1])) {
      const own = [line]
      for (i++; i < lines.length && lines[i].trim(); i++) own.push(lines[i])
      const e = make('pre', own.join('\n'))
      e.dataset.markdown = ''
      to.append(e)
    } else if ((m = /^ {0,3}(#{1,6}) +(.*?)(?: +#+)? *$/.exec(line))) { const e = make('h' + m[1].length); putInline(e, m[2]); to.append(e); i++ }
    else if (/^ {0,3}([-*_])( *\1){2,} *$/.test(line)) to.append(make('hr')), i++
    else if (/^ {0,3}>/.test(line)) {
      const inside = []
      for (; i < lines.length && /^ {0,3}>/.test(lines[i]); i++) inside.push(lines[i].replace(/^ {0,3}> ?/, ''))
      const e = make('blockquote')
      putBlocks(e, inside)
      to.append(e)
    } else if ((m = isItem.exec(line))) {
      const numbered = /\d/.test(m[2]), deep = m[1].length, list = make(numbered ? 'ol' : 'ul')
      if (numbered && parseInt(m[2]) !== 1) list.setAttribute('start', parseInt(m[2]))
      while (i < lines.length && (m = isItem.exec(lines[i])) && m[1].length < deep + 2 && /\d/.test(m[2]) === numbered) {
        const item = make('li'), own = [m[3]], inside = [], room = deep + m[2].length + 1 // so far the lines of its inner lists stand to the right
        for (i++; i < lines.length && lines[i].trim() && !(isItem.exec(lines[i])?.[1].length < room); i++)
          if (inside.length || isItem.test(lines[i])) inside.push(lines[i].slice(Math.min(room, lines[i].search(/\S/)))); else own.push(lines[i].trim())
        putInline(item, own.join('\n'))
        putBlocks(item, inside)
        list.append(item)
        if (!lines[i]?.trim() && isItem.exec(lines[i + 1] ?? '')?.[1].length === deep && /\d/.test(isItem.exec(lines[i + 1])[2]) === numbered) i++
      }
      to.append(list)
    } else {
      const own = [line.trimStart()]
      for (i++; i < lines.length && lines[i].trim() && !/^ {0,3}(#{1,6} |>|```|~~~)/.test(lines[i]) && !isItem.test(lines[i]); i++) own.push(lines[i].trimStart())
      const e = make('p')
      putInline(e, own.join('\n').trimEnd())
      to.append(e)
    }
  }
}

export function toElements(to, markdown) {
  to.textContent = ''
  putBlocks(to, markdown.replace(/\r\n?/g, '\n').replace(/\t/g, '    ').split('\n'))
}

// ---------- Elements to Markdown ----------

const blocks = /^(P|DIV|H[1-6]|UL|OL|LI|BLOCKQUOTE|PRE|HR|TABLE|TBODY|THEAD|TR|SECTION|ARTICLE|MAIN|HEADER|FOOTER|BODY|NAV|FIGURE)$/
const nothing = /^(SCRIPT|STYLE|TEMPLATE|NOSCRIPT|HEAD|TITLE|META|LINK|IFRAME|OBJECT|SVG|BUTTON|INPUT|SELECT|TEXTAREA)$/i

function escape(text) {
  return text.replace(/[\u00a0\s]+/g, ' ').replace(/[\\`*[\]]/g, '\\$&').replace(/~~/g, '\\~\\~').replace(/(^|[^\p{L}\p{N}_])_|_(?![\p{L}\p{N}_])/gu, (all, a) => (a ?? '') + '\\_')
}
const escapeStart = text => text.split('\n').map(l => l.replace(/^(#{1,6}(?= |$)|>|[-+](?= |$)|-(?=[ -]*$)|=+(?= *$)|\|)/, '\\$1').replace(/^(\d{1,9})([.)])(?= |$)/, '$1\\$2')).join('\n')

function inlineOf(nodes, has = '') {
  let out = ''
  for (const n of nodes) {
    if (n.nodeType === 3) { out += escape(n.data); continue }
    if (n.nodeType !== 1 || nothing.test(n.nodeName)) continue
    const name = n.nodeName, look = n.getAttribute('style') ?? '', weight = /font-weight: *(\w+)/i.exec(look)?.[1] // n.style is empty: the rules of the page forbid styles in HTML
    if (name === 'BR') { out += '\\\n'; continue }
    if (name === 'CODE' || name === 'KBD') {
      const text = n.textContent.replace(/\s+/g, ' '), most = Math.max(0, ...(text.match(/`+/g) ?? []).map(t => t.length)), sign = '`'.repeat(most + 1)
      if (text.trim()) out += most ? `${sign} ${text} ${sign}` : sign + text + sign
      continue
    }
    const heavy = parseInt(weight) >= 600 || /^bold/.test(weight)
    let signs = '', to = name === 'A' ? n.getAttribute('href') ?? '' : ''
    if ((/^(B|STRONG)$/.test(name) && !/^(normal|400)$/.test(weight) || heavy) && !has.includes('b')) signs += 'b'
    if ((/^(I|EM)$/.test(name) || /font-style: *italic/i.test(look)) && !has.includes('i')) signs += 'i'
    if ((/^(S|DEL|STRIKE)$/.test(name) || /line-through/i.test(look)) && !has.includes('s')) signs += 's'
    let text = inlineOf(n.childNodes, has + signs + (to ? 'a' : ''))
    const [, first, middle, last] = /^((?:\s|\\\n)*)([\s\S]*?)((?:\s|\\\n)*)$/.exec(text)
    if (!middle) { out += text; continue }
    text = middle
    if (signs.includes('s')) text = `~~${text}~~`
    if (signs.includes('i')) text = `*${text}*`
    if (signs.includes('b')) text = `**${text}**`
    if (to && safe(to) && !has.includes('a')) text = `[${text}](${to.replace(/[\s()]/g, c => '%' + c.charCodeAt(0).toString(16).padStart(2, '0'))})`
    out += first + text + last
  }
  return out
}

function blocksOf(parent) {
  const out = []
  let run = []
  const flush = () => {
    const text = inlineOf(run).replace(/^(\s|\\\n)+|(\s|\\\n)+$/g, '').replace(/ *\\\n */g, '\\\n')
    run = []
    if (text) out.push(escapeStart(text))
  }
  for (const n of parent.childNodes) {
    if (n.nodeType === 1 && nothing.test(n.nodeName)) continue
    if (n.nodeType !== 1 || !(blocks.test(n.nodeName) || n.querySelector('p,div,ul,ol,h1,h2,h3,h4,h5,h6,pre,blockquote,table'))) { run.push(n); continue }
    flush()
    const name = n.nodeName
    if (/^H\d$/.test(name)) { const text = inlineOf(n.childNodes).replace(/\\\n|\n/g, ' ').trim(); if (text) out.push('#'.repeat(+name[1]) + ' ' + text) }
    else if (name === 'HR') out.push('---')
    else if (name === 'PRE') {
      const c = n.cloneNode(true)
      for (const b of c.querySelectorAll('br')) b.replaceWith('\n')
      const text = c.textContent.replace(/\u00a0/g, ' ').replace(/\n$/, ''), sign = '`'.repeat(Math.max(3, ...(text.match(/`{3,}/g) ?? []).map(t => t.length + 1)))
      if (text.trim()) out.push(n.dataset.markdown !== undefined ? text : `${sign}${n.dataset.language ?? ''}\n${text}\n${sign}`)
    } else if (name === 'BLOCKQUOTE') { const all = blocksOf(n).join('\n\n'); if (all) out.push(all.split('\n').map(l => l ? '> ' + l : '>').join('\n')) }
    else if (name === 'UL' || name === 'OL') out.push(listOf(n))
    else if (name === 'TR') { const cells = [...n.children].map(c => blocksOf(c).join(' ').replace(/\n/g, ' ')).filter(Boolean); if (cells.length) out.push(cells.join(' – ')) }
    else out.push(...blocksOf(n))
  }
  flush()
  return out.filter(Boolean)
}

function listOf(list) {
  let number = parseInt(list.getAttribute('start') ?? '1') || 1, out = []
  for (const n of list.children) {
    if (/^(UL|OL)$/.test(n.nodeName)) { const inside = listOf(n); if (inside) out.push(inside.replace(/^/gm, list.nodeName === 'OL' ? '   ' : '  ')); continue } // some browsers put it beside the item
    const all = blocksOf(n)
    if (!all.length) continue
    const sign = list.nodeName === 'OL' ? `${number++}. ` : '- '
    out.push(sign + all.join('\n').split('\n').map((l, i) => i ? ' '.repeat(sign.length) + l : l).join('\n'))
  }
  return out.join('\n')
}

export function toMarkdown(from) {
  return blocksOf(from).join('\n\n')
}

// ---------- The editor ----------

const editors = new WeakMap() // of each text field

export function startEditor(place, area, words, onChange) {
  const field = area.matches('textarea') ? area : area.querySelector('textarea'), label = field.closest('label')?.querySelector('.an-label')
  const box = make('div'), bar = make('div'), page = make('div'), asks = make('div'), address = make('input'), put = make('button', 'OK')
  const name = label?.textContent ?? 'Text', needed = field.required
  const names = words.split(',').map(w => w.trim())
  let last = null, kept = null
  const css = (e, all) => Object.assign(e.style, all)
  const title = make('span', name)
  title.className = 'an-label'
  page.className = field.className
  page.contentEditable = 'true'
  page.dir = 'auto'
  for (const [k, v] of Object.entries({ role: 'textbox', 'aria-multiline': 'true', 'aria-label': name })) page.setAttribute(k, v)
  if (needed) page.setAttribute('aria-required', 'true'), field.required = false // a hidden field cannot show its message
  css(page, { minHeight: field.rows * 1.5 + 'em', height: 'auto', overflowWrap: 'anywhere', display: 'block', paddingBlock: '0' }) // the paragraphs have space of their own
  bar.setAttribute('role', 'toolbar'); bar.setAttribute('aria-label', name)
  css(bar, { display: 'flex', flexWrap: 'wrap', gap: '4px', margin: '4px 0' })
  css(asks, { display: 'none', gap: '4px', margin: '4px 0' })
  address.type = 'text'; address.className = field.className; address.placeholder = 'https://'; address.setAttribute('aria-label', names[10] ?? 'Address')
  put.type = 'button'
  asks.append(address, put)

  const show = () => {
    toElements(page, field.value)
    if (!page.firstChild) page.append(make('p', make('br')))
    last = field.value
  }
  const changed = () => {
    const now = toMarkdown(page)
    if (now === last) return
    last = field.value = now
    field.dispatchEvent(new Event('input', { bubbles: true }))
    onChange(now)
  }
  const run = (command, value) => { page.focus(); document.execCommand('styleWithCSS', false, false); document.execCommand(command, false, value); changed(); state() }
  const inside = tag => { let n = getSelection().anchorNode; for (; n && n !== page; n = n.parentNode) if (n.nodeName === tag) return n; return null }
  const block = tag => run('formatBlock', inside(tag) ? 'p' : tag)
  const quote = () => inside('BLOCKQUOTE') ? run('outdent') : run('formatBlock', 'blockquote')
  const code = () => {
    const old = inside('CODE'), chosen = getSelection()
    if (old) { const text = document.createTextNode(old.textContent); old.replaceWith(text); chosen.selectAllChildren(text.parentNode); return changed() }
    if (!chosen.isCollapsed) run('insertHTML', make('div', make('code', chosen.toString())).innerHTML)
  }
  const link = () => {
    if (inside('A')) { getSelection().selectAllChildren(inside('A')); return run('unlink') }
    if (!getSelection().rangeCount || !page.contains(getSelection().anchorNode)) page.focus()
    kept = getSelection().rangeCount ? getSelection().getRangeAt(0).cloneRange() : null
    asks.style.display = 'flex'; address.value = ''; address.focus()
  }
  const linked = () => {
    let to = address.value.trim()
    if (to && !safe(to) && !/^[a-z][a-z0-9+.-]*:(?!\d)/i.test(to)) to = (/^[^\s/]+@[^\s/]+$/.test(to) ? 'mailto:' : 'https://') + to
    asks.style.display = 'none'
    page.focus()
    if (kept) getSelection().removeAllRanges(), getSelection().addRange(kept)
    if (!to || !safe(to)) return
    if (getSelection().isCollapsed) { const a = make('a', to.replace(/^mailto:/, '')); a.setAttribute('href', to); run('insertHTML', make('div', a).innerHTML) } else run('createLink', to)
  }
  const buttons = [
    ['B', 'Bold', () => run('bold'), 'bold'], ['I', 'Italic', () => run('italic'), 'italic'], ['S', 'Line through', () => run('strikeThrough'), 'strikeThrough'],
    ['H', 'Heading', () => block('H2'), 'H2'], ['h', 'Small heading', () => block('H3'), 'H3'], ['•', 'List', () => run('insertUnorderedList'), 'insertUnorderedList'],
    ['1.', 'Numbered list', () => run('insertOrderedList'), 'insertOrderedList'], ['❝', 'Quote', quote, 'BLOCKQUOTE'], ['</>', 'Code', code, 'CODE'], ['🔗', 'Link', link, 'A']
  ].map(([text, english, work, on], i) => {
    const b = make('button', text)
    b.type = 'button'; b.title = names[i] || english; b.setAttribute('aria-label', b.title)
    css(b, { minWidth: '34px', height: '34px', padding: '0 8px', border: '1px solid color-mix(in srgb, currentColor 25%, transparent)', borderRadius: '6px', background: 'transparent', color: 'inherit', cursor: 'pointer',
      font: 'inherit', fontWeight: text === 'B' ? '700' : '', fontStyle: text === 'I' ? 'italic' : '', textDecoration: text === 'S' ? 'line-through' : '' })
    b.onmousedown = e => e.preventDefault() // the text stays selected
    b.onclick = work
    b.on = on
    bar.append(b)
    return b
  })
  const state = () => {
    if (!box.isConnected) return document.removeEventListener('selectionchange', state)
    if (!page.contains(getSelection().anchorNode)) return
    for (const b of buttons) {
      const on = /^[A-Z]/.test(b.on) ? !!inside(b.on) : document.queryCommandState(b.on)
      b.setAttribute('aria-pressed', on)
      b.style.background = on ? 'color-mix(in srgb, currentColor 15%, transparent)' : 'transparent'
    }
  }
  const take = from => { // pasted or dropped: only what Markdown can say
    const html = from.getData('text/html'), text = from.getData('text/plain')
    if (!html || inside('PRE')) return document.execCommand('insertText', false, text)
    const clean = make('div')
    toElements(clean, toMarkdown(new DOMParser().parseFromString(html, 'text/html').body)) // that document runs nothing and loads nothing
    const only = clean.children.length === 1 && clean.firstChild.nodeName === 'P' ? clean.firstChild : clean
    document.execCommand('insertHTML', false, only.innerHTML)
  }
  page.onpaste = e => { e.preventDefault(); take(e.clipboardData); changed() }
  page.ondrop = e => { e.preventDefault(); page.focus(); take(e.dataTransfer); changed() }
  page.oninput = changed
  page.onclick = e => { if ((e.ctrlKey || e.metaKey) && e.target.closest('a')) window.open(e.target.closest('a').href, '_blank', 'noopener') }
  page.onfocus = () => document.execCommand('defaultParagraphSeparator', false, 'p')
  page.onkeydown = e => { if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'k') e.preventDefault(), link() }
  put.onclick = linked
  address.onkeydown = e => { if (e.key === 'Enter') e.preventDefault(), linked(); if (e.key === 'Escape') asks.style.display = 'none', page.focus() }
  document.addEventListener('selectionchange', state)
  field.form?.addEventListener('reset', () => setTimeout(show))
  field.form?.addEventListener('submit', e => { if (needed && !field.value.trim()) e.preventDefault(), e.stopImmediatePropagation(), page.focus() }, true)

  field.style.display = 'none'
  if (label) label.style.display = 'none'
  box.append(title, bar, asks, page)
  place.replaceChildren(box)
  show()
  editors.set(field, text => { if (text !== last) field.value = text, show() })
}

// The program has a new text, for example of another row
export function showText(area, text) {
  const field = area.matches('textarea') ? area : area.querySelector('textarea')
  editors.get(field)?.(text)
}
