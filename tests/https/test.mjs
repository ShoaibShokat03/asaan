// Visits a real website with HTTPS and HTTP/2. Started by run.ps1.
import { spawn, spawnSync } from "node:child_process";
import { mkdirSync, rmSync, copyFileSync, utimesSync, writeFileSync } from "node:fs";
import { randomBytes } from "node:crypto";
import http from "node:http";
import https from "node:https";
import http2 from "node:http2";
import net from "node:net";
import tls from "node:tls";
import { makeAll } from "./certs.mjs";

const folder = "build/https/files", windows = process.platform === "win32", exe = windows ? "build\\https\\site.exe" : "build/https/site";
rmSync(folder, { recursive: true, force: true });
mkdirSync(folder, { recursive: true });
const ca = makeAll(folder);
const port = 21000 + Math.floor(Math.random() * 18000), second = port + 1;
const only = process.argv[2];
let bad = 0, count = 0, where = "";
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
function check(name, ok, more = "") {
  count++;
  if (!ok) bad++, console.log(`FAIL https: ${where} ${name}\n${String(typeof more === "string" ? more : JSON.stringify(more)).slice(0, 600)}`);
}
const timed = (p, ms, what) => Promise.race([p, sleep(ms).then(() => { throw new Error(`too slow: ${what}`); })]);
async function part(name, run) {
  if (only && !name.includes(only)) return;
  where = name;
  const t = Date.now();
  try { await timed(run(), 120000, name); } catch (e) { check("goes on", false, e.stack); }
  if (process.env.TIMES) console.log(name, Date.now() - t);
}

// ---------- The program ----------

const clean = Object.fromEntries(Object.entries(process.env).filter(([n]) => !/^(HTTPS?_|HTTP2|HSTS|ACME|PORT$|HOST$|SITE_URL)/i.test(n)));
function start(settings) {
  const p = spawn(exe, [], { env: { ...clean, PORT: String(port), ASAAN_CHECK_MEMORY: "1", SECRET_KEY: "a key only for these tests", ...settings }, stdio: ["ignore", "pipe", "pipe"] });
  p.text = "";
  for (const s of [p.stdout, p.stderr]) s.on("data", (d) => (p.text += d));
  p.ended = new Promise((r) => p.on("exit", (code) => r(code)));
  p.ready = Promise.race([p.ended, (async () => { while (!p.text.includes("Ctrl+C")) await sleep(20); })()]);
  return p;
}
async function stop(p) {
  await get("/-stop", { rejectUnauthorized: false }).catch(() => {});
  const code = await Promise.race([p.ended, sleep(15000).then(() => "never")]);
  if (code === "never") p.kill();
  check("stops", code === 0, `${code}\n${p.text}`);
  check("memory", !/memory/i.test(p.text), p.text);
  check("no secret in the log", !/PRIVATE KEY|asaan-https/.test(p.text), p.text);
  return p.text;
}
const files = (name) => ({ HTTPS_CERT: `${folder}/${name}.pem`, HTTPS_KEY: `${folder}/${name}.key` });
async function site(settings, run) {
  const p = start(settings);
  await p.ready;
  if (p.exitCode !== null) return check("starts", false, p.text);
  try { await run(p); } catch (e) { check("goes on", false, e.stack); }
  return stop(p);
}

// ---------- Visits ----------

function get(path, o = {}) {
  return timed(new Promise((good, wrong) => {
    const r = (o.plain ? http : https).request({ host: "127.0.0.1", port, path, ca, servername: "localhost", agent: false, ...o }, (a) => {
      const parts = [];
      a.on("data", (d) => parts.push(d));
      a.on("end", () => good({ status: a.statusCode, headers: a.headers, body: Buffer.concat(parts), text: Buffer.concat(parts).toString(), whole: a.complete, tls: a.socket?.getProtocol?.() }));
      a.on("error", wrong);
    });
    r.on("error", wrong);
    r.end(o.body);
  }), 20000, path);
}
const two = (o = {}) => { const s = http2.connect(`https://localhost:${port}`, { ca, ...o }); s.on("error", () => {}); return s; };
function ask(s, headers, body) {
  return timed(new Promise((good, wrong) => {
    const r = s.request(typeof headers === "string" ? { ":path": headers } : headers, { endStream: body === undefined }), parts = [];
    let head = {};
    r.on("response", (h) => (head = h));
    r.on("data", (d) => parts.push(d));
    r.on("error", (e) => wrong(e));
    r.on("close", () => good({ status: head[":status"], headers: head, body: Buffer.concat(parts), text: Buffer.concat(parts).toString(), code: r.rstCode }));
    if (body !== undefined) r.end(body);
  }), 20000, JSON.stringify(headers));
}
const form = (data) => {
  const b = "----x";
  return { type: `multipart/form-data; boundary=${b}`, body: Buffer.concat([Buffer.from(`--${b}\r\nContent-Disposition: form-data; name="photo"; filename="a.bin"\r\nContent-Type: application/octet-stream\r\n\r\n`), data, Buffer.from(`\r\n--${b}--\r\n`)]) };
};

