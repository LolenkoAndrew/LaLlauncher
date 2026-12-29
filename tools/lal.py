#!/usr/bin/env python3
"""Prepares and checks the versions that friends see in LaLlauncher.

  lal.py check                           check catalog/catalog.json
  lal.py list                            list the versions
  lal.py info MINECRAFT                  show the Java and the newest mod loaders for a Minecraft version
  lal.py new ID --name N --minecraft V   add a version (see --help for loader, server, copy)
  lal.py sync ID                         list the files of catalog/packs/ID/ in the version
  lal.py mod ID SLUG [--version V]       add or update a mod from Modrinth
  lal.py unmod ID PATH                   remove a file from a version
  lal.py server ID NAME ADDRESS          add a server or change its address
  lal.py java NAME MAJOR                 write a Java entry with the newest Temurin release

Every command that changes a version also raises its revision, which is what makes launchers update.
Uses only the Python standard library.
"""
import argparse
import hashlib
import json
import pathlib
import re
import sys
import urllib.parse
import urllib.request

ROOT = pathlib.Path(__file__).resolve().parent.parent / "catalog"
LOADERS = ("fabric", "neoforge", "forge", "quilt")
PLATFORMS = {
    "linux-x64": ("x64", "linux"),
    "linux-arm64": ("aarch64", "linux"),
    "windows-x64": ("x64", "windows"),
    "windows-arm64": ("aarch64", "windows"),
    "mac-os-x64": ("x64", "mac"),
    "mac-os-arm64": ("aarch64", "mac"),
}
HASHES = {"sha512": 128, "sha256": 64, "sha1": 40}
ID = re.compile(r"[a-z0-9][a-z0-9._-]{0,63}")


def die(message):
    sys.exit(f"error: {message}")


def catalog_path():
    return ROOT / "catalog.json"


def load():
    return json.loads(catalog_path().read_text(encoding="utf-8"))


