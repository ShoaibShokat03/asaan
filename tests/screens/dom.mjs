// A small fake page for node: only what browser.js uses, with the rules of real browsers that matter here.
// `changes` counts every change of the page, to see that connecting changes nothing.

export const log = { changes: 0 }

class Node {
  parentNode = null
  childNodes = []
  get nodeName() { return this.nodeType === 1 ? this.localName : this.nodeType === 3 ? "#text" : "#comment" }
  get firstChild() { return this.childNodes[0] ?? null }
  get nextSibling() { return this.parentNode?.childNodes[this.parentNode.childNodes.indexOf(this) + 1] ?? null }
  get isConnected() { let n = this; while (n.parentNode) n = n.parentNode; return n instanceof Page }
  get ownerPage() { let n = this; while (n.parentNode) n = n.parentNode; return n instanceof Page ? n : null }
  isEqualNode(other) { // the order of the attributes does not count
    if (!other || this.nodeName !== other.nodeName || this.data !== other.data || this.childNodes.length !== other.childNodes.length) return false
    if (this.nodeType === 1 && (this.attributes.size !== other.attributes.size || [...this.attributes].some(([name, value]) => other.getAttribute(name) !== value))) return false
    return this.childNodes.every((n, i) => n.isEqualNode(other.childNodes[i]))
  }
  contains(other) { for (let n = other; n; n = n.parentNode) if (n === this) return true; return false }
  get children() { return this.childNodes.filter((n) => n.nodeType === 1) }
  replaceChildren(...nodes) { for (const n of [...this.childNodes]) n.remove(); for (const n of nodes) this.appendChild(n) }
  remove() {
    if (!this.parentNode) return
    const page = this.ownerPage
    if (page && this.contains(page.focused)) page.focused = null // the focus is lost, also when it is only moved
    this.parentNode.childNodes.splice(this.parentNode.childNodes.indexOf(this), 1)
    this.parentNode = null
    log.changes++
  }
  insertBefore(node, before) {
    if (before && before.parentNode !== this) throw new Error("NotFoundError")
    if (node.contains(this)) throw new Error("HierarchyRequestError")
    if (before === node) return node
    node.remove()
    this.childNodes.splice(before ? this.childNodes.indexOf(before) : this.childNodes.length, 0, node)
    node.parentNode = this
    log.changes++
    return node
  }
  appendChild(node) { return this.insertBefore(node, null) }
  replaceWith(node) { this.parentNode.insertBefore(node, this); this.remove() }
  get textContent() { return this.childNodes.filter((n) => n.nodeType !== 8).map((n) => n.textContent).join("") }
  set textContent(s) {
    for (const n of [...this.childNodes]) n.remove()
    if (s !== "") this.appendChild(new Text(s))
    log.changes++
  }
}
class Text extends Node {
  nodeType = 3
  constructor(data) { super(); this.data = String(data) }
  get textContent() { return this.data }
}
class Comment extends Node {
  nodeType = 8
  constructor(data) { super(); this.data = data }
}
class Style {
  constructor(el) { this.el = el }
  list() { return (this.el.getAttribute("style") ?? "").split(/;(?![^(]*\))/).filter(Boolean).map((d) => [d.slice(0, d.indexOf(":")), d.slice(d.indexOf(":") + 1)]) }
  get cssText() { return this.el.getAttribute("style") ?? "" }
  set cssText(s) { if (s) this.el.setAttribute("style", s) }
  save(list) { list.length ? this.el.setAttribute("style", list.map((d) => d.join(":")).join(";")) : this.el.setAttribute("style", "") }
  getPropertyValue(name) { return this.list().find((d) => d[0] === name)?.[1] ?? "" }
  setProperty(name, value) {
    const list = this.list(), old = list.find((d) => d[0] === name)
    if (old) old[1] = value
    else list.push([name, value])
    this.save(list)
  }
  removeProperty(name) { const list = this.list(); if (list.some((d) => d[0] === name)) this.save(list.filter((d) => d[0] !== name)) }
}
const empty = new Set(["meta", "link", "img", "input", "br"])
const named = { amp: "&", lt: "<", gt: ">", quot: '"' }
const decode = (s) => s.replace(/&(?:#(\d+)|(amp|lt|gt|quot));/g, (_, n, name) => (n ? String.fromCodePoint(Number(n)) : named[name])).replaceAll("\0", "\uFFFD")
const encode = (s) => s.replace(/[&<>"\r]/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "\r": "&#13;" })[c])

// The attributes, as pairs for write() and as objects with a name and a value for browser.js.
class Attributes extends Map {
  *[Symbol.iterator]() { for (const [name, value] of this.entries()) yield Object.assign([name, value], { name, value }) }
}

// "input", ".an-panel", "[popovertarget]", ".a>.b", "#an a[href]" and lists of them
function matches(el, selector) {
  return selector.split(",").some((one) => {
    const steps = one.trim().replace(/\s*>\s*/g, " > ").split(" ")
    const fits = (el, simple) => (simple.match(/^[a-z0-9]+|\.[-\w]+|#[-\w]+|\[[^\]]+\]/gi) ?? []).every((part) => {
      if (part[0] === ".") return el.className.split(" ").includes(part.slice(1))
      if (part[0] === "#") return el.id === part.slice(1)
      if (part[0] !== "[") return el.localName === part
      const [name, value] = part.slice(1, -1).split("=")
      return el.hasAttribute(name) && (value === undefined || el.getAttribute(name) === value.replaceAll('"', ""))
    })
    const from = (el, i) => {
      if (!(el instanceof Element) || !fits(el, steps[i])) return false
      if (!i) return true
      if (steps[i - 1] === ">") return from(el.parentNode, i - 2)
      for (let n = el.parentNode; n; n = n.parentNode) if (from(n, i - 1)) return true
      return false
    }
    return from(el, steps.length - 1)
  })
}

class Element extends Node {
  nodeType = 1
  attributes = new Attributes()
  listeners = {}
  typed = null // the value, once it is another one than in the HTML
  marked = null
  selectionStart = 0
  selectionEnd = 0
  constructor(tag) { super(); this.localName = tag; this.style = new Style(this); if (tag === "template") this.content = new Element("#content") }
  matches(selector) { return matches(this, selector) }
  closest(selector) { for (let n = this; n instanceof Element; n = n.parentNode) if (matches(n, selector)) return n; return null }
  querySelectorAll(selector) { return this.all.filter((e) => matches(e, selector)) }
  querySelector(selector) { return this.querySelectorAll(selector)[0] ?? null }
  get id() { return this.getAttribute("id") ?? "" }
  get name() { return this.getAttribute("name") ?? "" }
  get lang() { return this.getAttribute("lang") ?? "" }
  getAttribute(name) { return this.attributes.get(name) ?? null }
  hasAttribute(name) { return this.attributes.has(name) }
  setAttribute(name, value) { this.attributes.set(name, String(value)); log.changes++ }
  removeAttribute(name) { this.attributes.delete(name); log.changes++ }
  get className() { return this.getAttribute("class") ?? "" }
  set className(s) { this.setAttribute("class", s) }
  get type() { return this.localName === "input" ? this.getAttribute("type") ?? "text" : this.localName }
  set type(s) { this.setAttribute("type", s) }
  get disabled() { return this.hasAttribute("disabled") }
  tidy(s) { return ["textarea", "select", "radio"].includes(this.type) ? s : this.type === "checkbox" ? s : this.type === "email" ? s.replace(/[\r\n]/g, "").trim() : s.replace(/[\r\n]/g, "") }
  get defaultValue() { return this.localName === "textarea" ? this.textContent : this.getAttribute("value") ?? "" }
  get options() { return this.all.filter((e) => e.localName === "option") }
  get text() { return this.textContent }
  get defaultSelected() { return this.hasAttribute("selected") }
  get selectedIndex() {
    if (this.typed !== null) return this.options.findIndex((o) => (o.getAttribute("value") ?? o.textContent) === this.typed)
    return Math.max(this.options.length ? 0 : -1, this.options.findIndex((o) => o.defaultSelected))
  }
  get value() {
    if (this.localName !== "select") return this.typed ?? this.tidy(this.defaultValue)
    const o = this.options[this.selectedIndex]
    return o ? o.getAttribute("value") ?? o.textContent : ""
  }
  set value(s) {
    if (this.type === "radio" || this.localName === "option") return this.setAttribute("value", s)
    this.typed = this.tidy(String(s)); this.selectionStart = this.selectionEnd = this.typed.length; log.changes++ }
  get defaultChecked() { return this.hasAttribute("checked") }
  get checked() { return this.marked ?? this.defaultChecked }
  set checked(b) { this.marked = b; log.changes++ }
  setSelectionRange(from, to) { this.selectionStart = from; this.selectionEnd = to }
  addEventListener(name, work) { (this.listeners[name] ??= []).push(work) }
  fire(name, more = {}) {
    const event = { type: name, target: this, button: 0, defaultPrevented: false, preventDefault() { this.defaultPrevented = true }, ...more }
    for (let n = this; n; n = n.parentNode) for (const work of n.listeners?.[name] ?? []) work(event)
    return event
  }
  click(more) {
    if (this.disabled) return
    const event = this.fire("click", more)
    if (this.localName === "button" && this.getAttribute("type") === "submit") {
      for (let n = this; n; n = n.parentNode) if (n.localName === "form") return n.fire("submit", { submitter: this })
    }
    return event
  }
  type_(s) { this.typed = this.tidy(s); this.selectionStart = this.selectionEnd = s.length; this.fire("input") } // as a visitor
  tick() { // as a visitor
    if (this.type === "radio") for (const r of this.ownerPage.all) if (r.type === "radio" && r.name === this.name) r.marked = false
    this.marked = this.type === "radio" || !this.checked
    this.fire("change")
  }
  pick(s) { this.typed = s; this.fire("change") }
  focus() { if (this.isConnected) this.ownerPage.focused = this }
  scrollIntoView() {}
  set innerHTML(html) {
    if (this.content) return void parseInto(this.content, html)
    for (const n of [...this.childNodes]) n.remove()
    parseInto(this, html)
    log.changes++
  }
  get innerHTML() { return this.childNodes.map(write).join("") }
  get all() { return this.childNodes.flatMap((n) => (n.nodeType === 1 ? [n, ...n.all] : [])) }
  find(tag, i = 0) { return this.all.filter((e) => e.localName === tag || e.className.split(" ").includes(tag)).at(i) }
  copy() {
    const el = new Element(this.localName)
    for (const [name, value] of this.attributes) el.attributes.set(name, value)
    for (const n of this.childNodes) el.appendChild(n.nodeType === 1 ? n.copy() : n.nodeType === 3 ? new Text(n.data) : new Comment(n.data))
    return el
  }
  get rel() { return this.getAttribute("rel") }
  set rel(s) { this.setAttribute("rel", s) }
  get href() { return this.getAttribute("href") }
  set href(s) { this.setAttribute("href", s); if (this.localName === "link") queueMicrotask(() => this.onload?.()) }
}

export function write(n) {
  if (n.nodeType === 3) return ["script", "style"].includes(n.parentNode?.localName) ? n.data : encode(n.data)
  if (n.nodeType === 8) return `<!--${n.data}-->`
  const start = `<${n.localName}${[...n.attributes].map(([k, v]) => ` ${k}="${encode(v)}"`).join("")}>`
  return empty.has(n.localName) ? start : `${start}${n.childNodes.map(write).join("")}</${n.localName}>`
}

// Reads HTML the way browsers do, as far as our pages and the attack texts need it.
function parseInto(root, html) {
  html = html.replace(/\r\n?/g, "\n")
  let at = 0, now = root
  const text = (s) => { if (s) now.appendChild(new Text(decode(s))) }
  while (at < html.length) {
    const next = html.indexOf("<", at)
    if (next < 0) { text(html.slice(at)); break }
    text(html.slice(at, next))
    const rest = html.slice(next)
    let m
    if (rest.startsWith("<!--")) {
      const end = html.indexOf("-->", next + 4), stop = end < 0 ? html.length : end
      now.appendChild(new Comment(html.slice(next + 4, stop)))
      at = stop + 3
    } else if ((m = /^<!doctype[^>]*>\n?/i.exec(rest))) {
      at = next + m[0].length
    } else if ((m = /^<\/([a-z][a-z0-9]*)[^>]*>/i.exec(rest))) {
      for (let n = now; n && n !== root.parentNode; n = n.parentNode) if (n.localName === m[1].toLowerCase() && n !== root) { now = n.parentNode; break }
      at = next + m[0].length
    } else if ((m = /^<([a-z][a-z0-9]*)((?:\s+[^\s=>"'\/]+(?:\s*=\s*(?:"[^"]*"|'[^']*'|[^\s>"']+))?)*)\s*\/?>/i.exec(rest))) {
      const el = new Element(m[1].toLowerCase())
      for (const a of m[2].matchAll(/([^\s=>"'\/]+)(?:\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s>"']+)))?/g)) if (!el.attributes.has(a[1].toLowerCase())) el.attributes.set(a[1].toLowerCase(), decode(a[2] ?? a[3] ?? a[4] ?? ""))
      now.appendChild(el)
      at = next + m[0].length
      if (["script", "style", "title"].includes(el.localName)) {
        const end = html.toLowerCase().indexOf("</" + el.localName, at), stop = end < 0 ? html.length : end
        const inside = html.slice(at, stop)
        if (inside) el.appendChild(new Text(el.localName === "title" ? decode(inside) : inside))
        at = end < 0 ? html.length : html.indexOf(">", end) + 1
      } else if (!empty.has(el.localName) && !m[0].endsWith("/>")) {
        now = el
        if (el.localName === "textarea" && html[at] === "\n") at++
      }
    } else {
      now.appendChild(new Text("<"))
      at = next + 1
    }
  }
}

export class Page extends Element {
  focused = null
  constructor(html) { super("#document"); parseInto(this, html) }
  get activeElement() { return this.focused ?? this.body }
  get body() { return this.find("body") }
  get head() { return this.find("head") }
  get title() { return this.find("title").textContent }
  set title(s) { this.find("title").textContent = s }
  getElementById(id) { return this.all.find((e) => e.getAttribute("id") === id) ?? null }
  get documentElement() { return this.find("html") }
  dispatchEvent(event) { this.fire(event.type) }
  createElement(tag) { return new Element(tag) }
  createComment(text) { return new Comment(text) }
  importNode(node) { return node.nodeType === 1 ? node.copy() : node.nodeType === 3 ? new Text(node.data) : new Comment(node.data) }
}
