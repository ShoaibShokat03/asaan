// A list with inputs, for the tests of focus and order.
import * as an from "./browser.js"

class Item { constructor(id, name) { this.id = id; this.name$ = an.state(name) } get name() { return this.name$.v } set name(x) { this.name$.v = x } }
globalThis.testItem = Item
an.page(1, (p) => {
  const items = an.state([new Item(1, "a"), new Item(2, "b"), new Item(3, "c")])
  globalThis.testStates = { items }
  p.show((at) => {
    at.each(() => items.v, (x) => x.id, (at, x, i) => {
      at.input({ label: () => an.show(i.v), bind: [() => x.v.name, (y) => { x.v.name = y }] })
      at.if(() => x.v.name === "b", (at) => { at.text({ text: "bee" }) })
    })
    at.text({ text: () => items.v.map((x) => x.name).join("") })
  })
})
