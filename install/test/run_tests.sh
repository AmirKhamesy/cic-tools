#!/bin/sh
# runs install, boot and uninstall on the Mac against a fake CIC, once with ksh and once with dash
set -u
cd "$(dirname "$0")/.."
SRC=$PWD
W=$(mktemp -d /tmp/cit.XXXX)
FAILS=0
[ -n "${KEEP:-}" ] || trap 'chmod -R u+w "$W"; rm -rf "$W"' EXIT

ok() {
 if "$@" > /dev/null 2>&1; then echo "ok   $NAME"; else echo "FAIL $NAME"; echo "     $*, the log ends with: $(tail -2 "${STICK:-}/CICTOOLS.TXT" 2>/dev/null)"; FAILS=$((FAILS + 1)); fi
}

no() {
 if "$@" > /dev/null 2>&1; then echo "FAIL $NAME"; FAILS=$((FAILS + 1)); else echo "ok   $NAME"; fi
}

logged() {
 grep -q "$1" "$STICK/CICTOOLS.TXT"
}

booted() {
 grep -q "$1" "$BASE/boot.txt"
}

# stand-ins for the CIC's pidin, df, codingtool and mount, and a cp that can be made to fail
fake_tools() {
 mkdir -p "$W/bin"
 cat > "$W/bin/pidin" <<'EOF'
#!/bin/sh
echo pidin
[ -f "$CICTOOLS_ROOT/hmi-up" ] && echo usr/Hmi/bin/HmiMain
exit 0
EOF
 cat > "$W/bin/df" <<'EOF'
#!/bin/sh
case "$*" in
*EFS_RO*) echo "/dev/fs0p3  32512  31506  ${FAKE_FLASH_KB:-1005}  97%  /mnt/EFS_RO" ;;
*) echo "/dev/hd0t77.5  168632  19526  ${FAKE_FREE_KB:-149106}  12%  /mnt/hbdebug/" ;;
esac
EOF
 cat > "$W/bin/codingtool" <<'EOF'
#!/bin/sh
[ "$*" = "get gHMI fREMOTE_HMI" ] || exit 1
echo "codingtool set  gHMI fREMOTE_HMI ${FAKE_REMOTE_HMI:-vAKTIV} # 0x1"
EOF
 # read only flash = no write permission anywhere in the fake EFS_RO
 cat > "$W/bin/mount" <<'EOF'
#!/bin/sh
F=$CICTOOLS_ROOT/mnt/EFS_RO
case "$*" in
"-uw /mnt/EFS_RO" | "-u -w /dev/fs0p3 /mnt/EFS_RO") [ -n "${FAKE_RW_FAILS:-}" ] && exit 1; chmod -R u+w "$F"; echo rw > "$CICTOOLS_ROOT/flash" ;;
"-ur /mnt/EFS_RO" | "-u -r /dev/fs0p3 /mnt/EFS_RO") chmod -R a-w "$F"; echo ro > "$CICTOOLS_ROOT/flash" ;;
*) exit 1 ;;
esac
echo "$*" >> "$CICTOOLS_ROOT/mount.log"
EOF
 cat > "$W/bin/cp" <<'EOF'
