// asaan phone and asaan phone check, with a stand-in for adb. No real phone is needed. Part of run.mjs
import fs from "fs"
import path from "path"
export async function testPhone({ run, asaan, here, work, say }) {
  const folder = path.join(work, "phone-command"), adb = path.join(folder, "adb.exe"), log = path.join(folder, "log.txt")
  fs.mkdirSync(folder)
  const made = await run("gcc", ["-O1", "-w", "-o", adb, `${here}/adb.c`])
  if (made.code) return say("phone: the stand-in", false, made.text)
  fs.writeFileSync(path.join(folder, "counter.an"), 'screen Main() {\n  title("Counter")\n  print("hello")\n}\n'.replace('  print("hello")\n', ""))
  const call = async (is, ...args) => {
    process.env.ASAAN_ADB = adb, process.env.FAKE_PHONE = is, process.env.FAKE_LOG = log
    const r = await run(asaan, ["phone", ...args], undefined, folder)
    delete process.env.ASAAN_ADB, delete process.env.FAKE_PHONE, delete process.env.FAKE_LOG
    return r
  }
  const has = (name, r, code, ...words) => say(`phone: ${name}`, (r.code === 0) === (code === 0) && words.every(w => r.text.includes(w)), r.text)
  has("no main.an", await call("good"), 1, "There is no main.an here")
  let r = await call("none", "check")
  const tools = !/tools:\s+missing/.test(r.text)
  if (!tools) return has("check without the tools", r, 1, "asaan install android") // the rest needs them
  has("no phone", r, 1, "No phone was found", "USB debugging")
  has("not allowed yet", await call("unauthorized", "check"), 1, 'tap "Allow"')
  has("two phones", await call("two", "check"), 1, "more than one phone", "emulator-5554")
  has("an old phone", await call("old", "check"), 1, "too old")
  has("another processor", await call("intel", "check"), 1, "another processor")
  has("ready", await call("good", "check"), 0, "SM_A057F, Android 14", "Everything is ready")
  has("no phone: nothing is made", await call("none", "counter.an"), 1, "No phone was found")
  say("phone: nothing is made without a phone", !fs.existsSync(path.join(folder, "counter.apk")), "")
  fs.rmSync(log, { force: true })
  r = await call("good", "counter.an")
  has("on the phone", r, 0, "app.asaan.counter is open on SM_A057F", "hello from the phone")
  const did = fs.readFileSync(log, "utf8")
  say("phone: what adb was asked", did.includes("install -r counter.apk") && did.includes("am start -n app.asaan.counter/asaan.app.Main") && did.includes("-T 01-01 12:30:05.000"), did)
  has("another key", await call("key", "counter.an"), 1, "with another key")
}
