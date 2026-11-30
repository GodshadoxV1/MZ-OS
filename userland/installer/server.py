#!/usr/bin/env python3
"""MZ userland installer: a small local web page around sti2dos_install.py.

Listens on 127.0.0.1 only. Shows the calculator (model, official version,
free slot), the apps of the project's library (library/ai, library/games) and
the ones added here, and installs MZ with the chosen apps in the
inactive slot. Same method as the PSP-OS installer.

  python3 userland/installer/server.py [--port 8766] [--no-browser]
"""

import argparse
import base64
import json
import mimetypes
import os
import socket
import threading
import webbrowser
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import unquote, urlsplit

import sti2dos_install as inst
import wallpaper

HERE = Path(__file__).resolve().parent
PROJECT = HERE.parent.parent
LIBRARY = [("ai", PROJECT / "library" / "ai"), ("game", PROJECT / "library" / "games"),
           ("mine", HERE / "apps")]
PAGE = HERE / "index.html"
MAX_UPLOAD = 6 * 1024 * 1024


def app_name(path):
    """The name the app shows (its .rodata.eadk_app_name), or None if not an EADK app.

    Read directly from the ELF section table, so that adding an app works without
    GNU Arm installed (objcopy is only needed later, to link the chosen apps)."""
    import struct
    try:
        data = Path(path).read_bytes()
        if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
            return None
        shoff, = struct.unpack_from("<I", data, 32)
        shentsize, shnum, shstrndx = struct.unpack_from("<HHH", data, 46)
        if shentsize < 40 or not shnum or shstrndx >= shnum:
            return None
        sections = [struct.unpack_from("<IIIIII", data, shoff + i * shentsize) for i in range(shnum)]
        names_offset = sections[shstrndx][4]
        for name, kind, _, _, offset, size in sections:
            end = data.index(b"\0", names_offset + name)
            if data[names_offset + name:end] == b".rodata.eadk_app_name" and kind != 8:  # 8 = NOBITS
                raw = data[offset:offset + size].split(b"\0")[0]
                return raw.decode("utf-8", "replace") or None
    except (OSError, struct.error, ValueError, IndexError):
        return None
    return None


_names = {}

def catalog_names():
    result = {}
    for kind, filename in (("ai", "ai.js"), ("game", "games.js")):
        manifest = PROJECT / "web" / "data" / filename
        records = json.loads(manifest.read_text(encoding="utf-8").split("=", 1)[1].strip().rstrip(";"))
        result.update({(kind, record["filename"]): record["title"] for record in records})
    return result


CATALOG_NAMES = catalog_names()


def library():
    items = []
    for kind, folder in LIBRARY:
        if not folder.exists():
            continue
        for p in sorted(folder.glob("*.nwa"), key=lambda p: p.name.lower()):
            key = (str(p), p.stat().st_mtime)
            name = CATALOG_NAMES.get((kind, p.name))
            if not name and key not in _names:
                _names[key] = app_name(p)
            items.append({"id": f"{kind}/{p.name}", "kind": kind, "file": p.name,
                          "name": name or _names.get(key) or p.stem, "size": p.stat().st_size})
    return items


def resolve(app_id):
    kind, _, name = app_id.partition("/")
    name = os.path.basename(unquote(name))
    for k, folder in LIBRARY:
        if k == kind and name.endswith(".nwa"):
            p = folder / name
            if p.exists():
                return p
    return None


class Job:
    def __init__(self):
        self.lock = threading.Lock()
        self.running, self.steps, self.log, self.result = False, [], [], None

    def snapshot(self):
        with self.lock:
            return {"running": self.running, "steps": list(self.steps),
                    "log": "\n".join(self.log[-300:]), "result": self.result}

    def step(self, label):
        with self.lock:
            if self.steps and self.steps[-1]["state"] == "running":
                self.steps[-1]["state"] = "done"
            self.steps.append({"label": label, "state": "running"})

    def write(self, text):
        with self.lock:
            self.log += [l.rstrip() for l in str(text).splitlines() if l.strip()]


JOB = Job()


