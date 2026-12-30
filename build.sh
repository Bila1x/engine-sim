#!/bin/sh
# Build the desktop engine-sim app into build/app/engine-sim-app.
# Usage: ./build.sh [--clean] [--run] [cmake-args...]
set -eu
root=$(cd "$(dirname "$0")" && pwd)
cd "$root"

build_dir=build/app
clean=0
run=0

# Parse leading flags; remaining arguments are forwarded to cmake.
while [ $# -gt 0 ]; do
    case "$1" in
        -h|--help)
            cat <<'EOF'
Usage: ./build.sh [--clean] [--run] [cmake-args...]

Builds the desktop app into build/app/engine-sim-app.
  --clean   Remove build/app before configuring
  --run     Launch the app after building
  -h,--help Show this help

Any other arguments are passed to `cmake -B build/app`.
EOF
            exit 0
            ;;
        --clean) clean=1; shift ;;
        --run)   run=1; shift ;;
        --)      shift; break ;;
        *)       break ;;
    esac
done

for module in delta-studio piranha simple-2d-constraint-solver csv-io; do
    path=dependencies/submodules/$module
    [ -e "$path/CMakeLists.txt" ] || git submodule update --init "$path"
    case $(git submodule status "$path" 2>/dev/null) in +*)
        echo "warning: $path isn't at the commit recorded here;" \
            "\`git submodule update $path\` restores it" >&2 ;;
    esac
done

if [ "$clean" -eq 1 ]; then
    rm -rf "$build_dir"
fi

if [ ! -f "$build_dir/CMakeCache.txt" ] || [ $# -gt 0 ]; then
    cmake -B "$build_dir" -DDISCORD_ENABLED=OFF "$@"
fi

jobs=$(nproc 2>/dev/null || echo 4)
cmake --build "$build_dir" --target engine-sim-app -j"$jobs"

if [ "$run" -eq 1 ]; then
    exec "$build_dir/engine-sim-app"
fi

echo "Built $build_dir/engine-sim-app"
