#!/usr/bin/env bash

# Usage: cook.sh
#
# The game that is given to people: cooked/macos/<name>.app and its .zip. The macOS twin of cook.bat (each platform cooks its own).
#   1. builds it (build.sh cooked) and the editor, which does the cook;
#   2. cooks what is marked in Settings > Cook into game.pack (editor --cook);
#   3. puts the .app together, signs it for this Mac only and compresses it.
# The name of the game is the line of data/game_name.txt. If something fails, what there was in cooked/ stays as it was.
#
# Without a paid signature from Apple, another Mac says it does not know who made it: System Settings > Privacy & Security > Open Anyway.

THIS_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BIN_DIR="$THIS_DIR/bin"
OUT_DIR="$THIS_DIR/cooked/macos"
WORK_DIR="$THIS_DIR/cooked/macos_work"

fail()
{
	echo "[cook] FAILED: $1"
	rm -rf "$WORK_DIR"
	exit 1
}

NAME="$(head -n 1 "$THIS_DIR/data/game_name.txt" | tr -d '\r')"
case "$NAME" in
	""|*/*|*:*|.*) fail "data/game_name.txt has to have the name of the game, without / : nor a dot at the start" ;;
esac

"$THIS_DIR/scripts/build.sh" editor || fail "the editor does not build"
"$THIS_DIR/scripts/build.sh" cooked || fail "the game does not build"

rm -rf "$WORK_DIR"
CONTENTS="$WORK_DIR/$NAME.app/Contents"
mkdir -p "$CONTENTS/MacOS" "$CONTENTS/Resources" || fail "$WORK_DIR could not be made"

echo "Cooking..."
"$BIN_DIR/editor" --cook "$CONTENTS/Resources/game.pack" --log "$THIS_DIR/logs/cook.log" || fail "the content could not be cooked (above, and logs/cook.log)"

cp "$BIN_DIR/cooked/engine" "$CONTENTS/MacOS/$NAME" || fail "the executable"
cp "$BIN_DIR/cooked/game.dylib" "$CONTENTS/MacOS/game.dylib" || fail "the game's code"

# The icon, in the sizes macOS asks for, from the engine's.
ICONS="$WORK_DIR/icon.iconset"
mkdir "$ICONS"
sips -s format png "$THIS_DIR/data/engine/engine.ico" --out "$WORK_DIR/icon.png" > /dev/null || fail "the icon"
for size in 16 32 128 256; do
	sips -z $size $size "$WORK_DIR/icon.png" --out "$ICONS/icon_${size}x${size}.png" > /dev/null || fail "the icon"
	sips -z $((size * 2)) $((size * 2)) "$WORK_DIR/icon.png" --out "$ICONS/icon_${size}x${size}@2x.png" > /dev/null || fail "the icon"
done
iconutil -c icns "$ICONS" -o "$CONTENTS/Resources/icon.icns" || fail "the icon"
rm -rf "$ICONS" "$WORK_DIR/icon.png"

# Who it is, for macOS. Its identifier: the name with only letters, numbers and dashes.
IDENTIFIER="$(echo "$NAME" | tr '[:upper:]' '[:lower:]' | tr -cs 'a-z0-9\n' '-')"
XML_NAME="$(echo "$NAME" | sed 's/&/\&amp;/g; s/</\&lt;/g')"
cat > "$CONTENTS/Info.plist" << PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>CFBundleName</key><string>$XML_NAME</string>
	<key>CFBundleExecutable</key><string>$XML_NAME</string>
	<key>CFBundleIdentifier</key><string>game.$IDENTIFIER</string>
	<key>CFBundleIconFile</key><string>icon</string>
	<key>CFBundlePackageType</key><string>APPL</string>
	<key>CFBundleShortVersionString</key><string>0.1</string>
	<key>CFBundleVersion</key><string>1</string>
	<key>LSMinimumSystemVersion</key><string>14.0</string>
	<key>LSApplicationCategoryType</key><string>public.app-category.games</string>
	<key>NSHighResolutionCapable</key><true/>
</dict>
</plist>
PLIST
plutil -lint "$CONTENTS/Info.plist" > /dev/null || fail "Info.plist"

# Signed "ad hoc": it runs, and it is seen if something changes inside. The library first: it goes in the app's signature.
codesign --force --sign - "$CONTENTS/MacOS/game.dylib" || fail "the signature"
codesign --force --sign - "$WORK_DIR/$NAME.app" || fail "the signature"
codesign --verify --deep --strict "$WORK_DIR/$NAME.app" || fail "the signature"

ditto -c -k --keepParent "$WORK_DIR/$NAME.app" "$WORK_DIR/$NAME.zip" || fail "the .zip"

# All good: in place of the last one.
rm -rf "$OUT_DIR"
mv "$WORK_DIR" "$OUT_DIR" || fail "$OUT_DIR could not be written"
echo "[cook] OK: $OUT_DIR/$NAME.app ($(du -sh "$OUT_DIR/$NAME.app" | cut -f1 | tr -d ' ')) and $NAME.zip"
