// The page that `asaan db` opens. The place in the address says what is shown: #/db/notes?page=2, #/db/notes/columns or #/db?sql
const $ = (what, from = document) => from.querySelector(what)
const root = document.documentElement, main = $('main'), side = $('.side'), panel = $('.panel')

function h(name, about, ...inside) {
  const e = document.createElement(name)
  for (const [key, value] of Object.entries(about || {})) {
    if (value === undefined || value === null || value === false) continue
    if (key.startsWith('on')) e[key] = value
    else if (key === 'value') e.value = value
    else e.setAttribute(key, value === true ? '' : value)
  }
  e.append(...inside.flat(Infinity).filter(x => x !== null && x !== undefined && x !== false))
  return e
}
const plain = text => text.replaceAll('`', '') // the messages are also for a terminal
const count = (n, one, many = one + 's') => `${Number(n).toLocaleString('en')} ${Number(n) === 1 ? one : many}`

// ---------- The key and the server ----------

const store = { get: name => { try { return localStorage.getItem(name) } catch { return null } }, set: (name, value) => { try { localStorage.setItem(name, value) } catch { } } }
let key = store.get('asaan-db-key') || ''
function takeKey() {
  const m = /^#key=([\da-f]{32})$/.exec(location.hash)
  if (!m) return false
  key = m[1]
  store.set('asaan-db-key', key)
  history.replaceState(null, '', location.pathname) // so the key is not in a screenshot or the history
  return true
}

function lost(title, text) {
  panel.open && panel.close()
  side.replaceChildren()
  main.replaceChildren(h('div', { class: 'empty' }, h('h1', {}, title), h('p', {}, text)))
}

// Gives the answer, or null when the page itself cannot go on.
async function ask(path, form, body) {
  let answer
  try {
    answer = await fetch(path, { method: 'POST', headers: { 'X-Asaan-Key': key }, body: body ?? new URLSearchParams(form).toString() })
  } catch {
    lost('The page has no connection', `The window of \`asaan db\` was closed. Start it again and use the new address: asaan db ${data?.program || 'site.an'}`)
    return null
  }
  if (answer.status === 403) {
    lost('This page needs its key', 'Every start of `asaan db` has a new address with a new key. It is in the window where you started it.')
    return null
  }
  return answer.headers.get('Content-Type').startsWith('text/csv') ? answer.blob() : answer.json()
}

let toastTime
function toast(text) {
  $('.toast').textContent = text
  clearTimeout(toastTime)
  toastTime = setTimeout(() => $('.toast').textContent = '', 3500)
}

// ---------- Where are we ----------