// ---------- HTTPS ----------

await part("certificates", async () => {
  for (const [name, settings] of Object.entries({
    rsa: files("rsa"), ec: files("ec"), ec384: files("ec384"),
    "rsa old": { ...files("rsa"), HTTPS_KEY: `${folder}/rsa-old.key` }, "ec old": { ...files("ec"), HTTPS_KEY: `${folder}/ec-old.key` },
    together: { HTTPS_CERT: `${folder}/together.pem` },
  })) {
    where = `certificates ${name}`;
    await site(settings, async (p) => {
      const a = await get("/"); // trusts only the top one, so the one between must be sent
      check("answer", a.status === 200 && a.text.includes("Hello"), a);
      check("version", /^TLSv1\.[23]$/.test(a.tls), a.tls);
      check("says https", p.text.includes(`https://localhost:${port}`), p.text);
      const old = await get("/", { minVersion: "TLSv1", maxVersion: "TLSv1.1", ciphers: "DEFAULT@SECLEVEL=0" }).catch((e) => e);
      check("no TLS 1.1", old instanceof Error, old);
    });
  }
  where = "certificates";
  const text = await site({ ...files("ended"), HTTPS_KEY: `${folder}/ec.key` }, async () => check("ended works", (await get("/", { rejectUnauthorized: false })).status === 200));
  check("ended is said", /has ended/.test(text), text);
});

await part("pfx", async () => {
  // The one of macOS itself is another program, and makes files in an old way.
  const openssl = ["/opt/homebrew/opt/openssl@3/bin/openssl", "/usr/local/opt/openssl@3/bin/openssl", "openssl", "C:\\Program Files\\Git\\mingw64\\bin\\openssl.exe"].find((n) => spawnSync(n, ["version"]).status === 0);
  if (!openssl) return console.log("https: no openssl here, so .pfx files are not tested");
  const make = (kind, ...more) => spawnSync(openssl, ["pkcs12", "-export", "-in", `${folder}/${kind}.pem`, "-inkey", `${folder}/${kind}.key`, "-out", `${folder}/${kind}.pfx`, "-passout", "pass:abc", ...more]);
  make("ec");
  make("rsa", "-keypbe", "PBE-SHA1-3DES", "-certpbe", "PBE-SHA1-3DES", "-macalg", "sha1");
  for (const kind of ["ec", "rsa"]) await site({ HTTPS_CERT: `${folder}/${kind}.pfx`, HTTPS_PASSWORD: "abc" }, async () => check(kind, (await get("/")).status === 200));
  for (const settings of [{ HTTPS_PASSWORD: "no-this" }, {}]) {
    const p = start({ HTTPS_CERT: `${folder}/ec.pfx`, ...settings }), code = await Promise.race([p.ended, sleep(10000)]);
    if (code === undefined) p.kill();
    check("wrong password", code === 1 && /password of ec\.pfx is wrong/.test(p.text) && !p.text.includes("no-this"), p.text);
  }
});

await part("wrong files", async () => {
  const wrong = {
    "cannot be read": { HTTPS_CERT: `${folder}/none.pem`, HTTPS_KEY: `${folder}/ec.key` },
    "none.key cannot be read": { HTTPS_CERT: `${folder}/ec.pem`, HTTPS_KEY: `${folder}/none.key` },
    "does not belong": { HTTPS_CERT: `${folder}/ec.pem`, HTTPS_KEY: `${folder}/rsa.key` },
    "does not belong to": { HTTPS_CERT: `${folder}/rsa.pem`, HTTPS_KEY: `${folder}/ec-old.key` },
    "locked.key has a password": { HTTPS_CERT: `${folder}/ec.pem`, HTTPS_KEY: `${folder}/locked.key` },
    "or it has a password": { HTTPS_CERT: `${folder}/rsa.pem`, HTTPS_KEY: `${folder}/locked-old.key` },
    "no private key in ec.pem": { HTTPS_CERT: `${folder}/ec.pem`, HTTPS_KEY: `${folder}/ec.pem` },
    "private key is missing": { HTTPS_CERT: `${folder}/ec.pem` },
    "HTTPS_CERT is missing": { HTTPS_KEY: `${folder}/ec.key` },
    "no certificate in empty.pem": { HTTPS_CERT: `${folder}/empty.pem`, HTTPS_KEY: `${folder}/ec.key` },
    "is not correct": { HTTPS_CERT: `${folder}/broken.pem`, HTTPS_KEY: `${folder}/ec.key` },
    "HTTP_PORT sends": { HTTP_PORT: String(second) },
    "on or off": { ...files("ec"), HTTP2: "maybe" },
  };
  for (const [want, settings] of Object.entries(wrong)) {
    const p = start(settings), code = await Promise.race([p.ended, sleep(10000)]);
    if (code === undefined) p.kill();
    check(want, code === 1 && p.text.includes(want) && !/PRIVATE KEY-|MI[GIE][A-Za-z0-9+/]{20}/.test(p.text), `${code}\n${p.text}`);
  }
});

