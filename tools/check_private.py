#!/usr/bin/env python3
"""Looks for private data that must never get into this public repository.

  check_private.py             every file that git tracks or is about to track (run this before each commit)
  check_private.py --history   also every commit on every branch and tag: old contents, messages, names and mail addresses

Finds keys, tokens, passwords in addresses, IP addresses, mail addresses, home folders and files that usually hold sign-ins.
Words of your own (server names, user names, folders) belong into private/words.txt, one per line. Git ignores that folder.
It cannot know everything: also read your change yourself. A harmless find goes into ALLOWED, with a reason.
"""
import pathlib
import re
import subprocess
import sys

RULES = {
    "private key": r"-----BEGIN [A-Z ]*PRIVATE KEY",
    "token": r"\b(gh[pousr]_[A-Za-z0-9]{30,}|github_pat_\w{30,}|glpat-[\w-]{20,}|AKIA[0-9A-Z]{16}|xox[abprs]-[\w-]{10,}"
             r"|sk-[A-Za-z0-9_-]{24,}|AIza[\w-]{35}|eyJ[\w-]{15,}\.eyJ[\w-]{15,}\.[\w-]{10,})",
    "Discord webhook": r"discord(app)?\.com/api/webhooks/\d+",
    "password in an address": r"\b[a-z][a-z0-9+.-]*://[^\s/:@\"'<>{}$]+:[^\s/@\"'<>{}$]+@",
    "password": r"(?i)\b(password|passwd|passphrase|api_?key|secret_?key)\b[\"']?\s*[:=]\s*[\"'][^\"'\s${}<>%]{6,}[\"']",
    "IP address": r"(?<![\w.%-])(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)(?![\w%-]|\.\d)",
    "mail address": r"[\w.+-]+@[\w-]+(?:\.[\w-]+)*\.[A-Za-z]{2,}\b",
    "home folder": r"(?:/Users/|/home/|[A-Z]:\\+Users\\+)(?!runner\b|user\b|username\b|you\b)[A-Za-z][\w.-]*",
}
FILES = re.compile(
    r"(^|/)(\.env(\..*)?|id_(rsa|ed25519|ecdsa)[^/]*|accounts\.json|\.runner|\.credentials[^/]*|[^/]*\.(pem|p8|p12|pfx|ppk|key|kdbx)"
    r"|[^/]*[Kk]ey[^/]*\.txt|private/.*|[^/]*\.local\.md)$")
# What is meant to be public, or an example
ALLOWED = [
    r"127\.0\.0\.\d+|0\.0\.0\.0|255\.255\.255\.\d+|1\.2\.3\.4|1\.1\.1\.1|8\.8\.8\.8",
    r"192\.0\.2\.\d+|198\.51\.100\.\d+|203\.0\.113\.\d+",  # reserved for examples
    r".*@(users\.)?noreply\.(github\.com|anthropic\.com)|noreply@(github|anthropic)\.com",
    r".+@\dx\.png|6\.0\.0\.0",  # picture names, a Windows version number
    r".*@([\w-]+\.)*example\.(com|org|net)|git@(github|gitlab)\.com",
]
ALLOWED = re.compile("|".join(f"(?:{a})" for a in ALLOWED))
SERVER = re.compile(r'"address": "[^"]*",?')
LOCAL = re.compile(r"10\.|192\.168\.|172\.(1[6-9]|2\d|3[01])\.|169\.254\.")
# Files of Prism Launcher, already public. Names and addresses in them are those of its authors.
PRISM = "Import Prism Launcher"

root = pathlib.Path(__file__).resolve().parent.parent


def git(*args):
    return subprocess.run(["git", "-C", root, *args], check=True, capture_output=True).stdout.decode("utf-8", "replace")


def rules():
    found = {name: re.compile(rule) for name, rule in RULES.items()}
    words = root / "private/words.txt"
    lines = [w.strip() for w in words.read_text().splitlines()] if words.is_file() else []
    if words := [re.escape(w) for w in lines if w]:
        found["private word"] = re.compile("|".join(words), re.I)
    return found


def check_line(where, line, found, problems):
    for name, rule in found.items():
        for match in rule.finditer(line):
            if name == "IP address" and SERVER.fullmatch(line.strip()) and "catalog/catalog.json" in where \
                    and not LOCAL.match(match[0]):
                continue  # the address of a Minecraft server is there for everyone to join
            if not ALLOWED.fullmatch(match[0]):
                # do not print secrets: build logs are public too
                problems.add(f"{where}: {name} ({match[0][:4]}…)")


def prism_import():
    # the first commit with this title; empty when git has only a part of the history
    commits = git("log", "--all", "--format=%H", "--reverse", f"--grep=^{PRISM}").split()
    return commits[0] if commits else ""


def check_diff(text, found, problems):
    path = commit = ""
    for line in text.split("\n"):
        if line.startswith("commit "):
            commit = f"commit {line[7:16]}, "
        elif line.startswith("+++ "):
            path = commit + line[6:].strip('"')
            if FILES.search(line[6:].strip('"')):
                problems.add(f"{path}: this kind of file does not belong here")
        elif line.startswith("+"):
            check_line(path, line[1:], found, problems)


def check_files(found, problems, prism):
    check_diff(git("diff", "--text", "--no-color", "--no-ext-diff", "-U0", prism), found, problems)
    for path in git("ls-files", "-z", "--others", "--exclude-standard").split("\0")[:-1]:
        if FILES.search(path):
            problems.add(f"{path}: this kind of file does not belong here")
        for line in (root / path).read_bytes().decode("utf-8", "replace").splitlines():
            check_line(path, line, found, problems)


def check_history(found, problems, prism):
    for commit in git("rev-list", "--all").split():
        for line in git("show", "-s", "--format=%an <%ae>%n%cn <%ce>%n%B", commit).splitlines():
            check_line(f"commit {commit[:9]}", line, found, problems)
    check_diff(git("log", "--all", "-p", "-U0", "--text", "--no-color", "--no-ext-diff", "-m", "--format=commit %H", f"^{prism}"),
               found, problems)


def main():
    history = "--history" in sys.argv[1:]
    found, problems, prism = rules(), set(), prism_import()
    if not prism:
        sys.exit("error: get the whole history first (git fetch --unshallow)")
    check_files(found, problems, prism)
    if history:
        check_history(found, problems, prism)
    if problems:
        print("Private data? Remove it, also from commits that are not pushed yet:", *sorted(problems), sep="\n  ")
        sys.exit(1)
    print("No private data found" + (" in the files and the whole history" if history else ""))


if __name__ == "__main__":
    main()
