# Minecraft servers

The version in the catalog and the server must use exactly the same Minecraft version. Minecraft 26.1 needs Java 25.

The catalog has a placeholder now, `127.0.0.1:25565`: a test server that only its own computer can join, so friends see it as
offline. When the owner gives the real address:
`python3 tools/lal.py server vanilla-26.1 "LaL test server" NEW_ADDRESS`, check, merge.

**That address becomes public**, because the catalog is in this repository and on the update server. So use a name or the address of
a proxy, never the address of somebody's home, and switch on the server's whitelist.

A small server needs about 4 GB of memory, a modded one 6 to 8 GB. For a modpack, install the same loader version and every mod that
is not client-only on the server.

On which machine it runs, its open ports and its firewall are private, see [privacy.md](privacy.md).