await part("pages", async () => {
  await site({ ...files("ec"), HTTP_PORT: String(second), ACME_FOLDER: `${folder}/proofs` }, async () => {
    const a = await get("/");
    check("secure cookie", /seen=.*; Secure/.test(a.headers["set-cookie"]), a.headers);
    check("no hsts at home", !a.headers["strict-transport-security"], a.headers);
    const name = { headers: { Host: "shop.test" } }, b = await get("/", name);
    check("hsts", b.headers["strict-transport-security"] === "max-age=2592000", b.headers);
    check("hsts with a mistake", (await get("/mistake", name)).headers["strict-transport-security"]);
    check("hsts without a page", (await get("/none", name)).headers["strict-transport-security"]);
    check("no hsts for an address", !(await get("/", { headers: { Host: "1.2.3.4" } })).headers["strict-transport-security"]);
    check("security headers", b.headers["x-content-type-options"] === "nosniff" && b.headers["content-security-policy"], b.headers);
    check("sitemap", (await get("/sitemap.xml", name)).text.includes("<loc>https://shop.test/"), (await get("/sitemap.xml", name)).text);
    const send = (origin) => get("/size", { method: "POST", headers: { Host: "shop.test", Origin: origin, "Content-Type": "application/json" }, body: '{"text":"abc"}' });
    check("own page", (await send("https://shop.test")).text === "3");
    check("http page", (await send("http://shop.test")).status === 403);
    check("other page", (await send("https://bad.test")).status === 403);
    // From http to https.
    const go = (path, o) => get(path, { plain: true, port: second, ...o });
    const c = await go("/a%20b?c=1&d=%0d%0a", { headers: { Host: `shop.test:${second}` } });
    check("redirect", c.status === 308 && c.headers.location === `https://shop.test:${port}/a%20b?c=1&d=%0d%0a`, c);
    check("redirect post", (await go("/size", { method: "POST", body: "x" })).status === 308);
    check("redirect [::1]", (await go("/", { headers: { Host: "[::1]:80" } })).headers.location === `https://[::1]:${port}/`);
    check("no redirect to nowhere", (await go("/", { headers: { Host: "a<b" } })).status === 400);
    // The proof for Let's Encrypt.
    const proofs = `${folder}/proofs/.well-known/acme-challenge`;
    mkdirSync(proofs, { recursive: true });
    writeFileSync(`${proofs}/abc_D-1`, "abc.proof");
    writeFileSync(`${proofs}/x.txt`, "no");
    check("proof", (await go("/.well-known/acme-challenge/abc_D-1")).text === "abc.proof");
    check("proof with https", (await get("/.well-known/acme-challenge/abc_D-1")).text === "abc.proof");
    for (const path of ["x.txt", "none", "..%2f..%2f..%2fec.key", ""]) check(`no proof ${path}`, (await go(`/.well-known/acme-challenge/${path}`)).status !== 200);
    // http on the port of https.
    const d = await get("/", { plain: true }).catch((e) => e);
    check("http is told", d.status === 400 && d.text.includes("https://"), String(d));
  });
  await site({ ...files("ec"), HSTS_DAYS: "0" }, async () => check("hsts off", !(await get("/", { headers: { Host: "shop.test" } })).headers["strict-transport-security"]));
  await site({ ACME_FOLDER: `${folder}/proofs` }, async (p) => {
    check("proof before the first certificate", (await get("/.well-known/acme-challenge/abc_D-1", { plain: true })).text === "abc.proof");
    check("http stays", p.text.includes(`http://localhost:${port}`));
    await get("/-stop", { plain: true }).catch(() => {});
  });
});

await part("behind a proxy", async () => {
  await site({ TRUSTED_PROXY: "127.0.0.1" }, async () => {
    const cookie = async (proto) => String((await get("/", { plain: true, headers: { Host: "localhost", "X-Forwarded-Proto": proto } })).headers["set-cookie"]);
    check("secure", /Secure/.test(await cookie("https")), await cookie("https"));
    check("not secure", !/Secure/.test(await cookie("http")));
    await get("/-stop", { plain: true }).catch(() => {});
  });
});

await part("bodies", async () => {
  await site(files("ec"), async () => {
    const big = randomBytes(9000000), f = form(big);
    const agent = new https.Agent({ keepAlive: true, maxSockets: 1 });
    check("upload", (await get("/file", { method: "POST", agent, headers: { "Content-Type": f.type, "Content-Length": f.body.length }, body: f.body })).text === "9000000");
    const n = await get("/numbers?count=50000", { agent });
    check("long stream", n.text.startsWith("1\n2\n") && n.text.endsWith("\n50000\n") && n.text.length === 288894, n.text.length);
    const m = await get("/breaks").catch((e) => e);
    check("a broken stream is seen", m instanceof Error || !m.whole, m);
    agent.destroy();
    check("too big", (await get("/size", { method: "POST", headers: { "Content-Type": "application/json", "Content-Length": 2e6 } , body: Buffer.alloc(2e6) }).catch((e) => ({ status: e.code }))).status !== 200);
  });
});

