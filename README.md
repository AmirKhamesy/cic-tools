# cic-tools

Adds two things to the BMW CIC iDrive. Tested on an F30 with CIC High.

- A volume bar, on top of the BMW menus and CarPlay.
- A monitor on the whole screen with live engine values such as boost, temperatures and oil pressure, as numbers and bars.
  It can record them, show the logs as graphs and copy them to a USB stick. It only reads, and only while it is open.

## Requirements

- A CIC with `REMOTE_HMI` coded in. **It will not work without it.** The installer checks this before it changes
  anything.
- An empty USB stick, formatted as FAT32.

## Install

1. Open the [latest release](https://github.com/AmirKhamesy/cic-tools/releases/latest) and download the `cic-tools`
   zip, not "Source code".
2. Unzip it, open the folder and copy `copie_scr.sh` and `APPS` to the USB stick.
3. Start the iDrive, wait until it is fully on, then plug in the stick.
4. A menu comes up after about 30 seconds. Pick **Install**.
5. When it is done, pick **Restart iDrive**.

**Update:** do the same steps with the new release and pick **Update**. Your settings are kept.

**Remove:** plug in the stick and pick **Uninstall**.

Not made or supported by BMW. Use at your own risk.

## Monitor

Multimedia > CIC Tools > Monitor opens it. Press for the options, BACK closes it.

- **Record** starts and stops a log, two presses do it. The top line is red while it records.
- **Saved logs** shows them as graphs.
- **Layout** has 1 to 8 places and a few ready made sets.
- **Settings** has psi or bar, °C or °F, and which values are on the screen and in the log. The logs themselves are always in psi and °C.

While the oil is cold it shows coolant, oil and gearbox from red to green, with the fuel trims or the misfires of each cylinder
under them. At 90 °C your own layout comes back by itself.

It makes way when the camera or another page needs the screen and comes back after it. A recording goes on meanwhile.

## What it changes

The tools and the logs go on the CIC's hard disk. A small plugin of our own (three files, about 20 KB) goes in its own
folder next to the iDrive's plugins and starts them. None of BMW's own files and no other plugin is changed. Uninstall removes all
of it.

The letters of the monitor are Barlow Semi Condensed, under the [SIL Open Font License](apps/monitor/screen/font/OFL.txt).

## Build

Needs Docker. This makes the zip in `dist`:

    ./make_release.sh 0.5.2
