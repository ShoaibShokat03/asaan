// Sends broken values to every `server fn` of hostile.an, as a visitor with bad plans would: node hostile.mjs address
// The server must refuse each one, stay alive, and (run.ps1 looks at this when it stops) free all memory.
const at = process.argv[2]
let checks = 0, bad = 0
const check = (ok, what) => { checks++; if (!ok && ++bad <= 10) console.log("FAIL hostile:", String(what).slice(0, 600)) }
const home = /"home":"([^"]+)"/.exec(await (await fetch(at + "/")).text())[1]
const call = async (name, body) => {
  const text = typeof body === "string" ? body : JSON.stringify(body)
  try {
    const r = await fetch(`${at}/_an/call/${name}`, { method: "POST", headers: { "content-type": "application/json", "x-an-home": home }, body: text })
    return { status: r.status, text: await r.text() }
  } catch (e) { return { status: 0, text: `no answer: ${e.cause?.code ?? e}` } }
}
const refused = (r) => r.status === 400 && r.text === '{"fail":{"kind":"badInput","message":"The server did not accept this"}}'
const refuse = async (name, body, what) => { const r = await call(name, body); check(refused(r), `${name} ${what ?? JSON.stringify(body)}: ${r.status} ${r.text}`) }
const accept = async (name, body, want, what) => { const r = await call(name, body); check(r.status === 200 && r.text === JSON.stringify({ ok: want }), `${name} ${what ?? JSON.stringify(body)}: ${r.status} ${r.text}`) }

const tree = (name = "a", children = [], extra = []) => ({ name, children, extra })
const card = { card: { number: "42", sizes: ["small"] } }
const good = {
  one: { tree: tree("a", [tree("b")], [["x", tree("c")]]) }, list: { items: [tree(), tree("b", [tree()])] }, texts: { items: ["a", null] }, names: { items: [["a", null], ["b", "x"]] },
  sizes: { items: [["small", ["cash", card]], ["large", []]] }, numbers: { items: [[1, "1.5"], [2, null]] }, way: { value: card },
  maybe: { tree: tree(), way: "cash", items: [1], map: [[true, 1.5]] }, simple: { yes: true, whole: 1, number: 1.5, price: "2.5", words: "x" },
}
const answers = { one: "a 1 7", list: 2, texts: 2, names: 2, sizes: 2, numbers: 2, way: 'card("42", [small])', maybe: "false false false false", simple: "true 1 1.5 2.5 x" }
for (const name in good) await accept(name, good[name], answers[name])
await accept("maybe", {}, "true true true true")
await accept("maybe", { tree: null, way: null, items: null, map: null }, "true true true true")

// Every value inside every good input, replaced by a wrong one or left out.
const wrong = [null, true, 5, -1.5, 1e300, "", "x", "small", [], [[]], [null], [[1]], [[1, 2, 3]], [["a", "b"]], {}, { a: 1 }, { cash: {} }, { card: null }, { card: {} }, { card: { number: 1, sizes: [1] } }, { card: {}, cash: {} }]
const places = (v, path = []) => [path, ...(v && typeof v === "object" ? Object.keys(v).flatMap((k) => places(v[k], [...path, k])) : [])]
const change = (v, path, f) => {
  const copy = structuredClone(v), last = path.at(-1), inside = path.slice(0, -1).reduce((o, k) => o[k], copy)
  f(inside, last)
  return copy
}
let number = 0
const alive = async (name, body) => { // some of these are right by chance
  const r = await call(name, body)
  number++
  check(refused(r) || (r.status === 200 && r.text.startsWith('{"ok":')), `${name} ${JSON.stringify(body)}: ${r.status} ${r.text}`)
  return r
}
for (const name in good) {
  for (const path of places(good[name])) {
    if (!path.length) continue
    for (const w of wrong) await alive(name, change(good[name], path, (o, k) => { o[k] = w }))
    await alive(name, change(good[name], path, (o, k) => { if (Array.isArray(o)) o.splice(k, 1); else delete o[k] }))
  }
  for (const w of wrong) await alive(name, w)
  const text = JSON.stringify(good[name])
  for (let i = 0; i < text.length; i++) await refuse(name, text.slice(0, i), `cut off at ${i}`)
}
check(number > 1000, `${number} changed inputs`)

// The kinds that stopped the server: a wrong list, map, object or choice as the input itself.
for (const [name, input] of [["one", "tree"], ["list", "items"], ["texts", "items"], ["names", "items"], ["sizes", "items"], ["numbers", "items"], ["way", "value"]])
  for (const w of [true, 5, 1.5, "x", "", null, { a: 1 }, [5]]) await refuse(name, { [input]: w })
await refuse("one", {}, "nothing")
await refuse("one", { tree: { name: "a", children: [] } }, "a missing field")
await refuse("numbers", { items: [["x", "1"]] })
await refuse("sizes", { items: [["huge", []]] })
await accept("one", { tree: { ...tree(), owner: "me", more: [1, { a: [] }], count: 3 }, other: tree() }, "a 0 3", "extra fields")

// Deep, long and strange
const deep = (n) => { let t = tree(); while (n--) t = tree("d", [t]); return t }
await accept("one", { tree: deep(40) }, "d 1 7", "40 levels")
await refuse("one", { tree: deep(200) }, "200 levels")
await refuse("one", '{"tree":' + "[".repeat(200000), "200000 open lists")
await refuse("one", '{"tree":' + '{"children":['.repeat(100000), "100000 open objects")
await refuse("one", '{"x":' + "[".repeat(5000) + "]".repeat(5000) + "}", "5000 closed lists")
await accept("texts", { items: Array(200000).fill("a") }, 200000, "a long list")
await refuse("texts", { items: [...Array(200000).fill("a"), 1] }, "a long list with a wrong end")
await refuse("list", { items: [...Array(20000).fill(tree("a", [tree()])), { name: 1 }] }, "a long list of objects with a wrong end")
await accept("names", { items: Array.from({ length: 50000 }, (_, i) => ["n" + i % 100, "v"]) }, 100, "the same names again")
{
  const r = await call("texts", `{"items":[${"1,".repeat(1200000)}1]}`)
  check(refused(r) || r.status === 413, `too many values: ${r.status} ${r.text}`)
}
for (const text of ['{"items":["\\ud800"]}', '{"items":["\\u00"]}', '{"items":["a\u0000"]}', '{"items":[1e99999]}', '{"items":["a"]} x', '{"items":["a",]}', "\uFEFF{}", '{"items":[NaN]}']) await refuse("texts", text, text)
for (const whole of [9223372036854775808n, -9223372036854775809n]) await refuse("simple", `{"yes":true,"whole":${whole},"number":1,"price":"1","words":""}`, whole)
for (const price of ['"1e5"', '"99999999999999999999999999999999999999999"', '""', '"x"', "[]"]) await refuse("simple", `{"yes":true,"whole":1,"number":1,"price":${price},"words":""}`, price)

for (const name in good) await accept(name, good[name], answers[name], "still right at the end")
console.log(`hostile: ${checks} checks, ${bad} failed`)
process.exit(bad ? 1 : 0)
