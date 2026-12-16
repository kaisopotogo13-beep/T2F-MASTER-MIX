#!/bin/bash
# Construit T2F-Master-Mix-Installer-Mac.pkg à partir du dossier « package » (VST3, AU, app déjà signés localement)
set -e
VERSION="$1"
OUT="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="$(mktemp -d)"
mk () {   # $1 id, $2 fichier source, $3 dossier de destination, $4 nom du paquet
  mkdir -p "$WORK/root-$4"
  cp -R "$2" "$WORK/root-$4/"
  pkgbuild --analyze --root "$WORK/root-$4" "$WORK/$4.plist"
  /usr/libexec/PlistBuddy -c "Set :0:BundleIsRelocatable false" "$WORK/$4.plist" || true
  pkgbuild --root "$WORK/root-$4" --component-plist "$WORK/$4.plist" --identifier "$1" --version "$VERSION" \
           --install-location "$3" --scripts "$HERE/scripts" "$WORK/$4.pkg"
}
mk com.t2faudio.mastermix.vst3 "package/T2F Master Mix.vst3"      "/Library/Audio/Plug-Ins/VST3"       vst3
mk com.t2faudio.mastermix.au   "package/T2F Master Mix.component" "/Library/Audio/Plug-Ins/Components" au
mk com.t2faudio.mastermix.app  "package/T2F Master Mix.app"       "/Applications"                       app
mkdir -p "$WORK/res"
cp "$HERE/resources/"*.html "$WORK/res/"
cp LICENSE "$WORK/res/license.txt"
productbuild --distribution "$HERE/distribution.xml" --resources "$WORK/res" --package-path "$WORK" "$OUT"
ls -la "$OUT"
