# Hosting: the update server

The update server gives friends everything that changes: the version list with its Minecraft servers, the modpacks and new
launcher builds. GitHub keeps the source and builds it.

```
merge to main (catalog/)  ─► .github/workflows/catalog.yml ─┐
tag 0.2.0                 ─► .github/workflows/release.yml ─┴► tools/publish.py ─► https://launcher.eblalka.org
                                                                                      │
launchers: version list at every start, launcher update every hour ◄──────────────────┴► server/updates.py
```

| Address | What |
| --- | --- |
| `/` | Download page to send to friends. |
| `/catalog/catalog.json`, `/catalog/packs/…` | Copy of `catalog/` on `main`. |
| `/launcher/releases.json` | List for the updater on Windows and Linux (same format as GitHub's releases). |
| `/launcher/latest/appcast.xml` | List for the updater on macOS. |
| `/launcher/latest/NAME`, `/launcher/VERSION/NAME` | Launcher downloads. The newest three versions are kept. |

## How publishing is protected

There is no password or key. GitHub signs a short-lived token for each workflow run (OpenID Connect). The server accepts it only
from the repository `LolenkoAndrew/LaLlauncher`; the version list only from `main`, a launcher only from the tag with its version.
Uploads are checked against their SHA-256, and a new list goes online in one step after all its files have arrived. If the
repository is renamed, start the server with `--repository NEW/NAME`.

## The program

`server/updates.py` needs only Python 3.11 or newer. Options: `--data`, `--host`, `--port`, `--url` (or `LAL_DATA`, `LAL_HOST`,
`LAL_PORT`, `LAL_URL`). It listens on `127.0.0.1` and expects a proxy with HTTPS in front of it. Tests:
`python3 server/test_updates.py`. Such proxies often refuse uploads over 100 MB, so `publish.py` sends large files in parts.

Try it here: `python3 server/updates.py --data /tmp/lal --url http://127.0.0.1:8090`.

The launcher has the address built in (`Launcher_LAL_SERVER_URL` in `CMakeLists.txt`). Installed launchers keep asking there, so
keep the name `launcher.eblalka.org` when the hosting moves to another machine.

## The machine

The server belongs to the owner of the repository. Where it is, what else runs there and how to reach it is private: it is in the
project's memory, not here. Ask the owner if you cannot see it.

After a change to `server/updates.py`, copy it to the server and restart only this program. This is not automatic.
