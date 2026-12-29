# Status

Last update: 2026-12-29. Update this file when something here changes.

## Works, tested on Linux

- Home screen: version dropdown, news, servers with online state, account button.
- Installing a version: instance, Java 25 from the catalog, mods and settings, server list.
- Updating a modpack: changed and removed files, a new server address. A friend's own mods, worlds, options and memory setting stay.
- Minecraft 26.1 starts up to its title screen with our Java 25 (in demo mode, because no account was available there).
- Removing the mod loader from a version.
- No internet: the last list is shown, or the built-in one at the first start. A download with a wrong checksum is refused and the old file stays.
- Hosting is live at https://launcher.eblalka.org. The version list and launcher 0.1.0 were published
  there by the workflows. The published Linux launcher starts.
- The update server's own tests, and a portable Linux launcher that updated itself from it and restarted.
- Prism's 23 test groups and ours. All three systems build in CI.

- The published Mac launcher starts and loads the version list.

## Not tested yet

- Microsoft sign-in, and joining a server from the launcher.
- Starting a version with a mod loader. The versions resolve, but `maven.fabricmc.net` was blocked in the cloud session.
- The program on a real Windows PC. It compiles and passes the unit tests in CI, and a trial build started in Wine.
- An update from one launcher release to the next on Windows, macOS and with the AppImage.

## Left to do

- Sparkle key for macOS updates (0.1.0 has none, so Macs with 0.1.0 need one manual download later), see [releasing.md](releasing.md).
- The real server and its address, see [server.md](server.md).
- First modpack.
