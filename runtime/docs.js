// The page of app.start(apiDocs: "/docs"). It reads docs.json, which has only the apis that this visitor may use.
// Texts go into the page as text, never as HTML.
const make = (name, more = {}, ...inside) => {
  const e = document.createElement(name)
  for (const [k, v] of Object.entries(more)) k.startsWith("on") ? (e[k] = v) : v === true ? e.setAttribute(k, "") : v !== undefined && v !== false && e.setAttribute(k, v)
  e.append(...inside)
  return e
}
const kindOf = (s) => {
  if (!s) return "anything"
  if (s.enum) return s.enum.map((one) => `"${one}"`).join(" or ")
  if (s.type === "array") return `list of ${kindOf(s.items)}`
  if (s.format === "binary") return "a file"
  if (s.format === "date-time") return "a time"
  if (s.format === "decimal") return "an exact number, such as 2.50"
  if (s.type === "object" && s.properties) return `{ ${Object.entries(s.properties).map(([name, one]) => `${name}: ${kindOf(one)}`).join(", ")} }`
  const text = { string: "text", integer: "a whole number", number: "a number", boolean: "true or false", object: "an object" }[s.type] ?? "anything"
  const limits = [s.format === "email" && "an email address", s.minLength && `at least ${s.minLength} letters`, s.maxLength && `at most ${s.maxLength} letters`,
    s.minimum !== undefined && `at least ${s.minimum}`, s.maximum !== undefined && `at most ${s.maximum}`].filter(Boolean)
  return limits.length ? `${text}, ${limits.join(", ")}` : text
}
const example = (s) => {
  if (!s) return null
  if (s.enum) return s.enum[0]
  if (s.type === "array") return [example(s.items)]
  if (s.type === "object") return Object.fromEntries(Object.entries(s.properties ?? {}).map(([name, one]) => [name, example(one)]))
  return { string: s.format === "date-time" ? new Date().toISOString() : s.format === "decimal" ? "2.50" : "", integer: s.minimum ?? 0, number: s.minimum ?? 0, boolean: false }[s.type] ?? null
}
const token = document.getElementById("token"), list = document.getElementById("apis"), find = document.getElementById("find")

const showApi = (path, method, api) => {
  const body = api.requestBody?.content, form = body?.["multipart/form-data"], sent = (form ?? body?.["application/json"])?.schema
  const all = [...(api.parameters ?? []).map((p) => ({ name: p.name, where: p.in, needed: p.required, schema: p.schema })),
    ...Object.entries(sent?.properties ?? {}).map(([name, schema]) => ({ name, where: "body", needed: sent.required?.includes(name), schema }))]
  for (const one of all) {
    const s = one.schema, label = `${one.name}, ${kindOf(s)}`
    one.plain = !s || ["string", "integer", "number"].includes(s.type)
    one.box = s?.format === "binary" ? make("input", { type: "file", "aria-label": label })
      : s?.enum || s?.type === "boolean" ? make("select", { "aria-label": label }, ...(one.needed ? [] : [make("option", { value: "" }, "")]), ...(s.enum ?? ["true", "false"]).map((v) => make("option", {}, String(v))))
      : one.plain ? make("input", { "aria-label": label, type: "text", inputmode: s?.type === "integer" ? "numeric" : undefined })
      : make("textarea", { "aria-label": label, rows: 4, spellcheck: "false" })
    if (one.box.tagName === "TEXTAREA" && one.needed) one.box.value = JSON.stringify(example(s), null, 2)
  }
  const answer = make("pre", { hidden: true, tabindex: "0", "aria-label": "Answer" }), state = make("p", { role: "status" })
  const go = make("button", { type: "submit" }, method === "get" ? "Try it" : "Send it")
  const send = async (event) => {
    event.preventDefault()
    let to = path
    const query = new URLSearchParams(), values = {}, files = new FormData()
    try {
      for (const one of all) {
        if (one.box.type === "file") { if (one.box.files[0]) files.append(one.name, one.box.files[0]); continue }
        const text = one.box.value
        if (text === "" && !one.needed) continue
        if (one.where === "path") { to = to.replace(`{${one.name}}`, encodeURIComponent(text)); continue }
        if (one.where === "query") {
          if (one.schema?.type === "array") for (const part of JSON.parse(text)) query.append(one.name, part)
          else query.append(one.name, text)
          continue
        }
        if (form) { files.append(one.name, text); continue }
        values[one.name] = one.schema?.type === "string" ? text : JSON.parse(text)
      }
    } catch { state.textContent = "One of the values is not correct JSON."; return }
    const headers = {}
    if (api.security?.some((s) => s.token) && token.value) headers.Authorization = `Bearer ${token.value.trim()}`
    if (sent && !form) headers["Content-Type"] = "application/json"
    go.disabled = true
    state.textContent = "Waiting..."
    const start = performance.now()
    try {
      const got = await fetch(to + (query.size ? `?${query}` : ""), { method: method.toUpperCase(), headers, body: sent ? form ? files : JSON.stringify(values) : undefined })
      const type = got.headers.get("content-type") ?? "", text = /json|text/.test(type) ? await got.text() : ""
      let shown = text
      try { shown = JSON.stringify(JSON.parse(text), null, 2) } catch { }
      state.textContent = `${got.status} ${got.ok ? "It worked" : "It did not work"}, ${Math.round(performance.now() - start)} ms${got.redirected ? `, and it went to ${new URL(got.url).pathname}` : ""}`
      answer.textContent = shown || (type && !/json|text/.test(type) ? `A file: ${type}` : "The answer is empty")
      answer.hidden = false
    } catch { state.textContent = "The website did not answer." }
    go.disabled = false
  }
  const gives = api.responses?.["200"]?.content?.["application/json"]?.schema
  const who = api.security?.some((s) => s.token) ? "needs a token" : api.security?.length ? api["x-role"] ? `only for ${api["x-role"]}` : "signed-in users" : "everybody"
  return make("details", { "data-words": `${method} ${path} ${all.map((one) => one.name).join(" ")}`.toLowerCase() },
    make("summary", {}, make("b", { class: method }, method.toUpperCase()), make("code", {}, path), make("small", {}, who)),
    make("form", { onsubmit: send },
      ...all.map((one) => make("label", {}, make("span", {}, make("b", {}, one.name), ` ${kindOf(one.schema)}${one.needed ? "" : " (can be left out)"}`), one.box)),
      gives ? make("p", {}, "It gives: ", make("code", {}, kindOf(gives))) : "",
      go, state, answer))
}

const start = async () => {
  const got = await fetch(`${location.pathname.replace(/\/$/, "")}/docs.json`)
  if (!got.ok) throw new Error()
  const docs = await got.json()
  for (const [path, methods] of Object.entries(docs.paths)) for (const [method, api] of Object.entries(methods)) list.append(showApi(path, method, api))
  list.querySelector("[aria-busy]").remove()
  if (!list.children.length) list.append(make("p", {}, "There are no apis that you can use. Some can need you to sign in first."))
  document.getElementById("with-token").hidden = !list.textContent.includes("needs a token")
  find.oninput = () => { for (const one of list.children) one.hidden = one.dataset.words !== undefined && !one.dataset.words.includes(find.value.trim().toLowerCase()) }
}
start().catch(() => { list.textContent = "The documents could not be loaded. Load the page again." })
