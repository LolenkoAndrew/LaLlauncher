# Privacy: this repository is public

Everyone can read every file, every old commit, commit messages, pull requests, releases and the logs of GitHub Actions. What was
public once stays public: others may have copied it.

## Never put here

- Keys, tokens, passwords, sign-ins, `accounts.json`, also not "only for a test" or in encoded form.
- IP addresses of real machines, open ports, firewall notes, SSH users, folders and names of machines, what else runs there.
- Mail addresses, real names, home folders (`/Users/…`, `/home/…`), pictures or logs that show any of these.
- Anything a friend or the owner said in private.

Public on purpose: the GitHub name `LolenkoAndrew`, the address `launcher.eblalka.org`, Prism's public client ID.

Private notes belong into the project's memory, or into the folder `private/`, which git ignores. Secrets for workflows belong into
GitHub's repository secrets.

## Before every commit

1. Read your whole change (`git diff --cached`) with the list above in mind, also file names, comments and the message.
2. Run `python3 tools/check_private.py`. It must find nothing. Words it cannot know go into `private/words.txt` on your computer.
3. Found something, also in old files that are not from you? Remove it, and tell the owner.

`git config core.hooksPath tools/hooks` runs the check before each commit and each push. Do it once in every clone. The workflow
"Privacy" checks the whole history on every push, but then it is already public: it is only the last net.

Commit with a GitHub address that ends in `@users.noreply.github.com` or `noreply@anthropic.com`.

## If something got out

1. Tell the owner at once. A key, token or password must be replaced; removing it from the repository is not enough.
2. Remove it from the files and rewrite the history (only with the owner's yes). GitHub keeps old commits reachable by their hash until
   its support removes them.
3. Look at releases, tags and logs of the workflows too.
