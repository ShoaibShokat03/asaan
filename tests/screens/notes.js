import * as an from "./browser.js"

class User {
  constructor(email) {
    this.email = email
  }
}
const UserType = an.object(() => User, () => [["email", an.string]])

class Note {
  constructor(id, userId, text) {
    this.id = id
    this.userId = userId
    this.text = text
  }
}
const NoteType = an.object(() => Note, () => [["id", an.int], ["userId", an.int], ["text", an.string]])

const signUp = an.server("signUp", [["email", an.string], ["password", an.string]], an.nothing)
const signIn = an.server("signIn", [["email", an.string], ["password", an.string]], an.nothing)
const signOut = an.server("signOut", [], an.nothing)
const getNotes = an.server("getNotes", [], an.list(NoteType))
const addNote = an.server("addNote", [["text", an.string]], an.nothing)
const removeNote = an.server("removeNote", [["id", an.int]], an.nothing)

an.page(1, (p) => {
  const email = an.state("")
  const password = an.state("")
  const problem = an.state("")
  async function enter() {
    try {
      await signIn(email.v, password.v)
    } catch (e) {
      const err = an.caught(e)
      problem.v = err.message
      return
    }
    p.goTo("/")
  }
  async function create() {
    try {
      await signUp(email.v, password.v)
    } catch (e) {
      const err = an.caught(e)
      problem.v = err.message
      return
    }
    p.goTo("/")
  }
  p.show((at) => {
    at.column({ class: "c1" }, (at) => {
      at.heading({ text: "Welcome" })
      at.form({ onSubmit: () => enter() }, (at) => {
        at.input({ label: "Email", type: "email", bind: [() => email.v, (x) => { email.v = x }] })
        at.input({ label: "Password", type: "password", bind: [() => password.v, (x) => { password.v = x }] })
        at.button({ text: "Sign in" })
      })
      at.button({ text: "Create account", onClick: () => create() })
      at.if(() => problem.v !== "", (at) => {
        at.text({ class: "c2", text: () => problem.v })
      })
    })
  })
})

an.page(2, (p) => {
  const user = p.get("user", UserType)
  const notes = p.load("notes", an.list(NoteType))
  const draft = an.state("")
  const problem = an.state("")
  async function save() {
    try {
      await addNote(draft.v)
    } catch (e) {
      const err = an.caught(e)
      problem.v = err.message
      return
    }
    draft.v = ""
    problem.v = ""
    await refresh()
  }
  async function remove(id) {
    try {
      await removeNote(id)
    } catch (e) {
      const err = an.caught(e)
      problem.v = err.message
      return
    }
    await refresh()
  }
  async function refresh() {
    try {
      notes.v = await getNotes()
    } catch (e) {
      const err = an.caught(e)
      problem.v = err.message
      return
    }
  }
  async function leave() {
    try {
      await signOut()
    } catch (e) {
      const err = an.caught(e)
      problem.v = err.message
      return
    }
    p.goTo("/login")
  }
  p.show((at) => {
    at.column({ class: "c1" }, (at) => {
      at.row({ class: "c3" }, (at) => {
        at.heading({ text: `Notes for ${user.email}` })
        at.button({ text: "Sign out", onClick: () => leave() })
      })
      at.form({ onSubmit: () => save() }, (at) => {
        at.input({ label: "New note", bind: [() => draft.v, (x) => { draft.v = x }] })
        at.button({ text: "Save" })
      })
      at.if(() => problem.v !== "", (at) => {
        at.text({ class: "c2", text: () => problem.v })
      })
      at.each(() => notes.v, (note) => note.id, (at, note) => {
        at.row({ class: "c3" }, (at) => {
          at.text({ text: () => note.v.text })
          at.button({ text: "Delete", onClick: () => remove(note.v.id) })
        })
      })
    })
  })
})
