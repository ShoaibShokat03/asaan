// form(save) without loading the page again, and the buttons in fields. Without this file the form is sent like any other form
// and the server says the same, so this only makes it nicer.
(() => {
  const root = document.documentElement, sending = new WeakSet()
  root.dataset.anJs = ""
  const words = {
    ur: { "There was no answer from the server. Check your connection, and see if it worked before you try again": "سرور سے جواب نہیں آیا۔ انٹرنیٹ دیکھیں، اور دوبارہ بھیجنے سے پہلے دیکھیں کہ کام ہوا یا نہیں", "The two are not the same": "دونوں ایک جیسے نہیں ہیں", "This file is too big": "یہ فائل بہت بڑی ہے", Show: "دکھائیں", Hide: "چھپائیں", "Nothing found": "کچھ نہیں ملا", "Loading": "تلاش ہو رہی ہے", "Choose all": "سب چنیں", "Clear": "صاف کریں", "Add": "شامل کریں", "Remove": "ہٹائیں", "This could not be loaded": "یہ فہرست نہیں کھل سکی" },
    ar: { "There was no answer from the server. Check your connection, and see if it worked before you try again": "لم يصل رد من الخادم. تحقق من الاتصال، وتأكد هل نجح الأمر قبل أن تحاول مرة أخرى", "The two are not the same": "القيمتان غير متطابقتين", "This file is too big": "هذا الملف كبير جدًا", Show: "إظهار", Hide: "إخفاء", "Nothing found": "لا توجد نتائج", "Loading": "جارٍ التحميل", "Choose all": "اختيار الكل", "Clear": "مسح", "Add": "إضافة", "Remove": "إزالة", "This could not be loaded": "تعذر تحميل القائمة" },
  }
  const word = (english) => words[root.lang?.slice(0, 2)]?.[english] ?? english
  // The rules of Asaan that HTML has no message for: This must look like ABC-1234
  const rules = {
    ur: { "This must look like ": "یہ ایسا ہو: ", "This must be a phone number such as ": "درست فون نمبر لکھیں، جیسے ", "This must be an address such as ": "درست پتہ لکھیں، جیسے ", "This can only have letters": "صرف حروف لکھیں", "This can only have the digits 0 to 9": "صرف ہندسے لکھیں" },
    ar: { "This must look like ": "يجب أن يكون مثل ", "This must be a phone number such as ": "اكتب رقم هاتف صحيحًا مثل ", "This must be an address such as ": "اكتب عنوانًا صحيحًا مثل ", "This can only have letters": "اكتب أحرفًا فقط", "This can only have the digits 0 to 9": "اكتب أرقامًا فقط" },
  }
  const ruled = (say) => {
    const found = Object.entries(rules[root.lang?.slice(0, 2)] ?? {}).find(([english]) => say.startsWith(english))
    return found ? found[1] + say.slice(found[0].length) : say
  }
  const home = document.currentScript ? new URL("./", document.currentScript.src).pathname : "/" // it has the number of this build
  const ours = (form) => form?.matches?.("[data-an-form]")
  const place = (el) => el.closest("fieldset.an-field") ?? el.closest(".an-field, .an-check")

  // Shows what is wrong with a field, or takes it away.
  const say = (el, text) => {
    const at = place(el)
    if (!at) return false
    let span = at.querySelector(":scope > .an-mistake")
    if (text) {
      if (!span) {
        span = document.createElement("span")
        span.className = "an-mistake"
        span.setAttribute("role", "alert")
        at.append(span)
      }
      if (span.textContent !== text) span.textContent = text
      el.setAttribute("aria-invalid", "true")
    } else {
      span?.remove()
      for (const one of at.querySelectorAll("[aria-invalid]")) one.removeAttribute("aria-invalid")
    }
    return true
  }
  const sayAll = (form, text, kind = "an-mistake", role = "alert") => {
    form.querySelectorAll(":scope > .an-mistake, :scope > .an-done").forEach((el) => el.remove())
    if (!text) return
    const p = document.createElement("p")
    p.className = kind
    p.setAttribute("role", role)
    p.textContent = text
    form.append(p)
  }
  const wrong = (el) => {
    if (el.type === "file" && el.dataset.anMax) el.setCustomValidity([...el.files].some((f) => f.size > Number(el.dataset.anMax)) ? word("This file is too big") : "")
    const other = el.dataset.anSame && el.form.elements.namedItem(el.dataset.anSame)
    if (other) el.setCustomValidity(el.value === other.value ? "" : word("The two are not the same"))
    return el.validity.valid ? "" : el.dataset.anSay || (el.validity.patternMismatch && el.dataset.anRule && ruled(el.dataset.anRule)) || el.validationMessage
  }

  const grow = (el) => {
    el.style.setProperty("--an-rows", el.dataset.anRows)
    el.style.setProperty("--an-least", el.rows)
    if (CSS.supports("field-sizing", "content")) return
    el.style.height = "auto"
    el.style.height = `${el.scrollHeight + 2}px`
  }
  let reveal = () => { }, sent = () => { }, post = () => null // see form_more.js
  const start = () => document.querySelectorAll("textarea[data-an-rows]").forEach(grow)
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", start); else start()
  document.addEventListener("an-show", start)

  // While the visitor writes: the message comes when a field is left, and goes as soon as it is right.
  const written = (event) => {
    const el = event.target
    if (!el.validity) return
    if (el.dataset.anRows) grow(el)
    const count = el.closest(".an-field")?.querySelector(":scope > .an-count")
    if (count) count.textContent = [...el.value].length + (el.maxLength > 0 ? ` / ${el.maxLength}` : "")
    if (ours(el.form) && (event.type === "change" || place(el)?.querySelector(":scope > .an-mistake"))) say(el, wrong(el))
  }
  document.addEventListener("input", written)
  document.addEventListener("change", written)

  // The browser found a mistake, so the form is not sent. The first wrong field gets the cursor.
  let first = null
  document.addEventListener("invalid", (event) => {
    const el = event.target
    if (!ours(el.form)) return
    event.preventDefault()
    say(el, wrong(el))
    if (first) return
    first = el
    sayAll(el.form, "")
    queueMicrotask(() => { reveal(first); first.focus(); first = null })
  }, true)

  // Rules that HTML does not have are looked at before the browser checks the form.
  document.addEventListener("click", (event) => {
    const form = event.target.closest?.("button")?.form
    if (ours(form)) for (const el of form.elements) if (el.dataset.anSame || el.dataset.anMax) wrong(el)
  }, true)

  const send = async (form, button) => {
    const live = !!document.querySelector('script[type="module"][src$="/app.js"]'), all = new FormData(form, button)
    let answer = null, json = null
    try {
      const how = {
        method: "POST",
        body: form.enctype === "multipart/form-data" ? all : new URLSearchParams(all),
        headers: { accept: "application/json", "x-an-form": live ? "live" : "page", "x-an-language": root.lang || "en" },
        credentials: "same-origin",
        cache: "no-store",
      }
      answer = await (post(form, form.action, how) ?? fetch(form.action, how))
      json = JSON.parse(await answer.text())
    } catch { /* below */ }
    if (typeof json?.go === "string" || json?.ok === true) sent(form)
    if (typeof json?.go === "string") return void location.assign(json.go)
    if (json?.ok === true) {
      form.reset()
      if (!live) return void location.reload() // with what was saved
      sayAll(form, form.dataset.anDone, "an-done", "status")
      form.dispatchEvent(new CustomEvent("an-done"))
      return true
    }
    const rest = []
    let focus = null
    for (const [name, text] of Object.entries(json?.fields ?? {})) {
      const found = form.elements.namedItem(name), el = found instanceof RadioNodeList ? found[0] : found
      const mine = json.rules?.includes(name) && el?.dataset?.anSay
      if (!el || el.type === "hidden" || !say(el, mine || text)) rest.push(text)
      else if (!focus || el.compareDocumentPosition(focus) & Node.DOCUMENT_POSITION_FOLLOWING) focus = el
    }
    if (!focus && !rest.length) rest.push(json?.error ?? word("There was no answer from the server. Check your connection, and see if it worked before you try again"))
    sayAll(form, rest.join(". "))
    if (focus) reveal(focus)
    focus?.focus()
    return true
  }

  document.addEventListener("submit", async (event) => {
    const form = event.target, button = event.submitter
    if (!ours(form) || event.defaultPrevented) return
    event.preventDefault()
    if (sending.has(form)) return // a double click
    sending.add(form)
    sayAll(form, "")
    button?.setAttribute("aria-busy", "true")
    const stays = await send(form, button)
    if (!stays) return // another page comes
    sending.delete(form)
    button?.removeAttribute("aria-busy")
    form.dispatchEvent(new CustomEvent("an-sent", { bubbles: true }))
  })
  window.addEventListener("pageshow", (event) => { // back to a page that the browser kept
    if (event.persisted) for (const form of document.querySelectorAll("[data-an-form]")) sending.delete(form), form.querySelectorAll("[aria-busy]").forEach((b) => b.removeAttribute("aria-busy"))
  })
  document.addEventListener("reset", (event) => {
    setTimeout(() => { for (const el of event.target.elements) if (place(el)) say(el, ""), written({ target: el }) })
  })

  document.addEventListener("click", (event) => {
    const button = event.target.closest?.(".an-clear, .an-show"), el = button?.closest(".an-with").querySelector("input, textarea")
    if (!el) return
    event.preventDefault() // the button is inside the label
    if (button.matches(".an-clear")) {
      el.value = ""
      el.dispatchEvent(new Event("input", { bubbles: true }))
      return el.focus()
    }
    const open = el.type === "password"
    el.type = open ? "text" : "password"
    button.setAttribute("aria-pressed", String(open))
    button.textContent = word(open ? "Hide" : "Show")
  })

  // select(search: true, many: true, add: true): a box to type in. The real `select` stays in the page, holds the choice and is sent.
  const plainText = (s) => s.normalize("NFKD").replace(/\p{M}/gu, "").toLocaleLowerCase()
  let lists = 0, openList = null
  const pick = (select) => {
    const data = select.dataset, from = data.anFrom, many = select.multiple, ask = (data.anInputs ?? "").split(" ").filter(Boolean)
    const keys = Object.fromEntries((data.anKeys ?? "").split(" ").filter(Boolean).map((k) => k.split("=")))
    const others = ask.filter((n) => n !== "word" && n !== "page")
    const make = (tag, look, set = {}) => Object.assign(document.createElement(tag), { className: look }, set)
    const all = make("span", "an-pick"), tags = make("span", "an-pick-tags"), box = make("input", "an-input", { type: "text", autocomplete: "off", placeholder: data.anHint ?? "", disabled: select.disabled })
    const list = make("span", "an-pick-list", { hidden: true, id: `an-pick${++lists}` }), status = make("span", "an-pick-say")
    for (const [name, value] of Object.entries({ role: "combobox", "aria-expanded": "false", "aria-autocomplete": "list", "aria-controls": list.id, "aria-label": select.closest(".an-field")?.querySelector(".an-label")?.textContent ?? "" })) box.setAttribute(name, value)
    list.setAttribute("role", "listbox")
    if (many) list.setAttribute("aria-multiselectable", "true")
    status.setAttribute("role", "status")
    select.tabIndex = -1
    select.classList.add("an-picked")
    all.append(...(many ? [tags] : []), box, list)
    select.after(all)

    const read = (o) => ({ value: o.value, text: o.textContent, detail: o.dataset.anDetail ?? "", picture: o.dataset.anPicture ?? "", group: o.parentElement.label ?? "", off: o.disabled })
    const local = () => [...select.options].filter((o) => o.value !== "" || o.textContent).filter((o) => o.value !== "").map(read)
    const chosen = () => [...select.selectedOptions].filter((o) => o.value !== "")
    let shown = [], at = -1, page = 1, more = false, turn = 0, timer = 0, typed = false

    const show = () => { // what is chosen
      if (!many) box.value = chosen()[0]?.textContent ?? ""
      else {
        box.value = ""
        tags.replaceChildren(...chosen().map((o) => {
          const tag = make("span", "an-pick-tag", { textContent: o.textContent }), x = make("button", "", { type: "button", textContent: "×", disabled: select.disabled })
          x.setAttribute("aria-label", `${word("Remove")} ${o.textContent}`)
          x.addEventListener("click", (event) => { event.preventDefault(); event.stopPropagation(); o.selected = false; changed(); box.focus() })
          tag.append(x)
          return tag
        }))
      }
      typed = false
    }
    const changed = () => {
      show()
      select.dispatchEvent(new Event("input", { bubbles: true }))
      select.dispatchEvent(new Event("change", { bubbles: true }))
    }
    const close = () => {
      clearTimeout(timer)
      turn++
      list.hidden = true
      at = -1
      box.setAttribute("aria-expanded", "false")
      box.removeAttribute("aria-activedescendant")
    }
    const take = (c) => {
      if (!c || c.off) return
      let o = [...select.options].find((o) => o.value === c.value)
      if (!o) select.append(o = make("option", "", { value: c.value, textContent: c.text }))
      if (many) o.selected = !o.selected
      else select.value = c.value
      changed()
      if (many) draw(true)
      else close()
    }
    const mark = (to, scroll = true) => {
      const rows = list.querySelectorAll("[role=option]")
      rows[at]?.classList.remove("an-pick-at")
      at = to
      const row = rows[at]
      if (!row) return box.removeAttribute("aria-activedescendant")
      row.classList.add("an-pick-at")
      box.setAttribute("aria-activedescendant", row.id)
      if (scroll) row.scrollIntoView({ block: "nearest" })
    }
    const draw = (stay = false) => {
      const top = list.scrollTop, was = at, picked = new Set(chosen().map((o) => o.value)), rows = [], tools = make("span", "an-pick-tools")
      if (many && !from && shown.length) tools.append(make("button", "", { type: "button", textContent: word("Choose all"), onclick: (event) => { event.preventDefault(); const mine = new Set(shown.filter((c) => !c.off).map((c) => c.value)); for (const o of select.options) if (mine.has(o.value)) o.selected = true; changed(); draw(true) } }))
      if (many && picked.size) tools.append(make("button", "", { type: "button", textContent: word("Clear"), onclick: (event) => { event.preventDefault(); for (const o of select.options) o.selected = false; changed(); draw(true) } }))
      if (tools.childElementCount) rows.push(tools)
      let group = ""
      shown.slice(0, from ? undefined : 100 * page).forEach((c, i) => {
        if (c.group !== group) rows.push(make("span", "an-pick-group", { textContent: group = c.group }))
        const row = make("span", "an-pick-row", { id: `${list.id}-${i}` }), words = make("span", "")
        row.setAttribute("role", "option")
        row.setAttribute("aria-selected", String(picked.has(c.value)))
        if (c.off) row.setAttribute("aria-disabled", "true")
        if (c.picture) row.append(make("img", "", { src: c.picture, alt: "", loading: "lazy" }))
        words.append(make("span", "", { textContent: c.isNew ? `${word("Add")} “${c.text}”` : c.text }))
        if (c.detail) words.append(make("small", "", { textContent: c.detail }))
        row.append(words)
        row.addEventListener("click", (event) => { event.preventDefault(); take(c); box.focus() })
        rows.push(row)
      })
      list.replaceChildren(...rows, status)
      list.hidden = false
      box.setAttribute("aria-expanded", "true")
      if (stay) list.scrollTop = top, mark(was, false)
      else mark(shown.length && typed ? 0 : -1)
    }
    const withNew = (found, text) => {
      const mine = text.trim()
      if ("anAdd" in data && mine && !found.some((c) => plainText(c.text) === plainText(mine))) found.push({ value: mine, text: mine, detail: "", picture: "", group: "", isNew: true })
      return found
    }
    const search = async (next = false) => {
      if (openList !== close) openList?.()
      openList = close
      const text = typed ? box.value : "", now = ++turn
      if (!from) {
        const parts = plainText(text).split(/\s+/).filter(Boolean)
        page = 1
        shown = withNew(local().filter((c) => { const all = plainText(`${c.text} ${c.detail} ${c.group}`); return parts.every((p) => all.includes(p)) }), text)
        status.textContent = shown.length ? "" : word("Nothing found")
        return draw()
      }
      if (!next) page = 1, shown = []
      status.textContent = word("Loading")
      draw(next)
      const body = {}
      for (const name of ask) body[name] = name === "word" ? text : name === "page" ? page : valueOf(name)
      let json = null
      try {
        json = await (await fetch(new URL(`/_an/call/${from}`, location.origin), { method: "POST", headers: { "content-type": "application/json", "x-an-home": home }, body: JSON.stringify(body), credentials: "same-origin", cache: "no-store" })).json()
      } catch { /* below */ }
      if (now !== turn) return // something newer was asked
      if (!Array.isArray(json?.ok)) return void (status.textContent = json?.fail?.message ?? json?.error ?? word("This could not be loaded"))
      const got = json.ok.map((r) => {
        if (typeof r !== "object" || !r) return { value: String(r), text: String(r), detail: "", picture: "", group: "", off: false }
        const of = (k) => String(r[keys[k]] ?? "")
        return { value: of("value" in keys ? "value" : "text"), text: of("text"), detail: of("detail"), picture: of("picture"), group: of("group"), off: r[keys.off] === true }
      })
      more = ask.includes("page") && got.length > 0
      shown = next ? [...shown, ...got] : withNew(got, text)
      status.textContent = shown.length ? "" : word("Nothing found")
      draw(next)
    }
    const valueOf = (name) => {
      const el = select.form?.elements.namedItem(name)
      return !el ? null : el.type === "checkbox" ? el.checked : el.type === "number" || el.type === "range" ? (el.value === "" ? null : Number(el.value)) : el.value
    }
    const later = () => { clearTimeout(timer); timer = setTimeout(search, from ? 250 : 0) }

    box.addEventListener("input", (event) => { event.stopPropagation(); typed = true; later() })
    box.addEventListener("change", (event) => event.stopPropagation())
    box.addEventListener("click", () => { if (list.hidden) search() })
    box.addEventListener("focus", () => { if (!many) box.select() })
    box.addEventListener("blur", () => {
      if (!many && typed && !box.value.trim() && chosen().length && !select.required) select.value = "", changed()
      close()
      show()
      if (!many) select.dispatchEvent(new Event("change", { bubbles: true })) // so that a message can come
    })
    box.addEventListener("keydown", (event) => {
      const count = list.querySelectorAll("[role=option]").length, open = !list.hidden
      if (event.key === "ArrowDown" || event.key === "ArrowUp") {
        event.preventDefault()
        if (!open) return search()
        if (count) mark(event.key === "ArrowDown" ? (at + 1) % count : (at <= 0 ? count : at) - 1)
      } else if (event.key === "Enter" && open) {
        event.preventDefault()
        if (at >= 0) take(shown[at])
      } else if (event.key === "Escape" && open) {
        event.preventDefault()
        event.stopPropagation()
        close()
        show()
      } else if (event.key === "Backspace" && many && !box.value && chosen().length) chosen().at(-1).selected = false, changed(), open && draw(true)
    })
    list.addEventListener("mousedown", (event) => event.preventDefault()) // the cursor stays in the box
    list.addEventListener("scroll", () => {
      if (list.scrollTop + list.clientHeight < list.scrollHeight - 60) return
      if (from && more) more = false, page++, search(true)
      else if (!from && shown.length > 100 * page) page++, draw(true)
    })
    select.addEventListener("focus", () => box.focus()) // from the label, or from a mistake
    select.addEventListener("change", () => { if (document.activeElement !== box) show() })
    select.form?.addEventListener("reset", () => setTimeout(show))
    if (others.length) select.form?.addEventListener("change", (event) => { // another country, so other cities
      if (!others.includes(event.target.name)) return
      for (const o of [...select.options]) if (o.value !== "") o.remove()
      if (!many) select.value = ""
      changed()
    })
    show()
  }
  const picks = () => document.querySelectorAll("select[data-an-search]:not(.an-picked), select[data-an-many]:not(.an-picked), select[data-an-from]:not(.an-picked)").forEach((el) => { if (!el.closest(".an-rows-one[hidden]")) pick(el) })
  const watch = () => { picks(); new MutationObserver(picks).observe(document.body, { childList: true, subtree: true }) } // a live page writes its parts again
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", watch); else watch()
//= more: here comes form_more.js
})()
