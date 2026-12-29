#!/bin/sh
# Open the desktop app with one engine script, leaving the user's own app settings alone:
#
#   sh tools/headless/app.sh ENGINE.mr [APP]
#
# APP is another build of the app, to hear a C++ change (default: build/app/engine-sim-app).
set -eu
[ $# -ge 1 ] && [ -f "$1" ] || { sed -n '2,6s/^# \{0,1\}//p' "$0"; exit 1; }
engine=$(realpath "$1")
app=$(realpath "${2:-$(dirname "$0")/../../build/app/engine-sim-app}")
[ -x "$app" ] || { echo "$app isn't built: see 'Building on Linux' in README.md"; exit 1; }

folder=$(mktemp -d)
trap 'rm -rf "$folder"' EXIT
mkdir -p "$folder/engine-sim/assets"
printf 'import "engine_sim.mr"\nimport "themes/default.mr"\nimport "%s"\n\nuse_default_theme()\nmain()\n' \
    "$engine" > "$folder/engine-sim/assets/main.mr"
XDG_DATA_HOME=$folder "$app"
