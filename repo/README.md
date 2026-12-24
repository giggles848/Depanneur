# The app list

`apps.json` is the list Depanneur reads.

```json
{
  "format": 1,
  "name": "My Wii apps",
  "updated": "2026-12-21",
  "apps": [
    {
      "id": "example-app",
      "name": "Example App",
      "zip": "https://example.com/files/ExampleApp.zip",
      "sha256": "64 hex characters, from sha256sum",
      "folder": "apps/exampleapp",
      "author": "Someone",
      "version": "1.0",
      "category": "Games",
      "date": "2026-12-01",
      "short": "One line summary.",
      "long": "A few sentences for the app page.",
      "source": "https://github.com/someone/example-app",
      "icon": "https://example.com/files/example-icon.png",
      "needs": ["Wii Remote", "SD card"],
      "size": 1048576,
      "writes_to_nand": false
    }
  ]
}
```

Only `id`, `name`, `zip` and `sha256` are required.

- `id`: letters, digits, `-` and `_`, up to 39 characters, unique.
- `zip`: an https link. It unpacks onto the root of the SD card, like `apps/exampleapp/boot.dol`. A zip with one extra folder around `apps`, or just one folder holding `boot.dol`, also works when `folder` is set.
- `icon`: an https PNG, 128 x 48.
- `size`: in bytes.
- `writes_to_nand`: true if the app can write to the Wii's internal memory.

`python3 tools/add_app.py` prints an entry with the checksum and size filled in.

## Automatic updates

Add `"repo": "owner/name"` to an entry and it follows that repo's newest GitHub release. The zip can have any name. If a release has more than one, the one that installs into `folder` is used. The check runs every five minutes.
