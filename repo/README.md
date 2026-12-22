# The app list

Depanneur reads one file, `apps.json`, hosted over https. The `apps.json` in this folder is the default list. The default address is set in `source/store.h` and can be changed on the SD card (see the main README).

## File layout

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
      "license": "MIT",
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

Required for each app: `id`, `name`, `zip` and `sha256`. Everything else is optional.

- `id`: letters, digits, `-` and `_`, up to 39 characters. It must be unique.
- `zip`: an https address. Plain http is refused.
- `sha256`: the SHA-256 of the zip file. Depanneur refuses to unpack a download that does not match.
- `folder`: the main folder the app lives in, shown on the app page.
- `icon`: an https PNG, 128 by 48 pixels works best.
- `size`: bytes, used for the progress bar.
- `writes_to_nand`: set to true if the app can write to the Wii's internal memory, so the page can say so.

An entry with a bad field is skipped and the rest still load.

## Zip layout

The zip is unpacked at the root of the SD card, so it should hold the same folders you would copy by hand, for example `apps/exampleapp/boot.dol`. Only stored and deflate compression are read. Encrypted zips and zip64 are refused, and so is any file name that is absolute, contains `..`, or has characters FAT cannot hold.

## Adding an app

`python3 tools/add_app.py` reads a zip and prints a ready entry with its checksum and size. Paste the entry into `apps.json`.