def run_install(paths, confirmed_version, background=None, mode=None):
    try:
        inst.install(paths, log=JOB.write, step=JOB.step, confirmed_version=confirmed_version,
                     background=background, mode=mode)
        with JOB.lock:
            if JOB.steps:
                JOB.steps[-1]["state"] = "done"
            JOB.result = "ok"
    except Exception as e:  # surfaced to the page
        with JOB.lock:
            if JOB.steps:
                JOB.steps[-1]["state"] = "error"
            JOB.log.append("ERREUR : " + str(e))
            JOB.result = "error"
    finally:
        with JOB.lock:
            JOB.running = False


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send_json(self, data, code=200):
        body = json.dumps(data).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def same_origin(self):
        origin = self.headers.get("Origin")
        return origin is None or origin == f"http://{self.headers.get('Host', '')}"

    def do_GET(self):
        if self.path == "/":
            self.send_response(302)
            self.send_header("Location", "/web/index.html")
            self.end_headers()
            return
        public_path = unquote(urlsplit(self.path).path)
        if public_path == "/web/":
            public_path += "index.html"
        parts = public_path.lstrip("/").split("/")
        safe = all(part and not part.startswith(".") and "\\" not in part and ":" not in part for part in parts)
        public = (parts[0] == "web"
                  or len(parts) == 3 and parts[:2] in (["library", "games"], ["library", "ai"]) and parts[-1].endswith(".nwa")
                  or public_path in ("/tools/pdf_to_stidoc.py", "/userland/firmware/n0120/mz.A.dfu", "/userland/firmware/n0120/mz.B.dfu")
                  or public_path in tuple("/firmware/sti2d-play-source-v1/customize/ld/" + f
                                          for f in ("ld.js", "ld.wasm", "objcopy.js", "objcopy.wasm")))
        if safe and public:
            resource = PROJECT.joinpath(*parts).resolve()
            if not resource.is_relative_to(PROJECT) or not resource.is_file():
                return self.send_json({"error": "not found"}, 404)
            body = resource.read_bytes()
            if public_path == "/web/index.html":
                body = body.replace(b'<html ', b'<html data-local-installer ', 1)
            self.send_response(200)
            self.send_header("Content-Type", mimetypes.guess_type(resource.name)[0] or "application/octet-stream")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        if urlsplit(self.path).path in ("/install", "/index.html"):
            body = PAGE.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)
        elif self.path == "/api/status":
            busy = JOB.snapshot()["running"]
            calc = {"connected": None} if busy else inst.status()
            self.send_json({"calculator": calc, "apps": library(), "capacity": calc.get("appCapacity"),
                            "sector": inst.link_apps.SECTOR})
        elif self.path == "/api/job":
            self.send_json(JOB.snapshot())
        else:
            self.send_json({"error": "not found"}, 404)

    def do_POST(self):
        if not self.same_origin():
            return self.send_json({"error": "forbidden"}, 403)
        try:
            length = int(self.headers.get("Content-Length", "0"))
        except ValueError:
            return self.send_json({"error": "Longueur de requête invalide."}, 400)
        if self.path == "/api/wallpaper":
            if not 0 < length <= 65536:
                return self.send_json({"error": "Choisis une image STIMG de 64 Ko maximum."}, 400)
            try:
                resource = wallpaper.decode(self.rfile.read(length).decode("utf-8-sig"))
            except ValueError as error:
                return self.send_json({"error": str(error)}, 400)
            return self.send_json({"pixels": base64.b64encode(resource).decode("ascii")})
        if self.path == "/api/install":
            if not 0 < length <= 128 * 1024:
                return self.send_json({"error": "Demande trop volumineuse ou vide."}, 400)
            try:
                request = json.loads(self.rfile.read(length))
                if not isinstance(request, dict):
                    raise ValueError("Demande invalide.")
                background = wallpaper.decode(request["wallpaper"]) if request.get("wallpaper") is not None else None
                # "image" (the included or imported STIMG), "logo" (MZ turning), "chess" or "mzhands"
                choice = request.get("wallpaperMode", "mzhands" if background is None else "image")
                if choice not in wallpaper.MODES or (choice != "image" and background is not None):
                    raise ValueError("Choisis un seul fond d’écran pour l’installation.")
                mode = wallpaper.MODES[choice]
            except (ValueError, TypeError) as error:
                return self.send_json({"error": str(error)}, 400)
            ids = request.get("apps", [])
            if not isinstance(ids, list) or not all(isinstance(i, str) for i in ids):
                return self.send_json({"error": "Liste d’apps invalide."}, 400)
            confirmed_version = request.get("confirmedVersion")
            if confirmed_version is not None and not isinstance(confirmed_version, str):
                return self.send_json({"error": "Version Epsilon invalide."}, 400)
            paths = [resolve(i) for i in ids]
            if any(p is None for p in paths):
                return self.send_json({"error": "App introuvable."}, 400)
            with JOB.lock:
                if JOB.running:
                    return self.send_json({"error": "Installation déjà en cours."}, 409)
                JOB.running, JOB.steps, JOB.log, JOB.result = True, [], [], None
            threading.Thread(target=run_install, args=([str(p) for p in paths], confirmed_version, background, mode), daemon=True).start()
            return self.send_json({"started": True})
        if self.path == "/api/apps":
            name = os.path.basename(unquote(self.headers.get("X-Filename", "")))
            if not name.lower().endswith(".nwa") or name.startswith("."):
                return self.send_json({"error": "Seuls les fichiers .nwa sont acceptés."}, 400)
            if length <= 0 or length > MAX_UPLOAD:
                return self.send_json({"error": "Fichier vide ou trop gros (6 Mo max)."}, 400)
            data = self.rfile.read(length)
            if data[:4] != b"\x7fELF" or data[4] != 1 or int.from_bytes(data[18:20], "little") != 40:
                return self.send_json({"error": "Ce n'est pas un ELF ARM 32 bits (.nwa)."}, 400)
            (HERE / "apps").mkdir(exist_ok=True)
            target = HERE / "apps" / name
            target.write_bytes(data)
            if app_name(target) is None:
                target.unlink()
                return self.send_json({"error": "Pas une app NumWorks (aucun nom d'app EADK)."}, 400)
            return self.send_json({"ok": True})
        self.send_json({"error": "not found"}, 404)

    def do_DELETE(self):
        if not self.same_origin():
            return self.send_json({"error": "forbidden"}, 403)
        if self.path.startswith("/api/apps/mine/"):
            p = resolve("mine/" + self.path[len("/api/apps/mine/"):])
            if p is None:
                return self.send_json({"error": "App introuvable."}, 404)
            p.unlink()
            return self.send_json({"ok": True})
        self.send_json({"error": "not found"}, 404)


