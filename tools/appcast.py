#!/usr/bin/env python3
"""Prints the Sparkle feed that installed macOS launchers read to find an update."""
import os
import sys
from email.utils import formatdate
from xml.sax.saxutils import quoteattr

version, archive, signature = sys.argv[1:]
server = os.environ.get("LAL_URL", "https://launcher.eblalka.org").rstrip("/")
url = f"{server}/launcher/{version}/{os.path.basename(archive)}"
print(f"""<?xml version="1.0" encoding="utf-8"?>
<rss version="2.0" xmlns:sparkle="http://www.andymatuschak.org/xml-namespaces/sparkle">
  <channel>
    <title>LaLlauncher</title>
    <item>
      <title>{version}</title>
      <pubDate>{formatdate()}</pubDate>
      <sparkle:version>{version}</sparkle:version>
      <sparkle:shortVersionString>{version}</sparkle:shortVersionString>
      <sparkle:minimumSystemVersion>13.0</sparkle:minimumSystemVersion>
      <enclosure url={quoteattr(url)} length="{os.path.getsize(archive)}" type="application/octet-stream"
                 sparkle:edSignature={quoteattr(signature.strip())}/>
    </item>
  </channel>
</rss>""")
