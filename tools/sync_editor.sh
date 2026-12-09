#!/bin/sh
# Copies the editor page (index.html, luma_midi.js) from the Luma-mu MIDI
# firmware's web/ folder into editor/, and shows what changed.
#   tools/sync_editor.sh [path/to/Luma_MIDI_firmware]   (default: ../Luma_MIDI_firmware)
# Run the firmware's test/check_web.sh there first: it checks luma_midi.js
# against the firmware's parameter tables.
set -e
cd "$(dirname "$0")/.."
SRC="${1:-../Luma_MIDI_firmware}/web"
[ -f "$SRC/index.html" ] && [ -f "$SRC/luma_midi.js" ] || { echo "No editor page in $SRC" >&2; exit 1; }
for f in index.html luma_midi.js; do
  if cmp -s "$SRC/$f" "editor/$f"; then echo "unchanged  editor/$f"; else cp "$SRC/$f" "editor/$f"; echo "updated    editor/$f"; fi
done
