# cic-tools

Small tools for the BMW CIC head unit that run from a USB stick. They stay in memory until the iDrive turns off,
or you can install them so they start by themselves.

Tested on an F30 with CIC High.

## Tools

- **volume**: shows the current volume at the bottom right of the screen, on top of the BMW menus and CarPlay.

## Use

Download the zip from Releases and copy what's inside the folder (`copie_scr.sh` and `APPS`) to an empty FAT32
USB stick. Plug it in once the iDrive has started, wait about 30 seconds, then unplug it.

## Install

Installing puts the tools on the head unit's hard disk and starts them about a minute after every start of the
iDrive. To start them, it adds a small plugin of its own (two files, about 3 KB) in its own folder next to the
iDrive's plugins. Nothing of the head unit's own software and no other plugin is changed.

The iDrive only loads plugins when `REMOTE_HMI` is on in its coding. Install checks this and refuses while it is off.

1. On the stick, delete the file `off` in `APPS/install`.
2. Plug the stick in once the iDrive has started, wait about a minute, then unplug it.
3. Put an empty file named `off` back in `APPS/install`.

`CICTOOLS.TXT` on the stick says what was done. Install refuses and changes nothing if the head unit's software is
not the version these tools know, if `REMOTE_HMI` is off, or if there is not enough room.

If a start is cut short twice in a row, or the iDrive has a problem right after a start, the tools stop starting by
themselves until you install again.

## Update

Same steps as Install, with the stick from the new release. Settings and logs on the head unit are kept. The new
version starts at the next start of the iDrive. The plugin is only written again when it changed.

## Uninstall

Same steps as Install, but with the `off` file in `APPS/uninstall`. It removes the plugin first, then the files on the
hard disk. A bar already on the screen goes away when the iDrive turns off.

To skip the start once without uninstalling, plug in a stick with an empty file named `cic-tools-off` at the top
before the iDrive starts.

Not made or supported by BMW. Use at your own risk.

## Build

Needs Docker.

    ./build/build.sh volume     # writes out/volume/volume
    ./build/build.sh plugin     # writes out/plugin/CicTools.so and checks its shape
    ./make_release.sh 0.2.0     # writes dist/cic-tools-0.2.0.zip
    install/test/run_tests.sh   # tests install, boot and uninstall on the Mac
