# Make a new version and share it with friends

There are two kinds of "new version". Most of the time you want the first one.

| You want to give friends… | What to do | Friends get it |
| --- | --- | --- |
| a Minecraft version, a modpack, a mod update, a server address or a message | [Change the version list](#1-a-minecraft-version-modpack-or-server) | at the next start of the launcher |
| a change of the launcher program itself | [Release the launcher](#2-the-launcher-itself) | as an update offer, on a Mac as a new download |

**The easy way:** ask Claude Code in this repository. It has a skill for it: type `/new-version` and say what you want, for example "Add a modpack for Minecraft 26.1 with Fabric, Sodium and
these mods, with the server play.example.com". It asks before anything goes to your friends. The rest shows how it works by hand.

Everything in this repository is public. Never put passwords, keys, your home address on the internet or other private data into it, see
[specs/privacy.md](specs/privacy.md).

## 1. A Minecraft version, modpack or server

The list that friends see is `catalog/catalog.json` on the `main` branch. You need git and Python 3.9 or newer.

### Prepare

```sh
git clone https://github.com/LolenkoAndrew/LaLlauncher      # only the first time
cd LaLlauncher
git config core.hooksPath tools/hooks                        # only the first time: blocks commits with private data
git switch main && git pull
```

Your commits show a mail address to everyone. Use the private one that GitHub gives you: take it from
[your mail settings](https://github.com/settings/emails) (it ends in `@users.noreply.github.com`) and set it once in this folder with
`git config user.email THAT_ADDRESS`.

### Change the list

A new Minecraft version without mods:

```sh
python3 tools/lal.py new vanilla-26.2 --name "Vanilla 26.2" --minecraft 26.2 --copy vanilla-26.1
```

`--copy` takes over Java, memory and the servers of that version. The new version comes first in the dropdown. Newer Minecraft may need
a newer Java, see [specs/catalog.md](specs/catalog.md).

A modpack. `python3 tools/lal.py info 26.1` shows the newest Fabric, Quilt, NeoForge and Forge for that Minecraft version, and which
Java it needs:

```sh
python3 tools/lal.py new party-26.1 --name "Party pack" --minecraft 26.1 --loader fabric:0.20.1 --copy vanilla-26.1
python3 tools/lal.py mod party-26.1 sodium       # a mod from Modrinth: the last part of its page's address
python3 tools/lal.py sync party-26.1             # your own files, see below
```

Your own mods and settings go into `catalog/packs/party-26.1/`, in the folders they have in the game: `mods/my-mod.jar`,
`config/my-mod.toml`. Run `sync` after every change there.

A new server, or a new address for one (the name decides which):

```sh
python3 tools/lal.py server party-26.1 "Party server" play.example.com
```

`python3 tools/lal.py list` shows all versions. To update mods later, run `mod` or `sync` again for the same version. The first word (`party-26.1`) is the `id`. **Never rename it**,
because friends' worlds belong to it. A short message for everyone goes into `"news"` at the top of `catalog/catalog.json`.

More options are in [specs/catalog.md](specs/catalog.md).

### The server

If the version has a server, first set that up with the same Minecraft version, the same loader and the same mods (without those that
are only for the player's side). See [specs/server.md](specs/server.md).

### Check, then share

```sh
python3 tools/lal.py check
git add catalog
git commit -m "Add the Party pack"
git push
```

**That push reaches all friends.** After about a minute the [Catalog workflow](https://github.com/LolenkoAndrew/LaLlauncher/actions/workflows/catalog.yml)
shows a green tick, and the list is online. Start your own launcher, choose the new version and press **Install and play** to try it.

### What friends do

Nothing special: close the launcher and open it again. The new version is in the dropdown. If a version they already have was changed,
the button says **Update and play**. Their worlds, own mods and settings stay.

### Something is wrong?

Correct it with the same commands, then check and push. `python3 tools/lal.py unmod party-26.1 mods/NAME.jar` removes a file. Do not
undo with `git revert` alone: launchers only notice a change when the version's `revision` goes up, which the commands do for you. To
stop offering a version, delete its entry; friends keep what they installed.

## 2. The launcher itself

1. Change the program and raise `Launcher_VERSION_MAJOR`, `MINOR` or `PATCH` in `CMakeLists.txt`, for example to 0.2.0. Push to `main`.
2. Wait for the green tick of the [Build workflow](https://github.com/LolenkoAndrew/LaLlauncher/actions/workflows/build.yml). To try
   Windows and Mac before the release, press **Run workflow** there.
3. Open [a new release](https://github.com/LolenkoAndrew/LaLlauncher/releases/new). Under **Tag**, type exactly the same number (`0.2.0`,
   without a "v") and choose **Create new tag**. Target is `main`. Press **Publish release**.
4. The [Release workflow](https://github.com/LolenkoAndrew/LaLlauncher/actions/workflows/release.yml) builds for Windows, Mac and Linux and
   puts the files on https://launcher.eblalka.org. When it has a green tick, download the new version there and try it.

Installed launchers on Windows and Linux look for updates every hour and offer the new version. Macs do not update themselves yet: those
friends download the new version from the page. Details are in [specs/releasing.md](specs/releasing.md).

## 3. A new friend

Send them **https://launcher.eblalka.org**. They do not need GitHub or access to this repository. The page has the download for each
system. The apps are not signed, so the first start shows a warning; what to click is in the [README](../README.md#install). Then they
sign in with the Microsoft account that owns Minecraft, choose a version and press **Install and play**.

If your server has a whitelist, add their Minecraft name there.
