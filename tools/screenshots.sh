#!/bin/sh
# Takes the screenshots in data/screenshots/ in a hidden KWin, which draws the
# window frames. Needs KWin on the computer and the installed Flatpak.
#
# Usage: tools/screenshots.sh BUILD [FOLDER]
#   BUILD   a build directory made with -Dui_tests=true, see AGENTS.md
set -e

[ -x "$1/tests/screenshots" ] || { sed -n '/^# Usage/,/^set/s/^# \{0,1\}//p' "$0" >&2; exit 2; }
program=$(realpath "$1/tests/screenshots")
folder=$(realpath "${2:-$(dirname "$0")/../data/screenshots}")

settings=$(mktemp -d)
trap 'rm -rf "$settings"' EXIT
socket=caki-screenshots
export XDG_CONFIG_HOME="$settings" XDG_CURRENT_DESKTOP=KDE KWIN_SCREENSHOT_NO_PERMISSION_CHECKS=1
unset DISPLAY WAYLAND_DISPLAY
# A bus that starts no services; portals would only crash here.
cat > "$settings/bus.conf" <<EOF
<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-Bus Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <type>session</type>
  <listen>unix:tmpdir=/tmp</listen>
  <policy context="default"><allow send_destination="*" eavesdrop="true"/><allow eavesdrop="true"/><allow own="*"/></policy>
</busconfig>
EOF
# English for the store, and Turkish for the Turkish web page.
for language in en tr; do
    output=$folder
    [ $language = en ] || output=$folder/$language
    mkdir -p "$output"
    dbus-run-session --config-file="$settings/bus.conf" -- \
        kwin_wayland --virtual --width 2400 --height 1800 --no-lockscreen --socket "$socket" \
        --exit-with-session "flatpak run --filesystem=$(dirname "$program"):ro --filesystem=$folder \
        --talk-name=org.kde.KWin.ScreenShot2 --talk-name=org.kde.KWin --env=LANGUAGE=$language --env=NO_AT_BRIDGE=1 \
        --env=QT_QPA_PLATFORM=wayland --env=XDG_CONFIG_HOME=/tmp/config \
        --command=$program io.github.sabriunal.caki $output"
done