await part("sockets", async () => {
  await site(files("ec"), async () => {
    const s = tls.connect({ port, host: "127.0.0.1", ca, servername: "localhost", ALPNProtocols: ["http/1.1"] });
    let got = Buffer.alloc(0);
    s.on("data", (d) => (got = Buffer.concat([got, d])));
    s.on("error", () => {});
    s.write(`GET /chat HTTP/1.1\r\nHost: localhost:${port}\r\nOrigin: https://localhost:${port}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: ${randomBytes(16).toString("base64")}\r\n\r\n`);
    const wait = async (text) => { for (let i = 0; i < 100 && !got.includes(text); i++) await sleep(20); check(text, got.includes(text), got.toString("latin1")); };
    await wait("Welcome");
    const line = (text) => { const m = randomBytes(4), b = Buffer.from(text); return Buffer.concat([Buffer.from([0x81, 0x80 | b.length]), m, b.map((c, i) => c ^ m[i & 3])]); };
    s.write(Buffer.concat([line("one"), line("two"), line("three")])); // in one piece of TLS
    await wait("Said: one");
    await wait("Said: three");
    for (const c of line("byte by byte")) s.write(Buffer.from([c])), await sleep(1);
    await wait("Said: byte by byte");
  });
});

await part("new files", async () => {
  copyFileSync(`${folder}/ec.pem`, `${folder}/live.pem`);
  copyFileSync(`${folder}/ec.key`, `${folder}/live.key`);
  const text = await site(files("live"), async (p) => {
    const agent = new https.Agent({ keepAlive: true, maxSockets: 1 });
    const print = () => new Promise((r, no) => { const s = tls.connect({ port, ca, servername: "localhost" }, () => { r(s.getPeerCertificate().fingerprint256); s.destroy(); }); s.on("error", no); });
    const first = await print();
    await get("/", { agent });
    copyFileSync(`${folder}/next.pem`, `${folder}/live.pem`); utimesSync(`${folder}/live.pem`, new Date(), new Date()); // only one of the two
    for (let i = 0; i < 50 && !p.text.includes("old one stays"); i++) await sleep(100);
    check("half of it is not used", (await print()) === first && p.text.includes("old one stays"), p.text);
    copyFileSync(`${folder}/next.key`, `${folder}/live.key`); utimesSync(`${folder}/live.key`, new Date(), new Date());
    for (let i = 0; i < 50 && (await print()) === first; i++) await sleep(100);
    check("new", (await print()) !== first);
    check("open connections go on", (await get("/", { agent })).status === 200);
    agent.destroy();
  });
  check("said once", text.split("old one stays").length === 2 && text.includes("new certificate"), text);
});

await part("bad visitors", async () => {
  await site(files("rsa"), async (p) => {
    const raw = (data, end) => new Promise((r) => { const s = net.connect(port, "127.0.0.1", () => { if (data) s.write(data); if (end) s.end(); }); let n = 0; s.on("data", (d) => (n += d.length)); s.on("error", () => r(n)); s.on("close", () => r(n)); setTimeout(() => s.destroy(), 1500); });
    const many = [];
    for (let i = 0; i < 60; i++) {
      const junk = randomBytes(1 + Math.floor(Math.random() * 600));
      many.push(raw(i % 3 ? Buffer.concat([Buffer.from([0x16, 3, 1, 2, 0, 1, 0, 1, 0xfc, 3, 3]), junk]) : junk, i % 2));
      many.push(raw(null, i % 2)); // says nothing
    }
    const t = Date.now(), a = await get("/");
    check("others go on", a.status === 200 && Date.now() - t < 1500, Date.now() - t);
    await Promise.all(many);
    // The connection breaks in the middle, or its bytes are changed.
    await Promise.all(Array.from({ length: 30 }, (_, i) => new Promise((r) => {
      const inner = net.connect(port, "127.0.0.1"), s = tls.connect({ socket: inner, ca, servername: "localhost" }, () => {
        s.write("GET /numbers?count=100000 HTTP/1.1\r\nHost: localhost\r\n\r\n");
        if (i % 2) inner.write(randomBytes(50));
        setTimeout(() => { inner.destroy(); r(); }, i * 5);
      });
      s.on("error", () => {});
      inner.on("error", () => {});
    })));
    const slow = await new Promise((r) => {
      const inner = net.connect(port, "127.0.0.1");
      inner.setNoDelay(true);
      const s = tls.connect({ socket: inner, ca, servername: "localhost" }, () => s.write("GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"));
      let text = "";
      s.on("data", (d) => (text += d));
      s.on("close", () => r(text));
      s.on("error", (e) => r(String(e)));
    });
    check("after all that", slow.includes("200 OK") && slow.includes("Hello"), slow);
    // A new greeting inside the connection is refused in TLS 1.2.
    const again = await new Promise((r) => {
      const s = tls.connect({ port, ca, servername: "localhost", maxVersion: "TLSv1.2" }, () => { if (!s.renegotiate({}, (e) => r(e ? "refused" : "allowed"))) r("refused"); });
      s.on("error", () => r("refused"));
      s.on("close", () => r("refused"));
    });
    check("no new greeting", again === "refused", again);
    check("still works", (await get("/")).status === 200, p.text);
  });
});

