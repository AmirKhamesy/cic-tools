# cic-tools

Small tools for the BMW CIC head unit that run from a USB stick. Nothing gets installed: they stay in memory
until the iDrive turns off.

Tested on an F30 with CIC High.

## Tools

- **volume**: shows the current volume at the bottom right of the screen, on top of the BMW menus and CarPlay.

## Use

Download the zip from Releases and copy what's inside the folder (`copie_scr.sh` and `APPS`) to an empty FAT32
USB stick. Plug it in once the iDrive has started, wait about 30 seconds, then unplug it.

Not made or supported by BMW. Use at your own risk.

## Build

Needs Docker.

    ./build/build.sh volume     # writes out/volume/volume
