// Only with `asaan dev`: shows a new version of the website in the open page, without loading it again.
// What was typed, the focus and the scrolling stay. `state` is kept by hot.js.
// When something cannot be changed safely, the page loads again.
(function () {
  let mine = document.currentScript.src.split("?")[1], box = null
  const key = "asaan-build", CONTROLS = "input,textarea,select"

  function show(text) {
    if (!text) { box?.remove(); box = null; return }
    if (!box) {
      box = document.createElement("div")
      box.id = "asaan-mistake"
      box.setAttribute("role", "alert")
      box.style.cssText = "position:fixed;inset:0;z-index:2147483647;overflow:auto;margin:0;padding:2rem;background:#1b1d24;color:#f4f4f6;font:15px/1.6 ui-monospace,Consolas,monospace;white-space:pre-wrap;text-align:left"
      document.documentElement.appendChild(box)
    }
    const all = "There is a mistake in the code. This page comes back when it is fixed.\n\n" + text
    if (box.textContent !== all) box.textContent = all
  }

  // ----- What the visitor did -----

  function isTyped(el) {
    if (el.type === "checkbox" || el.type === "radio") return el.checked !== el.defaultChecked
    if (el.localName === "select") {
      const first = [...el.options].filter((o) => o.defaultSelected).map((o) => o.index)
      return el.multiple ? [...el.options].some((o) => o.selected !== o.defaultSelected) : el.selectedIndex !== (first.at(-1) ?? 0)
    }
    return el.type !== "file" && el.type !== "hidden" && el.value !== el.defaultValue
  }
  // The same input in two versions has the same name. The number is for more inputs with one name.
  function nameAll(find) {
    const seen = new Map(), all = new Map()
    for (const el of document.querySelectorAll(find)) {
      if (el === box || box?.contains(el)) continue
      let name = el.id || el.name || el.labels?.[0]?.textContent.trim() || el.getAttribute("aria-label") || el.placeholder || (el.matches(CONTROLS) ? "" : el.textContent.trim().slice(0, 80))
      name = `${el.localName} ${el.type ?? ""} ${name}${el.type === "radio" || el.type === "checkbox" ? " " + el.value : ""}`
      const number = seen.get(name) ?? 0
      seen.set(name, number + 1)
      all.set(`${name} ${number}`, el)
    }
    return all
  }
  const nameOf = (all, el) => { for (const [name, one] of all) if (one === el) return name }
  function placeOf(el) {
    const steps = []
    for (; el && el !== document.body; el = el.parentElement) steps.unshift([...el.parentElement.children].indexOf(el))
    return steps
  }

  function remember() {
    const controls = nameAll(CONTROLS), typed = [], active = document.activeElement, focus = { name: nameOf(nameAll(CONTROLS + ",button,a[href]"), active) }
    for (const [name, el] of controls) if (isTyped(el)) typed.push({ name, value: el.value, checked: el.checked, chosen: el.options && [...el.options].filter((o) => o.selected).map((o) => o.value) })
    try { focus.from = active.selectionStart; focus.to = active.selectionEnd } catch { /* some inputs do not have this */ }
    const opened = [...nameAll("details")].filter(([, el]) => el.open).map(([name]) => name)
    const scrolled = [...document.body.querySelectorAll("*")].filter((el) => el.scrollTop || el.scrollLeft).map((el) => ({ place: placeOf(el), top: el.scrollTop, left: el.scrollLeft }))
    return { typed, focus, opened, scrolled, x: window.scrollX, y: window.scrollY }
  }

  function putBack(old) {
    const controls = nameAll(CONTROLS), details = nameAll("details")
    for (const { name, value, checked, chosen } of old.typed) {
      const el = controls.get(name)
      if (!el || globalThis.asaanPage?.isBound(el)) continue // the `state` says what is in it
      if (el.type === "checkbox" || el.type === "radio") el.checked = checked
      else if (chosen) { for (const o of el.options) o.selected = chosen.includes(o.value) }
      else if (el.value !== value) el.value = value
    }
    for (const name of old.opened) { const el = details.get(name); if (el) el.open = true }
    const el = old.focus.name && nameAll(CONTROLS + ",button,a[href]").get(old.focus.name)
    if (el && el !== document.activeElement) {
      el.focus({ preventScroll: true })
      try { if (typeof old.focus.from === "number") el.setSelectionRange(old.focus.from, old.focus.to) } catch { /* the same */ }
    }
    for (const { place, top, left } of old.scrolled) {
      const at = place.reduce((from, i) => from?.children[i], document.body)
      if (at) at.scrollTop = top, at.scrollLeft = left
    }
    window.scrollTo({ left: old.x, top: old.y, behavior: "instant" })
  }

  // ----- Changing the page -----

  const dataOf = (from) => { const el = from.getElementById("an-data"); return el && JSON.parse(el.textContent) }
  const stylesOf = (from) => [...from.querySelectorAll('link[rel="stylesheet"]')]
  // Every script, without the part of its address that changes with each version.
  const scriptsOf = (from) => [...from.querySelectorAll("script")].filter((el) => !(el.getAttribute("src") ?? "").startsWith("/-asaan/") && el.id !== "an-data")
    .map((el) => (el.getAttribute("src") ?? el.textContent).replace(/^\/_an\/[0-9a-f]{16}\//, "/_an/")).join("\n")

  // A script of the program itself must start from the beginning.
  const hasOwnScript = (from) => [...from.querySelectorAll("script")].some((el) => !/^\/(_an|-asaan)\//.test(el.getAttribute("src") ?? "") && !/json/.test(el.type))

  // Pictures and styles in the folder `public` keep their address when they change.
  async function freshFiles() {
    const isOwn = (address) => { const url = new URL(address, location.href); return url.origin === location.origin && !url.pathname.startsWith("/_an/") }
    const styles = stylesOf(document).filter((l) => isOwn(l.href)), images = [...document.images].filter((i) => i.currentSrc && isOwn(i.currentSrc))
    await Promise.all([...new Set([...styles.map((l) => l.href), ...images.map((i) => i.currentSrc)])].slice(0, 100).map(async (address) => {
      const old = await fetch(address, { cache: "force-cache" }).then((a) => a.headers.get("etag")).catch(() => null)
      const now = await fetch(address, { cache: "reload" }).then((a) => a.headers.get("etag")).catch(() => null)
      if (old && old === now) return
      for (const i of images) if (i.currentSrc === address) i.src = i.getAttribute("src")
      for (const l of styles) if (l.href === address) {
        const next = l.cloneNode()
        next.onload = next.onerror = () => l.remove()
        l.after(next)
      }
    }))
  }

  function changeAttributes(el, want) {
    for (const { name } of [...el.attributes]) if (!want.hasAttribute(name) && !(el.localName === "details" && name === "open")) el.removeAttribute(name)
    for (const { name, value, namespaceURI } of [...want.attributes]) {
      if (el.getAttribute(name) === value) continue
      if (name === "style") el.style.cssText = value // setAttribute is not allowed for it
      else if (namespaceURI) el.setAttributeNS(namespaceURI, name, value)
      else el.setAttribute(name, value)
    }
  }
  // `whole`: has events of the old version, so a new one must take its place.
  function change(el, now, whole) {
    const same = (a, b) => a.nodeType === b.nodeType && a.nodeName === b.nodeName && (a.nodeType !== 1 || (a.id === b.id && !whole(a)))
    let at = el.firstChild
    for (const want of [...now.childNodes]) {
      let found = null
      for (let node = at, i = 0; node && i < 40 && !found; node = node.nextSibling, i++) if (node.isEqualNode(want) && same(node, want)) found = node
      if (!found && at && same(at, want) && !(want.nodeType === 1 && want.matches("script,iframe,video,audio,object,embed,template"))) found = at
      if (!found) { el.insertBefore(document.importNode(want, true), at); continue }
      while (at !== found) { const gone = at; at = at.nextSibling; gone.remove() }
      at = found.nextSibling
      if (found.nodeType !== 1) { if (found.data !== want.data) found.data = want.data; continue }
      if (found.isEqualNode(want)) { if (found.localName !== "details" && !found.querySelector?.("details")) continue }
      const typed = found.matches("textarea") && isTyped(found) ? found.value : null
      changeAttributes(found, want)
      change(found, want, whole)
      if (typed !== null) found.value = typed
    }
    while (at) { const gone = at; at = at.nextSibling; gone.remove() }
  }

  async function addStyles(next) {
    const have = stylesOf(document), wanted = stylesOf(next).map((l) => l.getAttribute("href"))
    await Promise.all(wanted.filter((href) => !have.some((l) => l.getAttribute("href") === href)).map((href) => new Promise((done) => {
      const l = document.createElement("link")
      l.rel = "stylesheet"
      l.href = href
      l.onload = l.onerror = done
      document.head.appendChild(l)
    })))
    return () => { for (const l of have) if (!wanted.includes(l.getAttribute("href"))) l.remove() }
  }

  // Gives false when the page must load again.
  async function swap(build) {
    const answer = await fetch(location.href, { headers: { accept: "text/html" }, cache: "no-store" })
    if (answer.redirected || !/^text\/html/.test(answer.headers.get("content-type") ?? "")) return false
    const next = new DOMParser().parseFromString(await answer.text(), "text/html")
    if (!next.querySelector(`script[src="/-asaan/dev.js?${build}"]`) || scriptsOf(next) !== scriptsOf(document) || hasOwnScript(next)) return false
    const before = dataOf(document), now = dataOf(next), live = globalThis.asaanPage
    if (!before !== !now || (now && !live)) return false
    // Get everything first, so that the page changes at once.
    const removeStyles = await addStyles(next)
    if (now && now.home !== before.home) {
      const code = await (await fetch(now.home + "app.js")).text()
      await Promise.all(["browser.js", "library.js"].filter((name) => code.includes(`"./${name}"`)).map((name) => fetch(now.home + name).then((a) => a.blob())))
    }
    const old = remember()
    calm = performance.now() + 1000
    globalThis.asaanKept = live?.save() ?? null
    live?.end()
    removeStyles()
    document.title = next.title
    changeAttributes(document.documentElement, next.documentElement)
    const inHead = (from) => [...from.head.querySelectorAll('script[src^="/_an/"]')], scripts = inHead(next)
    inHead(document).forEach((el, i) => el.setAttribute("src", scripts[i].getAttribute("src"))) // does not run it. For links, see travel in browser.js
    changeAttributes(document.body, next.body)
    change(document.body, next.body, (el) => now && el.id === "an")
    if (now && now.home !== before.home) await import(now.home + "app.js")
    else if (now) live.start()
    else document.dispatchEvent(new Event("an-show"))
    await new Promise((done) => setTimeout(done)) // the states are back, and shown
    putBack(old)
    freshFiles()
    setTimeout(() => { globalThis.asaanKept = null }, 500) // not for a page that opens later
    return true
  }

  // ----- How fast the page is, in the window of `asaan dev` -----
  // The three numbers of Google: when the biggest thing is there, what jumps, and how long a click takes.

  let calm = 0 // until then, what moves is because of a new version
  function measure() {
    const kinds = globalThis.PerformanceObserver?.supportedEntryTypes ?? []
    if (!kinds.includes("largest-contentful-paint")) return // Firefox and Safari do not have all of them
    let biggest = null, jumps = 0, worst = null, mostJump = 0, told = false
    const told2 = new Set(), clicks = new Map(), page = location.pathname
    const say = (text) => { fetch("/-asaan/speed?text=" + encodeURIComponent(text)).catch(() => { }) }
    const short = (s) => (s.length > 60 ? s.slice(0, 57) + "..." : s)
    const nameOf = (el) => {
      if (el?.nodeType === 3) el = el.parentElement
      if (!el?.localName) return "something that is gone now"
      const text = (el.getAttribute("aria-label") || el.textContent || "").trim().replace(/\s+/g, " ")
      return el.localName === "img" ? `the picture ${short(el.getAttribute("src") ?? "")}` : `<${el.localName}>${text ? ` "${short(text)}"` : ""}`
    }
    const mark = (n, good, bad) => (n <= good ? "good" : n <= bad ? "slow" : "bad")
    const watch = (type, use, more) => { try { new PerformanceObserver((list) => list.getEntries().forEach(use)).observe({ type, buffered: true, ...more }) } catch { /* not in this browser */ } }
    const jumped = () => `Jumps on ${page}: ${jumps.toFixed(2)}, ${jumps > 0.25 ? "bad" : "not good"}. The most: ${worst}. Good is 0.10 or less.`
    watch("largest-contentful-paint", (e) => { biggest = { time: e.startTime, name: nameOf(e.element) } })
    watch("layout-shift", (e) => {
      if (e.hadRecentInput || e.startTime < calm) return
      jumps += e.value
      if (e.value > mostJump) mostJump = e.value, worst = nameOf(e.sources?.[0]?.node)
      if (told && jumps > 0.1 && !told2.has("jumps")) told2.add("jumps"), say(jumped())
    })
    watch("event", (e) => {
      if (!e.interactionId || e.duration <= 200) return
      const one = clicks.get(e.interactionId) ?? { time: 0 } // one click gives several events, and not all say where it was
      if (!clicks.has(e.interactionId)) clicks.set(e.interactionId, one), setTimeout(() => {
        const name = nameOf(one.target)
        if (told2.has(name)) return
        told2.add(name)
        say(`Slow click on ${page}: ${Math.round(one.time)} ms, ${name}. Good is 200 ms or less.`)
      }, 300)
      one.time = Math.max(one.time, e.duration)
      one.target ??= e.target
    }, { durationThreshold: 200 })
    setTimeout(() => {
      told = true
      if (!biggest) return // the page is in a tab behind another one
      const result = mark(biggest.time, 2500, 4000)
      let before = null
      try { before = sessionStorage.getItem("asaan-speed " + page); sessionStorage.setItem("asaan-speed " + page, result) } catch { /* not allowed */ }
      if (before !== result) say(`Speed of ${page}: the biggest thing is there after ${(biggest.time / 1000).toFixed(1)} s, ${result}${result === "good" ? "" : `. It is ${biggest.name}. Good is 2.5 s or less`}.`)
      if (jumps > 0.1) told2.add("jumps"), say(jumped())
    }, 3000)
  }
  measure()

  async function look() {
    try {
      const answer = await fetch("/-asaan/state", { cache: "no-store" }), now = await answer.json()
      if (now.build !== mine) {
        let done = false
        try { done = await swap(now.build) } catch (e) { console.warn("Asaan: the page loads again.", e) }
        if (done) mine = now.build
        else {
          let last = null
          try { last = sessionStorage.getItem(key); sessionStorage.setItem(key, now.build) } catch { /* not allowed */ }
          if (last !== now.build) { location.reload(); return }
        }
      } else try { sessionStorage.removeItem(key) } catch { /* not allowed */ }
      show(now.problem)
    } catch { /* the website starts again now */ }
    setTimeout(look, 200)
  }
  look()
})()
