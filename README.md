# cic-tools

Small tools for the BMW CIC head unit that run from a USB stick. They stay in memory until the iDrive turns off,
or you can install them so they start by themselves.

Tested on an F30 with CIC High.

## Tools

- **volume**: shows the current volume on top of the BMW menus and CarPlay, as a small panel at the bottom right or as a
  wide modern bar at the bottom.

## Use

Download the zip from Releases and copy what's inside the folder (`copie_scr.sh` and `APPS`) to an empty FAT32
USB stick. Plug it in once the iDrive has started. A menu comes up on the screen after about 30 seconds.

Turn the knob to move, press it to pick, and press BACK to close. While the menu is up the knob only works the menu,
and the iDrive gets it back when the menu closes. The menu closes by itself after two minutes without a turn or press.

## Install

The menu shows the iDrive coding, the software version and what is installed. Tick the tools you want, then pick
Install. They go on the head unit's hard disk and start by themselves about a minute after every start of the iDrive.
Once it is done, pick Restart iDrive to start using them.
To start them, install adds a small plugin of its own (three files, about 6 KB) in its own folder next to the iDrive's
plugins. Nothing of the head unit's own software and no other plugin is changed.

The iDrive only loads plugins when `REMOTE_HMI` is on in its coding. The menu says when it is off, and Install stays
greyed out until it is on. Install also refuses and changes nothing if the head unit's software is not the version
these tools know, or if there is not enough room. `CICTOOLS.TXT` on the stick says what was done.

If a start is cut short twice in a row, or the iDrive has a problem right after a start, the tools stop starting by
themselves until you install again.

The plugin also adds a CIC Tools page to the iDrive's Multimedia menu, where the volume bar can be turned on and off
and switched to its modern look.
If the iDrive stops right after a start three times in a row, the page stays away until you install again.

## Update

Plug in the stick from the new release and pick Update in the menu. Settings and logs on the head unit are kept. The
new version starts once the iDrive restarts, which the menu offers when it is done. The plugin is only written again when it changed.

## Uninstall

Pick Uninstall in the menu. It removes the plugin first, then the files on the hard disk. A bar already on the screen
goes away when the iDrive turns off.

If the menu does not come up, uninstall works without it too: on the stick, delete the file `off` in `APPS/uninstall`,
plug the stick in, wait about a minute and unplug it.

To skip the start once without uninstalling, plug in a stick with an empty file named `cic-tools-off` at the top
before the iDrive starts.

Not made or supported by BMW. Use at your own risk.

## Build

Needs Docker.

    ./build/build.sh volume     # writes out/volume/volume
    ./build/build.sh plugin     # writes out/plugin/CicTools.so and checks its shape
    ./build/build.sh menu       # writes out/menu/menu
    ./make_release.sh 0.2.0     # writes dist/cic-tools-0.2.0.zip
    install/test/run_tests.sh   # tests the menu's script, install, boot and uninstall on the Mac
