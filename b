#!/bin/sh
# Runs the pinned Blood compiler in this repository, and our apps. ./b help lists what it does.
set -eu
root=$(cd "$(dirname "$0")" && pwd)
usage() {
    echo "./b check             type-check everything"
    echo "./b test [PATH]       run the tests"
    echo "./b headers           write the headers that C and Metal share with Blood"
    echo "./b drive help        run an app without a window and use it from the command line"
    echo "./b hot [flags]       open the gallery and load every saved change into it"
    echo "./b APP [flags]       build and open an example:"
    for app in "$root"/examples/*/main.blood; do echo "    $(basename "$(dirname "$app")")"; done
    echo "Anything else goes to the compiler, such as ./b show NAME."
}
case "${1:-help}" in help | -h | --help) usage; exit 0 ;; esac
# Only its start builds something. The rest answers at once, and paths are the caller's.
case "$1 ${2:-}" in "drive start") ;; "drive "*) shift; exec python3 "$root/scripts/drive.py" "$@" ;; esac
blood=$(sh "$root/scripts/toolchain.sh")
mkdir -p "$root/.toolchain/home"
. "$root/scripts/compiler-env.sh"
cd "$root"
# Builds examples/$1 into build/, with _ for the - in its name.
build_app() {
    mkdir -p build
    "$blood" build "$(sh scripts/package.sh "$1").main" -o "build/$(echo "$1" | tr - _)" >&2
}
case "$1" in
headers) exec sh scripts/headers.sh "$blood" ;;
test) export GIFTAPFEL_BACKGROUND=1; exec "$blood" "$@" ;;
hot) shift; exec sh scripts/hot.sh "$blood" giftapfel "$@" ;;
drive)
    if [ -f "examples/${3:--}/main.blood" ]; then build_app "$3"; fi
    shift
    exec python3 scripts/drive.py "$@"
    ;;
esac
if [ -f "examples/$1/main.blood" ]; then
    build_app "$1"
    name=$(echo "$1" | tr - _); shift
    # Replays and captures stay behind every window, without the keyboard.
    for argument in "$@"; do
        case "$argument" in --bench | --script | --shot | --headless | --pictures) export GIFTAPFEL_BACKGROUND=1 ;; esac
    done
    exec "$(sh scripts/bundle.sh "$name")" "$@"
fi
exec "$blood" "$@"
