// ai.work(): looks every 4 seconds for changes, while somebody can see the page
(() => {
  const all = () => [...document.querySelectorAll(".an-work")]
  const look = async () => {
    const old = all()
    if (document.hidden || !old.length) return
    try {
      const r = await fetch(location.href, { headers: { Accept: "text/html" } })
      if (!r.ok || r.redirected) return
      const fresh = [...new DOMParser().parseFromString(await r.text(), "text/html").querySelectorAll(".an-work")]
      old.forEach((box, i) => { if (fresh[i] && fresh[i].innerHTML !== box.innerHTML) box.innerHTML = fresh[i].innerHTML })
    } catch { }
  }
  setInterval(look, 4000)
  document.addEventListener("visibilitychange", look)
  document.addEventListener("submit", (e) => { if (e.target.closest(".an-work")) for (const b of document.querySelectorAll(".an-work button")) setTimeout(() => b.disabled = true) })
})()
