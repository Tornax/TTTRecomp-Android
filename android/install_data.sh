#!/bin/sh
# Copies the data the APK reads (game/ and assets/, as built by tools/build_from_iso.py, plus the repo's games/: fonts for
# names, button icons, renders...) to shared storage:
#   /storage/emulated/0/TTTRecomp/{game,assets,games}   (TTT_DATA_DIR in the APK changes the folder)
# rsync only copies what changed, so it is also the way to update the data after rebuilding assets.
# Needs termux-setup-storage (~/storage/shared) and: pkg install rsync
ROOT=$(cd "$(dirname "$0")/.." && pwd)
DEST=${1:-$HOME/storage/shared/TTTRecomp}
[ -f "$ROOT/game/EBOOT.OLD" ] && [ -d "$ROOT/assets/Packfile" ] || { echo "faltan game/ o assets/: corre antes tools/build_from_iso.py" >&2; exit 1; }
[ -d "$HOME/storage/shared" ] || { echo "falta ~/storage/shared: corre termux-setup-storage" >&2; exit 1; }
mkdir -p "$DEST/generated/src" || exit 1
for d in game assets games; do
    echo "== $d -> $DEST/$d"
    # shared storage has no owners, permissions or links: only contents and dates (the port's caches compare dates)
    # assets/cache/ls_index.bin (folder index, runtime/disc/disc.h) holds absolute paths of the tree it was made in
    rsync -rt --delete --info=progress2 --no-inc-recursive --exclude=/cache/ls_index.bin "$ROOT/$d/" "$DEST/$d/" || exit 1
done
# the copied files may differ from what the phone's index lists, and nothing watches assets/ outside Windows: the port
# makes a new index on its next start
rm -f "$DEST/assets/cache/ls_index.bin"
# the settings the port writes next to itself (graphics.cfg, saves...) are kept if they already exist
[ -f "$DEST/generated/src/graphics.cfg" ] || { [ -f "$ROOT/generated/src/graphics.cfg" ] && cp "$ROOT/generated/src/graphics.cfg" "$DEST/generated/src/"; }
echo "listo: $DEST"
