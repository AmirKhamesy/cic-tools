# cic-tools

Adds a volume bar to the BMW CIC iDrive, on top of the BMW menus and CarPlay. Tested on an F30 with CIC High.

## Install

You need an empty USB stick (FAT32) and a CIC with `REMOTE_HMI` turned on in its coding. Not sure? The menu in step 4
tells you.

1. Open the [latest release](https://github.com/AmirKhamesy/cic-tools/releases/latest) and download the `cic-tools`
   zip, not "Source code".
2. Unzip it, open the folder and copy `copie_scr.sh` and `APPS` to the USB stick.
3. Start the iDrive, wait until it is fully on, then plug in the stick.
4. A menu comes up after about 30 seconds. Pick **Install** with the knob.
5. When it is done, pick **Restart iDrive**.

About a minute after the restart, turn the volume and the bar shows up. Change its look or turn it off in
**Multimedia > CIC Tools**.

**Update:** do the same steps with the new release and pick **Update**. Your settings are kept.

**Remove:** plug in the stick and pick **Uninstall**.

Not made or supported by BMW. Use at your own risk.

## If something goes wrong

- **Install is greyed out:** the menu shows why. `REMOTE_HMI` is off, or the CIC's software is not the version these
  tools know.
- **The install did not finish:** `CICTOOLS.TXT` on the stick says what was done.
- **The bar stopped coming up:** after two starts in a row that were cut short, or a problem right after a start, the
  tools stay off until you install again. After three, the CIC Tools page stays away too.
- **The menu does not come up and you want to uninstall:** on the stick, delete the file `off` in `APPS/uninstall`,
  plug the stick in, wait about a minute and unplug it.
- **Skip the tools for one start:** plug in a stick with an empty file named `cic-tools-off` at the top before the
  iDrive starts.

## What it changes

The tools go on the CIC's hard disk. A small plugin of our own (three files, about 6 KB) goes in its own folder next to
the iDrive's plugins and starts them. None of BMW's own files and no other plugin is changed. Uninstall removes all
of it.

## Build

Needs Docker.

    ./build/build.sh volume     # writes out/volume/volume
    ./build/build.sh plugin     # writes out/plugin/CicTools.so and checks its shape
    ./build/build.sh menu       # writes out/menu/menu
    ./make_release.sh 0.5.0     # writes dist/cic-tools-0.5.0.zip
    install/test/run_tests.sh   # tests the menu's script, install, boot and uninstall on the Mac
