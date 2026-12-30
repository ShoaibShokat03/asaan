// dataTable without loading the page again. Without this file its links and forms do the same, so this only makes it nicer.
(() => {
  const said = document.createElement("p"), waiting = new Map()
  said.className = "an-hidden"
  said.setAttribute("role", "status")
  const table = (el) => el?.closest?.(".an-data")
  // How many rows are chosen decides which buttons work.
  const count = (t) => {
    const all = [...t.querySelectorAll("tbody .an-data-pick input")], chosen = all.filter((x) => x.checked).length
    for (const b of t.querySelectorAll(".an-data-choose button")) b.disabled = !chosen
    const top = t.querySelector("thead .an-data-pick input")
    if (top) top.checked = chosen > 0 && chosen === all.length, top.indeterminate = chosen > 0 && chosen < all.length
  }
  const prepare = (t) => {
    const head = t.querySelector("thead .an-data-pick")
    if (head && !head.querySelector("input") && t.querySelector("tbody .an-data-pick")) {
      const label = document.createElement("label"), box = document.createElement("input")
      box.type = "checkbox"
      box.className = "an-checkbox"
      box.setAttribute("aria-label", head.textContent)
      label.append(box)
      head.replaceChildren(label)
    }
    count(t)
  }
  const show = () => {
    if (!said.isConnected) document.body.append(said)
    document.querySelectorAll(".an-data").forEach(prepare)
  }
  // Which part has the focus, so that the new table gives it back.
  const focused = (t) => {
    const el = document.activeElement
    if (!t.contains(el)) return () => {}
    const name = el.getAttribute("name"), id = el.id, from = el.selectionStart, to = el.selectionEnd
    const places = [".an-data-tools", ".an-data-columns", "thead", ".an-data-pages", ".an-data-bar", ".an-data-box"], place = places.find((p) => el.closest(p))
    const at = place ? [...t.querySelectorAll(`${place} :is(a, button, summary, input, select)`)].indexOf(el) : -1
    return (now) => {
      let next = name && [...now.querySelectorAll("[name]")].find((x) => x.name === name && x.type === el.type && (x.type !== "checkbox" || x.value === el.value))
      next ||= (id && document.getElementById(id)) || (place && [...now.querySelectorAll(`${place} :is(a, button, summary, input, select)`)][at]) || now.querySelector(".an-data-box")
      next?.focus({ preventScroll: true })
      if (from != null && next?.setSelectionRange) try {
        const typed = next.value !== el.value // written while the rows came
        next.value = el.value
        if (typed && next.type === "search") next.dispatchEvent(new Event("input", { bubbles: true }))
        next.setSelectionRange(from, to)
      } catch { /* not a text */ }
    }
  }
  const load = async (t, address, how) => {
    const before = waiting.get(t.id), stop = new AbortController()
    before?.abort()
    waiting.set(t.id, stop)
    t.setAttribute("aria-busy", "true")
    try {
      const answer = await fetch(address, { signal: stop.signal, headers: { accept: "text/html" } })
      if (!answer.ok || answer.redirected) return void location.assign(address)
      const page = new DOMParser().parseFromString(await answer.text(), "text/html"), next = page.getElementById(t.id)
      if (stop.signal.aborted) return
      if (!next?.classList.contains("an-data")) return void location.assign(address)
      const open = t.querySelector(".an-data-columns")?.open, back = focused(t)
      t.replaceWith(next)
      if (open && next.querySelector(".an-data-columns")) next.querySelector(".an-data-columns").open = true
      if (how === "new") history.pushState(history.state, "", address)
      if (how === "same") history.replaceState(history.state, "", address)
      // The other tables of this page must keep what was chosen here when their links are used.
      for (const other of document.querySelectorAll(".an-data")) if (other !== next && page.getElementById(other.id)) other.replaceWith(page.getElementById(other.id))
      show()
      back(next)
      said.textContent = next.querySelector(".an-data-count")?.textContent ?? ""
    } catch (e) {
      if (e.name !== "AbortError") location.assign(address)
    } finally {
      if (waiting.get(t.id) === stop) waiting.delete(t.id), t.removeAttribute("aria-busy")
    }
  }
  const address = (form) => {
    const to = new URL(form.action), values = new URLSearchParams()
    for (const [name, value] of new FormData(form)) if (value !== "") values.append(name, value)
    to.search = values
    return to.href
  }
  document.addEventListener("click", (e) => {
    const a = e.target.closest?.(".an-data-tools a, .an-data-columns a, .an-data thead a, .an-data-pages a")
    if (!a || e.defaultPrevented || e.button || e.ctrlKey || e.metaKey || e.shiftKey || e.altKey) return
    e.preventDefault()
    load(table(a), a.href, "new")
  })
  document.addEventListener("submit", (e) => {
    if (e.defaultPrevented || !e.target.matches?.(".an-data-tools")) return
    e.preventDefault()
    clearTimeout(e.target.timer)
    load(table(e.target), address(e.target), "new")
  })
  document.addEventListener("input", (e) => {
    const form = e.target.matches?.("input:is([type=search], [type=number])") && e.target.closest(".an-data-tools")
    if (!form || e.isComposing) return
    clearTimeout(form.timer)
    form.timer = setTimeout(() => form.isConnected && load(table(form), address(form), "same"), 300)
  })
  document.addEventListener("change", (e) => {
    const el = e.target, form = el.matches?.("select, input[list], input[type=date]") && el.closest(".an-data-tools")
    if (form) return void load(table(form), address(form), "new")
    if (!el.closest?.(".an-data-pick")) return
    const t = table(el)
    if (el.closest("thead")) for (const x of t.querySelectorAll("tbody .an-data-pick input")) x.checked = el.checked
    count(t)
  })
  addEventListener("popstate", () => {
    const t = document.querySelector(".an-data")
    if (t && !document.getElementById("an-data")) load(t, location.href, "back") // app.singlePage does it itself
  })
  document.addEventListener("an-show", show)
  addEventListener("pageshow", show) // the browser can keep the chosen rows after going back
  show()
})()
