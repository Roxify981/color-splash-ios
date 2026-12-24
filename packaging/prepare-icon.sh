#!/bin/bash
# No new artwork: format/resize the supplied square JPEG in a private copy.
set -euo pipefail
umask 077
[[ $# -eq 2 && -f "$1" && ! -e "$2" && ! -L "$2" && "$2" = *.xcassets ]] || { echo 'usage: prepare-icon.sh /path/to/supplied-icon.jpg /new/private/Assets.xcassets' >&2; exit 64; }
src=$1; assets=$2
command -v sips >/dev/null || { echo 'requires macOS sips' >&2; exit 1; }
dimensions=$(sips -g pixelWidth -g pixelHeight -g format "$src")
width=$(printf '%s\n' "$dimensions" | awk '/pixelWidth:/ {print $2}')
height=$(printf '%s\n' "$dimensions" | awk '/pixelHeight:/ {print $2}')
format=$(printf '%s\n' "$dimensions" | awk '/format:/ {print $2}')
[[ "$format" = jpeg && "$width" =~ ^[1-9][0-9]*$ && "$height" = "$width" ]] || { echo 'expected the supplied square JPEG; refusing to crop or stretch' >&2; exit 1; }
mkdir -p -- "$(dirname -- "$assets")"
mkdir -m 700 -- "$assets"
mkdir -- "$assets/AppIcon.appiconset"
echo '{"info":{"author":"xcode","version":1}}' > "$assets/Contents.json"
echo '{"images":[{"filename":"GameIcon.png","idiom":"universal","platform":"ios","size":"1024x1024"}],"info":{"author":"xcode","version":1}}' > "$assets/AppIcon.appiconset/Contents.json"
sips -s format png -z 1024 1024 "$src" --out "$assets/AppIcon.appiconset/GameIcon.png" >/dev/null
printf 'Add %s to the private app target resources.\n' "$assets"
