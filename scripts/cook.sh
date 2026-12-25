#!/usr/bin/env bash

# Usage: cook.sh <project>   (its folder in projects/: cook.sh projectphoenix)
#
# The game that is given to people: cooked/macos/<name>.app and its .zip. The macOS twin of cook.bat (each platform cooks its own).
#   1. builds it (build.sh cooked) and the editor, which does the cook;
#   2. cooks what is marked in Settings > Cook into game.pack (editor --cook);
#   3. puts the .app together, signs it for this Mac only and compresses it.
# Its name and its icon are the ones of Settings > Cook, or the project's and the engine's: the cook leaves them next to the pack. If something fails, what there was in cooked/ stays as it was.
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

PROJECT="$1"
PROJECT_FILE="$(ls "$THIS_DIR/projects/$PROJECT"/*.project 2> /dev/null | head -n 1)"
[ -n "$PROJECT" ] && [ -f "$PROJECT_FILE" ] || fail "which project? cook.sh <its folder in projects/>"
# The text between the first and the last quotes of a line of the .project.
project_value()
{
	sed -n 's/^[[:space:]]*'"$1"'[[:space:]]*"\(.*\)".*$/\1/p' "$PROJECT_FILE" | head -n 1
}
LIBRARY="$(project_value library)"

# --no-editor-build: with the one there is. The editor asks for it so (Actions > Cook the game): it is that one, running.
if [ "$2" != "--no-editor-build" ]; then
	"$THIS_DIR/scripts/build.sh" editor "$PROJECT" || fail "the editor does not build"
fi
"$THIS_DIR/scripts/build.sh" cooked "$PROJECT" || fail "the game does not build"

rm -rf "$WORK_DIR"
mkdir -p "$WORK_DIR" || fail "$WORK_DIR could not be made"

echo "Cooking..."
"$BIN_DIR/editor" --project "$PROJECT" --cook "$WORK_DIR/game.pack" --log "$THIS_DIR/projects/$PROJECT/saved/logs/cook.log" || fail "the content could not be cooked (above, and saved/logs/cook.log of the project)"

NAME="$(cat "$WORK_DIR/game.name")"
CONTENTS="$WORK_DIR/$NAME.app/Contents"
mkdir -p "$CONTENTS/MacOS" "$CONTENTS/Resources" || fail "$CONTENTS could not be made"
mv "$WORK_DIR/game.pack" "$CONTENTS/Resources/game.pack" || fail "the pack"

cp "$BIN_DIR/cooked/engine" "$CONTENTS/MacOS/$NAME" || fail "the executable"
cp "$BIN_DIR/cooked/$LIBRARY.dylib" "$CONTENTS/MacOS/game.dylib" || fail "the game's code"

# The icon, in the sizes macOS asks for.
ICONS="$WORK_DIR/icon.iconset"
mkdir "$ICONS"
sips -s format png "$WORK_DIR/game.ico" --out "$WORK_DIR/icon.png" > /dev/null || fail "the icon"
for size in 16 32 128 256; do
	sips -z $size $size "$WORK_DIR/icon.png" --out "$ICONS/icon_${size}x${size}.png" > /dev/null || fail "the icon"
	sips -z $((size * 2)) $((size * 2)) "$WORK_DIR/icon.png" --out "$ICONS/icon_${size}x${size}@2x.png" > /dev/null || fail "the icon"
done
iconutil -c icns "$ICONS" -o "$CONTENTS/Resources/icon.icns" || fail "the icon"
rm -rf "$ICONS" "$WORK_DIR/icon.png" "$WORK_DIR/game.ico" "$WORK_DIR/game.name"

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
