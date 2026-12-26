// The setup of an app: installs, opens, updates and removes it, as people do. It uses the real places of this user (the
// start menu, the list of apps), with a name that no other app has, and leaves nothing there.
import { execFileSync } from "child_process"
import fs from "fs"
import path from "path"
const name = "Asaan Probe & Co- رنگ", key = `HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Asaan.${name}`
const folder = path.join(process.env.LOCALAPPDATA, "Programs", name)
const menu = path.join(process.env.APPDATA, "Microsoft/Windows/Start Menu/Programs", `${name}.lnk`)
const pause = ms => new Promise(done => setTimeout(done, ms))
const until = async (what, test) => { for (let i = 0; i < 100; i++) { if (test()) return; await pause(100) } throw Error(`waited too long: ${what}`) }
const reg = value => { try { return execFileSync("reg", ["query", key, "/v", value], { encoding: "utf8", stdio: "pipe" }).split(/REG_\w+/)[1].trim() } catch { return null } }
const need = (ok, what) => { if (!ok) throw Error(what) }

export async function testSetup({ run, asaan, driver, here, work }) {
  const exe = path.join(work, "own.exe"), setup = path.join(work, "own-setup.exe"), next = path.join(work, "next")
  const app = path.join(folder, "own.exe"), remover = path.join(folder, "uninstall.exe"), mine = path.join(folder, "mine.txt")
  const desk = path.join(execFileSync("powershell", ["-NoProfile", "-Command", "[Environment]::GetFolderPath('Desktop')"], { encoding: "utf8" }).trim(), `${name}.lnk`)
  let started
  try {
    need(!fs.existsSync(folder), `${folder} is there already`)
    let r = await run(asaan, ["build", `${here}/own.an`, "--installer", "-o", exe])
    need(!r.code && fs.existsSync(setup), r.text)
    // By hand: install, and open it from the setup.
    const steps = "window Asaan Probe & Co: رنگ setup\nsee Install Asaan Probe & Co: رنگ\nsee Version 1.2.3, made by Sara Khan\npicture setup.bmp\nclick &Install\nsee Asaan Probe & Co: رنگ is installed\nsee You find it in the start menu.\npicture done.bmp\nclick &Close\nwait 200\nends 0"
    r = await run(driver, [setup], steps, work)
    need(!r.code, r.text)
    need(fs.readFileSync(app).equals(fs.readFileSync(exe)), "the installed program is another one")
    need(fs.existsSync(menu), "no line in the start menu")
    need(reg("DisplayVersion") === "1.2.3" && reg("Publisher") === "Sara Khan", `the list of apps has: ${reg("DisplayVersion")}, ${reg("Publisher")}`)
    need(reg("InstallLocation")?.startsWith(path.join(process.env.LOCALAPPDATA, "Programs", "Asaan Probe & Co")), "the wrong folder")
    // The shortcut starts in the folder of the app.
    const link = execFileSync("powershell", ["-NoProfile", "-Command", "$l = (New-Object -ComObject Shell.Application).NameSpace((Split-Path $env:PROBE)).ParseName((Split-Path -Leaf $env:PROBE)).GetLink; [int]($l.Path -eq $env:PROBE_APP); [int]($l.WorkingDirectory -eq (Split-Path $env:PROBE_APP)); $l.Path; $l.WorkingDirectory"], { env: { ...process.env, PROBE: menu, PROBE_APP: app }, encoding: "utf8" })
    need(/^1\s+1\s/.test(link), `the shortcut is wrong: ${link}`)
    // A new version, while the app is open: it says so, and the old one stays. The app runs on a desktop of its own.
    started = run(driver, [".\\own.exe"], "window Probe\nsee hello\nsee stop\nclick End\nwait 300\nends 0", folder)
    await until("the app writes its file", () => fs.existsSync(mine))
    fs.mkdirSync(next)
    fs.copyFileSync(`${here}/flag.png`, `${next}/flag.png`)
    fs.writeFileSync(`${next}/own.an`, fs.readFileSync(`${here}/own.an`, "utf8").replace("1.2.3", "1.3"))
    r = await run(asaan, ["build", `${next}/own.an`, "--installer"])
    need(!r.code, r.text)
    r = await run(`${next}/own-setup.exe`, ["/quiet"])
    need(r.code === 1 && reg("DisplayVersion") === "1.2.3" && !fs.existsSync(`${app}.new`), "it updated an open app")
    fs.writeFileSync(path.join(folder, "stop.txt"), "")
    r = await started
    need(!r.code, r.text)
    r = await run(driver, [`${next}/own-setup.exe`], "window Asaan Probe & Co: رنگ setup\nsee From version 1.2.3 to 1.3\nclick &Update\nsee Asaan Probe & Co: رنگ is installed\nclick &Open\nwindow Probe\nclick End\nwait 300\nnoWindow Probe\nends 0", work)
    need(!r.code, r.text)
    need(reg("DisplayVersion") === "1.3" && fs.readFileSync(app).equals(fs.readFileSync(`${next}/own.exe`)), "the update did not arrive")
    // Removing: first no, then yes. The file of the app stays.
    r = await run(driver, [".\\uninstall.exe"], "message\nclick &No\nwait 200\nends 0", folder)
    need(!r.code && fs.existsSync(app), `after "No": ${r.text}`)
    r = await run(remover, ["/quiet"])
    need(!r.code, r.text)
    await until("the app is removed", () => !reg("DisplayVersion"))
    await pause(300)
    need(!fs.existsSync(menu), "the line in the start menu stays")
    need(fs.readdirSync(folder).sort().join() === "mine.txt,stop.txt", `the folder has: ${fs.readdirSync(folder)}`)
    // Again, and without files the folder goes too. The temporary copy of the uninstaller goes by itself.
    fs.rmSync(mine), fs.rmSync(path.join(folder, "stop.txt"))
    need(!(await run(setup, ["/quiet", "/desktop"])).code, "the quiet setup failed")
    need(fs.existsSync(desk), "no shortcut on the desktop")
    need(!(await run(remover, ["/quiet"])).code, "the quiet removing failed")
    await until("the folder is removed", () => !fs.existsSync(folder))
    need(!fs.existsSync(desk), "the shortcut stays on the desktop")
    await until("the temporary copy goes", () => !fs.readdirSync(process.env.TEMP).some(f => /^asaan-remove-.*\.exe$/.test(f)))
    return [true, ""]
  } catch (e) {
    // Leaves nothing behind after a failure. These have a name that only this test uses.
    if (fs.existsSync(folder)) fs.writeFileSync(path.join(folder, "stop.txt"), "")
    await started
    try { execFileSync("reg", ["delete", key, "/f"], { stdio: "pipe" }) } catch {}
    fs.rmSync(menu, { force: true }), fs.rmSync(desk, { force: true })
    fs.rmSync(folder, { recursive: true, force: true, maxRetries: 5 })
    return [false, String(e.message)]
  }
}
