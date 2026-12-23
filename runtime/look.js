// The switch between light and dark: darkMode(). The choice is kept in this browser.
(() => {
  const root = document.documentElement, dark = matchMedia("(prefers-color-scheme: dark)")
  let chosen = null
  try { chosen = localStorage.getItem("an-look") } catch { /* it can be switched off */ }
  const show = () => {
    root.dataset.look = chosen === "dark" || chosen === "light" ? chosen : dark.matches ? "dark" : "light"
    for (const el of document.querySelectorAll(".an-dark")) el.setAttribute("aria-pressed", String(root.dataset.look === "dark"))
  }
  show()
  dark.addEventListener("change", show)
  document.addEventListener("DOMContentLoaded", show)
  document.addEventListener("an-show", show)
  document.addEventListener("click", (e) => {
    if (!e.target.closest?.(".an-dark")) return
    chosen = root.dataset.look === "dark" ? "light" : "dark"
    try { localStorage.setItem("an-look", chosen) } catch { /* only for this page then */ }
    show()
  })
})()
