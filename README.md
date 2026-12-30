<p align="center"><img src="logo.png" alt="Depanneur" width="512"></p>

An app store for Wii homebrew. It installs, updates and removes apps from its own app list, along with everything on [Open Shop Channel](https://oscwii.org). It also installs Riivolution mods from [GameBanana](https://gamebanana.com).

## Features

- Categories, search and sorting.
- Install, update, reinstall and remove.
- Checks every download against its checksum before unpacking.
- Removing an app leaves its save files.
- Riivolution mods in zip, 7z or rar, installed and removed from the Mods tab.
- Works with the Wii Remote, Classic Controller, Wii U Pro Controller, GameCube controller or a USB keyboard.

## Using it

1. Download `Depanneur.zip` from Releases and copy `apps/depanneur` into `apps` on your SD card.
2. Start it from the Homebrew Channel with the Wii connected to the internet.
3. It checks for a newer Depanneur when it starts and asks before installing it.

To use a different app list, put its https address on the first line of `apps/depanneur/list_url.txt`. The list format is in `repo/README.md`.

## Controllers

| | Classic and Pro | GameCube |
| --- | --- | --- |
| Move the pointer | Left stick or D-pad | Control Stick or D-pad |
| Select, back | A, B | A, B |
| Search, sort | X, Y | X, Y |
| Pages | L and R, or - and + | L and R |
| Scroll a description | Right stick | C Stick |
| Menu | HOME | START |

To pair a Wii U Pro Controller, press SYNC on the console, then SYNC on the controller.

## Mods

Open the Mods tab, pick a game and pick a mod. Depanneur puts it on your SD card; start the game with Riivolution or RiftWii to play it. The list and the downloads come straight from GameBanana.

## Submit your app

See [SUBMIT.md](SUBMIT.md).

## Building

Needs devkitPPC, libogc, GRRLIB and the libraries in `LIBS` in the Makefile.

```
python3 tools/embed.py   # after changing anything in data/
make
```

## AI disclosure

Most of Depanneur's code was written with the help of Claude, an AI assistant. Some of the documentation and on-screen text was also drafted with AI help.
