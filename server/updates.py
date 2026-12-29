#!/usr/bin/env python3
"""The update server of LaLlauncher: serves the version list, modpacks and launcher downloads.

Runs on the owner's server, behind a proxy with HTTPS, with nothing but the Python standard library. See docs/specs/hosting.md.

Reading is open to everybody:
  /                          download page for friends
  /catalog/...               a copy of catalog/ in the repository
  /launcher/releases.json    what the Windows and Linux updater reads
  /launcher/latest/NAME      a file of the newest launcher
  /launcher/VERSION/NAME     a file of that launcher

Writing needs a token that GitHub gives to this repository's own workflows, so there is no password to keep or to leak:
  HEAD /api/blob/SHA256      is this file there?
  PUT /api/blob/SHA256?offset=N&total=N      upload one file, in parts if it is large
  POST /api/publish              put uploaded files online, all at once

Files are kept by checksum in DATA/blobs, and DATA/site.json says which address shows which file. Addresses from the
internet are only ever looked up in that list and never used as a path on the disk.
"""
import argparse
import base64
import hashlib
import html
import json
import mimetypes
import os
import pathlib
import re
import shutil
import threading
import time
import urllib.parse
import urllib.request
from email.utils import formatdate
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ISSUER = "https://token.actions.githubusercontent.com"
MAX_PART = 100 * 1000 * 1000  # proxies often refuse larger uploads
MAX_FILE = 1000 * 1000 * 1000
MAX_JSON = 4 * 1000 * 1000
MIN_FREE = 5 * 1000 * 1000 * 1000  # always leave this much of the disk to the other services
KEEP_RELEASES = 3
SHA256 = re.compile(r"[0-9a-f]{64}")
VERSION = re.compile(r"[0-9]{1,6}\.[0-9]{1,6}\.[0-9]{1,6}")
CHUNK = 256 * 1024
DOWNLOADS = (
    ("Windows", r"-Windows-MSVC-Setup-.*\.exe"),
    ("Mac", r"-macOS-.*\.dmg"),
    ("Linux", r"-Linux-x86_64\.AppImage"),
)


class Refused(Exception):
    def __init__(self, status, message):
        super().__init__(message)
        self.status = status


def unbase64(text):
    return base64.urlsafe_b64decode(text + "=" * (-len(text) % 4))


class Tokens:
    """Checks the tokens GitHub signs for workflows (OpenID Connect, RS256)."""

    def __init__(self, audience, repository, keys_url):
        self.audience, self.repository, self.keys_url = audience, repository, keys_url
        self.keys, self.loaded, self.lock = {}, 0.0, threading.Lock()

    def key(self, key_id):
        with self.lock:
            if key_id not in self.keys and time.time() - self.loaded > 60:
                self.loaded = time.time()
                with urllib.request.urlopen(self.keys_url, timeout=15) as reply:
                    keys = json.loads(reply.read(MAX_JSON))["keys"]
                self.keys = {
                    k["kid"]: (int.from_bytes(unbase64(k["n"])), int.from_bytes(unbase64(k["e"])))
                    for k in keys if k.get("kty") == "RSA"
                }
            return self.keys.get(key_id)

    def check(self, header):
        """Returns the git ref the workflow runs for."""
        try:
            scheme, token = header.split(" ")
            head, body, signature = token.split(".")
            info, claims = json.loads(unbase64(head)), json.loads(unbase64(body))
            if scheme != "Bearer" or info["alg"] != "RS256":
                raise ValueError
            modulus, exponent = self.key(info["kid"])
            size = (modulus.bit_length() + 7) // 8
            digest = hashlib.sha256(f"{head}.{body}".encode()).digest()
            tail = bytes.fromhex("3031300d060960864801650304020105000420") + digest
            expected = b"\x00\x01" + b"\xff" * (size - len(tail) - 3) + b"\x00" + tail
            raw = unbase64(signature)
            number = int.from_bytes(raw)
            if size < 256 or len(raw) != size or number >= modulus:
                raise ValueError
            if pow(number, exponent, modulus).to_bytes(size) != expected:
                raise ValueError
            now = time.time()
            if not claims["nbf"] - 60 <= now <= claims["exp"] + 60:
                raise ValueError
            if (claims["iss"], claims["aud"], claims["repository"]) != (ISSUER, self.audience, self.repository):
                raise ValueError
            return str(claims["ref"])
        except OSError:
            raise Refused(503, "cannot reach GitHub to check the token") from None
        except Exception:  # whatever is wrong with a token, the answer is the same
            raise Refused(401, "a valid token is needed") from None


