#!/bin/bash
# Starts the iOS build in a simulator of its own, which it deletes again.
#
#   Redivivus/tools/ios-smoke.sh <Redivivus.app> [game data folder]
#
# The bundle is a simulator build (-DD2_IOS_SIMULATOR=ON). Without a data folder it checks that
# the application loads, starts and asks for the game's files. With one (a full set of the 1.14d
# MPQs; CI has none) it makes a character by the script of D2_POSIX_SCRIPT, enters Act 1, sends
# the application to the background and checks that the character was saved.
#
# SHOT=<file.png> keeps a picture of the screen at the end.
set -euo pipefail

app=${1:?usage: ios-smoke.sh <Redivivus.app> [game data folder]}
data=${2:-}
id=$(plutil -extract CFBundleIdentifier raw "$app/Info.plist")
work=$(mktemp -d)
type=$(xcrun simctl list devicetypes | grep -Eo 'com\.apple\.CoreSimulator\.SimDeviceType\.iPhone-[0-9]+-Pro$|com\.apple\.CoreSimulator\.SimDeviceType\.iPhone-[0-9]+-Pro\)' | tr -d ')' | sort -V | tail -1)
sim=$(xcrun simctl create "Redivivus smoke test" "$type")
cleanup() {
    xcrun simctl shutdown "$sim" >/dev/null 2>&1 || true
    xcrun simctl delete "$sim" >/dev/null 2>&1 || true
    rm -rf "$work"
}
trap cleanup EXIT

fail() {
    echo "FAIL: $*"
    echo "---- the application's output"
    cat "$work/log.txt" 2>/dev/null || true
    exit 1
}

# wait_for <seconds> <what> <command...>
wait_for() {
    local n=$1 what=$2
    shift 2
    for ((i = 0; i < n; i++)); do
        if "$@"; then echo "ok   $what"; return 0; fi
        sleep 1
    done
    fail "$what"
}
said() { grep -q -- "$1" "$work/log.txt"; }

xcrun simctl bootstatus "$sim" -b >/dev/null
xcrun simctl install "$sim" "$app"
home=$(xcrun simctl get_app_container "$sim" "$id" data)
if [ -n "$data" ]; then
    mkdir -p "$home/Documents"
    find "$data" -maxdepth 1 -iname '*.mpq' -exec cp -c {} "$home/Documents/" \;
    # In the 800x600 picture's own places: Single Player, the Sorceress, her name, OK.
    cat > "$work/script.txt" <<SCRIPT
12000 click 400 308
17000 click 615 300
21000 type Smoke
23000 click 700 553
SCRIPT
    export SIMCTL_CHILD_D2_POSIX_SCRIPT="$work/script.txt"
fi
: > "$work/log.txt"
xcrun simctl launch --console "$sim" "$id" >> "$work/log.txt" 2>&1 &

if [ -z "$data" ]; then
    # The first start in a new simulator can take minutes on a busy CI machine.
    wait_for 300 "it starts and asks for the game's files" said 'Win32Posix: not in '
else
    save="$home/Documents/Save/Smoke.d2s"
    wait_for 90 "a character is made" test -s "$save"
    sleep 12  # Act 1 loads
    made=$(stat -f %z "$save")
    xcrun simctl launch "$sim" com.apple.Preferences >/dev/null
    grew() { [ "$(stat -f %z "$save")" -gt "$made" ]; }
    wait_for 10 "the game is saved on the way to the background" grew
    xcrun simctl launch "$sim" "$id" >/dev/null
    wait_for 10 "it comes back" said 'Win32Posix: back on the screen'
fi
sleep 2
xcrun simctl spawn "$sim" launchctl list | grep "$id" >/dev/null || fail "it is still running"
echo "ok   it is still running"
[ -z "${SHOT:-}" ] || xcrun simctl io "$sim" screenshot "$SHOT" >/dev/null 2>&1
