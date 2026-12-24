# Depanneur

An app store for Wii homebrew. It installs, updates and removes apps from an app list you host, along with everything on [Open Shop Channel](https://oscwii.org).

## Features

- Categories, search and sorting.
- Install, update, reinstall and remove.
- Checks every download against its checksum before unpacking.
- Removing an app leaves its save files.
- Works with the Wii Remote or a USB keyboard.

## Using it

1. Download `Depanneur.zip` from Releases and copy `apps/depanneur` into `apps` on your SD card.
2. Start it from the Homebrew Channel with the Wii connected to the internet.
3. It checks for a newer Depanneur when it starts and asks before installing it.

To use a different app list, put its https address on the first line of `apps/depanneur/list_url.txt`. The list format is in `repo/README.md`.

## Submit your app

See [SUBMIT.md](SUBMIT.md).

## Building

Needs devkitPPC, libogc, GRRLIB and the libraries in `LIBS` in the Makefile.

```
python3 tools/embed.py   # after changing anything in data/
make
```