await part("many visitors", async () => {
  await site(files("ec"), async () => {
    const t = Date.now();
    const all = await Promise.all(Array.from({ length: 300 }, (_, i) => get(i % 3 ? "/slow" : `/echo?text=${i}`).then((a) => a.status, (e) => e.message)));
    check("all", all.every((s) => s === 200), all.filter((s) => s !== 200).slice(0, 5));
    check("in time", Date.now() - t < 15000, Date.now() - t);
  });
});

// ---------- HTTP/2 ----------

await part("two", async () => {
  await site(files("ec"), async () => {
    const s = two(), a = await ask(s, "/");
    check("chosen", s.alpnProtocol === "h2", s.alpnProtocol);
    check("page", a.status === 200 && a.text.includes("Hello") && a.headers["x-frame-options"] === "SAMEORIGIN" && !a.headers.connection, a);
    check("cookie", /Secure/.test(a.headers["set-cookie"]), a.headers);
    const t = Date.now(), all = await Promise.all(Array.from({ length: 90 }, () => ask(s, "/slow")));
    check("at once", all.every((x) => x.status === 200) && Date.now() - t < 5000, Date.now() - t);
    const lots = await Promise.all(Array.from({ length: 400 }, (_, i) => ask(s, `/echo?text=${i}`)));
    check("more than 100", lots.every((x, i) => x.text === JSON.stringify(String(i))), lots.find((x, i) => x.text !== JSON.stringify(String(i))));
    const h = await ask(s, { ":path": "/", ":method": "HEAD" });
    check("head", h.status === 200 && !h.body.length && Number(h.headers["content-length"]) > 0, h);
    check("404", (await ask(s, "/none")).status === 404);
    check("500", (await ask(s, "/mistake")).status === 500);
    const json = { ":method": "POST", ":path": "/size", "content-type": "application/json" };
    check("post", (await ask(s, json, '{"text":"abcd"}')).text === "4");
    check("from elsewhere", (await ask(s, { ...json, origin: "https://bad.test" }, '{"text":"abcd"}')).status === 403);
    check("too big", (await ask(s, json, Buffer.alloc(3e6)).catch((e) => ({ status: 413, e }))).status === 413);
    const big = randomBytes(9e6), f = form(big);
    const up = await Promise.all([1, 2].map(() => ask(s, { ":method": "POST", ":path": "/file", "content-type": f.type }, f.body)));
    check("uploads", up.every((x) => x.text === "9000000"), up.map((x) => x.text));
    const n = await Promise.all([1, 2, 3].map(() => ask(s, "/numbers?count=200000")));
    check("long streams", n.every((x) => x.text.length === 1288895 && x.text.endsWith("\n200000\n")), n.map((x) => x.text.length));
    const b = await ask(s, "/breaks").catch((e) => e);
    check("a broken stream is seen", b instanceof Error, b);
    // The pieces come one by one.
    const times = [], r = s.request({ ":path": "/ticks" });
    r.on("data", () => times.push(Date.now()));
    await new Promise((done) => r.on("close", done));
    check("in pieces", times.length >= 4 && times.at(-1) - times[0] > 250, times);
    await new Promise((done, no) => s.ping((e) => (e ? no(e) : done())));
    // One that is not read does not hold up the others.
    const lazy = s.request({ ":path": "/numbers?count=2000000" });
    lazy.on("error", () => {});
    await new Promise((done) => lazy.on("response", done));
    lazy.pause();
    check("beside a slow one", (await ask(s, "/echo?text=x")).text === '"x"');
    lazy.close(http2.constants.NGHTTP2_CANCEL);
    check("after a cancelled one", (await ask(s, "/echo?text=y")).text === '"y"');
    s.close();
  });
  await site({ ...files("ec"), HTTP2: "off" }, async () => {
    const s = tls.connect({ port, ca, servername: "localhost", ALPNProtocols: ["h2", "http/1.1"] });
    await new Promise((r) => s.on("secureConnect", r));
    check("off", s.alpnProtocol === "http/1.1", s.alpnProtocol);
    s.destroy();
  });
});

await part("two stops", async () => {
  await site(files("ec"), async () => {
    const s = two();
    let gone = null;
    s.on("goaway", (code) => (gone = code));
    await ask(s, "/");
    const late = ask(s, "/ticks");
    await sleep(100);
    await get("/-stop").catch(() => {});
    const a = await late;
    check("open ones end well", a.text.endsWith("tick 5\n"), a.text);
    check("goaway", gone === 0, gone);
  });
});

// ---------- HTTP/2, byte by byte ----------

