#!/bin/bash
# Makes the reading fonts in OUT, as <name>-<Style>.font. usage: make-fonts.sh OUT DOWNLOADS
# Files missing from DOWNLOADS are fetched from Google's font repository at a fixed commit; all are checked.
set -e
cd "$(dirname "$0")"; O=$1 D=$2; mkdir -p "$O" "$D"
BASE=https://raw.githubusercontent.com/google/fonts/3a82a6c599053207d17ea087d97325dede9e62ee/ofl
while read -r sum file path; do
  [ "$sum" = "#" ] && continue
  [ -e "$D/$file" ] || { curl -sfL --retry 3 -o "$D/$file.part" "$BASE/$path" && mv "$D/$file.part" "$D/$file"; }
  echo "$sum  $D/$file" | sha256sum -c --quiet
done < fonts.txt
for s in Regular Bold Italic BoldItalic; do cp "$D/AtkinsonHyperlegible-$s.ttf" "$O/atkinson-$s.font"; done
# The others are adjustable fonts; cut out the regular and bold weights. "drop" pins an axis at its default.
cut() { fonttools varLib.instancer -q "$D/$1.ttf" "wght=$3" "${@:4}" -o "$O/$2.font"; }
family() { cut $1 $2-Regular 400 "${@:3}" & cut $1 $2-Bold 700 "${@:3}" & cut $1-Italic $2-Italic 400 "${@:3}" & cut $1-Italic $2-BoldItalic 700 "${@:3}" & wait; }
family Literata literata opsz=drop; family Merriweather merriweather opsz=drop wdth=drop; family SourceSerif4 sourceserif opsz=drop
family Bitter bitter; family EBGaramond ebgaramond
[ "$(ls "$O"/*.font | wc -l)" = 24 ]
