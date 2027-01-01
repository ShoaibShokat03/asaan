// phone.backup() and phone.restore(): photos, a backup of an older version, and files that are wrong.
import fs from 'fs'
import path from 'path'
export async function testBackup({ run, asaan, driver, work, say }) {
  const folder = path.join(work, 'backup'), at = (name) => path.join(folder, name)
  fs.mkdirSync(at('photos'), { recursive: true })
  const program = (fields, values) => `class Note {
  id: int
  text: string${fields}
}
table notes of Note on phone { id: auto }
screen Main() {
  live notes = try await db.all<Note>(sort: "id")
  state result = ""
  title("Saved")
  text("Notes: {notes.map((n) => ${values}).join(",")}")
  text("Result: {result}")
  button("Add", onClick: async () => { try await db.insert<Note>(text: "note {notes.length}") })
  button("Backup", onClick: async () => { result = "{await phone.backup()}" })
  button("Restore", onClick: async () => { result = "{await phone.restore()}" })
}
`
  const build = async (name, text) => {
    fs.writeFileSync(at(name + '.an'), text)
    const made = await run(asaan, ['build', name + '.an', '-o', name + '.exe'], undefined, folder)
    if (made.code) say(`backup: build ${name}`, false, made.text)
    return !made.code
  }
  if (!await build('old', program('', 'n.text')) || !await build('new', program('\n  stars: int = 3\n  place: string?', '"{n.text} {n.stars} {n.place ?? "-"}"'))) return
  const photo = Buffer.from(Array.from({ length: 300000 }, (_, i) => (i * 7 + (i >> 8)) & 255))
  fs.writeFileSync(at('photos/a-1.jpg'), photo)
  fs.writeFileSync(at('photos/not a name.jpg'), 'x')
  const ask = (button, file, result) => `click ${button}\nmessage\nfile ${file}\nwait 400\nwindow Saved\nsee Result: ${result}\n`
  const go = async (name, exe, steps) => {
    const r = await run(driver, [at(exe + '.exe')], `window Saved\n${steps}close\nends 0\n`, folder)
    say(`backup: ${name}`, !r.code, r.text)
  }
  // Both programs use the same table file, as an app and its next version do.
  await go('saves', 'old', 'click Add\nsee Notes: note 0\nclick Add\nsee Notes: note 0,note 1\n' + ask('Backup', 'a.db', 'true'))
  fs.rmSync(at('photos/a-1.jpg'))
  await go('of an older version', 'new', 'click Add\nsee Notes: note 0 3 -,note 1 3 -,note 2 3 -\n' + ask('Restore', 'a.db', 'true') + 'see Notes: note 0 3 -,note 1 3 -\nclick Add\nsee Notes: note 0 3 -,note 1 3 -,note 2 3 -\n')
  say('backup: the photo is back', fs.existsSync(at('photos/a-1.jpg')) && fs.readFileSync(at('photos/a-1.jpg')).equals(photo), 'not the same')
  const whole = fs.readFileSync(at('a.db'))
  fs.writeFileSync(at('text.db'), 'This is not a backup')
  fs.writeFileSync(at('half.db'), whole.subarray(0, 9000))
  const all = 'see Notes: note 0 3 -,note 1 3 -,note 2 3 -\n'
  await go('a wrong file changes nothing', 'new', all + ask('Restore', 'text.db', 'false') + all)
  await go('half a file changes nothing', 'new', all + ask('Restore', 'half.db', 'false') + all)
  say('backup: no file stays behind', !fs.existsSync(at('backup.tmp')), 'backup.tmp is there')
}
