// A small "library", as somebody could have written it: it draws words into an element, and tells what was clicked.
const boards = new Map()
export function makeBoard(element, words, onPick) {
  element.replaceChildren(...words.map((word) => {
    const b = document.createElement("button")
    b.className = "word"
    b.textContent = word
    b.onclick = () => onPick(word, element.children.length)
    return b
  }))
  boards.set(element, words)
}
export async function longest(words) { return words.reduce((a, b) => (b.length > a.length ? b : a), "") }
const count = (element) => boards.get(element).length
export const wrong = () => "five"
export { count as countWords }
