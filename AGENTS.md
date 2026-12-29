# LaLlauncher: guide for agents

A Minecraft launcher for a group of friends. A fork of Prism Launcher 12.0.0 (C++23, Qt 6, CMake) with one extra, simple home
screen on top. The owner asks for new versions and modpacks; most tasks only touch `catalog/`.

**This repository is public. Never put private data into it.** Before every commit, read your whole change and run
`python3 tools/check_private.py`. If you find private data anywhere, also in old files, remove it and tell the owner. The rules are in
[docs/specs/privacy.md](docs/specs/privacy.md); read them before your first commit, and run `git config core.hooksPath tools/hooks` once.

[docs/new-version.md](docs/new-version.md) is the owner's guide from a new version to friends playing it. Keep it correct when something
in it changes. The skill `/new-version` (`.claude/skills/new-version/SKILL.md`) does those steps. Read the spec for your task first:

| Task | Spec |
| --- | --- |
| Add or change a version, modpack, server address or Java | [docs/specs/catalog.md](docs/specs/catalog.md) |
| Change the program | [docs/specs/architecture.md](docs/specs/architecture.md) |
| The update server that friends download from | [docs/specs/hosting.md](docs/specs/hosting.md) |
| Publish a new launcher build | [docs/specs/releasing.md](docs/specs/releasing.md) |
| Set up or move a Minecraft server | [docs/specs/server.md](docs/specs/server.md) |
| What must never get into this repository | [docs/specs/privacy.md](docs/specs/privacy.md) |
| What is done and what is left | [docs/specs/status.md](docs/specs/status.md) |

## Rules

- Never commit keys, tokens, passwords, mail addresses, or addresses and details of anyone's machines, see
  [privacy.md](docs/specs/privacy.md). The same goes for commit messages, pull requests, issues, releases and build logs.
- Never stop or restart anything on the owner's servers unless the owner asks for that exact service.
- Never connect the owner's computers to this repository as build machines.
- A merge to `main` that touches `catalog/` reaches every friend at once. Run `python3 tools/lal.py check` first.
- Raise a version's `revision` with every change. `tools/lal.py` does it for you.
- Never reuse or rename a version `id`: friends' worlds live in the instance that belongs to it.
- Keep our code in `launcher/lal/`, `launcher/ui/lal/`, `launcher/resources/lal/`, `catalog/`, `server/`, `tools/`
  and `docs/`. Change Prism's own files as little as possible, so that newer Prism releases can be merged.
- Do not send changes from here to the Prism Launcher project. It restricts AI-assisted contributions.
- New text on screen goes through `tr()`. Colours stay in `home.qss`.

## Build and test

Needs CMake 3.28+, Ninja, a C++23 compiler, JDK 17, Qt 6.8+ with NetworkAuth, extra-cmake-modules, cmark, libarchive, zlib,
tomlplusplus and libqrencode. `tools/get-vcpkg.sh` fetches vcpkg, which the CMake presets use to get most of them.

This repository has no submodules: `libraries/libnbtplusplus` is a plain copy of commit `3538933` of Prism's fork.

```sh
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release      # or: tools/get-vcpkg.sh && cmake --preset default
ninja -C build
(cd build && ctest --output-on-failure)                 # everything
(cd build && ctest -R LalCatalog --output-on-failure)   # only our tests
python3 tools/lal.py check
python3 server/test_updates.py
```

Try the program with a version list of your own. Plain `http` is accepted only for this computer:

```sh
python3 -m http.server 8123 --directory catalog &
LALLAUNCHER_CATALOG_URL=http://127.0.0.1:8123/catalog.json build/lallauncher --dir /tmp/lal-data
```

CI builds with warnings as errors. GitHub's machines build for free, see
[docs/specs/releasing.md](docs/specs/releasing.md).
