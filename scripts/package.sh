#!/bin/sh
# Prints the name of the package in examples/$1. The gallery's folder is called giftapfel, as the library already is.
set -eu
sed -n 's/^    name: "\(.*\)"$/\1/p' "examples/$1/package.blood"
