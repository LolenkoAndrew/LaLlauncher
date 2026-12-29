# Releasing the launcher

Only needed when the program changes. New versions and modpacks need no launcher release.

1. Raise `Launcher_VERSION_MAJOR/MINOR/PATCH` in `CMakeLists.txt` and merge to `main`.
2. The owner opens `https://github.com/LolenkoAndrew/LaLlauncher/releases/new?tag=0.2.0&target=main&title=LaLlauncher+0.2.0` with the
   new version (no `v`) and presses **Publish release**. That creates the tag. Agents in cloud sessions may not push tags.
3. `.github/workflows/release.yml` builds and tests on all three systems and publishes on the update server
   ([hosting.md](hosting.md)), with a copy on GitHub.

Installed launchers check for a newer release and offer it:

| System | How |
| --- | --- |
| Windows | Prism's updater downloads the new Setup file from the release and runs it. |
| Linux | The AppImage updates itself with AppImageUpdate, the portable folder with Prism's updater. |
| macOS | Sparkle reads `appcast.xml` from the latest release. |

## Needed once

- For macOS updates, Sparkle needs a key pair. Make it on the Mac, not in a cloud session:

  ```sh
  openssl genpkey -algorithm ed25519 -out sparkle.pem
  openssl pkey -in sparkle.pem -pubout -outform DER | tail -c 32 | base64
  ```

  Save the contents of `sparkle.pem` as the repository secret `SPARKLE_ED25519_KEY`. Put the printed line into
  `MACOSX_SPARKLE_UPDATE_PUBLIC_KEY` in `CMakeLists.txt`. Keep a backup of the file: without it, installed Macs can never update
  again. While the public key is empty, the macOS build has no updater.

The builds are not signed by Microsoft or Apple, because that needs paid accounts. Friends see a warning at the first start (see
README.md).

## Builds

GitHub's machines build for free, because the repository is public. Pushes to `main` that change the program build on Linux, pull
requests too, releases build on all three systems. To try all systems before a release, start the "Build" workflow by hand.
Build files are kept for one day. Releases stay on the update server and on GitHub.

Never connect a computer of the owner as a build machine (self-hosted runner): with a public repository, strangers could run their
code on it.