const frame = (kind, flags, id, body = Buffer.alloc(0)) => {
  const h = Buffer.alloc(9);
  h.writeUIntBE(body.length, 0, 3), (h[3] = kind), (h[4] = flags), h.writeUInt32BE(id, 5);
  return Buffer.concat([h, body]);
};
const hello = Buffer.concat([Buffer.from("PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n"), frame(4, 0, 0)]);
const text = (s) => { const b = Buffer.from(s); if (b.length < 127) return Buffer.concat([Buffer.from([b.length]), b]); let n = b.length - 127; const h = [127]; while (n >= 128) h.push((n & 127) | 128), (n >>= 7); return Buffer.concat([Buffer.from([...h, n]), b]); };
const head = (list) => Buffer.concat(list.flatMap(([n, v]) => [Buffer.from([0]), text(n), text(v)]));
const normal = (path = "/echo?text=ok", more = []) => head([[":method", "GET"], [":scheme", "https"], [":path", path], [":authority", "localhost"], ...more]);
async function byHand(parts, { ms = 1500, reads = true } = {}) { // gives the frames that came back
  const s = tls.connect({ port, ca, servername: "localhost", ALPNProtocols: ["h2"] });
  let got = Buffer.alloc(0), closed = false;
  s.on("error", () => {});
  s.on("close", () => (closed = true));
  await new Promise((r) => (s.on("secureConnect", r), s.on("close", r)));
  if (reads) s.on("data", (d) => (got = Buffer.concat([got, d])));
  for (const p of parts) { if (closed) break; if (typeof p === "number") await sleep(p); else if (!s.write(p)) await Promise.race([new Promise((r) => s.once("drain", r)), sleep(ms)]); }
  const end = Date.now() + ms;
  while (!closed && Date.now() < end) await sleep(10);
  s.destroy();
  const out = [];
  for (let i = 0; i + 9 <= got.length; ) { const n = got.readUIntBE(i, 3); out.push({ kind: got[i + 3], flags: got[i + 4], id: got.readUInt32BE(i + 5), body: got.subarray(i + 9, i + 9 + n) }); i += 9 + n; }
  out.closed = closed;
  out.goaway = out.find((f) => f.kind === 7)?.body.readUInt32BE(4);
  out.reset = (id) => out.find((f) => f.kind === 3 && f.id === id)?.body.readUInt32BE(0);
  out.data = (id) => Buffer.concat(out.filter((f) => f.kind === 0 && f.id === id).map((f) => f.body)).toString();
  return out;
}
const number = (n) => { const b = Buffer.alloc(4); b.writeUInt32BE(n); return b; };

