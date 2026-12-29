# LaLlauncher

A simple Minecraft launcher for a group of friends, on Windows, macOS and Linux. Pick a version, press Play. The launcher
downloads the right Java, mods, settings and server addresses by itself, and keeps them up to date.

It is a fork of [Prism Launcher](https://github.com/PrismLauncher/PrismLauncher) 12.0.0 and is not made, endorsed or
supported by the Prism Launcher project, Mojang or Microsoft. A Microsoft account that owns Minecraft is needed.

## Install

Download the newest file from [launcher.eblalka.org](https://launcher.eblalka.org):

| System | File | First start |
| --- | --- | --- |
| Windows | `LaLlauncher-Windows-MSVC-Setup-….exe` | The app is not signed. On the blue SmartScreen window choose **More info**, then **Run anyway**. |
| macOS 13 or newer | `LaLlauncher-macOS-….dmg` | The app is not notarized. After the first try, open **System Settings > Privacy & Security** and choose **Open Anyway**. |
| Linux | `LaLlauncher-Linux-x86_64.AppImage` | Make it executable, then start it. |

## Give friends a new version or modpack

Everything the launcher shows comes from [`catalog/catalog.json`](catalog/catalog.json) on the `main` branch. Merge a change
there, and it goes to the update server; every launcher has it at its next start.

**[Make a new version and share it with friends](docs/new-version.md)** explains every step, also for a new launcher build and for new
friends.

## Work on it

Start with [AGENTS.md](AGENTS.md). It is written for coding agents and works for people too.

## License

GPL-3.0-only, like Prism Launcher. See [LICENSE](LICENSE) and [COPYING.md](COPYING.md). The source of every
released launcher is in this repository.
