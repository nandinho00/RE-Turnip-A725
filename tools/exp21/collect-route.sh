#!/usr/bin/env bash
# Inspect the running Ludashi route and copy the installed APK splits via ADB.
set -euo pipefail

if [[ $# != 2 || ! $1 =~ ^[A-Za-z0-9_.]+$ ]]; then
    echo "Uso: $0 pacote.android pasta-nova" >&2
    exit 2
fi
package=$1
output=$2
adb_bin=${ADB:-adb}
"$adb_bin" get-state >/dev/null
paths=$("$adb_bin" shell pm path "$package" | tr -d '\r')
if [[ $paths != package:* ]]; then
    echo "O Android não retornou o caminho do pacote $package." >&2
    exit 1
fi
mkdir -- "$output"
"$adb_bin" shell dumpsys package "$package" |
    awk '/versionName=|versionCode=|primaryCpuAbi=|nativeLibraryDir=|pkgFlags=|codePath=/'     > "$output/package.txt"
printf '%s\n' "$paths" > "$output/apk-paths.txt"
while IFS= read -r entry; do
    [[ $entry == package:/* ]] || continue
    apk=${entry#package:}
    "$adb_bin" pull "$apk" "$output/${apk##*/}"
done <<< "$paths"

"$adb_bin" shell ps -A -o PID,NAME,ARGS | tr -d '\r' |
    awk -v pkg="$package" 'NR==1 || $2==pkg || index($2,pkg ":")==1 ||
         tolower($0) ~ /wine|re9\.exe|box64|fex/' > "$output/processes.txt"

while read -r pid _; do
    [[ $pid =~ ^[0-9]+$ ]] || continue
    if result=$("$adb_bin" shell "cat /proc/$pid/maps" 2>&1); then
        printf '%s\n' "$result" |
            awk 'tolower($0) ~ /vulkan|turnip|adreno|wine|box64|fex|wrapper|memfd/'             > "$output/maps-$pid.txt"
    else
        printf '%s\n' "$result" > "$output/maps-$pid.txt"
    fi
done < "$output/processes.txt"