#!/bin/sh
case "$*" in *"${FAKE_CP_FAILS:-no such file}"*) exit 1 ;; esac
exec /bin/cp "$@"
EOF
 printf '#!/bin/sh\n' > "$W/bin/sync" # the Mac's own takes long and there is no stick to pull out
 chmod 755 "$W/bin"/*
}

# a stick laid out like a release, with a fake version check and a fake app
make_stick() {
 A=$STICK/APPS
 mkdir -p "$A/install" "$A/uninstall" "$A/volume"
 cp install.sh "$A/install/run.sh"
 cp common.sh start.sh switch.sh open.sh CicTools.manifest CicTools.xml "$A/install/"
 echo "plugin $2" > "$A/install/CicTools.so"
 cp uninstall.sh "$A/uninstall/run.sh"
 cp common.sh "$A/uninstall/"
 echo "$1" > "$A/install/version"
 printf '#!/bin/sh\n[ "$1" = sums ] && { [ -n "${FAKE_DAMAGED:-}" ] && echo "$FAKE_DAMAGED" && exit 3; exit 0; }\nexit ${FAKE_VERSION:-0}\n' > "$A/install/vercheck"
 : > "$A/install/sums"
 mkdir -p "$A/codes"
 cp ../apps/codes/*.sh "$A/codes/"
 printf '#!/bin/sh\necho "= $LD_LIBRARY_PATH $2" > "$1"\n' > "$A/codes/codes"
 echo "list $1" > "$A/codes/faults.dat"
 echo "screen $1" > "$A/codes/screen"
 cat > "$A/volume/run.sh" <<'EOF'
echo started >> "$APP/ran"
[ -n "${CRASH_HMI:-}" ] && rm -f "$CICTOOLS_ROOT/hmi-up"
[ -n "${CRASH_CORE:-}" ] && : > "$CICTOOLS_ROOT/mnt/hbdebug/core/HmiMain.2.core"
exit 0
EOF
 echo "guard $1" > "$A/volume/guard.sh"
 echo "binary $1" > "$A/volume/volume"
 mkdir -p "$A/sometool"
 echo "exit 0" > "$A/sometool/run.sh"
 : > "$A/sometool/off"
 # what the menu runs, with a stand-in for the menu program
 cp install.sh uninstall.sh menu.sh "$A/install/"
 cp test/menu_mock.sh "$A/install/menu"
 chmod 755 "$A/install/vercheck" "$A/volume/volume" "$A/codes/codes" "$A/install/menu"
 : > "$A/install/off"
 : > "$A/uninstall/off"
}

# BMW's plugins and, with $1, another project's plugin in the read only flash
new_cic() {
 [ -d "$W/root" ] && chmod -R u+w "$W/root" && rm -rf "$W/root"
 ROOT=$W/root
 STICK=$ROOT/fs/usb0
 BASE=$ROOT/mnt/hbdebug/cic-tools
 PLUGINS=$ROOT/mnt/EFS_RO/Hmi/data/ro/Plugins
 PLUGIN=$PLUGINS/CTL
 mkdir -p "$ROOT/mnt/hbdebug/core" "$ROOT/proc" "$ROOT/tmp" "$STICK" "$PLUGINS/PIM" "$PLUGINS/A4AApp"
 echo "<plugin><name>PIM</name></plugin>" > "$PLUGINS/PIM/PIM.manifest"
 echo "<plugin><name>A4AApp</name></plugin>" > "$PLUGINS/A4AApp/A4AApp.manifest"
 [ -n "${1:-}" ] && add_other_plugin
 echo ro > "$ROOT/flash"
 chmod -R a-w "$ROOT/mnt/EFS_RO"
 : > "$ROOT/hmi-up"
 make_stick 0.1.0 1
}

add_other_plugin() {
 mkdir -p "$PLUGINS/Other" "$ROOT/mnt/hbdebug/other"
 echo "<plugin><name>OtherPlugin</name></plugin>" > "$PLUGINS/Other/OtherPlugin.manifest"
 echo "other library" > "$PLUGINS/Other/OtherPlugin.so"
 echo "other menu" > "$PLUGINS/Other/OtherPlugin.xml"
 echo "other settings" > "$ROOT/mnt/hbdebug/other/settings"
}

# another project installs its plugin the same way: open the flash, write, close it
other_project_installs() {
 chmod -R u+w "$ROOT/mnt/EFS_RO"
 add_other_plugin
 chmod -R a-w "$ROOT/mnt/EFS_RO"
}

other_files() {
 (cd "$ROOT/mnt" && find EFS_RO hbdebug/other -type f ! -path "*CicTools*" -exec cksum {} + | sort)
}

# run_app NAME [FAKE_SETTING=VALUE...]
run_app() {
 a=$1
 shift
 rm -f "$STICK/APPS/$a/off"
 (cd / && env PATH="$W/bin:$PATH" CICTOOLS_ROOT="$ROOT" USB="$STICK" APP="$STICK/APPS/$a" "$@" $SH "$STICK/APPS/$a/run.sh") > /dev/null 2>&1
 RC=$?
 : > "$STICK/APPS/$a/off"
 [ "$(cat "$ROOT/flash")" = ro ] || FLASH_LEFT_OPEN="$FLASH_LEFT_OPEN $a"
 return $RC
}

# run_menu PICK [FAKE_SETTING=VALUE...]: the stick's menu, where the stand-in picks PICK; what it saw goes to $SEEN.*
run_menu() {
 pick=$1
 shift
 SEEN=$W/seen
 rm -f "$SEEN".*
 (cd / && env PATH="$W/bin:$PATH" CICTOOLS_ROOT="$ROOT" CICTOOLS_MENU_FILES="$W/menu" MENU_POLL=0.05 MENU_PICK="$pick" MENU_SEEN="$SEEN" \
  USB="$STICK" APP="$STICK/APPS/install" "$@" $SH "$STICK/APPS/install/menu.sh") > /dev/null 2>&1
 RC=$?
 [ "$(cat "$ROOT/flash")" = ro ] || FLASH_LEFT_OPEN="$FLASH_LEFT_OPEN menu"
 return $RC
}

saw() {
 grep -qx "$2" "$SEEN.$1"
}

menu_files_left() {
 ls "$W"/menu* > /dev/null 2>&1
}

# what HmiMain does at boot with REMOTE_HMI on: load each plugin folder with a manifest, ours marks it ran and runs start.sh
# boot [FAKE_SETTING=VALUE...]
boot() {
 rm -f "$ROOT"/tmp/*
 [ -f "$PLUGIN/CicTools.manifest" ] && [ -f "$PLUGIN/CicTools.so" ] && [ -f "$BASE/start.sh" ] || return 0
 : > "$ROOT/tmp/cictools-plugin-loaded"
 : > "$ROOT/tmp/cictools-plugin-ran"
 (cd / && env PATH="$W/bin:$PATH" CICTOOLS_ROOT="$ROOT" HMI_WAIT=0 SETTLE=0 GOOD_AFTER=0 "$@" /bin/ksh "$BASE/start.sh") > /dev/null 2>&1
 return 0
}

open_menu() {
 env PATH="$W/bin:$PATH" CICTOOLS_ROOT="$ROOT" CICTOOLS_MENU_FILES="$W/menu" MENU_POLL=0.05 MENU_PICK= MENU_SEEN="$W/seen" \
  $SH "$BASE/open.sh" "$@" > /dev/null 2>&1
}

switch() {
 env PATH="$W/bin:$PATH" CICTOOLS_ROOT="$ROOT" $SH "$BASE/switch.sh" "$@" > /dev/null 2>&1
}

starts() {
 [ -f "$BASE/apps/volume/ran" ] && wc -l < "$BASE/apps/volume/ran" | tr -d ' ' || echo 0
}

nothing_installed() {
 [ ! -e "$BASE" ] && [ ! -e "$PLUGIN" ]
}

flash_untouched() {
 [ ! -f "$ROOT/mount.log" ]
}

install_and_boot() {
 new_cic
 NAME="refuses another software version"
 run_app install FAKE_VERSION=1
 ok logged "REFUSED: another software version"
 NAME="  and changes nothing"
 ok nothing_installed

 new_cic
 NAME="refuses when the main program is not found"
 run_app install FAKE_VERSION=2
 ok logged "REFUSED: BMW's main program not found"

 new_cic
 NAME="refuses when REMOTE_HMI is off"
 run_app install FAKE_REMOTE_HMI=vNICHT_AKTIV
 ok logged "REFUSED: REMOTE_HMI is off"
 NAME="  and changes nothing"
 ok sh -c "[ ! -e '$BASE' ] && [ ! -e '$PLUGIN' ] && [ ! -f '$ROOT/mount.log' ]"

 new_cic
 NAME="refuses when REMOTE_HMI cannot be read"
 run_app install FAKE_REMOTE_HMI=garbled
 ok logged "REFUSED: could not read REMOTE_HMI"
 ok nothing_installed

 new_cic
 chmod u+w "$ROOT/mnt/EFS_RO/Hmi/data/ro"
 chmod -R u+w "$PLUGINS" && rm -rf "$PLUGINS"
 NAME="refuses without a plugin folder"
 run_app install
 ok logged "REFUSED: .*Plugins is missing"
 ok nothing_installed

 new_cic
 NAME="refuses low hard disk space"
 run_app install FAKE_FREE_KB=500
 ok logged "REFUSED: hard disk needs"
 ok nothing_installed

 new_cic
 NAME="refuses low flash space"
 run_app install FAKE_FLASH_KB=100
 ok logged "REFUSED: flash needs"
 NAME="  and changes nothing"
 ok nothing_installed
 ok flash_untouched

 new_cic
 chmod -R u+w "$PLUGINS"
 mkdir "$PLUGIN"
 echo "<plugin><name>Someone</name></plugin>" > "$PLUGIN/CicTools.manifest"
 chmod -R a-w "$PLUGINS"
 NAME="refuses when Plugins/CTL is someone elses"
 run_app install
 ok logged "REFUSED: Plugins/CTL holds a plugin that is not ours"
 NAME="  and uninstall leaves it alone"
 run_app uninstall
 ok grep -q Someone "$PLUGIN/CicTools.manifest"
 ok logged "plugin: left alone"

 new_cic
 rm "$STICK/APPS/uninstall/off"
 NAME="refuses while uninstall is turned on"
 run_app install
 ok logged "REFUSED: uninstall is turned on too"
 : > "$STICK/APPS/uninstall/off"

 new_cic
 NAME="refuses damaged files on the stick"
 run_app install FAKE_DAMAGED=install/CicTools.so
 ok logged "REFUSED: files on the stick are damaged, copy the release onto it again: install/CicTools.so"
 NAME="  and changes nothing"
 ok nothing_installed
 ok flash_untouched

 new_cic
 rm "$STICK/APPS/install/sums"
 NAME="refuses without the sums on the stick"
 run_app install
 ok logged "REFUSED: APPS/install/sums is missing"

 new_cic
 rm "$STICK/APPS/install/CicTools.so"
 NAME="refuses without the plugin on the stick"
 run_app install
 ok logged "REFUSED: APPS/install/CicTools.so is missing"

 new_cic
 NAME="flash that does not open stops the install"
 run_app install FAKE_RW_FAILS=1
 ok logged "STOPPED: could not open the flash"
 NAME="  no plugin, nothing starts"
 ok sh -c "[ ! -e '$PLUGIN' ] && [ -f '$BASE/updating' ]"

 new_cic
 NAME="a failed flash write stops the install"
 run_app install FAKE_CP_FAILS=CicTools.manifest
 ok logged "STOPPED: copy to .*CicTools.manifest failed"
 NAME="  no manifest so HmiMain skips the folder, and nothing starts"
 ok sh -c "[ ! -e '$PLUGIN/CicTools.manifest' ] && [ ! -e '$PLUGIN/CicTools.manifest.new' ] && [ -f '$BASE/updating' ]"
 NAME="  install again finishes it"
 run_app install
 ok logged "INSTALLED 0.1.0"
 ok cmp "$STICK/APPS/install/CicTools.manifest" "$PLUGIN/CicTools.manifest"

 new_cic
 NAME="fresh install"
 ok run_app install
 ok logged "INSTALLED 0.1.0"
 NAME="  plugin in its own folder"
 ok sh -c "cmp '$STICK/APPS/install/CicTools.so' '$PLUGIN/CicTools.so' && cmp '$STICK/APPS/install/CicTools.manifest' '$PLUGIN/CicTools.manifest'"
 NAME="  plugin files read only"
 ok sh -c "ls -l '$PLUGIN/CicTools.so' | grep -q '^-r-xr-xr-x'"
 NAME="  its UI description next to it, as the manifest says"
 ok sh -c "cmp '$STICK/APPS/install/CicTools.xml' '$PLUGIN/CicTools.xml' && grep -q '<DescFile>/usr/Hmi/data/ro/Plugins/CTL/CicTools.xml</DescFile>' '$PLUGIN/CicTools.manifest'"
 NAME="  plugin folder not writable by others"
 ok sh -c "ls -ld '$PLUGIN' | grep -q '^d....-..-.'"
 NAME="  marks in RAM that it was installed this start"
 ok test -f "$ROOT/tmp/cictools-installed-now"
 NAME="  flash opened once and closed again"
 ok sh -c "[ \"\$(cat '$ROOT/mount.log')\" = \"\$(printf -- '-uw /mnt/EFS_RO\n-ur /mnt/EFS_RO')\" ]"
 NAME="  app and tools on the hard disk"
 ok sh -c "cmp '$STICK/APPS/volume/volume' '$BASE/apps/volume/volume' && cmp '$STICK/APPS/volume/guard.sh' '$BASE/apps/volume/guard.sh' && test -x '$BASE/start.sh' && test -x '$BASE/vercheck'"
 NAME="  the code reader starts with BMW's libraries"
 ok sh -c "CICTOOLS_ROOT='$ROOT' $SH '$BASE/apps/codes/read.sh' && grep -q '^= /usr/lib:.* $BASE/apps/codes/faults.dat' '$ROOT/tmp/cictools-codes.txt'"
 NAME="  with its list, its screen and the script that saves"
 ok sh -c "for f in faults.dat screen screen.sh reader.sh clear.sh save.sh; do cmp '$STICK/APPS/codes/'\$f '$BASE/apps/codes/'\$f || exit 1; done"
 NAME="  apps that are off on the stick are left out"
 no test -e "$BASE/apps/sometool"
 NAME="  version written"
 ok grep -qx "0.1.0" "$BASE/version"
 NAME="  no leftovers"
 no sh -c "ls -R '$ROOT/mnt' | grep -q '\.new$\|updating'"
 NAME="  BMW's plugins untouched"
 ok sh -c "grep -q PIM '$PLUGINS/PIM/PIM.manifest' && grep -q A4AApp '$PLUGINS/A4AApp/A4AApp.manifest'"
 NAME="  stick off files back"
 ok test -f "$STICK/APPS/install/off"

 NAME="boot starts the app once the iDrive is up"
 boot
 ok test "$(starts)" = 1
 NAME="  and marks the start finished"
 ok booted "boot 1: running fine"
 NAME="  guard state clean"
 no sh -c "ls '$BASE/state' | grep -q 'starting\|retry\|held'"

 NAME="boot waits for the iDrive and starts nothing without it"
 rm -f "$ROOT/hmi-up"
 boot
 ok booted "boot 2: the iDrive was not up"
 ok test "$(starts)" = 1
 : > "$ROOT/hmi-up"

 NAME="a start that did not finish is tried once more"
 : > "$BASE/state/starting"
 boot
 ok booted "the last start did not finish, trying once more"
 ok test "$(starts)" = 2

 NAME="two starts that did not finish hold the apps off"
 : > "$BASE/state/starting"
 : > "$BASE/state/retry"
 boot
 ok booted "held off: the last two starts did not finish"
 ok test "$(starts)" = 2
 NAME="  and they stay off at the next boot"
 boot
 ok test "$(starts)" = 2
 ok booted "held off after starts that did not finish"

 NAME="install again resets the guard without opening the flash"
 rm -f "$ROOT/mount.log"
 run_app install
 ok test ! -f "$BASE/state/held"
 ok logged "plugin: same"
 ok flash_untouched
 boot
 ok test "$(starts)" = 3

 NAME="a crash report of the monitor does not hold them off"
 : > "$BASE/state/starting"
 : > "$ROOT/mnt/hbdebug/core/screen.1.core"
 boot
 ok booted "the last start did not finish, trying once more"
 ok test "$(starts)" = 4

 NAME="a crash report during the last start holds them off"
 : > "$BASE/state/starting"
 : > "$ROOT/mnt/hbdebug/core/HmiMain.1.core"
 boot
 ok booted "held off: the iDrive wrote a crash report during the last start"
 ok test "$(starts)" = 4
 run_app install

 NAME="the iDrive going down after the start counts as a start that did not finish"
 boot CRASH_HMI=1
 ok booted "the iDrive went down after the start"
 ok test -f "$BASE/state/starting"
 : > "$ROOT/hmi-up"
 boot
 ok booted "the last start did not finish, trying once more"
 NAME="a crash report after the start holds them off"
 boot CRASH_CORE=1
 ok booted "held off: the iDrive wrote a crash report after the start"
 run_app install

 NAME="off file on the hard disk stops the start"
 : > "$BASE/off"
 n=$(starts)
 boot
 ok booted "switched off on the hard disk"
 ok test "$(starts)" = "$n"
 rm "$BASE/off"

 NAME="off file on the stick stops the start"
 : > "$STICK/cic-tools-off"
 boot
 ok booted "switched off by the stick"
 ok test "$(starts)" = "$n"
 rm "$STICK/cic-tools-off"

 NAME="unknown software at boot starts nothing"
 boot FAKE_VERSION=1
 ok booted "software not known"
 ok test "$(starts)" = "$n"

 NAME="an unfinished update starts nothing"
 : > "$BASE/updating"
 boot
 ok booted "an update did not finish"
 ok test "$(starts)" = "$n"
 rm "$BASE/updating"

 NAME="update to a newer release with the same plugin"
 : > "$BASE/apps/volume/off"
 echo "kept" > "$BASE/apps/volume/log-start.txt"
 rm -f "$ROOT/mount.log"
 make_stick 0.2.0 1
 run_app install
 ok logged "UPDATED 0.1.0 to 0.2.0"
 NAME="  new files in place, flash not opened"
 ok sh -c "grep -q 'binary 0.2.0' '$BASE/apps/volume/volume' && grep -qx 0.2.0 '$BASE/version'"
 ok flash_untouched
 NAME="  settings and logs kept"
 ok sh -c "test -f '$BASE/apps/volume/off' && grep -q kept '$BASE/apps/volume/log-start.txt' && test -f '$BASE/boot.txt'"
 NAME="  boot log copied to the stick"
 ok test -f "$STICK/APPS/install/boot.txt"
 rm "$BASE/apps/volume/off"

 NAME="update with a new plugin writes only the plugin library"
 make_stick 0.3.0 2
 run_app install
 ok logged "UPDATED 0.2.0 to 0.3.0"
 ok logged "plugin: to write: CicTools.so$"
 ok grep -q "plugin 2" "$PLUGIN/CicTools.so"

 NAME="uninstall"
 ok run_app uninstall
 ok logged "UNINSTALLED"
 NAME="  removes everything it made"
 ok nothing_installed
 NAME="  keeps BMW's plugins and the plugin folder"
 ok sh -c "test -f '$PLUGINS/PIM/PIM.manifest' && test -d '$PLUGINS' && test -d '$ROOT/mnt/hbdebug/core'"
 NAME="  saves the logs to the stick"
 ok test -f "$STICK/APPS/uninstall/saved/boot.txt"
 NAME="boot after uninstall does nothing"
 boot
 ok nothing_installed

 NAME="uninstall when nothing is installed"
 ok run_app uninstall
 ok logged "plugin: not there"

 new_cic
 run_app install
 NAME="uninstall with a flash that does not open"
 run_app uninstall FAKE_RW_FAILS=1
 ok logged "UNINSTALL NOT COMPLETE"
 NAME="  hard disk files gone so the plugin has nothing to start"
 ok sh -c "[ ! -e '$BASE' ] && [ -f '$PLUGIN/CicTools.manifest' ]"
 NAME="  running it again finishes it"
 run_app uninstall
 ok logged "UNINSTALLED"
 ok nothing_installed

 new_cic
 chmod -R u+w "$PLUGINS"
 mkdir -p "$PLUGIN" "$BASE/apps/volume"
 echo half > "$PLUGIN/CicTools.so"
 echo half > "$PLUGIN/CicTools.manifest.new"
 echo half > "$BASE/apps/volume/volume.new"
 chmod -R a-w "$PLUGINS"
 NAME="uninstall of a half install"
 ok run_app uninstall
 ok nothing_installed

 new_cic other
 before=$(other_files)
 NAME="with another project's plugin: install"
 ok run_app install
 ok logged "INSTALLED 0.1.0"
 boot
 ok test "$(starts)" = 1
 NAME="  update"
 make_stick 0.2.0 2
 ok run_app install
 NAME="  uninstall"
 ok run_app uninstall
 ok nothing_installed
 NAME="  its files untouched"
 ok test "$before" = "$(other_files)"

 new_cic
 NAME="the other project installed after ours"
 run_app install
 other_project_installs
 before=$(other_files)
 make_stick 0.2.0 2
 ok run_app install
 ok run_app uninstall
 ok nothing_installed
 NAME="  its files untouched"
 ok test "$before" = "$(other_files)"
}

menu_and_switch() {
 new_cic
 NAME="menu shows what it found"
 run_menu ""
 ok saw before "stick 0.1.0"
 ok saw before "installed "
 ok saw before "coding on"
 ok saw before "software known"
 ok saw before "app volume 0"
 ok saw before "usb $STICK"
 ok saw before "boot not"
 NAME="  and leaves no files behind"
 no menu_files_left
 NAME="menu shows REMOTE_HMI off"
 run_menu "" FAKE_REMOTE_HMI=vNICHT_AKTIV
 ok saw before "coding off"
 NAME="menu shows another software version"
 run_menu "" FAKE_VERSION=1
 ok saw before "software other"
 NAME="menu installs the apps picked"
 run_menu "install volume"
 ok saw done 0
 ok test -f "$BASE/apps/volume/volume"
 ok test -f "$PLUGIN/CicTools.manifest"
 ok saw after "installed 0.1.0"
 ok saw after "app volume 1"
 ok saw after "app codes 0"
 ok saw after "boot pending"
 NAME="  and only those"
 no test -e "$BASE/apps/codes"
 NAME="  without telling to put an off file back"
 no logged "off file back"
 NAME="  and starts them at boot"
 boot
 ok test "$(starts)" = 1
 NAME="  and after that start shows they started"
 run_menu ""
 ok saw before "boot started"
 NAME="  or that HmiMain loaded it but did not start it"
 rm -f "$ROOT"/tmp/*
 : > "$ROOT/tmp/cictools-plugin-loaded"
 run_menu ""
 ok saw before "boot loaded"
 NAME="  or that they did not, when HmiMain left them out"
 rm -f "$ROOT"/tmp/*
 run_menu ""
 ok saw before "boot not"
 NAME="menu install with nothing picked is refused"
 run_menu "install"
 ok saw done 1
 ok logged "REFUSED: no apps picked"
 NAME="menu update"
 make_stick 0.2.0 2
 run_menu "install volume"
 ok saw done 0
 ok saw after "installed 0.2.0"
 ok logged "UPDATED 0.1.0 to 0.2.0"
 NAME="monitor logs are copied when the menu opens"
 L=$BASE/apps/monitor/logs
 mkdir -p "$L" "$STICK/APPS/monitor"
 cp "$SRC/../apps/monitor/sync.sh" "$STICK/APPS/monitor/"
 echo one > "$L/log-0001.csv"; echo two > "$L/log-0002.csv"
 echo volume > "$ROOT/tmp/volume.log"
 echo busy > "$ROOT/mnt/hbdebug/core/SystemLoad.log"; echo us > "$BASE/apps/monitor/last.txt"
 run_menu ""
 ok test "$(cat "$STICK/MONITOR-LOGS"/log-0001.csv "$STICK/MONITOR-LOGS"/log-0002.csv | tr '\n' ' ')" = "one two "
 ok test -f "$L/log-0001.csv"
 ok logged "monitor logs: 2 logs saved to USB"
 ok grep volume "$STICK/APPS/install/volume-log.txt"
 ok grep busy "$STICK/APPS/install/SystemLoad.log"
 ok grep us "$STICK/APPS/install/monitor-last.txt"
 NAME="  a failed copy leaves nothing half done"
 echo three > "$L/log-0003.csv"
 run_menu "" FAKE_CP_FAILS=MONITOR-LOGS
 ok test "$(ls "$STICK/MONITOR-LOGS" | wc -l | tr -d ' ')" = 2
 ok logged "monitor logs: Stick full or not working"
 NAME="  uninstall from the menu saves them first"
 echo busy > "$L/log-0004.part"
 run_menu "uninstall"
 ok test "$(cat "$STICK/MONITOR-LOGS/log-0003.csv")" = three
 ok test "$(cat "$STICK/APPS/install/saved/log-0004.part")" = busy
 no test -d "$BASE"
 rm -rf "$STICK/APPS/monitor"
 NAME="the monitor has two programs"
 new_cic
 M=$STICK/APPS/monitor
 mkdir -p "$M" "$BASE/apps/monitor/logs"
 for f in run.sh read.sh screen.sh monitor screen OFL.txt; do echo "$f" > "$M/$f"; done
 for f in rows screen.txt logs/log-0001.csv; do echo mine > "$BASE/apps/monitor/$f"; done
 sleep 30 & fake=$!
 echo $fake > "$ROOT/tmp/cictools-screen.pid"
 (while kill -0 $fake 2> /dev/null; do sleep 0.1; done; rm -f "$ROOT/tmp/cictools-screen.pid") &
 CICTOOLS_APPS=monitor run_app install
 for f in run.sh read.sh screen.sh monitor screen OFL.txt; do ok cmp "$M/$f" "$BASE/apps/monitor/$f"; done
 ok test -x "$BASE/apps/monitor/screen"
 NAME="  an update closes the one that is open first"
 ok logged "monitor: closed"
 no kill -0 $fake
 NAME="  the fault codes and their reader too"
 sleep 30 & fake=$!
 sleep 30 & other=$!
 echo $fake > "$ROOT/tmp/cictools-codes-screen.pid"
 echo $other > "$ROOT/tmp/cictools-codes.pid"
 CICTOOLS_APPS=monitor run_app install
 ok logged "fault codes: closed"
 no kill -0 $fake
 no kill -0 $other
 NAME="  but not while codes are cleared"
 (sleep 2; echo done > "$ROOT/cleared"; rm -f "$ROOT/tmp/cictools-codes.pid") & other=$!
 echo $other > "$ROOT/tmp/cictools-codes.pid"
 printf c > "$ROOT/tmp/cictools-codes.mode"
 CICTOOLS_APPS=monitor run_app install
 ok test -f "$ROOT/cleared"
 rm -f "$ROOT"/tmp/cictools-codes*.pid "$ROOT/tmp/cictools-codes.mode"
 NAME="  keeps its settings and logs, what older versions chose goes"
 ok sh -c "cd '$BASE/apps/monitor' && [ ! -f rows ] && [ -f screen.txt ] && [ -f logs/log-0001.csv ]"
 mkdir -p "$BASE/apps/codes/saved"
 echo backup > "$BASE/apps/codes/saved/cleared-1.txt"
 NAME="  uninstall closes it and saves the settings"
 sleep 30 & fake=$!
 echo $fake > "$ROOT/tmp/cictools-screen.pid"
 (while kill -0 $fake 2> /dev/null; do sleep 0.1; done; rm -f "$ROOT/tmp/cictools-screen.pid") &
 run_app uninstall
 no kill -0 $fake
 ok sh -c "cd '$STICK/APPS/uninstall/saved' && [ -f monitor-screen.txt ] && [ ! -f monitor-OFL.txt ]"
 NAME="  and the codes that were cleared"
 ok test "$(cat "$STICK/APPS/uninstall/saved/cleared-1.txt")" = backup
 ok nothing_installed
 NAME="menu install refused when REMOTE_HMI is off"
 new_cic
 run_menu "install volume" FAKE_REMOTE_HMI=vNICHT_AKTIV
 ok saw done 1
 ok nothing_installed
 NAME="page tries"
 new_cic
 run_menu "install volume"
 ok test "$(cat "$BASE/state/menu")" = 3
 echo 1 > "$BASE/state/menu"
 boot
 NAME="  come back after a good start"
 ok test "$(cat "$BASE/state/menu")" = 3
 echo 1 > "$BASE/state/menu"
 boot CRASH_HMI=1
 NAME="  but not after a crash"
 ok test "$(cat "$BASE/state/menu")" = 1
 : > "$ROOT/hmi-up"
 rm -f "$BASE/state/starting" "$BASE/state/retry" "$BASE/state/held"
 echo x > "$BASE/state/menu"
 boot
 NAME="  and not once held off"
 ok test "$(cat "$BASE/state/menu")" = x
 run_menu "install volume"
 NAME="  until install runs again"
 ok test "$(cat "$BASE/state/menu")" = 3
 NAME="switch refuses an unknown app"
 no switch nothing off
 no switch volume
 before=$(starts)
 NAME="switch off stops the app and keeps it off"
 sleep 30 & fake=$!
 echo $fake > "$ROOT/tmp/volume.pid"
 : > "$ROOT/tmp/volume.log"
 (while kill -0 $fake 2>/dev/null; do sleep 0.1; done; rm -f "$ROOT/tmp/volume.pid") &
 ok switch volume off
 wait $fake 2>/dev/null
 ok test -f "$BASE/apps/volume/off"
 no test -e "$ROOT/tmp/volume.log"
 boot
 ok test "$(starts)" = "$before"
 NAME="switch on starts it now and at every start"
 ok switch volume on
 no test -e "$BASE/apps/volume/off"
 ok test "$(starts)" = $((before + 1))
 no test -e "$ROOT/tmp/cictools-switch"
 boot
 ok test "$(starts)" = $((before + 2))
 NAME="the look is kept, also after an update"
 ok switch volume modern
 ok test -f "$ROOT/tmp/volume.modern"
 ok test "$(starts)" = $((before + 2))
 run_menu "install volume"
 ok test -f "$BASE/apps/volume/modern"
 ok switch volume classic
 no test -e "$BASE/apps/volume/modern"
 no test -e "$ROOT/tmp/volume.modern"
 NAME="the CIC Tools page opens the stick's menu"
 cp "$STICK/APPS/install/menu.sh" "$STICK/APPS/install/run.sh"
 rm -f "$W/seen".*
 ok open_menu
 ok saw before "stick 0.1.0"
 NAME="  only once at a time"
 rm -f "$W/seen".*
 echo $$ > "$W/menu.pid"
 ok open_menu
 no test -e "$W/seen.before"
 NAME="  also after a menu that stopped early"
 echo 999999 > "$W/menu.pid"
 ok open_menu
 ok test -f "$W/seen.before"
 NAME="  not without the stick's menu"
 rm "$STICK/APPS/install/run.sh"
 no open_menu
 NAME="switch on leaves a running app alone"
 echo 1 > "$ROOT/tmp/volume.pid"
 ok switch volume on
 ok test "$(starts)" = $((before + 2))
 rm -f "$ROOT/tmp/volume.pid"
 NAME="menu installs both and removes the one unchecked later"
 run_menu "install codes volume"
 ok saw after "app codes 1"
 ok saw after "app volume 1"
 mkdir "$BASE/apps/other"
 : > "$BASE/apps/volume/modern"
 run_menu "install codes"
 ok saw done 0
 ok saw after "app codes 1"
 ok saw after "app volume 0"
 no test -e "$BASE/apps/volume/volume"
 ok logged "removed: volume"
 NAME="  its settings stay"
 ok test -f "$BASE/apps/volume/modern"
 NAME="  but nothing the stick does not know"
 ok test -d "$BASE/apps/other"
 rmdir "$BASE/apps/other"
 NAME="menu uninstall"
 run_menu "install volume"
 run_menu "uninstall"
 ok saw done 0
 ok nothing_installed
 ok saw after "installed "
 ok saw after "app volume 0"
 NAME="  and leaves no files behind"
 no menu_files_left
}

# suite SHELL CHECKS
suite() {
 SH=/bin/$1
 FLASH_LEFT_OPEN=
 fake_tools
 $2
 NAME="flash read only again after every run"
 ok test -z "$FLASH_LEFT_OPEN"
}

menu_screens() {
 clang -g -fsanitize=address,undefined -Wall -fno-builtin -Wno-incompatible-library-redeclaration -o "$W/menu_test" test/menu_test.c &&
  ASAN_OPTIONS=detect_leaks=0 "$W/menu_test" || FAILS=$((FAILS + 1))
}

script() {
 sh "test/$1" "$W" || FAILS=$((FAILS + 1))
}

# part NAME COMMAND...: runs beside the others, in a folder of its own
part() {
 mkdir "$W/$1"
 (
  W=$W/$1
  shift
  "$@" 2>&1
  exit $FAILS
 ) > "$W/$1.out" || echo "$1" >> "$W/failed" &
}

for shell in ksh dash; do
 part $shell-install suite $shell install_and_boot
 part $shell-menu suite $shell menu_and_switch
done
part plugin script plugin_test.sh
part menu menu_screens
part vercheck script vercheck_test.sh
wait
for p in ksh-install ksh-menu dash-install dash-menu plugin menu vercheck; do
 echo "== $p"
 grep -v "Terminated: 15" "$W/$p.out"
done
[ ! -f "$W/failed" ] && echo "all passed" || echo "failed: $(tr '\n' ' ' < "$W/failed")"
[ ! -f "$W/failed" ]
