# The same three answers as web.an, with only what comes with Python: its own small server.
import html
import json
import os
import sqlite3
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

with open(os.environ["HEAD_FILE"], encoding="utf-8", newline="") as f:
    head = f.read()
safe = lambda text: html.escape(text).replace("&#x27;", "&#39;")

def page(title, lines):
    return "text/html", head + f"<h1 class=\"an-heading\">{safe(title)}</h1>\n" + "".join(f"<p class=\"an-text\">{safe(line)}</p>\n" for line in lines) + "</main>\n</body>\n</html>\n"

def rows():
    db = sqlite3.connect(os.environ["DB"])
    try:
        return db.execute("select id, text from notes order by id limit 20").fetchall()
    finally:
        db.close()

class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    wbufsize = -1  # the head and the body go out together
    disable_nagle_algorithm = True

    def do_GET(self):
        if self.path == "/":
            kind, body = page("Hello", [f"Line {i}: 1 < 2 & more" for i in range(1, 6)])
        elif self.path == "/json":
            kind, body = "application/json", json.dumps({"name": "Asaan", "numbers": [1, 2, 3, 4, 5], "ok": True}, separators=(",", ":"))
        elif self.path == "/rows":
            kind, body = page("Notes", [f"{i}: {text}" for i, text in rows()])
        else:
            self.send_error(404)
            return
        data = body.encode()
        self.send_response(200)
        self.send_header("Content-Type", f"{kind}; charset=utf-8")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def log_message(self, *args):
        pass

class Server(ThreadingHTTPServer):
    request_queue_size = 128

Server(("127.0.0.1", int(os.environ["PORT"])), Handler).serve_forever()
