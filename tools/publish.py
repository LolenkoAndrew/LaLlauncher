#!/usr/bin/env python3
"""Puts files online on the update server (server/updates.py). Runs in GitHub Actions, which provides the token.

  publish.py catalog              the version list and the packs
  publish.py launcher V FOLDER    the downloads of launcher version V
"""
import hashlib
import json
import os
import pathlib
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request

URL = os.environ.get("LAL_URL", "https://launcher.eblalka.org").rstrip("/")
PART = int(os.environ.get("LAL_PART", 50_000_000))  # the proxy refuses uploads over 100 MB
ROOT = pathlib.Path(__file__).resolve().parent.parent


def token():
    """GitHub's tokens live for a few minutes only, so every request gets its own."""
    address = os.environ["ACTIONS_ID_TOKEN_REQUEST_URL"] + "&audience=" + urllib.parse.quote(URL, safe="")
    request = urllib.request.Request(address, headers={"Authorization": "Bearer " + os.environ["ACTIONS_ID_TOKEN_REQUEST_TOKEN"]})
    with urllib.request.urlopen(request, timeout=30) as reply:
        return json.load(reply)["value"]


def send(method, path, data=None):
    for attempt in range(4):
        try:
            headers = {"Authorization": "Bearer " + token(), "User-Agent": "LaLlauncher-publish"}
            if data is not None:
                headers["Content-Type"] = "application/octet-stream"
            request = urllib.request.Request(URL + path, data, headers, method=method)
            with urllib.request.urlopen(request, timeout=300) as reply:
                return reply.status
        except urllib.error.HTTPError as error:
            if error.code == 404 and method == "HEAD":
                return 404
            problem = f"{error.code} {error.read(300).decode(errors='replace')}"
            if error.code < 500 or error.code == 507:
                break
        except OSError as error:
            problem = str(error)
        time.sleep(5 * 2**attempt)
    sys.exit(f"error: {method} {path}: {problem}")


def main():
    if sys.argv[1:] == ["catalog"]:
        folder, request = ROOT / "catalog", {"area": "catalog"}
        # only what is in git, never a stray file
        names = subprocess.run(["git", "ls-files", "-z", "."], cwd=folder, check=True, capture_output=True, text=True).stdout
        files = {name: folder / name for name in names.split("\0") if name}
    elif len(sys.argv) == 4 and sys.argv[1] == "launcher":
        folder, request = pathlib.Path(sys.argv[3]), {"area": "launcher", "version": sys.argv[2]}
        files = {file.name: file for file in sorted(folder.iterdir())}
    else:
        sys.exit(__doc__)

    request["files"] = {}
    for name, file in files.items():
        data = file.read_bytes()
        sha256 = hashlib.sha256(data).hexdigest()
        if send("HEAD", f"/api/blob/{sha256}") == 404:
            print(f"uploading {name} ({len(data) / 1e6:.1f} MB)", flush=True)
            for offset in range(0, max(len(data), 1), PART):
                send("PUT", f"/api/blob/{sha256}?offset={offset}&total={len(data)}", data[offset:offset + PART])
        request["files"][name] = sha256
    send("POST", "/api/publish", json.dumps(request).encode())
    print(f"{len(files)} files are online at {URL}/{request['area']}/")


if __name__ == "__main__":
    main()