class Store:
    def __init__(self, folder):
        self.folder = pathlib.Path(folder)
        self.blobs = self.folder / "blobs"
        self.blobs.mkdir(parents=True, exist_ok=True)
        for leftover in self.blobs.glob("upload-*"):
            leftover.unlink()
        self.lock = threading.Lock()
        self.file = self.folder / "site.json"
        self.site = json.loads(self.file.read_text("utf-8")) if self.file.exists() else {"catalog": {}, "releases": []}

    def blob(self, sha256):
        return self.blobs / sha256

    def upload(self, sha256, stream, length, offset, total):
        """Saves one part of a file. Returns whether the file is complete."""
        if shutil.disk_usage(self.folder).free - length < MIN_FREE:
            raise Refused(507, "the disk is almost full")
        part = self.blobs / f"upload-{sha256}"
        if offset and (not part.exists() or part.stat().st_size < offset):
            raise Refused(409, "an earlier part is missing")
        with part.open("r+b" if offset else "wb") as out:
            out.truncate(offset)  # a part that is sent again replaces the first try
            out.seek(offset)
            left = length
            while left:
                data = stream.read(min(CHUNK, left))
                if not data:
                    raise Refused(400, "the upload stopped early")
                out.write(data)
                left -= len(data)
        if offset + length < total:
            return False
        with part.open("rb") as file:
            matches = hashlib.file_digest(file, "sha256").hexdigest() == sha256
        if not matches:
            part.unlink()
            raise Refused(400, "the checksum does not match")
        os.replace(part, self.blob(sha256))
        return True

    def entries(self, files):
        if not isinstance(files, dict) or not files:
            raise Refused(400, "no files")
        result = {}
        for path, sha256 in files.items():
            if not SHA256.fullmatch(str(sha256)) or not self.blob(sha256).is_file():
                raise Refused(409, f"{path} was not uploaded")
            result[path] = {"sha256": sha256, "size": self.blob(sha256).stat().st_size}
        return result

    def publish(self, request, ref):
        with self.lock:
            site = dict(self.site)
            if request.get("area") == "catalog":
                if ref != "refs/heads/main":
                    raise Refused(403, "the version list is published from main only")
                files = self.entries(request.get("files"))
                try:
                    versions = json.loads(self.blob(files["catalog.json"]["sha256"]).read_bytes())["versions"]
                except (KeyError, ValueError, TypeError):
                    versions = None
                if not versions:
                    raise Refused(400, "catalog.json is missing or has no versions")
                site["catalog"] = files
            elif request.get("area") == "launcher":
                version = str(request.get("version"))
                if not VERSION.fullmatch(version) or ref != f"refs/tags/{version}":
                    raise Refused(403, "a launcher is published from the tag with its version only")
                files = self.entries(request.get("files"))
                if any("/" in name for name in files):
                    raise Refused(400, "launcher files cannot be in folders")
                release = {"version": version, "date": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()), "files": files}
                others = [r for r in site["releases"] if r["version"] != version]
                newest = sorted([release, *others], key=lambda r: [int(n) for n in r["version"].split(".")], reverse=True)
                site["releases"] = newest[:KEEP_RELEASES]
            else:
                raise Refused(400, "unknown area")

            temporary = self.file.with_suffix(".new")
            temporary.write_text(json.dumps(site, indent=1), "utf-8")
            os.replace(temporary, self.file)
            self.site = site
            self.clean()

    def clean(self):
        """Removes files that no address shows, except new ones that a running upload may still need."""
        used = {f["sha256"] for f in self.site["catalog"].values()}
        used |= {f["sha256"] for r in self.site["releases"] for f in r["files"].values()}
        for blob in self.blobs.iterdir():
            if blob.name not in used and time.time() - blob.stat().st_mtime > 24 * 3600:
                blob.unlink(missing_ok=True)

    def find(self, path):
        area, _, rest = path.partition("/")
        if area == "catalog":
            return self.site["catalog"].get(rest)
        if area == "launcher":
            version, _, name = rest.partition("/")
            for release in self.site["releases"]:
                if version in ("latest", release["version"]):
                    return release["files"].get(name)
        return None


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    server_version = "LaLlauncher"
    sys_version = ""
    timeout = 60

    def store(self):
        return self.server.store

    def path_only(self):
        return urllib.parse.unquote(urllib.parse.urlsplit(self.path).path).lstrip("/")

    def answer(self, status, body=b"", kind="text/plain; charset=utf-8", headers=()):
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("X-Content-Type-Options", "nosniff")
        for name, value in headers:
            self.send_header(name, value)
        if self.close_connection:
            self.send_header("Connection", "close")
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def guarded(self, action):
        try:
            action()
        except Refused as problem:
            self.close_connection = True  # the rest of a refused upload was not read
            self.answer(problem.status, f"{problem}\n".encode())
        except (ConnectionError, TimeoutError):
            self.close_connection = True

    def do_GET(self):
        self.guarded(self.read)

    do_HEAD = do_GET

    def do_PUT(self):
        self.guarded(self.upload)

    def do_POST(self):
        self.guarded(self.publish)

    def read(self):
        path = self.path_only()
        fresh = [("Cache-Control", "no-cache")]
        if path == "":
            self.answer(200, self.page(), "text/html; charset=utf-8", fresh)
        elif path == "launcher/releases.json":
            self.answer(200, json.dumps(self.releases()).encode(), "application/json", fresh)
        elif path.startswith("api/blob/") and self.command == "HEAD":
            self.server.tokens.check(self.headers.get("Authorization", ""))
            sha256 = path.removeprefix("api/blob/")
            self.answer(200 if SHA256.fullmatch(sha256) and self.store().blob(sha256).is_file() else 404)
        elif entry := self.store().find(path):
            self.send_file(path, entry)
        else:
            raise Refused(404, "not found")

    def send_file(self, path, entry):
        size, etag = entry["size"], f'"{entry["sha256"]}"'
        fixed = path.startswith("launcher/") and not path.startswith("launcher/latest/")
        headers = [
            ("ETag", etag),
            ("Accept-Ranges", "bytes"),
            ("Cache-Control", "public, max-age=86400" if fixed else "no-cache"),
        ]
        if self.headers.get("If-None-Match") == etag:
            self.send_response(304)
            for name, value in headers:
                self.send_header(name, value)
            self.end_headers()
            return

        start, end, status = 0, size - 1, 200
        wanted = re.fullmatch(r"bytes=(\d*)-(\d*)", self.headers.get("Range", ""))
        if wanted and any(wanted.groups()) and self.headers.get("If-Range", etag) == etag:
            first, last = wanted.groups()
            start = int(first) if first else max(0, size - int(last))
            end = min(int(last), size - 1) if first and last else size - 1
            if start > end:
                self.answer(416, headers=[("Content-Range", f"bytes */{size}")])
                return
            status = 206
            headers.append(("Content-Range", f"bytes {start}-{end}/{size}"))

        with self.store().blob(entry["sha256"]).open("rb") as file:
            self.send_response(status)
            self.send_header("Content-Type", mimetypes.guess_type(path)[0] or "application/octet-stream")
            self.send_header("Content-Length", str(end - start + 1))
            self.send_header("X-Content-Type-Options", "nosniff")
            for name, value in headers:
                self.send_header(name, value)
            self.end_headers()
            if self.command == "HEAD":
                return
            file.seek(start)
            left = end - start + 1
            while left:
                data = file.read(min(CHUNK, left))
                self.wfile.write(data)
                left -= len(data)

    def length(self, limit):
        try:
            length = int(self.headers["Content-Length"])
        except (TypeError, ValueError):
            raise Refused(411, "the length is missing") from None
        if not 0 <= length <= limit:
            raise Refused(413, "too large")
        return length

    def upload(self):
        self.server.tokens.check(self.headers.get("Authorization", ""))
        area, _, sha256 = self.path_only().rpartition("/")
        if area != "api/blob" or not SHA256.fullmatch(sha256):
            raise Refused(404, "not found")
        length = self.length(MAX_PART)
        query = urllib.parse.parse_qs(urllib.parse.urlsplit(self.path).query)
        numbers = query.get("offset", ["0"])[0], query.get("total", [str(length)])[0]
        if not all(re.fullmatch(r"[0-9]{1,12}", n) for n in numbers):
            raise Refused(400, "wrong offset or total")
        offset, total = map(int, numbers)
        if offset + length > total or total > MAX_FILE:
            raise Refused(413, "too large")
        done = self.store().upload(sha256, self.rfile, length, offset, total)
        self.answer(201 if done else 202, b"saved\n")

    def publish(self):
        ref = self.server.tokens.check(self.headers.get("Authorization", ""))
        if self.path_only() != "api/publish":
            raise Refused(404, "not found")
        try:
            request = json.loads(self.rfile.read(self.length(MAX_JSON)))
        except ValueError:
            request = None
        if not isinstance(request, dict):
            raise Refused(400, "not a JSON object")
        self.store().publish(request, ref)
        self.answer(200, b"published\n")

    def releases(self):
        """The part of GitHub's release list that Prism's updater reads."""
        result = []
        for release in self.store().site["releases"]:
            number = int("".join(f"{int(n):06d}" for n in release["version"].split(".")[1:]))
            date = release["date"]
            assets = [
                {
                    "id": index,
                    "name": name,
                    "label": "",
                    "content_type": "application/octet-stream",
                    "size": file["size"],
                    "created_at": date,
                    "updated_at": date,
                    "browser_download_url": f"{self.server.url}/launcher/{release['version']}/{urllib.parse.quote(name)}",
                }
                for index, (name, file) in enumerate(release["files"].items(), 1)
            ]
            result.append({
                "id": number % 2_000_000_000, "name": f"LaLlauncher {release['version']}", "tag_name": release["version"],
                "created_at": date, "published_at": date, "draft": False, "prerelease": False, "body": "", "assets": assets,
            })
        return result

    def page(self):
        links = ""
        for release in self.store().site["releases"][:1]:
            for system, pattern in DOWNLOADS:
                for name in release["files"]:
                    if re.fullmatch(f"LaLlauncher{pattern}", name):
                        address = f"/launcher/{release['version']}/{urllib.parse.quote(name)}"
                        links += f'<a href="{html.escape(address)}">{system}</a>'
        text = "Pick your computer, install, sign in, play." if links else "The first version is on its way."
        return f"""<!doctype html><html lang="en"><meta charset="utf-8"><title>LaLlauncher</title>
<meta name="viewport" content="width=device-width, initial-scale=1"><style>
body{{font:18px system-ui,sans-serif;background:#fff5f8;color:#4a3342;display:grid;place-content:center;min-height:100vh;
margin:0;padding:24px;box-sizing:border-box;text-align:center}}
a{{display:inline-block;margin:6px;padding:14px 26px;border-radius:16px;background:#c93f72;color:#fff;text-decoration:none;
font-weight:600}}a:focus-visible{{outline:3px solid #4a3342;outline-offset:3px}}</style>
<h1>LaLlauncher</h1><p>{text}</p><p>{links}</p></html>""".encode()

    def log_message(self, form, *args):
        print(f"{formatdate(usegmt=True)} {form % args}", flush=True)


def main():
    parser = argparse.ArgumentParser(description="The update server of LaLlauncher")
    parser.add_argument("--data", default=os.environ.get("LAL_DATA", "data"))
    parser.add_argument("--host", default=os.environ.get("LAL_HOST", "127.0.0.1"))
    parser.add_argument("--port", type=int, default=int(os.environ.get("LAL_PORT", "8090")))
    parser.add_argument("--url", default=os.environ.get("LAL_URL", "https://launcher.eblalka.org"))
    parser.add_argument("--repository", default="LolenkoAndrew/LaLlauncher")
    parser.add_argument("--keys-url", default=f"{ISSUER}/.well-known/jwks", help="for tests")
    options = parser.parse_args()
    server = ThreadingHTTPServer((options.host, options.port), Handler)
    server.daemon_threads = True
    server.url = options.url.rstrip("/")
    server.store = Store(options.data)
    server.tokens = Tokens(server.url, options.repository, options.keys_url)
    print(f"LaLlauncher update server on {options.host}:{options.port}", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