def save(catalog):
    problems = check(catalog)
    if problems:
        die("nothing was saved:\n  " + "\n  ".join(problems))
    catalog_path().write_text(json.dumps(catalog, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def find(catalog, version_id):
    for version in catalog["versions"]:
        if version["id"] == version_id:
            return version
    die(f"there is no version '{version_id}'")


def bump(version):
    version["revision"] = version.get("revision", 1) + 1


def safe_path(path):
    if not path or path.startswith("/") or re.search(r'[\\:*?"<>|\x00-\x1f]', path):
        return False
    return all(part and not part.endswith((".", " ")) for part in path.split("/"))


def check_download(item, where, problems, sha256_only=False):
    url = item.get("url", "")
    parsed = urllib.parse.urlparse(url)
    local = parsed.scheme == ""
    if not url or not (local or parsed.scheme == "https"):
        problems.append(f"{where}: the address must be https or a path inside catalog/")
    kinds = [k for k in HASHES if item.get(k)]
    if sha256_only and kinds != ["sha256"]:
        problems.append(f"{where}: needs exactly a sha256")
    if not kinds:
        problems.append(f"{where}: has no checksum")
    for kind in kinds:
        if not re.fullmatch(r"[0-9a-f]{%d}" % HASHES[kind], item[kind]):
            problems.append(f"{where}: invalid {kind}")
    if local and url:
        file = ROOT / urllib.parse.unquote(url)
        if not file.is_file():
            problems.append(f"{where}: {url} does not exist in catalog/")
        else:
            data = file.read_bytes()
            for kind in kinds:
                if hashlib.new(kind, data).hexdigest() != item[kind]:
                    problems.append(f"{where}: {kind} does not match the file")


def check(catalog):
    """The same rules as launcher/lal/Catalog.cpp, plus checks of the files in this repository."""
    problems = []
    if catalog.get("schema") != 1:
        problems.append("schema must be 1")
    ids = [v.get("id", "") for v in catalog.get("versions", [])]
    if not ids:
        problems.append("there are no versions")
    if len(set(ids)) != len(ids):
        problems.append("two versions have the same id")
    if catalog.get("default") not in ids:
        problems.append("default must be the id of a version")
    for v in catalog.get("versions", []):
        name = v.get("id", "?")
        if not ID.fullmatch(v.get("id", "")):
            problems.append(f"{name}: invalid id")
        if not v.get("minecraft"):
            problems.append(f"{name}: no Minecraft version")
        if not isinstance(v.get("revision", 1), int) or v.get("revision", 1) < 1:
            problems.append(f"{name}: revision must be a number from 1")
        loader = v.get("loader")
        if loader and (loader.get("type") not in LOADERS or not loader.get("version")):
            problems.append(f"{name}: unknown mod loader")
        java = v.get("java")
        if java:
            if not ID.fullmatch(java.get("name", "")):
                problems.append(f"{name}: invalid Java name")
            for platform, item in java.get("downloads", {}).items():
                if platform not in PLATFORMS:
                    problems.append(f"{name}: unknown platform {platform}")
                check_download(item, f"{name} Java {platform}", problems, sha256_only=True)
        for server in v.get("servers", []):
            if not server.get("address", "").strip():
                problems.append(f"{name}: a server has no address")
        seen = set()
        for file in v.get("files", []):
            path = file.get("path", "")
            if not safe_path(path):
                problems.append(f"{name}: unsafe path '{path}'")
            if path.lower() in seen:
                problems.append(f"{name}: '{path}' is listed twice")
            seen.add(path.lower())
            check_download(file, f"{name} {path}", problems)
    return problems


def fetch(url):
    request = urllib.request.Request(url, headers={"User-Agent": "lal-catalog-tool/1"})
    with urllib.request.urlopen(request, timeout=60) as response:
        return response.read()


def cmd_check(_):
    problems = check(load())
    if problems:
        die("\n  ".join(["the catalog has problems:"] + problems))
    print("catalog.json is fine")


def cmd_list(_):
    catalog = load()
    for v in catalog["versions"]:
        loader = v.get("loader")
        mods = f" {loader['type']} {loader['version']}" if loader else ""
        star = " (default)" if v["id"] == catalog["default"] else ""
        print(f"{v['id']}: {v['name']}, Minecraft {v['minecraft']}{mods}, revision {v['revision']}, "
              f"{len(v.get('files', []))} files{star}")


def cmd_new(args):
    catalog = load()
    version = {"id": args.id, "name": args.name, "description": args.description, "revision": 1, "minecraft": args.minecraft}
    if args.loader:
        kind, _, number = args.loader.partition(":")
        version["loader"] = {"type": kind, "version": number}
    if args.copy:
        source = find(catalog, args.copy)
        for key in ("java", "servers", "memoryMb"):
            if key in source:
                version[key] = source[key]
    if args.memory:
        version["memoryMb"] = args.memory
    if args.server:
        name, _, address = args.server.partition("=")
        version["servers"] = [{"name": name, "address": address}]
    catalog["versions"].insert(0, version)
    if args.default:
        catalog["default"] = args.id
    save(catalog)
    print(f"added {args.id}")


def cmd_sync(args):
    catalog = load()
    version = find(catalog, args.id)
    folder = ROOT / "packs" / args.id
    prefix = f"packs/{args.id}/"
    old = version.get("files", [])
    options = {f["path"]: f for f in old}
    files = [f for f in old if not f["url"].startswith(prefix)]
    for file in sorted(p for p in folder.rglob("*") if p.is_file() and not p.name.startswith(".")):
        path = file.relative_to(folder).as_posix()
        entry = {"path": path, "url": prefix + urllib.parse.quote(path), "sha256": hashlib.sha256(file.read_bytes()).hexdigest()}
        # Settings that friends may change are only written when they don't exist yet
        if options.get(path, {}).get("overwrite", not path.startswith(("options", "optionsof"))) is False:
            entry["overwrite"] = False
        files.append(entry)
    if files == old:
        print("nothing changed")
        return
    version["files"] = files
    bump(version)
    save(catalog)
    print(f"{args.id} now has {len(files)} files, revision {version['revision']}")


def cmd_info(args):
    # the same lists that the launcher uses, so a loader from here can be installed
    meta = "https://meta.prismlauncher.org/v1"
    game = next((v for v in json.loads(fetch(f"{meta}/net.minecraft/index.json"))["versions"] if v["version"] == args.minecraft), None)
    if not game:
        die(f"there is no Minecraft {args.minecraft}")
    java = json.loads(fetch(f"{meta}/net.minecraft/{args.minecraft}.json")).get("compatibleJavaMajors", [])
    print(f"Minecraft {args.minecraft} ({game['type']}), Java {' or '.join(map(str, java)) or 'unknown'}")
    for kind, uid in (("fabric", "net.fabricmc.fabric-loader"), ("quilt", "org.quiltmc.quilt-loader"),
                      ("neoforge", "net.neoforged"), ("forge", "net.minecraftforge")):
        fitting = []
        for v in json.loads(fetch(f"{meta}/{uid}/index.json"))["versions"]:
            game = next((r.get("equals") for r in v.get("requires", []) if r["uid"] == "net.minecraft"), None)
            if game in (None, args.minecraft):  # Fabric and Quilt loaders fit every Minecraft version they support at all
                fitting.append(v)
        stable = [v for v in fitting if v.get("type") != "beta" and "beta" not in v["version"]]
        if fitting:
            best = (stable or fitting)[0]["version"]
            print(f"  {kind}:{best}" + ("" if stable else "  (only beta versions)"))


def cmd_mod(args):
    catalog = load()
    version = find(catalog, args.id)
    if "loader" not in version:
        die("this version has no mod loader")
    query = urllib.parse.urlencode({
        "loaders": json.dumps([version["loader"]["type"]]),
        "game_versions": json.dumps([version["minecraft"]]),
    })
    releases = json.loads(fetch(f"https://api.modrinth.com/v2/project/{urllib.parse.quote(args.slug)}/version?{query}"))
    if args.version:
        releases = [r for r in releases if r["version_number"] == args.version]
    if not releases:
        die(f"Modrinth has no matching release of {args.slug} for Minecraft {version['minecraft']}")
    release = releases[0]
    file = next((f for f in release["files"] if f["primary"]), release["files"][0])
    files = [f for f in version.get("files", []) if f.get("modrinth") != release["project_id"]]
    files.append({"path": f"mods/{file['filename']}", "url": file["url"], "sha512": file["hashes"]["sha512"],
                  "modrinth": release["project_id"]})
    version["files"] = files
    bump(version)
    save(catalog)
    print(f"added {file['filename']}")
    known = {f.get("modrinth") for f in files}
    for dependency in release["dependencies"]:
        if dependency["dependency_type"] == "required" and dependency["project_id"] not in known:
            print(f"  it also needs the Modrinth project {dependency['project_id']}: run 'mod {args.id} {dependency['project_id']}'")


def cmd_unmod(args):
    catalog = load()
    version = find(catalog, args.id)
    files = [f for f in version.get("files", []) if f["path"] != args.path]
    if len(files) == len(version.get("files", [])):
        die(f"'{args.path}' is not in {args.id}")
    version["files"] = files
    bump(version)
    save(catalog)


def cmd_server(args):
    catalog = load()
    version = find(catalog, args.id)
    servers = version.setdefault("servers", [])
    for server in servers:
        if server["name"] == args.name:
            server["address"] = args.address
            break
    else:
        servers.append({"name": args.name, "address": args.address})
    bump(version)
    save(catalog)


def cmd_java(args):
    downloads = {}
    release = ""
    for platform, (arch, system) in PLATFORMS.items():
        url = (f"https://api.adoptium.net/v3/assets/latest/{args.major}/hotspot"
               f"?architecture={arch}&image_type=jre&os={system}&vendor=eclipse")
        found = json.loads(fetch(url))
        if found:
            package = found[0]["binary"]["package"]
            downloads[platform] = {"url": package["link"], "sha256": package["checksum"]}
            release = found[0]["release_name"]
    print(json.dumps({"java": {"name": args.name, "downloads": downloads}}, indent=2))
    print(f"({release}) paste this into the version and raise its revision", file=sys.stderr)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(required=True)

    def command(name, handler, *arguments):
        sub = commands.add_parser(name)
        sub.set_defaults(handler=handler)
        for argument in arguments:
            sub.add_argument(argument)
        return sub

    command("check", cmd_check)
    command("list", cmd_list)
    command("info", cmd_info, "minecraft")
    new = command("new", cmd_new, "id")
    new.add_argument("--name", required=True)
    new.add_argument("--minecraft", required=True)
    new.add_argument("--description", default="")
    new.add_argument("--loader", help="for example fabric:0.18.4")
    new.add_argument("--copy", help="take Java, servers and memory from this version")
    new.add_argument("--memory", type=int, help="maximum memory in MB")
    new.add_argument("--server", help="NAME=ADDRESS")
    new.add_argument("--default", action="store_true", help="select it for new players")
    command("sync", cmd_sync, "id")
    command("mod", cmd_mod, "id", "slug").add_argument("--version")
    command("unmod", cmd_unmod, "id", "path")
    command("server", cmd_server, "id", "name", "address")
    command("java", cmd_java, "name", "major")
    args = parser.parse_args()
    args.handler(args)


if __name__ == "__main__":
    main()
