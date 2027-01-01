// ai.config(voice: ...): hold a button to speak, and hear the answer sentence by sentence. The browser listens and speaks. See chat.js
const anVoice = (box, send, problem) => {
  if (!box.dataset.voice) return
  const [language, speed, always, here] = box.dataset.voice.split("|")
  const field = box.querySelector("textarea"), hold = box.querySelector(".an-chat-hold"), aloud = box.querySelector(".an-chat-aloud")
  const Ear = window.SpeechRecognition ?? window.webkitSpeechRecognition, mouth = window.speechSynthesis
  let ear = null, spoken = false, speaks = false, rest = "", since = 0, wanted = false, before = ""
  const mine = language === "auto" ? navigator.language || "en" : language
  const kept = "asaan-aloud-" + box.dataset.chat
  let on = always === "1"
  try { on = (localStorage.getItem(kept) ?? (on ? "1" : "0")) === "1" } catch { }
  // The answer can have another language than the browser: letters of Urdu are not read by an English voice
  const languageOf = (text) => {
    const letters = text.match(/\p{L}/gu)?.length ?? 0, arabic = text.match(/\p{Script=Arabic}/gu)?.length ?? 0
    if (arabic * 2 > letters) return /^(ur|ar|fa|ps|sd)\b/.test(mine) ? mine : /[ٹڈڑںےگچپ]/.test(text) ? "ur-PK" : "ar"
    return /^(ur|ar|fa|ps|sd)\b/.test(mine) ? "en" : mine
  }
  const speak = (text) => {
    text = text.trim()
    if (!text || !mouth) return
    const u = new SpeechSynthesisUtterance(text), voices = mouth.getVoices(), short = (l) => l.toLowerCase().replace("_", "-").split("-")[0]
    u.lang = languageOf(text)
    u.rate = Number(speed) || 1
    const fit = voices.filter((v) => short(v.lang) === short(u.lang) && (here !== "1" || v.localService))
    if (here === "1" && !fit.length) return // no voice on this device: better silent than sent away
    if (fit.length) u.voice = fit.find((v) => v.lang.toLowerCase() === u.lang.toLowerCase()) ?? fit[0]
    mouth.speak(u)
  }
  const quiet = () => { rest = ""; mouth?.cancel() }
  const say = (text, end) => {
    rest += text
    for (let m; (m = /^[\s\S]*?[.!?\u061F\u06D4\u3002](?=\s)|^[^\n]*\n/.exec(rest));) speak(m[0]), rest = rest.slice(m[0].length)
    if (end) speak(rest), rest = ""
  }
  const listening = (yes) => { hold.classList.toggle("an-chat-listens", yes); hold.setAttribute("aria-pressed", yes) }
  const over = () => {
    ear = null
    listening(false)
    if (!wanted) return
    wanted = false
    const said = field.value.trim()
    if (said && said !== before.trim()) spoken = true, send()
  }
  const start = async () => {
    if (ear || hold.disabled) return
    quiet()
    since = Date.now()
    wanted = false
    before = field.value
    const now = ear = new Ear()
    now.lang = mine
    now.interimResults = now.continuous = true
    listening(true)
    if (here === "1") { // nothing may leave this device
      const want = { langs: [mine], processLocally: true }
      let state = "unavailable"
      try { if ("processLocally" in now && Ear.available) state = await Ear.available(want) } catch { }
      if (state === "available") now.processLocally = true
      else {
        if (state === "downloadable") Ear.install(want).catch(() => { })
        if (ear === now) ear = null, listening(false)
        return problem(state === "unavailable" ? "This browser cannot listen without sending your voice away, so please write." : "Your browser loads the language now. Please try again in some minutes, or write.")
      }
      if (ear !== now || wanted) return ear = null, listening(false) // the button was let go in the meantime
    }
    now.onresult = (e) => { field.value = ((before.trim() ? before.trim() + " " : "") + [...e.results].map((r) => r[0].transcript).join(" ").replace(/\s+/g, " ").trim()).slice(0, 4000) }
    now.onerror = (e) => {
      if (e.error === "no-speech" || e.error === "aborted") return
      wanted = false
      problem(e.error === "not-allowed" || e.error === "service-not-allowed" ? "The microphone is not allowed. Allow it for this page in your browser, or write." : "Your browser could not listen. Please try again, or write.")
    }
    now.onend = over
    try { now.start() } catch { over() }
  }
  const stop = () => {
    if (!ear) return
    wanted = true
    try { ear.stop() } catch { over() }
  }
  if (Ear) {
    hold.hidden = false
    // Hold it, or press it once to begin and once more to end
    hold.addEventListener("pointerdown", (e) => { if (e.button) return; e.preventDefault(); hold.focus(); if (ear) stop(); else { hold.setPointerCapture?.(e.pointerId); start() } })
    hold.addEventListener("pointerup", () => { if (ear && Date.now() - since > 400) stop() })
    hold.addEventListener("pointercancel", stop)
    hold.addEventListener("contextmenu", (e) => e.preventDefault())
    hold.addEventListener("keydown", (e) => { if ((e.key === " " || e.key === "Enter") && !e.repeat) e.preventDefault(), ear ? stop() : start() })
    hold.addEventListener("keyup", (e) => { if ((e.key === " " || e.key === "Enter") && ear && Date.now() - since > 400) stop() })
  }
  if (mouth) {
    aloud.hidden = false
    const show = () => aloud.setAttribute("aria-pressed", on)
    aloud.addEventListener("click", () => {
      on = !on
      if (!on) quiet()
      try { localStorage.setItem(kept, on ? "1" : "0") } catch { }
      show()
    })
    show()
  }
  window.addEventListener("pagehide", quiet)
  return {
    begin(live) { quiet(); speaks = live && (on || spoken); spoken = false }, // a new question, or old words that are only shown again
    event(e) {
      if (!speaks) return
      if ("say" in e) say(e.say)
      else if ("done" in e) say("", true)
      else if ("ask" in e) say("", true), say(e.ask, true) // the yes is still a click
      else if ("problem" in e) say("", true), say(e.problem, true)
    },
    first(text) { if (on) speak(text) },
    quiet
  }
}