let data
function here() {
  const [path, query] = location.hash.replace(/^#\/?/, '').split('?')
  const [name, tableName, tab] = path.split('/').map(decodeURIComponent), asked = new URLSearchParams(query)
  const base = data.bases.find(b => b.name === name), table = base?.tables.find(t => t.name === tableName)
  return { base, table, columns: tab === 'columns', sql: base && !table && asked.has('sql'), asked }
}
function place(base, table, asked, tab) {
  const words = new URLSearchParams(Object.entries(asked || {}).filter(([, v]) => v !== undefined && v !== null && v !== '')).toString()
  return '#/' + [base.name, table?.name, tab].filter(Boolean).map(encodeURIComponent).join('/') + (words ? '?' + words : '')
}
const link = (text, to, about) => h('a', { href: to, ...about }, text)

function drawSide() {
  const now = here()
  side.replaceChildren(...data.bases.map(base => h('section', { class: 'base' },
    h('h2', {}, base.name),
    h('small', {}, `${base.kind}, ${base.kind === 'SQLite' ? base.place : `${base.place} on ${base.host}`}${base.edit ? '' : ', only reading'}`),
    base.problem && h('p', { class: 'trouble' }, base.problem.error),
    base.tables.map(t => h('a', { href: place(base, t), 'aria-current': now.table === t ? 'page' : null }, h('span', { title: t.name }, t.name), h('i', {}, t.rows === null ? '–' : Number(t.rows).toLocaleString('en')))),
    !base.problem && link('Write SQL', place(base, null, { sql: 1 }), { class: 'box', 'aria-current': now.sql && now.base === base ? 'page' : null }))))
}

const showMenu = on => { document.body.classList.toggle('open', on); $('.menu').setAttribute('aria-expanded', on) }
$('.menu').onclick = () => showMenu(!document.body.classList.contains('open'))
$('.shade').onclick = () => showMenu(false)
addEventListener('keydown', e => { if (e.key === 'Escape') showMenu(false) })
$('.theme').onclick = () => {
  const dark = root.dataset.theme ? root.dataset.theme === 'dark' : matchMedia('(prefers-color-scheme: dark)').matches
  root.dataset.theme = dark ? 'light' : 'dark'
  store.set('asaan-theme', root.dataset.theme)
}
if (store.get('asaan-theme')) root.dataset.theme = store.get('asaan-theme')

async function load() {
  const got = await ask('/start', {})
  if (!got) return false
  data = got
  $('.program').textContent = data.program
  document.title = `${data.program} – database`
  const far = data.bases.filter(b => !b.near && b.edit)
  $('.danger').hidden = !far.length
  $('.danger').textContent = `Changes go to a database on another computer: ${far.map(b => `${b.name} on ${b.host}`).join(', ')}`
  return true
}

let turn = 0 // an old answer must not replace a newer one
async function draw() {
  if (!data) return
  showMenu(false)
  const at = here(), mine = ++turn
  if (!at.table && !at.sql) {
    const base = at.base || data.bases.find(b => b.tables.length && !b.problem) || data.bases[0], first = base.tables.find(t => !t.own) || base.tables[0]
    if (base.problem) { drawSide(); return main.replaceChildren(h('div', { class: 'empty' }, h('h1', {}, base.name), h('p', {}, base.problem.error))) }
    return location.replace(place(base, first, first ? {} : { sql: 1 }))
  }
  drawSide()
  if (at.sql) return drawSql(at.base)
  if (at.columns) return drawColumns(at.base, at.table)
  const asked = Object.fromEntries(at.asked), got = await ask('/rows', { base: at.base.name, table: at.table.name, ...asked })
  if (!got || mine !== turn) return
  if (!got.error && !asked.search && !asked.by && String(at.table.rows) !== String(got.total)) at.table.rows = got.total, drawSide()
  drawRows(at.base, at.table, asked, got)
}
addEventListener('hashchange', () => { if (takeKey()) start(); else draw() })

// ---------- Rows ----------

const pad = (n, size = 2) => String(n).padStart(size, '0')
function localTime(text) { // for a datetime-local field
  const d = new Date(text)
  return isNaN(d) ? '' : `${pad(d.getFullYear(), 4)}-${pad(d.getMonth() + 1)}-${pad(d.getDate())}T${pad(d.getHours())}:${pad(d.getMinutes())}:${pad(d.getSeconds())}`
}
const isNumber = c => ['int', 'float', 'decimal'].includes(c.kind) && !c.references

function cell(c, value, base) {
  if (value === null) return h('span', { class: 'none' }, 'null')
  if (c.kind === 'secret' || c.secret || value.secret) return h('span', { class: 'dots', title: 'A secret field is never shown' }, '••••••')
  if (value.bytes !== undefined) return h('span', { class: 'none' }, count(value.bytes, 'byte'))
  if (value.cut !== undefined) return value.cut + '…'
  if (c.kind === 'time') return localTime(value).replace('T', ' ') || value
  if (value === '') return h('span', { class: 'none' }, 'empty')
  const other = c.references && base.tables.find(t => t.name === c.references)
  if (other) return link(value, place(base, other, { by: c.field, is: value }), { title: `Row ${value} in ${c.references}`, onclick: e => e.stopPropagation() })
  return String(value)
}

function head(base, table, columns, ...tools) {
  return h('div', { class: 'head' }, h('h1', {}, table.name),
    h('nav', { class: 'tabs', 'aria-label': table.name }, link('Rows', place(base, table), { 'aria-current': columns ? null : 'page' }), link('Columns', place(base, table, {}, 'columns'), { 'aria-current': columns ? 'page' : null })),
    tools.length ? h('div', { class: 'tools' }, tools) : null)
}

let shown
function drawRows(base, table, asked, got) {
  const go = change => { location.hash = place(base, table, { ...asked, page: undefined, ...change }) }, edit = base.edit && !table.own
  let time
  const old = $('input[type=search]'), wasHere = old && document.activeElement === old && old.dataset.table === table.name
  const search = wasHere ? old : h('input', { type: 'search', placeholder: 'Search in all columns', 'aria-label': 'Search in all columns', 'data-table': table.name, value: asked.search || '' })
  if (wasHere && (asked.search || '') !== (search.sent ?? '')) search.value = asked.search || '' // the Back button
  search.sent = asked.search || ''
  search.oninput = () => { clearTimeout(time); time = setTimeout(() => go({ search: search.sent = search.value }), 250) }
  const tools = [search,
    edit && h('button', { class: 'button main', type: 'button', onclick: () => openRow(base, table) }, 'Add row'),
    h('button', { class: 'button', type: 'button', onclick: () => exportCsv(base, table, asked) }, 'Export CSV'),
    edit && h('button', { class: 'button', type: 'button', onclick: () => importCsv(base, table) }, 'Import CSV')]
  const parts = [head(base, table, false, ...tools)]
  if (table.own) parts.push(h('p', { class: 'only' }, 'Asaan itself uses this table, so it is only for reading.'))
  else if (!base.edit) parts.push(h('p', { class: 'only' }, 'This database is on another computer, so it is only for reading. To change it, start the page with --edit.'))
  if (asked.by) parts.push(h('p', { class: 'filter' }, `Only rows where ${asked.by} is ${asked.is}`, link('Show all rows', place(base, table))))
  if (got.error) parts.push(h('p', { class: 'wrong' }, plain(got.error)))
  else if (!got.rows.length) parts.push(h('div', { class: 'empty' }, asked.search || asked.by ? [h('h2', {}, 'Nothing found'), h('p', {}, 'No row fits. Secret fields are never searched.')]
    : [h('h2', {}, 'No rows yet'), h('p', {}, edit ? 'Add the first row here, import a CSV file, or use your program.' : 'Rows appear here as soon as your program adds them.')]))
  else {
    const id = Math.max(0, table.columns.findIndex(c => c.auto))
    parts.push(h('div', { class: 'wide', tabindex: 0, role: 'region', 'aria-label': `Rows of ${table.name}` }, h('table', { class: 'rows' },
      h('thead', {}, h('tr', {}, table.columns.map(c => {
        const on = (asked.sort || table.columns[id].name) === c.name
        return h('th', { class: isNumber(c) ? 'number' : null, 'aria-sort': on ? asked.down ? 'descending' : 'ascending' : null },
          c.secret ? c.name : h('button', { type: 'button', onclick: () => go({ sort: c.name, down: on && !asked.down ? 1 : undefined }) }, c.name))
      }))),
      h('tbody', {}, got.rows.map(row => h('tr', { onclick: e => { if (!e.target.closest('a, button') && !String(getSelection())) openRow(base, table, row[id]) } }, table.columns.map((c, i) =>
        h('td', { class: isNumber(c) ? 'number' : null, title: typeof row[i] === 'string' && !c.secret && row[i].length > 30 ? row[i] : null },
          i === id ? h('button', { type: 'button', 'aria-label': `Open row ${row[i]}`, onclick: () => openRow(base, table, row[i]) }, row[i]) : cell(c, row[i], base)))))))))
    const from = (got.page - 1) * got.size, last = Math.ceil(got.total / got.size)
    parts.push(h('div', { class: 'foot' }, h('span', {}, got.total > got.size ? `${(from + 1).toLocaleString('en')} to ${(from + got.rows.length).toLocaleString('en')} of ${count(got.total, 'row')}` : count(got.total, 'row')),
      last > 1 && [h('button', { class: 'button', type: 'button', disabled: got.page < 2, onclick: () => go({ page: got.page - 1 }) }, 'Previous'), h('span', {}, `Page ${got.page} of ${last}`),
        h('button', { class: 'button', type: 'button', disabled: got.page >= last, onclick: () => go({ page: got.page + 1 }) }, 'Next')]))
  }
  const before = shown === location.hash ? $('.wide', main) : null, top = before?.scrollTop, left = before?.scrollLeft
  shown = location.hash
  main.replaceChildren(...parts)
  if (before && $('.wide', main)) $('.wide', main).scrollTo(left, top) // after saving, the same rows stay in view
  if (wasHere) search.focus()
}

function drawColumns(base, table) {
  const rules = c => [c.auto && 'chosen by the database', c.unique && 'unique', c.max && `max ${c.max}`, c.nullable && 'can be null', c.now && 'gets the time when the row is made', c.index && 'index', c.secret && 'secret, never shown',
    c.usual !== undefined && c.usual !== null && `usually ${c.usual === '' ? 'an empty text' : c.usual}`, c.choices && `one of ${c.choices.join(', ')}`].filter(Boolean).join(', ')
  const other = c => c.references && base.tables.find(t => t.name === c.references)
  shown = null
  main.replaceChildren(head(base, table, true), h('div', { class: 'wide', tabindex: 0, role: 'region', 'aria-label': `Columns of ${table.name}` },
    h('table', { class: 'rules' }, h('thead', {}, h('tr', {}, ['Column', 'Type', 'Rules'].map(x => h('th', {}, x)))),
      h('tbody', {}, table.columns.map(c => h('tr', {}, h('td', {}, c.name), h('td', {}, h('code', {}, c.type)), h('td', {}, rules(c), c.references && [rules(c) ? ', ' : '', 'references ', other(c) ? link(c.references, place(base, other(c), {}, 'columns')) : c.references]))),
        table.indexes.map(i => h('tr', {}, h('td', {}, i.columns.join(' + ')), h('td', {}), h('td', {}, i.unique ? 'unique together' : 'index')))))),
  h('div', { class: 'foot' }, h('span', {}, 'The class of your program decides about the columns. Change the class and start the program, then the table is changed.')))
}

// ---------- One row ----------

function closePanel() {
  if (panel.changed?.() && !confirm('Close without saving?')) return
  panel.changed = null
  panel.close()
}
panel.oncancel = e => { e.preventDefault(); closePanel() }
panel.onmousedown = e => { if (e.target === panel) closePanel() }
function openPanel(title, body, foot, submit) {
  panel.changed = null
  panel.replaceChildren(h('form', { onsubmit: e => { e.preventDefault(); submit?.() }, novalidate: true },
    h('header', {}, h('h2', {}, title), h('button', { class: 'close', type: 'button', 'aria-label': 'Close', onclick: closePanel }, '✕')), h('div', { class: 'body' }, body), foot && h('footer', {}, foot)))
  if (!panel.open) panel.showModal()
}

// Makes the input for one column. read() gives nothing when there is nothing to send, null, or the text.
function field(c, value, isNew, can, base) {
  const id = 'f-' + c.name, note = [c.type + (c.nullable ? '?' : ''), c.unique && 'unique', c.max && `max ${c.max}`].filter(Boolean).join(', ')
  let input, box, read = () => undefined
  if (c.auto || c.secret || value?.bytes !== undefined || !can) {
    input = h('output', { id }, c.auto && isNew ? 'chosen by the database' : c.secret && isNew ? 'only your program can set a secret field' : cell(c, value, base))
  } else if (c.kind === 'choice' || (c.kind === 'bool' && c.nullable)) {
    input = h('select', { id }, c.nullable && h('option', { value: '' }, 'no value (null)'), isNew && !c.nullable && value === null && h('option', { value: '' }, 'choose'), (c.choices || ['true', 'false']).map(x => h('option', { value: x }, x)))
    input.value = value === null ? '' : String(value)
    if (input.selectedIndex < 0) input.prepend(h('option', { value: String(value) }, String(value))), input.selectedIndex = 0
    read = () => input.value || (c.nullable ? null : undefined)
  } else if (c.kind === 'bool') {
    input = h('input', { id, type: 'checkbox', class: 'switch', role: 'switch' })
    input.checked = value === true
    read = () => String(input.checked)
  } else if (c.kind === 'time') {
    input = h('input', { id, type: 'datetime-local', step: 1, value: value === null ? '' : localTime(value) })
    read = () => input.value ? new Date(input.value).toISOString() : c.nullable ? null : undefined
  } else if (['int', 'float', 'decimal'].includes(c.kind)) {
    input = h('input', { id, type: 'text', inputmode: c.kind === 'int' ? 'numeric' : 'decimal', autocomplete: 'off', placeholder: c.nullable ? 'null' : null, value: value ?? '' })
    read = () => input.value.trim() || (c.nullable ? null : isNew ? undefined : '')
  } else {
    const long = c.kind === 'json' || !c.max || c.max > 120 || /\n/.test(value ?? '')
    input = long ? h('textarea', { id, rows: 1, class: c.kind === 'json' ? 'mono' : null, spellcheck: 'false', value: value ?? '' }) : h('input', { id, type: 'text', autocomplete: 'off', value: value ?? '' })
    if (c.nullable) {
      box = h('input', { type: 'checkbox' })
      box.checked = value === null
      input.addEventListener('input', () => box.checked = false)
    }
    const windows = /\r\n/.test(value ?? '')
    read = () => box?.checked ? null : c.kind === 'json' && isNew && !input.value.trim() ? undefined : windows ? input.value.replace(/\n/g, '\r\n') : input.value
  }
  if (c.now && isNew && can) read = (inner => () => input.value ? inner() : undefined)(read)
  const wrong = h('em', { id: id + '-e', role: 'alert' }), first = JSON.stringify(read())
  const e = h('div', { class: 'field' }, h('div', {}, h('label', { for: id }, c.name), h('small', {}, note)), input,
    box && h('label', { class: 'null' }, box, 'no value (null)'), c.now && isNew && h('small', {}, 'Empty: the time when it is saved'))
  const other = can && !c.auto && c.references && base.tables.find(t => t.name === c.references)
  if (other) e.append(h('small', {}, `The ${c.field} of a row in `, link(c.references, place(base, other, value ? { by: c.field, is: value } : {}), { onclick: () => { panel.changed = null; panel.close() } })))
  return { name: c.name, e, input, isChanged: () => JSON.stringify(read()) !== first, read,
    say(text) { wrong.textContent = plain(text || ''); e.classList.toggle('wrongly', !!text); if (text) e.append(wrong), input.setAttribute('aria-describedby', wrong.id); else wrong.remove() } }
}

async function openRow(base, table, id) {
  const isNew = id === undefined, can = base.edit && !table.own, about = { base: base.name, table: table.name }
  if (isNew && table.needs) return openPanel('Add row', h('p', {}, `The field ${table.needs} is secret and needs a value. Only your program can add rows to this table, for example with its own page to sign up.`))
  const got = isNew ? null : await ask('/row', { ...about, id })
  if (!isNew && !got) return
  if (got?.error) return toast(got.error), refresh()
  showRow(base, table, id, got, can, about, isNew)
}

function showRow(base, table, id, got, can, about, isNew, message) {
  const fields = table.columns.map((c, i) => field(c, isNew ? c.usual ?? (c.kind === 'bool' && !c.nullable ? false : null) : got.row[i], isNew, can, base))
  const top = h('div', { role: 'alert' }), say = (text, more) => top.replaceChildren(h('div', { class: 'wrong' }, h('span', {}, plain(text)), more))
  const save = h('button', { class: 'button main', type: 'submit' }, isNew ? 'Add row' : 'Save'), cancel = h('button', { class: 'button', type: 'button', onclick: closePanel }, can ? 'Cancel' : 'Close')
  const remove = h('button', { class: 'button bad', type: 'button' }, 'Delete')
  const usual = can ? [save, cancel, !isNew && remove].filter(Boolean) : [cancel]
  const newer = answer => { // somebody else was faster
    if (!answer.changed) return answer.gone ? h('button', { class: 'button', type: 'button', onclick: () => { panel.changed = null; panel.close(); refresh() } }, 'Close') : null
    return h('button', { class: 'button', type: 'button', onclick: () => showRow(base, table, id, answer, can, about, false) }, 'Show the new values')
  }
  const submit = async () => {
    if (!can || save.disabled) return
    const form = { ...about, ...(isNew ? {} : { id, sign: got.sign }) }
    let any = isNew
    for (const f of fields) {
      f.say('')
      const value = isNew || f.isChanged() ? f.read() : undefined
      if (value === undefined) continue
      if (value === null) form['n.' + f.name] = 1; else form['v.' + f.name] = value
      any = true
    }
    if (!any) return panel.close()
    save.disabled = true
    const answer = await ask('/save', form)
    save.disabled = false
    if (!answer) return
    if (answer.error) {
      say(answer.error, newer(answer))
      for (const f of fields) f.say(answer.fields?.[f.name])
      const first = fields.find(f => answer.fields?.[f.name])
      first ? first.input.focus() : top.scrollIntoView()
      return
    }
    panel.changed = null
    panel.close()
    toast(isNew ? `Row ${answer.id} was added` : `Row ${id} was saved`)
    refresh()
  }
  openPanel(isNew ? `Add a row to ${table.name}` : `Row ${id} of ${table.name}`, [top, fields.map(f => f.e)], usual, submit)
  if (message) say(message)
  const foot = $('footer', panel)
  remove.onclick = () => {
    const yes = h('button', { class: 'button bad main', type: 'button', onclick: async () => {
      yes.disabled = true
      const answer = await ask('/delete', { ...about, id, sign: got.sign })
      if (!answer) return
      if (answer.error) { foot.replaceChildren(...usual); say(answer.error, newer(answer)); return top.scrollIntoView() }
      panel.changed = null
      panel.close()
      toast(`Row ${id} was deleted`)
      refresh()
    } }, `Delete row ${id}`), no = h('button', { class: 'button', type: 'button', onclick: () => { foot.replaceChildren(...usual); remove.focus() } }, 'Keep it')
    foot.replaceChildren(h('p', {}, 'Delete the row that you see here? This cannot be undone.'), yes, no)
    no.focus()
  }
  if (can) panel.changed = () => fields.some(f => f.isChanged())
  if (isNew) fields.find(f => !['OUTPUT'].includes(f.input.tagName))?.input.focus()
}

async function refresh() {
  if (await load()) draw()
}

// ---------- SQL ----------

const written = {}
const catalog = { // which tables are there? For a database whose tables have no class
  SQLite: "select name from sqlite_master where type = 'table' order by name", MySQL: 'select table_name from information_schema.tables where table_schema = database() order by table_name',
  PostgreSQL: 'select table_name from information_schema.tables where table_schema = current_schema() order by table_name'
}
function sqlResult(got) {
  if (!got.columns.length) return null
  return [h('div', { class: 'wide', tabindex: 0, role: 'region', 'aria-label': 'Result' }, h('table', {}, h('thead', {}, h('tr', {}, got.columns.map(c => h('th', { class: isNumber(c) ? 'number' : null }, c.name)))),
    h('tbody', {}, got.rows.map(row => h('tr', {}, row.map((v, i) => h('td', { class: isNumber(got.columns[i]) ? 'number' : null, title: typeof v === 'string' && v.length > 30 ? v : null }, cell(got.columns[i], v)))))))),
  h('div', { class: 'foot' }, h('span', {}, got.total > got.rows.length ? `The first ${got.rows.length} of ${count(got.total, 'row')}` : count(got.total, 'row')), h('span', {}, `${got.ms} ms`))]
}

function drawSql(base) {
  const example = base.tables.find(t => !t.own)
  const box = h('textarea', { 'aria-label': 'SQL', spellcheck: 'false', autocapitalize: 'off', value: written[base.name] ?? (example ? `select * from ${example.name} limit 20` : catalog[base.kind]) })
  const button = h('button', { class: 'button main', type: 'button', onclick: () => run() }, 'Run')
  box.oninput = () => { written[base.name] = box.value }
  box.onkeydown = e => { if (e.key === 'Enter' && (e.ctrlKey || e.metaKey)) e.preventDefault(), run() }
  const top = [h('div', { class: 'head' }, h('h1', {}, `SQL for ${base.name}`)), h('div', { class: 'sql' }, box, h('div', { class: 'line' }, button, h('span', {}, `Ctrl+Enter runs it. ${base.edit ? 'Before something is changed, you are asked.' : 'This database is only for reading.'}`)))]
  shown = null
  const show = (...parts) => main.replaceChildren(...top, ...parts.flat().filter(Boolean))
  async function run(save) {
    if (button.disabled) return
    const sql = box.value
    button.disabled = true
    const got = await ask('/sql', { base: base.name, sql, ...(save ? { save: 1 } : {}) })
    button.disabled = false
    if (!got || here().base?.name !== base.name || !here().sql) return
    if (got.error) return show(h('p', { class: 'wrong', role: 'alert' }, plain(got.error)))
    if (got.ask) {
      if (!got.changed) return show(h('p', { class: 'ask', role: 'status' }, 'This command changes no rows.'), sqlResult(got))
      const yes = h('button', { class: 'button main', type: 'button', onclick: () => { box.value === sql ? run(true) : run() } }, 'Save the change')
      show(h('div', { class: 'ask', role: 'alert' }, h('span', {}, `This command changes ${count(got.changed, 'row')}. Nothing is saved yet.`), yes, h('button', { class: 'button', type: 'button', onclick: () => { show(); box.focus() } }, 'Cancel')), sqlResult(got))
      return yes.focus()
    }
    if (got.saved) {
      if (await load()) drawSide()
      return show(h('p', { class: 'ask', role: 'status' }, `Saved. ${count(got.changed, 'row')} changed.`), sqlResult(got))
    }
    show(sqlResult(got) || h('p', { class: 'ask', role: 'status' }, 'Done.'))
  }
  show()
  box.focus()
}

// ---------- CSV ----------

const between = () => (1.5).toLocaleString().includes(',') ? ';' : ',' // Excel uses ; where 1,5 is a number
async function exportCsv(base, table, asked) {
  const got = await ask('/export', { base: base.name, table: table.name, between: between(), ...asked })
  if (!got) return
  if (got.error) return toast(got.error)
  const a = h('a', { href: URL.createObjectURL(got), download: `${table.name}.csv` })
  a.click()
  setTimeout(() => URL.revokeObjectURL(a.href), 60000)
  const hidden = table.columns.filter(c => c.secret).map(c => c.name)
  toast(`${table.name}.csv was made${asked.search || asked.by ? ' with the rows you see' : ''}${hidden.length ? `, without the secret ${hidden.join(', ')}` : ''}`)
}

function importCsv(base, table) {
  const out = h('div', { role: 'alert' }), yes = h('button', { class: 'button main', type: 'submit', disabled: true }, 'Import'), cancel = h('button', { class: 'button', type: 'button', onclick: closePanel }, 'Cancel')
  const file = h('input', { type: 'file', id: 'csv', accept: '.csv,.txt,text/csv' }), id = table.columns.find(c => c.auto)?.name
  let text
  const send = async save => {
    yes.disabled = true
    const got = await ask('/import?' + new URLSearchParams({ base: base.name, table: table.name, ...(save ? { save: 1 } : {}) }), null, text)
    if (!got) return
    if (got.error) return out.replaceChildren(h('div', { class: 'wrong' }, h('span', {}, got.error), got.mistakes && h('ul', {}, got.mistakes.map(m => h('li', {}, plain(m))))))
    const what = [Number(got.added) && `${count(got.added, 'new row')}`, Number(got.changed) && `${count(got.changed, 'changed row')}`, Number(got.same) && `${count(got.same, 'row')} already the same`].filter(Boolean).join(', ')
    if (got.saved) {
      panel.close()
      toast(`Imported: ${what}`)
      return refresh()
    }
    out.replaceChildren(h('div', { class: 'ask' }, `This file has ${what}. Nothing is saved yet.`))
    yes.disabled = !(Number(got.added) + Number(got.changed))
  }
  file.onchange = async () => {
    out.replaceChildren()
    yes.disabled = true
    if (!file.files.length) return
    if (file.files[0].size > 60 << 20) return out.replaceChildren(h('div', { class: 'wrong' }, 'This file is too big. The limit is 60 MB.'))
    const raw = new Uint8Array(await file.files[0].arrayBuffer()), wide = raw[0] === 255 && raw[1] === 254
    if (raw[0] === 80 && raw[1] === 75) return out.replaceChildren(h('div', { class: 'wrong' }, 'This is an Excel file. In Excel choose Save as, and then CSV UTF-8.'))
    try { text = new TextDecoder(wide ? 'utf-16le' : 'utf-8', { fatal: true }).decode(raw) } catch { text = new TextDecoder('windows-1252').decode(raw) } // an older Excel
    send(false)
  }
  openPanel(`Import into ${table.name}`, [out, h('p', {}, 'The first line has the names of the columns. ', id && `A line with a value for ${id} changes that row. A line where ${id} is empty adds a new row.`),
    h('p', {}, 'First the file is only checked. If one line is wrong, nothing is imported.'), h('div', { class: 'field' }, h('div', {}, h('label', { for: 'csv' }, 'CSV file')), file)], [yes, cancel], () => { if (!yes.disabled) send(true) })
}

// ---------- Start ----------

async function start() {
  if (!key) return lost('This page needs its key', 'Every start of `asaan db` has a new address with a new key. It is in the window where you started it.')
  if (await load()) draw()
}
takeKey()
start()
