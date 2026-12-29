"""Tests of the update server and tools/publish.py: python3 server/test_updates.py (needs openssl)."""
import base64
import hashlib
import http.client
import http.server
import json
import os
import pathlib
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import urllib.parse

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import updates  # noqa: E402

REPO = "LolenkoAndrew/LaLlauncher"


def b64(data):
    return base64.urlsafe_b64encode(data).rstrip(b"=").decode()


def openssl(*args, data=None):
    return subprocess.run(["openssl", *args], input=data, check=True, capture_output=True).stdout


class GitHub(http.server.BaseHTTPRequestHandler):
    """Stands in for GitHub: hands out the public key and tokens."""

    def do_GET(self):
        url = urllib.parse.urlsplit(self.path)
        if url.path == "/keys":
            reply = {"keys": [{"kid": "k1", "kty": "RSA", "n": self.server.modulus, "e": "AQAB"}]}
        else:
            audience = urllib.parse.parse_qs(url.query)["audience"][0]
            reply = {"value": self.server.test.token(ref=self.server.ref, aud=audience)}
        self.send_response(200)
        self.end_headers()
        self.wfile.write(json.dumps(reply).encode())

    def log_message(self, *args):
        pass


class UpdatesTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.folder = pathlib.Path(folder.name)
        self.key = str(self.folder / "key.pem")
        openssl("genrsa", "-out", self.key, "2048")
        modulus = openssl("rsa", "-in", self.key, "-noout", "-modulus").decode().strip().split("=")[1]

        self.github = self.serve(http.server.ThreadingHTTPServer(("127.0.0.1", 0), GitHub))
        self.github.modulus, self.github.test, self.github.ref = b64(bytes.fromhex(modulus)), self, "refs/heads/main"

        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), updates.Handler)
        self.url = self.server.url = f"http://127.0.0.1:{self.server.server_port}"
        self.server.store = updates.Store(self.folder / "data")
        self.server.tokens = updates.Tokens(self.url, REPO, f"http://127.0.0.1:{self.github.server_port}/keys")
        self.serve(self.server)
        updates.Handler.log_message = lambda *args: None

    def serve(self, server):
        server.daemon_threads = True
        threading.Thread(target=server.serve_forever, daemon=True).start()
        self.addCleanup(server.server_close)
        self.addCleanup(server.shutdown)
        return server

    def token(self, alg="RS256", kid="k1", **changes):
        claims = {"iss": updates.ISSUER, "aud": self.url, "repository": REPO, "ref": "refs/heads/main",
                  "nbf": time.time() - 5, "exp": time.time() + 300, **changes}
        text = b64(json.dumps({"alg": alg, "kid": kid}).encode()) + "." + b64(json.dumps(claims).encode())
        return text + "." + b64(openssl("dgst", "-sha256", "-sign", self.key, data=text.encode()))

    def ask(self, method, path, body=None, token=None, **headers):
        connection = http.client.HTTPConnection("127.0.0.1", self.server.server_port, timeout=10)
        if token:
            headers["Authorization"] = "Bearer " + token
        connection.request(method, path, body, {k.replace("_", "-"): v for k, v in headers.items()})
        reply = connection.getresponse()
        data = reply.read()
        connection.close()
        return reply.status, data, reply.headers

    def put(self, data):
        sha256 = hashlib.sha256(data).hexdigest()
        self.assertEqual(self.ask("PUT", f"/api/blob/{sha256}", data, self.token())[0], 201)
        return sha256

    def publish(self, request, **claims):
        return self.ask("POST", "/api/publish", json.dumps(request), self.token(**claims))[0]

    def test_tokens(self):
        path = "/api/blob/" + "0" * 64
        good = self.token()
        self.assertEqual(self.ask("HEAD", path, token=good)[0], 404)
        head, body, signature = good.split(".")
        forged = b64(json.dumps({**json.loads(updates.unbase64(body)), "ref": "refs/tags/9.9.9"}).encode())
        for name, bad in {
            "none": None,
            "junk": "abc",
            "changed": f"{head}.{forged}.{signature}",
            "unsigned": f"{head}.{body}.",
            "no alg": self.token(alg="none"),
            "other key": self.token(kid="k2"),
            "expired": self.token(exp=time.time() - 100),
            "future": self.token(nbf=time.time() + 100),
            "other repository": self.token(repository="someone/LaLlauncher"),
            "other audience": self.token(aud="https://example.com"),
            "other issuer": self.token(iss="https://example.com"),
        }.items():
            with self.subTest(name):
                self.assertEqual(self.ask("HEAD", path, token=bad)[0], 401)
                self.assertEqual(self.ask("PUT", path, b"x", bad)[0], 401)
                self.assertEqual(self.ask("POST", "/api/publish", b"{}", bad)[0], 401)

    def test_catalog(self):
        self.assertEqual(self.ask("GET", "/catalog/catalog.json")[0], 404)
        listing = self.put(b'{"versions": [1]}')
        mod = self.put(b"0123456789")
        files = {"catalog.json": listing, "packs/a b/x.jar": mod}
        self.assertEqual(self.publish({"area": "catalog", "files": files}, ref="refs/heads/other"), 403)
        self.assertEqual(self.publish({"area": "catalog", "files": {**files, "y": "1" * 64}}), 409)
        self.assertEqual(self.publish({"area": "catalog", "files": {"catalog.json": mod}}), 400)
        self.assertEqual(self.publish({"area": "catalog", "files": files}), 200)
        status, data, headers = self.ask("GET", "/catalog/catalog.json")
        self.assertEqual((status, data, headers["Cache-Control"]), (200, b'{"versions": [1]}', "no-cache"))
        self.assertEqual(self.ask("GET", "/catalog/catalog.json", If_None_Match=headers["ETag"])[0], 304)

        address = "/catalog/packs/a%20b/x.jar"
        for wanted, expected in {"bytes=2-4": b"234", "bytes=7-": b"789", "bytes=-2": b"89", "bytes=8-99": b"89"}.items():
            status, data, _ = self.ask("GET", address, Range=wanted)
            self.assertEqual((status, data), (206, expected))
        self.assertEqual(self.ask("GET", address, Range="bytes=10-")[0], 416)
        self.assertEqual(self.ask("GET", address, Range="bytes=0-1,4-5")[1], b"0123456789")
        self.assertEqual(self.ask("HEAD", address)[2]["Content-Length"], "10")
        for bad in ("/catalog/../site.json", "/catalog/%2e%2e/site.json", "//etc/passwd", "/blobs/" + mod, "/catalog/"):
            self.assertEqual(self.ask("GET", bad)[0], 404)

        # a restart shows the same files
        self.assertEqual(updates.Store(self.folder / "data").find("catalog/packs/a b/x.jar")["size"], 10)

    def test_uploads(self):
        self.assertEqual(self.ask("PUT", "/api/blob/" + "0" * 64, b"x", self.token())[0], 400)
        self.assertEqual(self.ask("PUT", "/api/blob/../../x", b"x", self.token())[0], 404)
        status = self.ask("PUT", "/api/blob/" + "0" * 64, token=self.token(), Content_Length=str(10**9))[0]
        self.assertEqual(status, 413)
        self.assertEqual(list((self.folder / "data/blobs").iterdir()), [])

    def test_upload_in_parts(self):
        address = "/api/blob/" + hashlib.sha256(b"0123456789").hexdigest()

        def part(offset, data, total=10):
            return self.ask("PUT", f"{address}?offset={offset}&total={total}", data, self.token())[0]

        self.assertEqual(part(4, b"456"), 409)
        self.assertEqual(part(0, b"01xx"), 202)
        self.assertEqual(part(2, b"2345"), 202)  # sent again after a broken connection
        self.assertEqual(part(8, b"89"), 409)
        self.assertEqual(self.ask("HEAD", address, token=self.token())[0], 404)
        self.assertEqual(part(6, b"67890"), 413)
        self.assertEqual(part(0, b"0", 10**10), 413)
        self.assertEqual(part("-1", b"0"), 400)
        self.assertEqual(part(6, b"6789"), 201)
        self.assertEqual(self.ask("HEAD", address, token=self.token())[0], 200)

    def test_releases(self):
        self.assertIn(b"on its way", self.ask("GET", "/")[1])
        for version in ("0.1.0", "0.2.0", "0.10.0", "0.9.0"):
            files = {f"LaLlauncher-macOS-{version}.dmg": self.put(version.encode()), "appcast.xml": self.put(b"feed" + version.encode())}
            request = {"area": "launcher", "version": version, "files": files}
            self.assertEqual(self.publish(request), 403)
            self.assertEqual(self.publish(request, ref=f"refs/tags/{version}"), 200)
        releases = json.loads(self.ask("GET", "/launcher/releases.json")[1])
        self.assertEqual([r["tag_name"] for r in releases], ["0.10.0", "0.9.0", "0.2.0"])
        address = releases[0]["assets"][0]["browser_download_url"].removeprefix(self.url)
        self.assertEqual(self.ask("GET", address)[1], b"0.10.0")
        self.assertEqual(self.ask("GET", "/launcher/latest/appcast.xml")[1], b"feed0.10.0")
        self.assertIn(b"LaLlauncher-macOS-0.10.0.dmg", self.ask("GET", "/")[1])

    def test_old_files_are_removed(self):
        first, second = self.put(b'{"versions": [1]}'), self.put(b'{"versions": [2]}')
        self.publish({"area": "catalog", "files": {"catalog.json": first}})
        blobs = self.folder / "data/blobs"
        for name in (first, second):
            os.utime(blobs / name, (1, 1))
        self.publish({"area": "catalog", "files": {"catalog.json": second}})
        self.assertEqual([b.name for b in blobs.iterdir()], [second])

    def test_publish_tool(self):
        environment = {**os.environ, "LAL_URL": self.url, "LAL_PART": "1000", "ACTIONS_ID_TOKEN_REQUEST_TOKEN": "x",
                       "ACTIONS_ID_TOKEN_REQUEST_URL": f"http://127.0.0.1:{self.github.server_port}/token?v=1"}
        tool = [sys.executable, str(HERE.parent / "tools/publish.py")]
        subprocess.run([*tool, "catalog"], env=environment, check=True, capture_output=True)
        expected = (HERE.parent / "catalog/catalog.json").read_bytes()
        self.assertEqual(self.ask("GET", "/catalog/catalog.json")[1], expected)

        out = self.folder / "out"
        out.mkdir()
        (out / "LaLlauncher-Linux-x86_64.AppImage").write_bytes(b"app")
        self.github.ref = "refs/tags/0.1.0"
        subprocess.run([*tool, "launcher", "0.1.0", str(out)], env=environment, check=True, capture_output=True)
        self.assertEqual(self.ask("GET", "/launcher/latest/LaLlauncher-Linux-x86_64.AppImage")[1], b"app")
        wrong = subprocess.run([*tool, "launcher", "0.2.0", str(out)], env=environment, capture_output=True, text=True)
        self.assertIn("403", wrong.stderr)


if __name__ == "__main__":
    unittest.main()
