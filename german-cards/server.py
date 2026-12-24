#!/usr/bin/env python3
"""German flash cards on http://localhost:8420 - only this computer can open it.

Serves the app/ folder and keeps your progress in data/progress.json.
"""
import hashlib
import json
import mimetypes
import os
import re
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import unquote, urlsplit

HERE = os.path.dirname(os.path.abspath(__file__))
APP = os.path.join(HERE, 'app')
SAVE = os.path.join(os.environ.get('GERMAN_CARDS_DATA') or os.path.join(HERE, 'data'), 'progress.json')
PORT = int(os.environ.get('PORT') or 8420)
mimetypes.add_type('audio/mp4', '.m4a')
mimetypes.add_type('audio/flac', '.flac')
LOCK = threading.Lock()
MAX_SAVE = 5_000_000


def saved():
    """The progress file and its fingerprint, which lets two open windows notice each other."""
    try:
        with open(SAVE, 'rb') as f:
            body = f.read()
    except FileNotFoundError:
        return b'null', '"none"'
    return body, '"%s"' % hashlib.sha256(body).hexdigest()[:20]


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def reply(self, code, body=b'', kind='application/json', extra=()):
        self.send_response(code)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        for k, v in extra:
            self.send_header(k, v)
        self.end_headers()
        if self.command != 'HEAD':
            self.wfile.write(body)

    def is_local(self):
        """Refuse other web sites that try to reach this server through the browser."""
        ok = {'localhost:%d' % PORT, '127.0.0.1:%d' % PORT}
        origin = self.headers.get('Origin')
        return self.headers.get('Host') in ok and (not origin or urlsplit(origin).netloc in ok)

    def do_GET(self):
        if not self.is_local():
            return self.reply(403)
        path = unquote(urlsplit(self.path).path)
        if path == '/api/progress':
            with LOCK:
                body, tag = saved()
            return self.reply(200, body, extra=[('Cache-Control', 'no-store'), ('ETag', tag)])
        full = os.path.realpath(os.path.join(APP, path.lstrip('/') or 'index.html'))
        if not full.startswith(os.path.realpath(APP) + os.sep) or not os.path.isfile(full):
            return self.reply(404, b'Not found', 'text/plain')
        info = os.stat(full)                          # unchanged files are not sent again
        tag = '"%x-%x"' % (info.st_mtime_ns, info.st_size)
        if self.headers.get('If-None-Match') == tag:
            return self.reply(304, extra=[('Cache-Control', 'no-cache'), ('ETag', tag)])
        with open(full, 'rb') as f:
            body = f.read()
        kind = mimetypes.guess_type(full)[0] or 'application/octet-stream'
        if kind.startswith('text/') or kind.endswith(('javascript', 'json')):
            kind += '; charset=utf-8'
        extra = [('Cache-Control', 'no-cache'), ('ETag', tag), ('Accept-Ranges', 'bytes')]
        # Safari only plays audio from servers that can send part of a file.
        m = re.fullmatch(r'bytes=(\d*)-(\d*)', self.headers.get('Range', ''))
        if m and (m.group(1) or m.group(2)):
            size = len(body)
            if m.group(1):
                start, end = int(m.group(1)), min(int(m.group(2) or size - 1), size - 1)
            else:
                start, end = max(size - int(m.group(2)), 0), size - 1
            if start > end:
                return self.reply(416, extra=[('Content-Range', 'bytes */%d' % size)])
            extra.append(('Content-Range', 'bytes %d-%d/%d' % (start, end, size)))
            return self.reply(206, body[start:end + 1], kind, extra)
        self.reply(200, body, kind, extra)

    do_HEAD = do_GET

    def do_PUT(self):
        size = int(self.headers.get('Content-Length') or 0)
        if not self.is_local() or self.path != '/api/progress' or not 0 < size <= MAX_SAVE:
            self.close_connection = True
            return self.reply(403)
        body = self.rfile.read(size)
        try:
            if not isinstance(json.loads(body)['cards'], dict):
                raise ValueError
        except (ValueError, KeyError, TypeError):
            return self.reply(400)
        with LOCK:
            want = self.headers.get('If-Match')
            if want and want != saved()[1]:
                return self.reply(412)
            os.makedirs(os.path.dirname(SAVE), exist_ok=True)
            with open(SAVE + '.new', 'wb') as f:
                f.write(body)
                f.flush()
                os.fsync(f.fileno())
            os.replace(SAVE + '.new', SAVE)       # a crash can never leave half a file
            tag = saved()[1]
        self.reply(204, extra=[('ETag', tag)])

    def log_message(self, fmt, *args):
        pass


if __name__ == '__main__':
    try:
        server = ThreadingHTTPServer(('127.0.0.1', PORT), Handler)
    except OSError:
        sys.exit('Port %d is already in use - the app is probably running: http://localhost:%d' % (PORT, PORT))
    print('German flash cards: http://localhost:%d  (Ctrl+C stops it)' % PORT, flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
