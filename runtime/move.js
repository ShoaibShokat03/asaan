// Movement in live screens, for parts with `animate`: they also move when they go, and when a list changes its order.
// Added after browser.js when a program uses `animate`.
const still = matchMedia("(prefers-reduced-motion: reduce)")
const canGo = /^an-(fade|up|down|start|end|grow)$/
const movement = (el) => { const css = getComputedStyle(el); return canGo.test(css.animationName) && (css.animationTimeline ?? "auto") === "auto" ? css : null }

// Plays the movement backwards. The part is out of the way at once, so what comes after it takes its place.
function leave(el) {
  const place = { position: "absolute", margin: "0", left: `${el.offsetLeft}px`, top: `${el.offsetTop}px`, width: `${el.offsetWidth}px`, height: `${el.offsetHeight}px` }, was = el.style.animation
  el.inert = el.anGoes = true
  for (const one of [el, ...el.querySelectorAll("[id], [name]")]) one.removeAttribute("id"), one.removeAttribute("name") // the next one can have the same
  el.style.animation = "none"
  Object.assign(el.style, place)
  el.getBoundingClientRect() // the browser must see it without its movement, else it does not start again
  el.style.animation = was
  const run = el.getAnimations().find((a) => canGo.test(a.animationName))
  if (!run) return el.remove()
  run.effect.updateTiming({ fill: "both" })
  run.reverse()
  run.finished.catch(() => { }).then(() => el.remove())
}

goAway = (start, end) => {
  for (let node = start.nextSibling, next; node !== end; node = next) {
    next = node.nextSibling
    if (node.nodeType === 1 && !node.anGoes && !still.matches && movement(node)) leave(node); else node.remove()
  }
}

// What is there before a list changes. Gives a function for after it.
watchRows = (rows) => {
  const all = [...rows.values()].slice(0, 200).map((row) => row.start.nextElementSibling).filter((el) => el && !el.anGoes)
  const css = all.length && !still.matches ? movement(all[0]) : null
  if (!css) return () => { }
  const before = all.map((el) => el.getBoundingClientRect()), duration = Number(css.animationDuration.slice(0, -1)) * 1000
  return () => all.forEach((el, i) => {
    if (!el.isConnected || el.anGoes) return
    for (const run of el.getAnimations()) if (canGo.test(run.animationName)) run.finish() // it starts again when the row moves in the page
    const now = el.getBoundingClientRect(), x = before[i].left - now.left, y = before[i].top - now.top
    if (x || y) el.animate([{ translate: `${x}px ${y}px` }, { translate: "0 0" }], { duration, easing: "ease-out" })
  })
}
