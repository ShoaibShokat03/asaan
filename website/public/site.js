// Copy buttons, and the list of pages beside the text. Everything else works without JavaScript.
{
  const side = document.querySelector(".side"), wide = matchMedia("(min-width: 801px)")
  const open = () => { if (side) side.open = wide.matches }
  open()
  wide.addEventListener("change", open)
  const now = side?.querySelector("[aria-current]")
  if (now && wide.matches) side.scrollTop = now.offsetTop - side.clientHeight / 2
  for (const box of document.querySelectorAll(".box.code")) {
    const button = document.createElement("button")
    button.className = "copy"
    button.type = "button"
    button.textContent = "Copy"
    button.onclick = async () => {
      try {
        await navigator.clipboard.writeText(box.querySelector("pre").textContent)
        button.textContent = "Copied"
      } catch { button.textContent = "Not possible" }
      setTimeout(() => button.textContent = "Copy", 1500)
    }
    box.append(button)
  }
}
