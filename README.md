<p align="center"><img src="logo.png" alt="Depanneur" width="512"></p>

An app store for Wii homebrew. It installs, updates and removes apps from its own app list, along with everything on [Open Shop Channel](https://oscwii.org). It also installs Riivolution mods from [GameBanana](https://gamebanana.com), plus Newer Super Mario Bros. Wii, its specials and CTGP Revolution.

## Features

- Categories, search and a New tab. Sort by name, newest, most downloaded or top rated.
- Favorites, and a queue to install several apps in one go.
- Shows the free space, and checks it before downloading.
- Install, update, reinstall and remove.
- Open an installed app straight from its page.
- Installs to an SD card or a USB drive.
- Checks every download against its checksum before unpacking.
- Removing an app leaves its save files.
- Riivolution mods in zip, 7z or rar, installed and removed from the Mods tab.
- Themes for the Homebrew Channel, installed from the Themes tab.
- Works with the Wii Remote, Classic Controller, Wii U Pro Controller, GameCube controller or a USB keyboard.

## Ratings and downloads

Each app page shows a download count and the average rating. The count is how many Wiis installed it through Depanneur. For Open Shop Channel apps, the Open Shop's own count is added to that. You can give 1 to 5 stars once the app is installed.

The shop sends the app's name, your stars and a random number it makes for your Wii (`apps/depanneur/id.txt`). Nothing else is saved. The server code is in [`server`](server).

## Using it

1. Download `Depanneur.zip` from Releases and copy `apps/depanneur` into `apps` on your SD card or USB drive.
2. Start it from the Homebrew Channel with the Wii connected to the internet.
3. It checks for a newer Depanneur when it starts and asks before installing it.

To use a different app list, put its https address on the first line of `apps/depanneur/list_url.txt`. The list format is in `repo/README.md`.

## USB drives

With both an SD card and a USB drive plugged in, Settings has a choice for where apps go. Use a FAT32 drive, in the USB port nearer the edge of the console. Some apps only work from the SD card.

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

Open the Mods tab and pick a mod. Depanneur puts it on your SD card, or on the USB drive if there is no card; start the game with Riivolution or RiftWii to play it. Most of the list comes straight from GameBanana. [Newer](https://newerteam.com) (with its specials) and [CTGP Revolution](https://chadsoft.co.uk) are downloaded from their makers' own MEGA links, with pictures and descriptions from their own pages. CTGP starts from the Homebrew Channel.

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
