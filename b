#!/bin/sh
# Runs the pinned Blood compiler in this repository, and our apps. ./b help lists what it does.
set -eu
root=$(cd "$(dirname "$0")" && pwd)
usage() {
    echo "./b check             type-check everything"
    echo "./b test [PATH]       run the tests"
    echo "./b headers           write the headers that C and Metal share with Blood"
    echo "./b APP [flags]       build and open an app:"
    for app in "$root"/apps/*/main.blood; do echo "    $(basename "$(dirname "$app")")"; done
    echo "Anything else goes to the compiler, such as ./b show NAME."
}
case "${1:-help}" in help | -h | --help) usage; exit 0 ;; esac
blood=$(sh "$root/scripts/toolchain.sh")
mkdir -p "$root/.toolchain/home"
. "$root/scripts/compiler-env.sh"
cd "$root"
case "$1" in
headers) exec sh scripts/headers.sh "$blood" ;;
test) export GIFTAPFEL_BACKGROUND=1; exec "$blood" "$@" ;;
esac
if [ -f "apps/$1/main.blood" ]; then
    name=$(echo "$1" | tr - _); shift
    mkdir -p build
    "$blood" build "$name.main" -o "build/$name" >&2
    exec "build/$name" "$@"
fi
exec "$blood" "$@"
