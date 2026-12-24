#!/usr/bin/env python3
"""Makes the card books for the real Xteink (xteink-books/*.xtc).

  python3 tools/make_xteink_books.py      then open http://localhost:8422/books.html?make=all
  ../xteink/bin/x4 put xteink-books/*.xtc /Books/Deutsch       (reader awake)
"""
import http.server, os, re, urllib.parse
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(HERE, 'xteink-books')
os.makedirs(OUT, exist_ok=True)

class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a):
        super().__init__(*a, directory=os.path.join(HERE, 'app'))
    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()
    def do_POST(self):
        u = urllib.parse.urlparse(self.path)
        name = urllib.parse.parse_qs(u.query).get('name', [''])[0]
        size = int(self.headers.get('Content-Length', 0))
        if (u.path != '/book' or self.headers.get('Origin') != 'http://localhost:8422'
                or not re.fullmatch(r'Deutsch \d{3,4}-\d{3,4}', name) or size > 40_000_000):
            return self.send_error(400)
        path = os.path.join(OUT, name + '.xtc')
        with open(path + '.part', 'wb') as f:
            f.write(self.rfile.read(size))
        os.replace(path + '.part', path)
        self.send_response(204)
        self.end_headers()
    def log_message(self, *a):
        pass

if __name__ == '__main__':
    http.server.ThreadingHTTPServer(('127.0.0.1', 8422), Handler).serve_forever()
