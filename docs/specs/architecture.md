# Architecture

## Goal

Friends open one window, choose a version in a dropdown and press Play. They never pick Java, mods or a server address.

## Parts

```
https://launcher.eblalka.org (docs/specs/hosting.md)
 version list, modpacks                          launcher builds
        │  read at every start                          │  checked by the updater
        ▼                                               ▼
CatalogService ─► HomeWindow ─► InstallTask ─► Prism's launch code ─► Minecraft
                     │              │
                     │              ├─ instance: Minecraft and mod loader versions
                     │              ├─ Java from the catalog, one folder per Java name
                     │              ├─ mods and settings, checked by hash
                     │              └─ servers.dat
                     └─ Microsoft sign-in (Prism's code)
```

| File | Job |
| --- | --- |
| `launcher/lal/Catalog.*` | Parses and validates the list, plans file changes, edits `servers.dat`. No UI, unit tested. |
| `launcher/lal/CatalogService.*` | Downloads the list, keeps the last good copy in the data folder for offline use. A copy is also built into the program for the first start. |
| `launcher/lal/InstallTask.*` | Creates or updates the Prism instance that belongs to a version. |
| `launcher/ui/lal/HomeWindow.*` | The home screen. |
| `launcher/resources/lal/` | Mascot, arrow and stylesheet. |
| `tests/LalCatalog_test.cpp` | Tests for `Catalog`. |

Changes in Prism's own files:

- `Application.cpp`: opens `HomeWindow` instead of `MainWindow`, and sets defaults instead of showing the setup wizard. Prism's
  full window is still there behind **Advanced**.
- `MSAStep.cpp`: always uses the `http://localhost` redirect for sign-in.
- `CMakeLists.txt`, `BuildConfig.*`, `program_info/`: name, icons, addresses and keys.
- `PrismUpdater.cpp`: file names of our program, and a release list from our server.
- `PrismExternalUpdater.cpp`: checks every hour, and says nothing when an automatic check fails.

## Decisions

**Fork instead of a wrapper.** One program with one window, one updater and one login. A wrapper around an unmodified Prism would
have shown friends two different programs.

**The owner's server hands out updates, GitHub builds them.** The owner asked for updates, server list and modpacks to come from
the owner's own server. The source stays in git with history and undo, and workflows copy the result to the server. See
[hosting.md](hosting.md).

**Files instead of modpack zips.** Each file is listed with its hash, so an update downloads only what changed and removes only
what the launcher itself installed before.

**Login.** At the owner's request the build uses Prism's public client ID (`Launcher_MSA_CLIENT_ID`). Prism asks forks to use
their own. If sign-in ever stops because of that: register an app at portal.azure.com (personal accounts only, public client
flows on, redirect `http://localhost`), get it approved at https://aka.ms/mce-reviewappid, and change that one value. Everyone
then signs in once more. The CurseForge and Imgur keys are empty, so those features are off.

## Behaviour to keep

- Updating never touches worlds, screenshots, mods that a friend added, or settings listed with `"overwrite": false`.
- Servers that a friend added stay in the list, after ours.
- Memory and Java arguments are only written when the catalog value changes, so a friend's own choice survives.
- Every download is checked against its hash. Paths that leave the game folder make the whole list invalid.
- When the list cannot be loaded, the last good one is used and installed versions still start.
- A list with another `schema` number is refused. Raise the number only for changes that old launchers cannot read.
