// Finds a name in JavaScript that nobody made: the compiler took out too much. Start node with --expose-internals.
import { createRequire } from 'node:module'
const acorn = createRequire(import.meta.url)('internal/deps/acorn/acorn/dist/acorn')
const KNOWN = new Set(`undefined NaN Infinity globalThis window document location history navigator localStorage sessionStorage console performance self
  Object Array Map Set WeakMap WeakSet String Number Boolean BigInt Symbol Math JSON Date RegExp Promise Proxy Reflect Error TypeError SyntaxError RangeError
  Uint8Array DataView ArrayBuffer TextEncoder TextDecoder TextDecoderStream Intl URL URLSearchParams Event CustomEvent Blob File FormData FileReader Node Element
  WebSocket AbortController AbortSignal DOMParser fetch setTimeout clearTimeout setInterval clearInterval queueMicrotask structuredClone requestAnimationFrame
  matchMedia getComputedStyle encodeURIComponent decodeURIComponent encodeURI decodeURI crypto MutationObserver IntersectionObserver ResizeObserver
  caches indexedDB Iterator parseInt parseFloat isNaN arguments CSS alert`.split(/\s+/))

export function crowded(text) { // entries of a list with `//= pieces` that are not the first on their line
  const bad = []
  for (const n of acorn.parse(text, { ecmaVersion: 'latest', sourceType: 'module' }).body) {
    const d = n.type === 'VariableDeclaration' && n.declarations[0]
    if (!d || !text.slice(n.start, text.indexOf('\n', n.start)).endsWith('//= pieces')) continue
    for (const p of d.init.properties) if (!/\n {2}$/.test(text.slice(0, p.start))) bad.push({ name: d.id.name, key: p.key.name ?? p.key.value })
  }
  return bad
}

// What the browser gets of a program. See src/small_js.c
export function check(files) { // { "browser.js": text, ... }. Gives a list of what is wrong
  const bad = [], given = {}
  const trees = Object.entries(files).map(([file, text]) => {
    try { return [file, acorn.parse(text, { ecmaVersion: 'latest', sourceType: 'module' })] } catch (e) { bad.push(`${file}: ${e.message}`); return [file, null] }
  })
  for (const [file, tree] of trees) {
    if (!tree) continue
    given[file] = new Set()
    for (const n of tree.body) if (n.type === 'ExportNamedDeclaration') {
      for (const s of n.specifiers) given[file].add(s.exported.name)
      for (const d of n.declaration?.declarations ?? (n.declaration ? [n.declaration] : [])) given[file].add(d.id.name)
    }
  }
  for (const [file, tree] of trees) {
    if (!tree) continue
    const made = new Set(), used = new Map(), from = new Map()
    const pattern = (p) => {
      if (!p) return
      if (p.type === 'Identifier') made.add(p.name)
      else if (p.type === 'ObjectPattern') p.properties.forEach((x) => pattern(x.value ?? x.argument))
      else if (p.type === 'ArrayPattern') p.elements.forEach(pattern)
      else if (p.type === 'AssignmentPattern') pattern(p.left), walk(p.right)
      else if (p.type === 'RestElement') pattern(p.argument)
      else walk(p)
    }
    const walk = (n) => {
      if (!n || typeof n !== 'object') return
      if (Array.isArray(n)) return n.forEach(walk)
      if (!n.type) return
      if (n.type === 'Identifier') { if (!used.has(n.name)) used.set(n.name, n.start); return }
      if (n.type === 'ImportDeclaration') {
        for (const s of n.specifiers) {
          made.add(s.local.name)
          const other = n.source.value.slice(2)
          if (s.type === 'ImportNamespaceSpecifier') from.set(s.local.name, other)
          else if (!given[other]?.has(s.imported.name)) bad.push(`${file}: ${other} does not give ${s.imported.name}`)
        }
        return
      }
      if (n.type === 'MemberExpression') {
        const other = n.object.type === 'Identifier' && from.get(n.object.name)
        if (other && !n.computed && !given[other]?.has(n.property.name)) bad.push(`${file}: ${other} does not give ${n.property.name}`)
        walk(n.object)
        if (n.computed) walk(n.property)
        return
      }
      if (n.type === 'Property' || n.type === 'MethodDefinition' || n.type === 'PropertyDefinition') { if (n.computed) walk(n.key); return walk(n.value) }
      if (n.type === 'ExportSpecifier') return walk(n.local)
      if (n.type === 'LabeledStatement') return walk(n.body)
      if (n.type === 'BreakStatement' || n.type === 'ContinueStatement' || n.type === 'MetaProperty') return
      if (n.type === 'VariableDeclarator') { pattern(n.id); return walk(n.init) }
      if (n.type === 'CatchClause') { pattern(n.param); return walk(n.body) }
      if (/Function/.test(n.type) || /^Class(Decl|Expr)/.test(n.type)) {
        pattern(n.id)
        n.params?.forEach(pattern)
        walk(n.superClass)
        return walk(n.body)
      }
      for (const key in n) if (key !== 'type') walk(n[key])
    }
    walk(tree.body)
    for (const [name] of used) if (!made.has(name) && !KNOWN.has(name)) bad.push(`${file}: nobody made ${name}`)
  }
  return bad
}
