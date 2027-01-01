// ai.chat(): sends what the person writes, and shows the answer while it comes. Texts of the AI are only text here,
// never HTML. The number of the talk stays in this tab, and the talk itself is on the server.
(() => {
  const start = (box) => {
    const path = "/ai/" + box.dataset.chat, key = "asaan-talk-" + box.dataset.chat
    const list = box.querySelector(".an-chat-list"), form = box.querySelector("form"), field = form.elements.say, button = form.querySelector("button:not([type])")
    const hello = list.innerHTML
    const voice = typeof anVoice === "function" ? anVoice(box, () => form.requestSubmit(), (text) => add("problem", text)) : undefined
    let busy = false, words = null, asked = null, waiting = null
    const kept = () => { try { return sessionStorage.getItem(key) ?? "" } catch { return box.talk ?? "" } }
    const keep = (id) => { box.talk = id; try { id ? sessionStorage.setItem(key, id) : sessionStorage.removeItem(key) } catch { } }
    const add = (kind, text) => {
      const near = list.scrollHeight - list.scrollTop - list.clientHeight < 80
      const p = document.createElement(kind === "show" ? "div" : "p")
      p.className = "an-chat-" + kind
      if (kind === "show") p.innerHTML = text; else p.textContent = text // `show` is made by the server from a view, like a page
      list.insertBefore(p, waiting)
      if (near || kind === "me") list.scrollTop = list.scrollHeight
      return p
    }
    const wait = (on) => {
      waiting?.remove()
      waiting = null
      if (on) waiting = add("wait", ""), waiting.setAttribute("aria-label", "...")
    }
    const question = (text, buttons, more, always) => {
      asked = add("ask", text)
      if (more) { // every step of a plan for files
        const all = document.createElement("details"), name = document.createElement("summary"), steps = document.createElement("div")
        name.textContent = box.dataset.steps
        steps.textContent = more
        all.append(name, steps)
        asked.append(all)
      }
      const row = document.createElement("span")
      row.className = text ? "an-chat-buttons" : "an-chat-buttons an-chat-only"
      for (const [name, run] of buttons) {
        const b = document.createElement("button")
        b.type = "button"
        b.textContent = name
        b.onclick = () => { if (!busy || always) run() }
        row.append(b)
      }
      asked.append(row)
      list.scrollTop = list.scrollHeight
      row.firstChild.focus({ preventScroll: true })
    }
    const event = (e) => {
      voice?.event(e)
      if (!("say" in e)) words = null
      if (busy && asked) asked.remove(), asked = null // the button to stop
      if ("talk" in e) return keep(e.talk)
      if ("gone" in e) return keep("")
      wait(!("done" in e || "ask" in e || "login" in e || "problem" in e) && busy)
      if ("say" in e) {
        if (words) words.textContent += e.say
        else words = add("ai", e.say)
        list.scrollTop = list.scrollHeight
      } else if ("first" in e) add("ai", e.first)
      else if ("me" in e) add("me", e.me)
      else if ("show" in e) add("show", e.show)
      else if ("did" in e) add("did", e.did)
      else if ("problem" in e) add("problem", e.problem)
      else if ("ask" in e) question(e.ask, [[box.dataset.yes, () => ask({ act: "yes:" + e.id })], [box.dataset.no, () => ask({ act: "no:" + e.id })]], e.more)
      else if ("stop" in e) question("", [[box.dataset.stop, () => {
        asked?.remove()
        asked = null
        fetch(path, { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ say: "", act: "stop", talk: kept() }) }).catch(() => { })
      }]], "", true)
      else if ("login" in e) question("", [[box.dataset.sign, async () => {
        await ask({ act: "login:" + location.pathname + location.search })
        location.href = "/login"
      }]])
    }
    const ask = async (what) => {
      if (busy) return
      busy = button.disabled = true
      asked?.remove()
      asked = words = null
      const live = !!what.say || /^(yes|no):/.test(what.act)
      voice?.begin(live)
      if (live) wait(true)
      try {
        const answer = await fetch(path, { method: "POST", headers: { "Content-Type": "application/json", Accept: "application/x-ndjson" }, body: JSON.stringify({ say: "", act: "", talk: kept(), ...what }) })
        if (!answer.ok) event({ problem: (await answer.json().catch(() => ({}))).error ?? answer.statusText })
        else if (answer.body) {
          const reader = answer.body.pipeThrough(new TextDecoderStream()).getReader()
          let rest = ""
          for (; ;) {
            const { value, done } = await reader.read()
            if (done) break
            const lines = (rest + value).split("\n")
            rest = lines.pop()
            for (const line of lines) if (line) event(JSON.parse(line))
          }
        }
      } catch { event({ problem: "The connection broke. Please try again." }) }
      wait(false)
      busy = button.disabled = false
    }
    form.addEventListener("submit", (e) => {
      e.preventDefault()
      const say = field.value.trim()
      if (!say || busy) return
      add("me", say)
      field.value = ""
      grow()
      ask({ say })
    })
    const grow = () => { field.style.height = "auto"; field.style.height = Math.min(field.scrollHeight + 2, 160) + "px" }
    field.addEventListener("input", grow)
    field.addEventListener("keydown", (e) => { if (e.key === "Enter" && !e.shiftKey && !e.isComposing) e.preventDefault(), form.requestSubmit() })
    box.querySelector(".an-chat-new:not([aria-pressed])").addEventListener("click", async () => {
      if (busy) return
      if (kept()) await ask({ act: "new" })
      keep("")
      list.innerHTML = hello
      field.focus()
    })
    // ai.config(first: news): the app may say something without a question. Only when the person has switched it on, and not at night
    const may = box.querySelector(".an-chat-first"), choice = key + "-first"
    if (may) {
      let on = false
      try { on = localStorage.getItem(choice) === "1" } catch { }
      const show = () => may.setAttribute("aria-pressed", on)
      const first = async () => {
        const hour = new Date().getHours()
        if (!on || busy || asked || document.hidden || !box.isConnected || hour < 8 || hour >= 21) return
        try {
          const answer = await fetch(path, { method: "POST", headers: { "Content-Type": "application/json", Accept: "application/x-ndjson" }, body: JSON.stringify({ say: "", act: "first", talk: kept() }) })
          if (answer.ok) for (const line of (await answer.text()).split("\n")) if (line) {
            const e = JSON.parse(line)
            if (on && "first" in e) add("ai", e.first), voice?.first(e.first)
            else if ("talk" in e) keep(e.talk)
          }
        } catch { }
      }
      may.addEventListener("click", () => {
        on = !on
        try { localStorage.setItem(choice, on ? "1" : "0") } catch { }
        show()
        first()
      })
      show()
      setTimeout(first, 5000)
      setInterval(first, 600000)
    }
    if (kept()) ask({ act: "open" })
  }
  const all = () => document.querySelectorAll(".an-chat").forEach((box) => { if (!box.ready) box.ready = true, start(box) })
  document.addEventListener("an-show", all) // another page of app.spa()
  all()
})()
