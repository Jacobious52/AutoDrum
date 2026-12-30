#!/bin/sh
# Build both slices separately so cached native objects cannot contaminate
# a universal build. No changes to a running app or its preferences.
set -eu
cd "$(dirname "$0")/.."
version=$(plutil -extract CFBundleShortVersionString raw Info.plist)
name="AutoDrum-$version-macOS-universal"
mkdir -p .build
stage=$(mktemp -d .build/package.XXXXXXXX)
dest="$stage/dist"
mkdir -p "$dest" "$stage/install"
for arch in arm64 x86_64; do
    src="$stage/$arch"
    mkdir -p "$src/.build/deps"
    cp -R Info.plist Makefile Sources Resources Tools "$src/"
    for archive in .build/deps/*.tar.gz; do
        if [ -f "$archive" ]; then cp "$archive" "$src/.build/deps/"; fi
    done
    if [ "$arch" = x86_64 ]; then
        cp "$stage"/arm64/.build/deps/*.tar.gz "$src/.build/deps/"
    fi
    make -C "$src" -j"${JOBS:-4}" ARCH="$arch" all
    lipo -verify_arch "$arch" "$src/AutoDrum.app/Contents/MacOS/AutoDrum"
done
app="$stage/install/AutoDrum.app"
ditto --norsrc --noextattr --noacl "$stage/arm64/AutoDrum.app" "$app"
lipo -create "$stage/arm64/.build/AutoDrum" "$stage/x86_64/.build/AutoDrum" -output "$app/Contents/MacOS/AutoDrum"
codesign --force --sign - --identifier local.jacob.AutoDrum "$app"
codesign --verify --strict --all-architectures "$app"
lipo -verify_arch arm64 "$app/Contents/MacOS/AutoDrum"
lipo -verify_arch x86_64 "$app/Contents/MacOS/AutoDrum"
ditto -c -k --norsrc --noextattr --noacl --keepParent "$app" "$dest/$name.zip"
ln -s /Applications "$stage/install/Applications"
hdiutil create -quiet -volname "AutoDrum $version" -fs HFS+ -format UDZO -srcfolder "$stage/install" "$dest/$name.dmg"
hdiutil verify "$dest/$name.dmg"
(cd "$dest" && shasum -a 256 "$name.dmg" "$name.zip" > SHA256SUMS.txt)
printf 'Packages in %s\n' "$dest"