await part("frames", async () => {
  await site(files("ec"), async () => {
    const ok = await byHand([hello, frame(1, 5, 1, normal())], { ms: 500 });
    check("normal", ok.data(1) === '"ok"' && ok.goaway === undefined, ok);
    const pieces = Buffer.concat([hello, frame(1, 5, 1, normal())]);
    check("in small pieces", (await byHand([...pieces].map((c) => Buffer.from([c])), { ms: 500 })).data(1) === '"ok"');
    const b = normal();
    check("in parts, with padding", (await byHand([hello, frame(1, 0x29, 1, Buffer.concat([Buffer.from([3, 0, 0, 0, 0, 5]), b.subarray(0, 10), Buffer.alloc(3)])), frame(9, 0, 1, b.subarray(10, 20)), frame(9, 4, 1, b.subarray(20))], { ms: 500 })).data(1) === '"ok"');
    check("unknown frames", (await byHand([hello, frame(99, 7, 1, Buffer.alloc(20)), frame(1, 5, 1, normal())], { ms: 500 })).data(1) === '"ok"');
    const whole = { // the connection ends, with this code
      "wrong greeting": [[Buffer.from("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n")], 1],
      "no settings": [[hello.subarray(0, 24), frame(6, 0, 0, Buffer.alloc(8))], 1],
      "too long frame": [[hello, frame(0, 0, 1, Buffer.alloc(16385))], 6],
      "settings with a stream": [[hello, frame(4, 0, 1)], 1],
      "settings of 5 bytes": [[hello, frame(4, 0, 0, Buffer.alloc(5))], 6],
      "window too big": [[hello, frame(4, 0, 0, Buffer.from([0, 4, 0x80, 0, 0, 0]))], 3],
      "push setting": [[hello, frame(4, 0, 0, Buffer.from([0, 2, 0, 0, 0, 2]))], 1],
      "frame size setting": [[hello, frame(4, 0, 0, Buffer.from([0, 5, 0, 0, 0, 1]))], 1],
      "ping of 7": [[hello, frame(6, 0, 0, Buffer.alloc(7))], 6],
      "even number": [[hello, frame(1, 5, 2, normal())], 1],
      "headers without a number": [[hello, frame(1, 5, 0, normal())], 1],
      "data without a request": [[hello, frame(0, 0, 1, Buffer.alloc(5))], 1],
      "too much padding": [[hello, frame(1, 0xd, 1, Buffer.from([200, 0]))], 1],
      "continuation alone": [[hello, frame(9, 4, 1, normal())], 1],
      "something between the parts": [[hello, frame(1, 1, 1, normal()), frame(6, 0, 0, Buffer.alloc(8))], 1],
      "push": [[hello, frame(5, 4, 1, Buffer.alloc(8))], 1],
      "reset of nothing": [[hello, frame(3, 0, 1, number(8))], 1],
      "update of nothing": [[hello, frame(8, 0, 0, number(0))], 1],
      "window over the top": [[hello, frame(8, 0, 0, number(0x7fffffff))], 3],
      "wrong hpack": [[hello, frame(1, 5, 1, Buffer.from([0xff, 0xff, 0xff, 0xff, 0xff, 0xff]))], 9],
      "hpack index": [[hello, frame(1, 5, 1, Buffer.from([0xfe]))], 9],
      "hpack table size": [[hello, frame(1, 5, 1, Buffer.concat([Buffer.from([0x3f, 0xff, 0xff, 3]), normal()]))], 9],
      "data past the window": [[hello, frame(1, 4, 1, head([[":method", "POST"], [":scheme", "https"], [":path", "/none"], [":authority", "localhost"]])), ...Array(17).fill(frame(0, 0, 1, Buffer.alloc(16384)))], null],
    };
    for (const [name, [parts, code]] of Object.entries(whole)) {
      const g = await byHand(parts);
      if (code !== null) check(name, g.goaway === code && g.closed, [g.goaway, g.closed]);
    }
    const one = { // only the request is refused
      "big letters": normal("/", [["Accept", "x"]]), "connection header": normal("/", [["connection", "close"]]), "chunked": normal("/", [["transfer-encoding", "chunked"]]),
      "line break": normal("/", [["a", "b\r\nc: d"]]), "line break in the address": normal("/\r\nx: y"), "space in the address": normal("/ HTTP/1.1"), "zero": normal("/", [["a", "b\0"]]), "te": normal("/", [["te", "gzip"]]),
      "two addresses": normal("/", [[":path", "/"]]), "late one": Buffer.concat([head([["a", "b"]]), normal()]), "unknown one": normal("/", []).length && head([[":x", "y"], [":method", "GET"], [":scheme", "https"], [":path", "/"], [":authority", "localhost"]]),
      "no address": head([[":method", "GET"], [":scheme", "https"], [":authority", "localhost"]]), "http": head([[":method", "GET"], [":scheme", "http"], [":path", "/"], [":authority", "localhost"]]),
      "other host": normal("/", [["host", "bad.test"]]), "space in a name": normal("/", [["a b", "c"]]),
    };
    for (const [name, block] of Object.entries(one)) {
      const g = await byHand([hello, frame(1, 5, 1, block), frame(1, 5, 3, normal())], { ms: 300 });
      check(name, g.reset(1) === 1 && g.data(3) === '"ok"' && !g.data(1), [g.reset(1), g.goaway, g.data(1), g.data(3)]);
    }
    const post = (more) => head([[":method", "POST"], [":scheme", "https"], [":path", "/size"], [":authority", "localhost"], ["content-type", "application/json"], ...more]);
    const less = await byHand([hello, frame(1, 4, 1, post([["content-length", "20"]])), frame(0, 1, 1, Buffer.from('{"text":"a"}'))], { ms: 300 });
    check("less than content-length", less.reset(1) === 1, less.reset(1));
    const more = await byHand([hello, frame(1, 4, 1, post([["content-length", "3"]])), frame(0, 1, 1, Buffer.from('{"text":"a"}'))], { ms: 300 });
    check("more than content-length", more.reset(1) === 1, more.reset(1));
    const trailers = await byHand([hello, frame(1, 4, 1, post([])), frame(0, 0, 1, Buffer.from('{"text":"ab"}')), frame(1, 5, 1, head([["x-sum", "1"]]))], { ms: 300 });
    check("trailers", trailers.data(1) === "2", trailers.data(1));
    const same = await byHand([hello, frame(1, 5, 3, normal()), frame(1, 5, 1, normal())], { ms: 300 });
    check("an old number", same.data(3) === '"ok"' && !same.data(1));
    const large = await byHand([hello, frame(1, 5, 1, normal("/", Array.from({ length: 150 }, (_, i) => [`x-${i}`, "y"]))), frame(1, 5, 3, normal())], { ms: 300 });
    check("too many headers", large.some((f) => f.id === 1 && f.kind === 1) && large.data(3) === '"ok"', large.data(1));
    const cookies = await byHand([hello, frame(1, 5, 1, normal("/", [["cookie", "a=1"], ["cookie", "b=2"]]))], { ms: 300 });
    check("cookies in parts", cookies.data(1).includes("Hello"));
  });
});

