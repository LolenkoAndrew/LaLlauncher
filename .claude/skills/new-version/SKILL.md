---
name: new-version
description: Make or change a version in the LaLlauncher list that friends play - a Minecraft version or modpack, with optional mods, own files, mod loader, server addresses, Java, memory and news. Use for "add a version", "make a modpack", "add or update a mod", "change the server IP".
argument-hint: "[Minecraft version] [mods, server address, anything else]"
---

# Make a new version for friends

Input from the owner: $ARGUMENTS

Everything is in `catalog/catalog.json`; `python3 tools/lal.py` edits it. **A push to `main` reaches all friends within about a minute.**
The launcher itself needs no new release for this. (For a change of the program, follow `docs/specs/releasing.md` instead.)

## 1. Find out what is wanted

Only the Minecraft version is needed. Use these defaults for the rest and say which you used. Ask one question at most, and only when a
wrong guess would matter, such as two mods that exclude each other.

| Option | Default |
| --- | --- |
| Change of an existing version, or a new one | New Minecraft version or new pack: new. "Update", "add a mod to", "change the IP": the existing one |
| `id` | Short name and Minecraft version, such as `party-26.1`. Lowercase. It can never be changed later. |
| Name and one-line description | From the request, in simple words |
| Mod loader | None without mods. With mods: the one that all of them support, Fabric if there is a choice |
| Mods from Modrinth | None |
| Own mods, settings, resource packs | None |
| Servers (name and address) | Those of the version it is copied from. If that is only `127.0.0.1`, tell the owner that friends cannot join it |
| Java | From the version it is copied from, if `lal.py info` says that it fits |
| Memory | 4096 MB, for more than about 50 mods 6144 |
| Preselected for new players | Yes only if asked |
| News line above the versions | Unchanged |

## 2. Prepare

```sh
git switch main && git pull
git config core.hooksPath tools/hooks      # stops commits with private data
python3 tools/lal.py list
python3 tools/lal.py info 26.1             # does it exist, which Java, newest mod loaders
```

## 3. Make the change

```sh
python3 tools/lal.py new party-26.1 --name "Party pack" --minecraft 26.1 --copy vanilla-26.1 \
  --description "Building with friends." --loader fabric:0.20.1 --memory 6144 --server "Party server=play.example.com"
```

Leave out what is not wanted. Then, each only if needed:

- **Mod from Modrinth:** `lal.py mod ID SLUG`, where SLUG is the last part of the mod's page address. Also add the mods that it names as
  needed; repeat until it names none. `--version` takes an exact release. Run it again later to update. If there is no release for this
  Minecraft version and loader, tell the owner; do not take one for another version.
- **Only for mods.** Resource packs, shaders and mods that are not on Modrinth are own files.
- **Own files:** put them into `catalog/packs/ID/` as in the game folder (`mods/x.jar`, `config/x.toml`, `resourcepacks/x.zip`), then
  `lal.py sync ID`. Files of other people only if their licence allows sharing. Under 50 MB each.
- **Remove a file:** `lal.py unmod ID mods/x.jar`.
- **Server:** `lal.py server ID "NAME" ADDRESS` adds one, or changes the one with that name. To remove one, delete it from the JSON.
- **Other Java:** `lal.py java temurin-25 25` prints an entry for the version's `java`. Give each Java build its own name.
- **Java options, preselected version, news:** edit `jvmArgs`, `default` or `news` in the JSON, see `docs/specs/catalog.md`.

After an edit by hand of a version that is already published, raise its `revision` by one, or launchers will not notice. The commands
do it for you. Never rename or reuse an `id`: friends' worlds belong to it.

## 4. Private data

The repository is public, and so is every server address in it. Before you add an IP address, make sure that the owner means it for
everyone; a name or the address of a proxy is better than the address of somebody's home. Look into own files too: configs can hold
tokens, passwords, webhook addresses or names. Never put a server's password or its RCON or admin settings here.

## 5. Check

```sh
python3 tools/lal.py check
python3 tools/check_private.py
git diff
```

Then install the version once, if a built launcher is at hand (AGENTS.md, "Try the program"). If not, say that nobody has started it yet.
Mods can pass every check here and still crash together.

## 6. Share

Show the owner the result in a few lines: name, Minecraft, loader, mods with their versions, servers, and what is untested. Push only
when the owner has asked to publish or says yes now:

```sh
git add catalog && git commit -m "Add the Party pack" && git push
```

If you may not push to `main`, open a pull request. Afterwards look at the "Catalog" workflow: only when its "publish" job is green is
the version online. Then tell the owner:

- Friends close and open the launcher, choose the version and press **Install and play**, or **Update and play** if they have it.
- New friends get the launcher from https://launcher.eblalka.org.
- The Minecraft server needs the same Minecraft version, loader and mods, without those that are only for the player's side. List them.
