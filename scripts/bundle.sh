#!/bin/sh
# Puts build/NAME into an app of its own, so that the Dock and the menu bar call it "Giftapfel Name" and not NAME, which
# could be the Mac's own app. Prints the program in it.
set -eu
name=$1
title="Giftapfel $(printf %s "$name" | tr '_-' '  ' | awk '{ for (i = 1; i <= NF; i++) $i = toupper(substr($i, 1, 1)) substr($i, 2) } 1')"
id="com.851labs.giftapfel.$(printf %s "$name" | tr _ -)"
# The gallery is called like the library.
if [ "$name" = giftapfel ]; then title=Giftapfel id=com.851labs.giftapfel; fi
inside="build/$title.app/Contents"
mkdir -p "$inside/MacOS"
ln -f "build/$name" "$inside/MacOS/$name"
cat >"$inside/Info.plist" <<END
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
<key>CFBundleName</key><string>$title</string>
<key>CFBundleDisplayName</key><string>$title</string>
<key>CFBundleIdentifier</key><string>$id</string>
<key>CFBundleExecutable</key><string>$name</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>NSHighResolutionCapable</key><true/>
</dict></plist>
END
echo "$inside/MacOS/$name"
