// form(save) without loading the page again, and the buttons in fields. Without this file the form is sent like any other form
// and the server says the same, so this only makes it nicer.
(() => {
  const root = document.documentElement, sending = new WeakSet()
  root.dataset.anJs = ""
  const words = {
    ur: { "There was no answer from the server. Check your connection, and see if it worked before you try again": "سرور سے جواب نہیں آیا۔ انٹرنیٹ دیکھیں، اور دوبارہ بھیجنے سے پہلے دیکھیں کہ کام ہوا یا نہیں", "The two are not the same": "دونوں ایک جیسے نہیں ہیں", "This file is too big": "یہ فائل بہت بڑی ہے", Show: "دکھائیں", Hide: "چھپائیں" },
    ar: { "There was no answer from the server. Check your connection, and see if it worked before you try again": "لم يصل رد من الخادم. تحقق من الاتصال، وتأكد هل نجح الأمر قبل أن تحاول مرة أخرى", "The two are not the same": "القيمتان غير متطابقتين", "This file is too big": "هذا الملف كبير جدًا", Show: "إظهار", Hide: "إخفاء" },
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
    queueMicrotask(() => { first.focus(); first = null })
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
      answer = await fetch(form.action, {
        method: "POST",
        body: form.enctype === "multipart/form-data" ? all : new URLSearchParams(all),
        headers: { accept: "application/json", "x-an-form": live ? "live" : "page", "x-an-language": root.lang || "en" },
        credentials: "same-origin",
        cache: "no-store",
      })
      json = JSON.parse(await answer.text())
    } catch { /* below */ }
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
})()
