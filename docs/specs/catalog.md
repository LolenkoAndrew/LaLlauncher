# Versions, modpacks, servers and Java

`catalog/catalog.json` lists what friends can choose. `tools/lal.py` edits it safely (Python 3.9+, nothing to install).

## Common jobs

**Change a server address**

```sh
python3 tools/lal.py server vanilla-26.1 "LaL test server" play.example.com:25565
```

The name picks the entry; a new name adds a server. The port can be left out when it is 25565.

**Add a version without mods**

```sh
python3 tools/lal.py new vanilla-26.2 --name "Vanilla 26.2" --minecraft 26.2 --copy vanilla-26.1
```

`--copy` takes Java, servers and memory from another version. Check that the Java still fits the new Minecraft version. Add
`--default` to preselect it for new players.

**Add a modpack**

```sh
python3 tools/lal.py new party-26.1 --name "Party pack" --minecraft 26.1 --loader fabric:LOADER_VERSION --copy vanilla-26.1
python3 tools/lal.py mod party-26.1 sodium        # from Modrinth, with its checksum; tells you about required mods
python3 tools/lal.py sync party-26.1              # own mods and settings from catalog/packs/party-26.1/
```

`python3 tools/lal.py info 26.1` shows the newest loader versions and the Java for a Minecraft version. Put your own files into `catalog/packs/<id>/` the way they should appear in the game folder, for example `mods/my-mod.jar` or
`config/my-mod.toml`, then run `sync`. Run it again after every change, also after deleting a file. Keep single files under
50 MB; GitHub refuses files over 100 MB.

Mods that need the server too must also be installed on the server, in the same version. Only put mods of other people into
`packs/` when their license allows it. Linking to Modrinth with `mod` is always fine.

**Remove a version**: delete its entry. Friends keep the installed copy and find it under Advanced.

Then run `python3 tools/lal.py check`, start the launcher with the list (see AGENTS.md), and merge to `main`. The
"Catalog" workflow then puts it on the update server, about a minute later.

## Format

| Field | Meaning |
| --- | --- |
| `schema` | Always `1`. |
| `news` | One short message above the versions. Empty hides it. |
| `default` | `id` that is selected for new players. |
| `versions[]` | In the order of the dropdown. |
| `.id` | Lowercase letters, digits, `.`, `_`, `-`. Never changes. |
| `.name`, `.description` | Shown to friends. |
| `.revision` | Raise with every change. The button then says "Update and play". |
| `.minecraft` | Exact Minecraft version, the same as on the server. |
| `.loader` | Optional: `type` is `fabric`, `neoforge`, `forge` or `quilt`, plus `version`. |
| `.java.name` | Folder name of this Java. Versions with the same name share it. |
| `.java.downloads` | Per platform `url` and `sha256`: `windows-x64`, `windows-arm64`, `mac-os-x64`, `mac-os-arm64`, `linux-x64`, `linux-arm64`. A platform that is missing gets the Java that Prism picks. |
| `.memoryMb`, `.jvmArgs` | Optional. |
| `.servers[]` | `name` and `address`. Written into the game's server list; each also gets a Join button. |
| `.files[]` | `path` in the game folder, `url`, one of `sha512`/`sha256`/`sha1`, and optional `overwrite: false` to keep a friend's own copy. |

An `url` is `https` or relative to `catalog/`.

`python3 tools/lal.py java temurin-25 25` prints a Java entry with the newest Temurin 25. Give each Java build its own name.