await part("attacks", async () => {
  await site(files("ec"), async (p) => {
    const calm = (name, g) => check(name, g.goaway === 11 && g.closed, [g.goaway, g.closed]);
    calm("rapid reset", await byHand([hello, ...Array.from({ length: 2000 }, (_, i) => Buffer.concat([frame(1, 5, 2 * i + 1, normal("/slow")), frame(3, 0, 2 * i + 1, number(8))]))]));
    calm("continuation flood", await byHand([hello, frame(1, 1, 1, normal()), ...Array(3000).fill(frame(9, 0, 1, Buffer.alloc(0)))]));
    calm("long continuation", await byHand([hello, frame(1, 1, 1, normal()), ...Array(100).fill(frame(9, 0, 1, Buffer.alloc(16000, 0x82)))]));
    calm("ping flood", await byHand([hello, Buffer.concat(Array(5000).fill(frame(6, 0, 0, Buffer.alloc(8))))]));
    calm("settings flood", await byHand([hello, Buffer.concat(Array(2000).fill(frame(4, 0, 0, Buffer.from([0, 4, 0, 0, 0, 1]))))]));
    calm("empty data", await byHand([hello, frame(1, 4, 1, normal("/none").fill(0, 0, 0)), Buffer.concat(Array(5000).fill(frame(0, 0, 1)))]));
    calm("priority flood", await byHand([hello, Buffer.concat(Array(5000).fill(frame(2, 0, 1, Buffer.alloc(5))))]));
    calm("small updates", await byHand([hello, Buffer.concat(Array(5000).fill(frame(8, 0, 0, number(1))))]));
    // HPACK bomb: one long header is remembered, and then named thousands of times.
    const bomb = Buffer.concat([normal(), Buffer.from([0x40]), text("x"), text("z".repeat(4000)), Buffer.alloc(16000 - 4100, 0xbe)]);
    const g = await byHand([hello, frame(1, 5, 1, bomb), frame(1, 5, 3, normal())], { ms: 600 });
    check("hpack bomb", g.data(3) === '"ok"' && !g.data(1).includes('"ok"'), [g.goaway, g.data(1)]);
    // More than 100 at once are refused, and the visitor may try them again.
    const lots = await byHand([hello, ...Array.from({ length: 120 }, (_, i) => frame(1, 5, 2 * i + 1, normal("/slow")))], { ms: 1200 });
    check("100 at once", lots.filter((f) => f.kind === 3 && f.body.readUInt32BE(0) === 7).length === 20 && lots.data(1).includes("late"), lots.filter((f) => f.kind === 3).length);
    // A window of 0 and of 1: nothing or little is sent, and others go on.
    const none = await byHand([Buffer.concat([hello.subarray(0, 24), frame(4, 0, 0, Buffer.from([0, 4, 0, 0, 0, 0]))]), frame(1, 5, 1, normal()), 200, frame(8, 0, 1, number(2)), 100, frame(4, 0, 0, Buffer.from([0, 4, 0, 0, 0, 9]))], { ms: 400 });
    check("window of 0", none.data(1) === '"ok"' && none.filter((f) => f.kind === 0 && f.id === 1).length >= 2, none.data(1));
    // Asks for a lot, and never reads.
    const t = Date.now();
    const lazy = Array.from({ length: 5 }, () => byHand([Buffer.concat([hello, frame(8, 0, 0, number(0x7000000))]), ...Array.from({ length: 50 }, (_, i) => frame(1, 5, 2 * i + 1, normal("/numbers?count=300000"))), Buffer.concat(Array(900).fill(frame(99, 0, 0)))], { ms: 1500, reads: false }));
    await sleep(500);
    check("others go on", (await get("/echo?text=a")).text === '"a"' && Date.now() - t < 5000, Date.now() - t);
    await Promise.all(lazy);
    check("still works", (await get("/")).status === 200, p.text);
  });
});

await part("noise", async () => {
  await site(files("ec"), async (p) => {
    const good = Buffer.concat([hello, frame(1, 5, 1, normal()), frame(1, 4, 3, normal("/slow")), frame(0, 1, 3, Buffer.from("abc")), frame(6, 0, 0, Buffer.alloc(8)), frame(8, 0, 3, number(5000)), frame(3, 0, 3, number(8))]);
    for (let k = 0; k < 10; k++)
      await Promise.all(Array.from({ length: 20 }, () => {
        const b = Buffer.from(good);
        for (let i = 0; i < 4; i++) b[24 + Math.floor(Math.random() * (b.length - 24))] = Math.floor(Math.random() * 256);
        return byHand([b], { ms: 100 });
      }));
    check("still works", (await get("/")).status === 200, p.text);
  });
});

await part("after a hard end", async () => {
  const p = start(files("ec"));
  await p.ready;
  await get("/");
  p.kill();
  await p.ended;
});

// ---------- What stays on the computer ----------

if (windows) {
  where = "traces";
  const ps = (text) => spawnSync("powershell", ["-NoProfile", "-Command", text], { encoding: "utf8" }).stdout;
  const keys = ps("certutil -user -key -csp 'Microsoft Software Key Storage Provider'");
  check("no key in the store", !keys.includes("asaan-https"), keys.split("\n").filter((l) => l.includes("asaan")).join("\n"));
  const certs = ps("Get-ChildItem Cert:\\CurrentUser\\CA, Cert:\\CurrentUser\\My, Cert:\\CurrentUser\\Root | ForEach-Object Subject");
  check("no certificate in the stores", !/Test (between|top)|CN=localhost/.test(certs), certs);
}
console.log(bad ? `https: ${bad} of ${count} failed` : `https: all ${count} good`);
process.exit(bad ? 1 : 0);