class LocalServer(ThreadingHTTPServer):
    allow_reuse_address = os.name != "nt"
    allow_reuse_port = False

    def handle_error(self, request, client_address):
        # The browser closed the tab, reloaded or gave up while the calculator answered slowly:
        # nothing to report, the next request starts again.
        import sys
        if isinstance(sys.exc_info()[1], (ConnectionAbortedError, ConnectionResetError, BrokenPipeError)):
            return
        super().handle_error(request, client_address)

    def server_bind(self):
        if os.name == "nt":
            self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_EXCLUSIVEADDRUSE, 1)
        super().server_bind()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int)
    ap.add_argument("--portal", action="store_true", help="Ouvrir le portail et son installateur ensemble")
    ap.add_argument("--no-browser", action="store_true")
    a = ap.parse_args()
    port = a.port if a.port is not None else (8000 if a.portal else 8766)
    try:
        server = LocalServer(("127.0.0.1", port), Handler)
    except OSError:
        if a.port is not None:
            raise
        server = LocalServer(("127.0.0.1", 0), Handler)
    landing = "/web/" if a.portal else "/install"
    url = f"http://127.0.0.1:{server.server_port}{landing}"
    print(f"Installateur MZ : {url}  (Ctrl+C pour quitter)")
    if not a.no_browser:
        threading.Timer(0.5, lambda: webbrowser.open(url)).start()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
