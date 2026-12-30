// offline "/notes": a script that the browser keeps. It gives a page back when there is no internet.
#ifndef AN_OFFLINE_H
#define AN_OFFLINE_H

#define AN_OFFLINE_ADDRESS "/-asaan-offline.js"

static const char *const *an_offline_pages; // such as {"/", "/notes"}
static int an_offline_count;

// The internet always comes first. Only the pages above are kept, as a visitor without a login sees them,
// with the css and js files that they name. A new version of the program has another `name`.
static const char *const an_offline_script =
  "const paths = pages.map((path) => new URL(path, location.href).pathname)\n"
  "const renewed = {}\n"
  "async function keep(path) {\n"
  "  const cache = await caches.open(name)\n"
  "  const language = await self.cookieStore?.get(\"an-lang\")\n"
  "  const page = await fetch(path, { credentials: \"omit\", cache: \"no-store\", headers: language ? { \"Accept-Language\": language.value } : {} })\n"
  "  if (!page.ok || page.redirected) throw new Error(path + \" cannot be kept\")\n"
  "  const files = [], find = /<(?:link rel=\"(?:stylesheet|modulepreload)\" href|script[^>]* src)=\"(\\/[^\"\\/\\\\][^\"]*)\"/g\n"
  "  for (const [, file] of (await page.clone().text()).matchAll(find)) files.push(file.replaceAll(\"&amp;\", \"&\"))\n"
  "  for (const file of files) {\n" // it can grow
  "    let answer = file.startsWith(\"/_an/\") ? await cache.match(file) : null\n"
  "    if (!answer) {\n"
  "      answer = await fetch(file, { credentials: \"omit\" })\n"
  "      if (!answer.ok) throw new Error(file + \" cannot be kept\")\n"
  "      await cache.put(file, answer.clone())\n"
  "    }\n"
  "    if (file.startsWith(\"/_an/\") && file.endsWith(\"/app.js\"))\n"
  "      for (const [, other] of (await answer.text()).matchAll(/^import .* from \"\\.\\/([a-z]+\\.js)\"/gm)) files.push(file.slice(0, -6) + other)\n"
  "  }\n"
  "  await cache.put(path, page)\n"
  "}\n"
  "self.addEventListener(\"install\", (event) => event.waitUntil(Promise.all(paths.map(keep)).then(() => self.skipWaiting())))\n"
  "self.addEventListener(\"activate\", (event) => event.waitUntil((async () => {\n"
  "  for (const old of await caches.keys()) if (old.startsWith(\"an-offline \") && old !== name) await caches.delete(old)\n"
  "  await self.clients.claim()\n"
  "})()))\n"
  "self.addEventListener(\"fetch\", (event) => {\n"
  "  const { request } = event, url = new URL(request.url), page = paths.includes(url.pathname)\n"
  "  if (request.method !== \"GET\" || url.origin !== location.origin || !(page || /\\.(css|js)$/.test(url.pathname))) return\n"
  "  const work = fetch(request)\n"
  "  event.respondWith(work.catch(async (problem) => {\n"
  "    const kept = await (await caches.open(name)).match(page ? url.pathname : request, { ignoreVary: true })\n"
  "    if (kept) return kept\n"
  "    throw problem\n"
  "  }))\n"
  "  if (!page || Date.now() - (renewed[url.pathname] ?? 0) < 60000) return\n"
  "  renewed[url.pathname] = Date.now()\n"
  "  event.waitUntil(work.then(() => keep(url.pathname)).catch(() => { renewed[url.pathname] = 0 }))\n"
  "})\n";

// For browsers that still have the script of an older version with `offline`.
static const char *const an_offline_end =
  "self.addEventListener(\"install\", () => self.skipWaiting())\n"
  "self.addEventListener(\"activate\", (event) => event.waitUntil((async () => {\n"
  "  for (const old of await caches.keys()) if (old.startsWith(\"an-offline \")) await caches.delete(old)\n"
  "  await self.registration.unregister()\n"
  "})()))\n";

static void an_offline_put_text(an_buf *b, const char *s) {
  an_put_c(b, "\"");
  for (; *s; s++) {
    char code[8];
    if (*s == '"' || *s == '\\' || (unsigned char)*s < 32) snprintf(code, sizeof code, "\\x%02x", (unsigned char)*s);
    else code[0] = *s, code[1] = 0;
    an_put_c(b, code);
  }
  an_put_c(b, "\"");
}

static bool an_offline_answer(const an_http_request *r, an_http_response *out) {
  if (!an_view_is(an_str_view(r->path), AN_OFFLINE_ADDRESS)) return false;
  an_buf b = {0};
  if (an_offline_count) {
    an_put_c(&b, "const pages = [");
    for (int i = 0; i < an_offline_count; i++) {
      if (i) an_put_c(&b, ", ");
      an_offline_put_text(&b, an_offline_pages[i]);
    }
    an_put_c(&b, "]\nconst name = \"an-offline \" + ");
    an_offline_put_text(&b, an_web_site_look->home);
    an_put_c(&b, " + pages.join(\" \")\n");
    an_put_c(&b, an_offline_script);
  } else an_put_c(&b, an_offline_end);
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-cache"));
  an_http_set_header(out, an_view_of("Content-Security-Policy"), an_view_of("default-src 'none'; connect-src 'self'"));
  an_http_send(out, 200, "text/javascript; charset=utf-8", (an_view){b.data, b.len});
  free(b.data);
  return true;
}

#endif
