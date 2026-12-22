#!/usr/bin/env python3
"""Print an apps.json entry for a zip file: its SHA-256 and size are filled in.

Usage: python3 tools/add_app.py package.zip https://example.com/package.zip "App Name" app-id
"""
import hashlib, json, os, sys

if len(sys.argv) != 5:
    sys.exit(__doc__)
path, url, name, app_id = sys.argv[1:]
h = hashlib.sha256()
with open(path, "rb") as f:
    for chunk in iter(lambda: f.read(1 << 20), b""):
        h.update(chunk)
entry = {"id": app_id, "name": name, "zip": url, "sha256": h.hexdigest(),
         "author": "", "version": "", "category": "", "license": "",
         "short": "", "long": "", "source": "", "icon": "", "needs": [],
         "size": os.path.getsize(path), "writes_to_nand": False}
print(json.dumps(entry, indent=2))
