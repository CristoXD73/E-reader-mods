#!/usr/bin/env python3
"""Makes reader/German.cards, the data file of the game on the real Xteink.

  python3 tools/make_reader_game.py       then open http://localhost:8423/gamefile.html?make
"""
import http.server, os, urllib.parse
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(HERE, 'reader', 'German.cards')

class Handler(http.server.SimpleHTTPRequestHandler):
    def __init__(self, *a):
        super().__init__(*a, directory=os.path.join(HERE, 'app'))
    def end_headers(self):
        self.send_header('Cache-Control', 'no-store')
        super().end_headers()
    def do_POST(self):
        u = urllib.parse.urlparse(self.path)
        size = int(self.headers.get('Content-Length', 0))
        if u.path != '/game' or self.headers.get('Origin') != 'http://localhost:8423' or size > 40_000_000:
            return self.send_error(400)
        first = urllib.parse.parse_qs(u.query).get('first') == ['1']
        with open(OUT, 'wb' if first else 'ab') as f:
            f.write(self.rfile.read(size))
        self.send_response(204)
        self.end_headers()
    def log_message(self, *a):
        pass

if __name__ == '__main__':
    http.server.ThreadingHTTPServer(('127.0.0.1', 8423), Handler).serve_forever()
