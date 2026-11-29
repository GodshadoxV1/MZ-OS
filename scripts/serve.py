#!/usr/bin/env python3
"""Serve only the MZ portal assets and downloads.

This is a convenience server, not a production-grade hosting stack. It deliberately
refuses access to firmware sources, Epsilon source, docs, tests, messaging internals,
configuration files and other project directories. Browser-delivered portal code is
still inspectable by design; keep secrets and proprietary server logic off the client.
"""
import argparse
import http.server
import os
import posixpath
import socket
import socketserver
import threading
import webbrowser
from urllib.parse import unquote, urlsplit
from urllib.request import urlopen

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def allowed(path):
    path = posixpath.normpath('/' + path.lstrip('/'))
    parts = [x for x in path.split('/') if x]
    if not parts or any(x.startswith('.') for x in parts):
        return False
    if parts[0] == 'web':
        return True  # Frontend files must be delivered to the browser to run.
    if parts == ['tools', 'pdf_to_stidoc.py']:
        return True
    if parts[0] == 'library' and len(parts) == 3 and parts[1] in ('games', 'ai'):
        return parts[2].lower().endswith('.nwa')
    if parts[:3] == ['userland', 'firmware', 'n0120'] and len(parts) == 4:
        return parts[3] in ('mz.A.dfu', 'mz.B.dfu')
    # GNU ld and objcopy as WebAssembly: the browser installer links the chosen apps
    if parts[:4] == ['firmware', 'sti2d-play-source-v1', 'customize', 'ld'] and len(parts) == 5:
        return parts[4] in ('ld.js', 'ld.wasm', 'objcopy.js', 'objcopy.wasm')
    return False


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = dict(http.server.SimpleHTTPRequestHandler.extensions_map)
    extensions_map.update({'.webmanifest': 'application/manifest+json', '.js': 'text/javascript', '.css': 'text/css', '.svg': 'image/svg+xml', '.nwa': 'application/octet-stream', '.dfu': 'application/octet-stream', '.wasm': 'application/wasm', '.py': 'application/octet-stream'})

    def __init__(self, *args, **kwargs):
        super().__init__(*args, directory=ROOT, **kwargs)

    def list_directory(self, path):
        self.send_error(403, 'Directory listing disabled')
        return None

    def do_GET(self):
        if urlsplit(self.path).path == '/':
            self.send_response(302)
            self.send_header('Location', '/web/')
            self.end_headers()
            return
        super().do_GET()

    def do_HEAD(self):
        if urlsplit(self.path).path == '/':
            self.send_response(302)
            self.send_header('Location', '/web/')
            self.end_headers()
            return
        super().do_HEAD()

    def translate_path(self, path):
        raw = unquote(urlsplit(path).path)
        if any(ch in raw for ch in ('\\', ':', '\x00')) or '..' in raw.split('/'):
            return os.path.join(ROOT, '__mz_forbidden__')
        clean = posixpath.normpath('/' + raw.lstrip('/'))
        if clean == '/':
            return os.path.join(ROOT, 'web', 'index.html')
        if not allowed(clean):
            return os.path.join(ROOT, '__sti2d_forbidden__')
        return os.path.join(ROOT, *[x for x in clean.split('/') if x])

    def end_headers(self):
        self.send_header('Cache-Control', 'no-cache')
        self.send_header('X-Content-Type-Options', 'nosniff')
        self.send_header('Referrer-Policy', 'strict-origin-when-cross-origin')
        self.send_header('X-Frame-Options', 'DENY')
        self.send_header('Permissions-Policy', 'camera=(), microphone=(), geolocation=()')
        super().end_headers()

    def log_message(self, fmt, *args):
        pass


def lan_address():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(('10.255.255.255', 1))
        return s.getsockname()[0]
    except OSError:
        return None
    finally:
        s.close()


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description='Serveur du portail MZ')
    parser.add_argument('port', type=int, nargs='?')
    parser.add_argument('--open-browser', action='store_true')
    args = parser.parse_args()
    host = '127.0.0.1' if args.open_browser else '0.0.0.0'
    port = args.port if args.port is not None else 8000
    try:
        httpd = Server((host, port), Handler)
    except OSError:
        if not args.open_browser:
            raise
        url = f'http://127.0.0.1:{port}/web/'
        try:
            with urlopen(url, timeout=2) as response:
                existing = response.read(32768)
        except OSError:
            existing = b''
        if b'<title>MZ-OS</title>' not in existing or b'assets/js/app.js' not in existing:
            parser.exit(1, f'Le port {port} est indisponible.\n')
        webbrowser.open(url)
        parser.exit()
    with httpd:
        port = httpd.server_port
        url = f'http://127.0.0.1:{port}/web/'
        print('MZ-OS : portail en ligne (serveur de développement)')
        print(f'  Sur cet ordinateur : {url}', flush=True)
        if args.open_browser:
            threading.Thread(target=webbrowser.open, args=(url,), daemon=True).start()
        ip = None if args.open_browser else lan_address()
        if ip:
            print(f'  Sur un téléphone du même Wi-Fi : http://{ip}:{port}/web/')
        print('  Accès limité aux fichiers publics nécessaires au portail.')
        print('  Pour une mise en ligne publique, utiliser un hébergement HTTPS avec configuration serveur adaptée.')
        print('Ctrl+C pour arrêter.')
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            pass
