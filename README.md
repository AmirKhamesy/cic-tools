# cic-tools

Adds two things to the BMW CIC iDrive. Tested on an F30 with CIC High.

- A volume bar, on top of the BMW menus and CarPlay.
- A Monitor page with live engine values such as boost, temperatures and oil pressure. It can record them, copy the logs to
  a USB stick and show them as graphs. It only reads, and only while the page is open.

## Requirements

- A CIC with `REMOTE_HMI` coded in. **It will not work without it.** The installer checks this before it changes
  anything.
- An empty USB stick, formatted as FAT32.

## Install

1. Open the [latest release](https://github.com/AmirKhamesy/cic-tools/releases/latest) and download the `cic-tools`
   zip, not "Source code".
2. Unzip it, open the folder and copy `copie_scr.sh` and `APPS` to the USB stick.
3. Start the iDrive, wait until it is fully on, then plug in the stick.
4. A menu comes up after about 30 seconds. Pick **Install** with the knob.
5. When it is done, pick **Restart iDrive**.

**Update:** do the same steps with the new release and pick **Update**. Your settings are kept.

**Remove:** plug in the stick and pick **Uninstall**.

Not made or supported by BMW. Use at your own risk.

## What it changes

The tools and the logs go on the CIC's hard disk. A small plugin of our own (three files, about 30 KB) goes in its own
folder next to the iDrive's plugins and starts them. None of BMW's own files and no other plugin is changed. Uninstall removes all
of it.

## Build

Needs Docker. This makes the zip in `dist`:

    ./make_release.sh 0.5.2
