# Depanneur

An app store for Wii homebrew. It reads an app list that you write and host, and installs, updates and removes those apps on the SD card.

Depanneur 0.1 is an early version. It is not affiliated with any other homebrew site or channel.

## What it does

- Categories: All, Updates, Installed, plus the ones in your list.
- Search, sort by name or newest, and an app page with a description, size, license, what the app needs, and a QR code for its source.
- Install, update one app or all of them, reinstall, and remove.
- Checks every download against the SHA-256 in the list before unpacking. A mismatch installs nothing.
- Refuses unsafe file names in a zip (absolute paths, `..`, characters FAT cannot hold) before it writes any file.
- Keeps a record of the files it installed, so an update deletes files the new version dropped and a removal deletes only what Depanneur put there. Save files an app made itself are left alone.
- Works with the Wii Remote pointer or a USB keyboard.
- Saves the last list to the SD card and refreshes it in the background.
- Certificate checking is on, with no switch to turn it off.

## Using it

1. Copy the `depanneur` folder from the zip into `apps` on your SD card.
2. Start it from the Homebrew Channel. It needs a working internet connection set up in Wii Settings.
3. The default list address is in `source/store.h`. To read a different list, put its https address on the first line of `apps/depanneur/list_url.txt` on the SD card and restart.

The list format and how to add an app are in `repo/README.md`.

## Building

Needs devkitPPC, libogc, GRRLIB and the devkitPro ports listed in `LIBS` in the Makefile. A prebuilt Mbed TLS for the Wii is in `libs/mbedtls`.

```
python3 tools/embed.py   # after changing anything in data/
make
```

## What was tested

Tested on a PC: the zip reader (good, stored, unsafe names, bad checksums, not a zip), SHA-256, the list parser, and the install, update and remove records, using a fake SD card folder. Screen layouts were checked with a software renderer on a PC, which is not the same as a Wii.

Builds cleanly with devkitPPC.

Not tested: anything on a real Wii. The screens, the pointer, the keyboard, downloading, TLS, unpacking to a real SD card, the HOME menu and exiting have not been run on hardware yet. Expect bugs.

## License

The code is MIT, see LICENSE. The background music, "Kokuhaku" (data/theme.ogg), is copyright giggles and is not covered by the MIT license. Credits and the licenses of everything Depanneur uses are in THIRD-PARTY.txt and the licenses folder.
