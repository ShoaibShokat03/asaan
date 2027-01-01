// The second part of form.js, only for programs that need it: rows, showWhen, step, draft, files, a check while writing, and
// fields that write themselves right. It stands inside the function of form.js.
  const ourWords = {
    ur: { Next: "آگے", Back: "واپس", Stop: "روکیں", "Your draft is back": "آپ کا لکھا ہوا واپس آ گیا", "Start again": "نئے سرے سے", "This was stopped": "یہ روک دیا گیا", "This is not saved yet": "یہ ابھی محفوظ نہیں ہوا", Country: "ملک", "Write the name": "نام لکھیں", "Your name": "آپ کا نام" },
    ar: { Next: "التالي", Back: "رجوع", Stop: "إيقاف", "Your draft is back": "استعدنا ما كتبته", "Start again": "البدء من جديد", "This was stopped": "تم الإيقاف", "This is not saved yet": "لم يتم الحفظ بعد", Country: "الدولة", "Write the name": "اكتب الاسم", "Your name": "اسمك" },
  }
  const say2 = (english) => ourWords[root.lang?.slice(0, 2)]?.[english] ?? english
  const make2 = (tag, look, set = {}) => Object.assign(document.createElement(tag), { className: look }, set)
  const tell = (el, ...names) => names.forEach((name) => el.dispatchEvent(new Event(name, { bubbles: true })))
  const spare = (el) => !!el.closest(".an-rows-one[hidden]") // new rows are made from this one
  const forms = () => document.querySelectorAll("form.an-form")

  // ----- rows("items") -----
  const rowsOf = (box) => [...box.querySelectorAll(":scope > .an-rows-one:not([hidden])")]
  const count = (box) => {
    const name = box.dataset.anList, rows = rowsOf(box)
    rows.forEach((row, i) => {
      for (const el of row.querySelectorAll("[name]")) if (el.name.startsWith(`${name}.`)) el.name = el.name.replace(/^([^.]*)\.[^.]*/, `$1.${i}`)
      const out = row.querySelector(":scope > .an-rows-out")
      out.value = `${name}.${i}`
      out.disabled = rows.length <= Number(box.dataset.anLeast)
    })
    box.querySelector(":scope > .an-rows-more").disabled = rows.length >= Number(box.dataset.anMost)
  }
  const addRow = (box) => {
    const from = box.querySelector(":scope > .an-rows-one[hidden]"), row = from.cloneNode(true)
    row.hidden = row.disabled = false
    from.before(row)
    count(box)
    ready()
    return row
  }
  document.addEventListener("click", (event) => {
    const button = event.target.closest?.(".an-rows-more, .an-rows-out"), box = button?.closest("[data-an-list]")
    if (!box) return
    event.preventDefault()
    if (button.matches(".an-rows-more")) addRow(box).querySelector("input:not(.an-picked), select, textarea")?.focus()
    else {
      const rows = rowsOf(box), at = rows.indexOf(button.closest(".an-rows-one"))
      rows[at].remove()
      count(box)
      ;(rowsOf(box)[Math.max(0, at - 1)]?.querySelector("input, select, textarea") ?? box.querySelector(":scope > .an-rows-more"))?.focus()
    }
    tell(box, "input", "change")
  })

  // ----- showWhen("kind", is: "company") -----
  const now = (form, name) => {
    const all = [...form.querySelectorAll(`[name="${CSS.escape(name)}"]`)].filter((el) => !el.matches(":disabled"))
    return all.flatMap((el) => el.type === "checkbox" || el.type === "radio" ? (el.checked ? [el.value] : []) : el.multiple ? [...el.selectedOptions].map((o) => o.value) : [el.value]).filter((v) => v !== "")
  }
  const shows = (form) => {
    for (const part of form.querySelectorAll("[data-an-when]")) {
      const row = part.closest(".an-rows-one"), name = part.dataset.anWhen
      const near = row?.querySelector("[name^='" + row.closest("[data-an-list]").dataset.anList + ".']")?.name.split(".").slice(0, 2).join(".")
      const full = near && form.querySelector(`[name="${CSS.escape(`${near}.${name}`)}"]`) ? `${near}.${name}` : name
      const values = now(form, full), is = part.dataset.anIs?.split("\n"), on = is ? values.some((v) => is.includes(v)) : values.length > 0
      part.classList.toggle("an-on", on)
      if (part.disabled === on) part.disabled = !on
    }
  }

  // ----- step("Your name") -----
  const stepsOf = (form) => [...form.querySelectorAll(":scope > .an-step")]
  const places = new WeakMap() // the form: which step is shown, and how to show another one
  const prepareSteps = (form) => {
    const all = stepsOf(form)
    if (all.length < 2 || places.has(form)) return
    const top = make2("p", "an-step-now"), nav = make2("div", "an-step-nav")
    const back = make2("button", "an-button an-plain", { type: "button", textContent: say2("Back") }), next = make2("button", "an-button an-main", { type: "button", textContent: say2("Next") })
    let at = 0
    top.setAttribute("role", "status")
    nav.append(back, next)
    all[0].before(top)
    all.at(-1).after(nav)
    const go = (to, focus = true) => {
      at = Math.max(0, Math.min(to, all.length - 1))
      all.forEach((step, i) => { step.hidden = i !== at })
      top.textContent = `${at + 1} / ${all.length}`
      back.hidden = at === 0
      next.hidden = at === all.length - 1
      for (const el of form.querySelectorAll(":scope > button[type=submit]")) el.hidden = at !== all.length - 1
      if (focus) { const head = all[at].querySelector("h2"); head.tabIndex = -1; head.focus() }
    }
    const right = () => {
      let first = null
      for (const el of all[at].querySelectorAll("input, select, textarea")) {
        if (!el.willValidate) continue
        const text = wrong(el)
        say(el, text)
        if (text) first ??= el
      }
      first?.focus()
      return !first
    }
    const forward = () => { if (right()) go(at + 1) }
    back.addEventListener("click", () => go(at - 1))
    next.addEventListener("click", forward)
    form.addEventListener("keydown", (event) => {
      if (event.key !== "Enter" || event.defaultPrevented || at === all.length - 1 || !event.target.matches("input")) return
      event.preventDefault() // it would send the form
      forward()
    })
    form.addEventListener("reset", () => go(0, false))
    places.set(form, (el) => { const i = all.findIndex((step) => step.contains(el)); if (i >= 0 && i !== at) go(i, false) })
    const bad = all.findIndex((step) => step.querySelector(".an-mistake"))
    go(bad < 0 ? 0 : bad, false)
  }
  reveal = (el) => places.get(el.form)?.(el)

  // ----- draft: true, and askToLeave: true -----
  const changed = new WeakSet()
  const secret = (el) => el.dataset.anAs === "signature" || /pass|secret|token|cvc|card|otp|(^|[._])(pin|code)$/i.test(el.name) || /^(password|file|hidden|submit|button)$/.test(el.type) || /^(cc-|one-time|current-|new-)/.test(el.autocomplete)
  const keyOf = (form) => `asaan-draft:${location.pathname}:${form.getAttribute("action")}`
  const kept = (form) => [...form.elements].filter((el) => el.name && !el.name.startsWith("-") && !secret(el) && !spare(el))
  const keep = (form) => {
    const all = kept(form).map((el) => [el.name, el.type === "checkbox" || el.type === "radio" ? (el.checked ? [el.value] : null) : el.multiple ? [...el.selectedOptions].map((o) => [o.value, o.textContent]) : el.matches("select") ? [el.value, el.selectedOptions[0]?.textContent ?? ""] : el.anPhone?.() ?? el.value])
    const rows = [...form.querySelectorAll("[data-an-list]")].map((box) => [box.dataset.anList, rowsOf(box).length])
    try { localStorage.setItem(keyOf(form), JSON.stringify({ at: Date.now(), all, rows })) } catch { /* full, or not allowed */ }
  }
  const forget = (form) => { changed.delete(form); try { localStorage.removeItem(keyOf(form)) } catch { /* not allowed */ } }
  sent = forget
  const bring = (form) => {
    let draft = null
    try { draft = JSON.parse(localStorage.getItem(keyOf(form))) } catch { /* below */ }
    if (!draft || form.querySelector(".an-mistake") || form.querySelector(":scope > .an-done")) return
    if (Date.now() - draft.at > 7 * 86400000) return forget(form)
    for (const [name, many] of draft.rows) {
      const box = [...form.querySelectorAll("[data-an-list]")].find((b) => b.dataset.anList === name)
      while (box && rowsOf(box).length < Math.min(many, Number(box.dataset.anMost))) addRow(box)
    }
    const left = [...draft.all]
    for (const el of kept(form)) {
      const i = left.findIndex(([name]) => name === el.name)
      if (i < 0) continue
      const [[, value]] = left.splice(i, 1)
      const option = ([v, text]) => [...el.options].find((o) => o.value === v) ?? (v ? el.appendChild(new Option(text, v)) : null)
      if (el.type === "checkbox" || el.type === "radio") el.checked = !!value
      else if (el.multiple) { for (const o of el.options) o.selected = false; for (const one of value ?? []) { const o = option(one); if (o) o.selected = true } }
      else if (el.matches("select")) option(value), el.value = value[0]
      else el.value = value
      tell(el, "input", "change")
    }
    changed.add(form)
    const note = make2("p", "an-draft"), again = make2("button", "an-button an-plain", { type: "button", textContent: say2("Start again") })
    note.setAttribute("role", "status")
    note.append(`${say2("Your draft is back")} `, again)
    again.addEventListener("click", () => { note.remove(); form.reset(); forget(form); shows(form) })
    form.prepend(note)
  }
  let later = 0
  const wrote = (event) => {
    const form = event.target.form ?? event.target.closest?.("form")
    if (!form?.matches(".an-form")) return
    shows(form)
    if (!event.isTrusted && event.type !== "change") return
    changed.add(form)
    if ("anDraft" in form.dataset) clearTimeout(later), later = setTimeout(() => changed.has(form) && keep(form), 400)
  }
  addEventListener("beforeunload", (event) => { for (const form of forms()) if ("anAskLeave" in form.dataset && changed.has(form) && !sending.has(form)) event.preventDefault() })

  // ----- plate: string check goodPlate. The server says while the visitor writes what is wrong -----
  const asked = new WeakMap()
  const ask = async (el) => {
    const value = el.type === "number" ? Number(el.value) : el.value, turn = {}
    if (el.value === "" || !el.validity.valid && !el.validity.customError) return
    asked.set(el, turn)
    try {
      const answer = await fetch(new URL(`/_an/call/${el.dataset.anAsk}`, location.origin), { method: "POST", headers: { "content-type": "application/json", "x-an-home": home }, body: JSON.stringify({ [el.name]: value }), credentials: "same-origin" })
      const json = await answer.json()
      if (asked.get(el) !== turn) return // more was written
      const text = typeof json?.ok === "string" ? json.ok : ""
      el.setCustomValidity(text)
      say(el, text)
    } catch { /* the server looks again when the form is sent */ }
  }
  const askLater = (event) => {
    const el = event.target
    if (!el.dataset?.anAsk) return
    asked.delete(el)
    el.setCustomValidity("")
    clearTimeout(el.anTimer)
    el.anTimer = setTimeout(() => ask(el), event.type === "change" ? 0 : 600)
  }

  // ----- Fields that write themselves right -----
  const plainNumber = (s) => s.replace(/[\s,]/g, "")
  const money = (el) => {
    const s = plainNumber(el.value), found = /^(-?)(\d+)(\.\d*)?$/.exec(s)
    if (found) el.value = found[1] + found[2].replace(/\B(?=(\d{3})+$)/g, ",") + (found[3] ?? "")
  }
  // like "AAA-0000": the signs between come by themselves.
  const fit = (el, event) => {
    if (event.inputType?.startsWith("delete") || el.selectionStart !== el.value.length) return
    const all = [...el.value.replace(/[^\p{L}\d]/gu, "")]
    let out = ""
    for (const sign of el.dataset.anLike) {
      if (!all.length && (sign === "A" || sign === "0")) break
      if (sign === "A" || sign === "0") out += all.shift()
      else { out += sign; if (all[0] === sign) all.shift() }
    }
    if (all.length) return // too much: the message says it
    if (out !== el.value) el.value = out
  }
  // The number of each country, and its two letters.
  const codes = "PK92 IN91 US1 GB44 AE971 SA966 AF93 AL355 AR54 AT43 AU61 AZ994 BA387 BD880 BE32 BG359 BH973 BR55 CA1 CH41 CL56 CM237 CN86 CO57 CY357 CZ420 DE49 DK45 DZ213 EE372 EG20 ES34 ET251 FI358 FR33 GE995 GH233 GR30 HK852 HR385 HU36 ID62 IE353 IL972 IQ964 IR98 IS354 IT39 JM1 JO962 JP81 KE254 KH855 KR82 KW965 KZ7 LB961 LK94 LT370 LU352 LV371 LY218 MA212 MK389 MM95 MT356 MV960 MX52 MY60 NG234 NL31 NO47 NP977 NZ64 OM968 PE51 PH63 PL48 PS970 PT351 QA974 RO40 RS381 RU7 SD249 SE46 SG65 SI386 SK421 SN221 SO252 SY963 TH66 TN216 TR90 TW886 TZ255 UA380 UG256 UY598 UZ998 VE58 VN84 YE967 ZA27 ZM260 ZW263".split(" ").map((c) => [c.slice(0, 2), c.slice(2)])
  const phone = (el) => {
    const place = el.closest(".an-with")?.querySelector(".an-side")
    if (!place) return
    const list = make2("select", "an-phone"), names = Intl.DisplayNames ? new Intl.DisplayNames([root.lang || "en"], { type: "region" }) : null
    const named = codes.map(([c, n]) => [c, n, names?.of(c) ?? c]).sort((a, b) => a[2].localeCompare(b[2]))
    list.setAttribute("aria-label", say2("Country"))
    for (const [c, n, name] of named) list.append(new Option(`${name} +${n}`, c))
    const guess = el.dataset.anCountry ?? /-([A-Z]{2})$/.exec(navigator.language)?.[1]
    const digits = el.value.startsWith("+") ? el.value.replace(/\D/g, "") : ""
    const known = digits && [...codes].sort((a, b) => b[1].length - a[1].length).find(([, n]) => digits.startsWith(n))
    list.value = known ? known[0] : codes.some(([c]) => c === guess) ? guess : "PK"
    if (known) el.value = digits.slice(known[1].length)
    const shown = make2("span", "", { textContent: "" }), show = () => { shown.textContent = `+${codes.find(([c]) => c === list.value)[1]}` }
    list.addEventListener("change", show)
    show()
    place.replaceChildren(shown, list)
    el.anPhone = () => {
      const s = el.value.trim()
      return !s || s.startsWith("+") || s.startsWith("00") ? s : `${shown.textContent}${s.replace(/\D/g, "").replace(/^0/, "")}`
    }
  }
  const stars = (el) => {
    const most = Math.min(Number(el.max) || 5, 20), all = make2("span", "an-stars")
    const show = () => all.childNodes.forEach((b, i) => { b.classList.toggle("an-on", i < Number(el.value)); b.setAttribute("aria-checked", String(i + 1 === Number(el.value))); b.tabIndex = i + 1 === (Number(el.value) || 1) ? 0 : -1 })
    all.setAttribute("role", "radiogroup")
    all.setAttribute("aria-label", el.closest(".an-field")?.querySelector(".an-label")?.textContent ?? "")
    const take = (n) => { el.value = String(Math.max(1, Math.min(n, most))); show(); all.childNodes[Number(el.value) - 1].focus(); tell(el, "input", "change") }
    for (let i = 1; i <= most; i++) {
      const b = make2("button", "", { type: "button", textContent: "★", disabled: el.disabled })
      b.setAttribute("role", "radio")
      b.setAttribute("aria-label", `${i} / ${most}`)
      b.addEventListener("click", (event) => { event.preventDefault(); take(i) })
      b.addEventListener("keydown", (event) => {
        const way = { ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1 }[event.key]
        if (way) event.preventDefault(), take(Number(el.value) + way)
      })
      all.append(b)
    }
    el.classList.add("an-picked")
    el.tabIndex = -1
    el.after(all)
    el.addEventListener("focus", () => all.querySelector("[tabindex='0']").focus())
    el.addEventListener("input", show)
    el.form?.addEventListener("reset", () => setTimeout(show))
    show()
  }
  // The person draws, and the field gets the picture as a text. Without JavaScript the name is written in the field.
  const signature = (el) => {
    const all = make2("span", "an-sign"), paper = make2("canvas", "", { width: 900, height: 300, tabIndex: el.disabled ? -1 : 0 }), draw = paper.getContext("2d")
    const label = el.closest(".an-field")?.querySelector(".an-label")?.textContent ?? ""
    const line = make2("span", "an-sign-tools"), clear = make2("button", "", { type: "button", textContent: word("Clear") }), write = make2("button", "", { type: "button", textContent: say2("Write the name") })
    const name = make2("input", "an-input", { type: "text", hidden: true, maxLength: 60, placeholder: say2("Your name"), autocomplete: "name" })
    let last = null
    const empty = () => { draw.fillStyle = "#fff"; draw.fillRect(0, 0, paper.width, paper.height); draw.fillStyle = draw.strokeStyle = "#14213d"; draw.lineWidth = 5; draw.lineCap = draw.lineJoin = "round" }
    const keep = (text) => { el.value = text; tell(el, "input", "change") }
    const back = () => { // the value that the server sent back, or an empty field
      empty()
      if (!el.value.startsWith("data:image/png;base64,")) return
      const old = new Image()
      old.onload = () => draw.drawImage(old, 0, 0, paper.width, paper.height)
      old.src = el.value
    }
    const at = (event) => { const r = paper.getBoundingClientRect(); return [(event.clientX - r.left) * paper.width / r.width, (event.clientY - r.top) * paper.height / r.height] }
    const go = (event) => {
      draw.beginPath()
      draw.moveTo(...last)
      for (const one of event.getCoalescedEvents?.() ?? []) draw.lineTo(...at(one))
      draw.lineTo(...(last = at(event)))
      draw.stroke()
    }
    paper.setAttribute("role", "img")
    paper.setAttribute("aria-label", label)
    paper.addEventListener("pointerdown", (event) => {
      if (el.disabled || event.button || last) return
      event.preventDefault()
      paper.setPointerCapture(event.pointerId)
      last = at(event)
      go(event) // a dot
    })
    paper.addEventListener("pointermove", (event) => { if (last && event.isPrimary) go(event) })
    for (const end of ["pointerup", "pointercancel"]) paper.addEventListener(end, () => { if (last) last = null, keep(paper.toDataURL("image/png")) })
    clear.addEventListener("click", (event) => { event.preventDefault(); name.value = ""; empty(); keep("") })
    write.addEventListener("click", (event) => { event.preventDefault(); name.hidden = !name.hidden; if (!name.hidden) name.focus() })
    name.addEventListener("keydown", (event) => { if (event.key === "Enter") event.preventDefault() })
    for (const type of ["input", "change"]) name.addEventListener(type, (event) => {
      event.stopPropagation()
      empty()
      const text = name.value.trim()
      let size = 120
      do draw.font = `italic ${size}px cursive`; while (draw.measureText(text).width > 840 && (size -= 6) > 12)
      draw.textAlign = "center"
      draw.textBaseline = "middle"
      draw.fillText(text, 450, 150)
      keep(text ? paper.toDataURL("image/png") : "")
    })
    clear.disabled = write.disabled = el.disabled
    line.append(clear, write)
    all.append(paper, line, name)
    all.addEventListener("click", (event) => { if (event.target === paper) event.preventDefault() }) // it stands in a label
    el.classList.add("an-picked")
    el.tabIndex = -1
    el.after(all)
    el.addEventListener("focus", () => paper.focus())
    el.form?.addEventListener("reset", () => setTimeout(() => { name.value = ""; back() }))
    back()
  }
  const steps = (el) => {
    const sides = el.closest(".an-with")?.querySelectorAll(".an-side") ?? []
    sides.forEach((side, i) => {
      side.classList.add("an-steps")
      side.setAttribute("aria-hidden", "true") // the arrow keys do the same
      side.addEventListener("click", (event) => { event.preventDefault(); if (el.value === "") el.value = el.min || "0"; else if (i) el.stepUp(); else el.stepDown(); tell(el, "input", "change") })
    })
  }

  // ----- Files: a small picture, how far it is, and stop -----
  const size = (n) => n < 1024 ? `${n} B` : n < 1048576 ? `${Math.round(n / 1024)} KB` : `${(n / 1048576).toFixed(1)} MB`
  const files = async (el) => {
    const at = place(el)
    at?.querySelector(":scope > .an-files")?.remove()
    if (!at || !el.files.length) return
    const all = make2("span", "an-files"), chosen = [...el.files].slice(0, 20)
    at.append(all)
    for (const file of chosen) {
      const one = make2("span", "an-file"), text = make2("small", "", { textContent: `${file.name}, ${size(file.size)}` })
      one.append(text)
      all.append(one)
      if (!/^image\/(png|jpeg|gif|webp|avif|bmp)$/.test(file.type) || file.size > 30 << 20) continue
      try { // a small copy, because the page allows only pictures from the website and data:
        const picture = await createImageBitmap(file, { resizeWidth: 160, resizeQuality: "low" }), canvas = document.createElement("canvas")
        canvas.width = picture.width
        canvas.height = picture.height
        canvas.getContext("2d").drawImage(picture, 0, 0)
        one.prepend(make2("img", "", { src: canvas.toDataURL("image/jpeg", .7), alt: "" }))
        picture.close()
      } catch { /* not a picture */ }
    }
  }
  post = (form, url, how) => {
    if (![...form.querySelectorAll("input[type=file]")].some((el) => el.files.length)) return null
    return new Promise((done, fail) => {
      const x = new XMLHttpRequest(), box = make2("p", "an-sending"), bar = make2("progress", "", { max: 100, value: 0 }), stop = make2("button", "an-button an-plain", { type: "button", textContent: say2("Stop") })
      const end = (then) => () => { box.remove(); then() }
      stop.addEventListener("click", () => x.abort())
      box.append(bar, stop)
      form.append(box)
      x.open("POST", url)
      for (const [name, value] of Object.entries(how.headers)) x.setRequestHeader(name, value)
      x.upload.addEventListener("progress", (event) => { if (event.lengthComputable) bar.value = 100 * event.loaded / event.total })
      x.upload.addEventListener("load", () => { bar.removeAttribute("value"); stop.hidden = true }) // now the server works
      x.addEventListener("load", end(() => done({ text: async () => x.responseText })))
      x.addEventListener("error", end(fail))
      x.addEventListener("abort", end(() => done({ text: async () => JSON.stringify({ error: say2("This was stopped") }) })))
      x.send(how.body)
    })
  }

  document.addEventListener("input", (event) => {
    const el = event.target
    if (el.dataset?.anLike) fit(el, event)
    if (el.dataset?.anAs === "code") el.value = el.value.replace(/\D/g, "")
    if (el.dataset?.anAs === "money" && /[^\d\s,.-]/.test(el.value)) el.value = el.value.replace(/[^\d\s,.-]/g, "")
    askLater(event)
    wrote(event)
  }, true)
  document.addEventListener("change", (event) => {
    if (event.target.type === "file") files(event.target)
    askLater(event)
    wrote(event)
  }, true)
  document.addEventListener("focusin", (event) => { if (event.target.dataset?.anAs === "money") event.target.value = plainNumber(event.target.value) })
  document.addEventListener("focusout", (event) => { if (event.target.dataset?.anAs === "money") money(event.target) })
  document.addEventListener("formdata", (event) => {
    for (const el of event.target.querySelectorAll("[data-an-as]")) {
      if (!el.name || el.matches(":disabled")) continue
      if (el.dataset.anAs === "money") event.formData.set(el.name, plainNumber(el.value))
      if (el.anPhone) event.formData.set(el.name, el.anPhone())
    }
  })
  document.addEventListener("reset", (event) => {
    const form = event.target
    changed.delete(form)
    setTimeout(() => { shows(form); form.querySelectorAll(".an-files").forEach((el) => el.remove()) })
  })

  // form.isValid, form.isSending, form.isChanged and form.mistakes
  const tellPage = (form) => {
    const bad = [...form.elements].filter((el) => el.willValidate && !el.validity.valid).length
    document.dispatchEvent(new CustomEvent("an-form", { detail: { isValid: !bad, isSending: sending.has(form), isChanged: changed.has(form), mistakes: form.querySelectorAll(".an-mistake").length } }))
  }
  const tellLater = (event) => { const form = event.target.form ?? event.target.closest?.("form"); if (form?.matches?.(".an-form")) setTimeout(() => tellPage(form)) }
  for (const name of ["input", "change", "reset", "submit", "invalid", "an-sent"]) document.addEventListener(name, tellLater, true)

  const done = new WeakSet()
  let told = false
  const ready = () => {
    for (const el of document.querySelectorAll("[data-an-as]")) {
      if (done.has(el) || spare(el)) continue
      done.add(el)
      ;({ stars, steps, phone, money, signature })[el.dataset.anAs]?.(el)
    }
    for (const el of document.querySelectorAll("[data-an-need]")) if (!spare(el)) el.required = true
    for (const form of forms()) {
      if (!form.anReady) {
        form.anReady = true
        form.querySelectorAll("[data-an-list]").forEach(count)
        if ("anDraft" in form.dataset) bring(form)
      }
      shows(form)
      prepareSteps(form)
    }
    const only = forms()[0]
    if (only && !told) told = true, setTimeout(() => tellPage(only))
  }
  const begin = () => { ready(); new MutationObserver(ready).observe(document.body, { childList: true, subtree: true }) }
  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", begin); else begin()
