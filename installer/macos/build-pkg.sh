#!/usr/bin/env bash
# Build the per-user macOS installer (.pkg) from the artefacts in build/.
#
#   installer/macos/build-pkg.sh <version> [output-dir]
#
# The package installs into the current user's home directory only, so no
# administrator prompt appears. Payload paths are therefore relative to the
# home directory: ~/Library/Audio/Plug-Ins/... and ~/Applications/Dubli.app.
# The build is arm64 only, which the distribution enforces with
# hostArchitectures so an Intel Mac is told so instead of installing a plugin
# it cannot load.
#
# The bundles are expected to be signed already; this script does not sign
# anything.

set -euo pipefail

version="${1:?usage: build-pkg.sh <version> [output-dir]}"
repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
out_dir="${2:-$repo_root/build/release}"

artefacts="$repo_root/build/plugin/Dubli_artefacts/Release"
app_artefacts="$repo_root/build/app/DubliApp_artefacts/Release"
stage="$repo_root/build/pkgroot"
component="$out_dir/Dubli-component.pkg"
distribution="$out_dir/distribution.xml"
output="$out_dir/Dubli-$version-macos-arm64.pkg"

for path in "$artefacts/VST3/Dubli.vst3" "$artefacts/AU/Dubli.component" "$app_artefacts/Dubli.app"; do
    [ -e "$path" ] || { echo "missing build artefact: $path" >&2; exit 1; }
done

mkdir -p "$out_dir"
rm -rf "$stage" "$component" "$distribution" "$output"

mkdir -p "$stage/Library/Audio/Plug-Ins/VST3" \
         "$stage/Library/Audio/Plug-Ins/Components" \
         "$stage/Applications"

cp -R "$artefacts/VST3/Dubli.vst3" "$stage/Library/Audio/Plug-Ins/VST3/"
cp -R "$artefacts/AU/Dubli.component" "$stage/Library/Audio/Plug-Ins/Components/"
cp -R "$app_artefacts/Dubli.app" "$stage/Applications/"

pkgbuild \
    --root "$stage" \
    --identifier com.dubli.dubli \
    --version "$version" \
    --install-location / \
    --ownership recommended \
    "$component"

cat > "$distribution" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Dubli $version</title>
    <options customize="never" require-scripts="false" hostArchitectures="arm64"/>
    <domains enable_anywhere="false" enable_currentUserHome="true" enable_localSystem="false"/>
    <choices-outline>
        <line choice="default">
            <line choice="com.dubli.dubli"/>
        </line>
    </choices-outline>
    <choice id="default"/>
    <choice id="com.dubli.dubli" visible="false">
        <pkg-ref id="com.dubli.dubli"/>
    </choice>
    <pkg-ref id="com.dubli.dubli" version="$version" onConclusion="none">Dubli-component.pkg</pkg-ref>
</installer-gui-script>
XML

productbuild \
    --distribution "$distribution" \
    --package-path "$out_dir" \
    "$output"

echo "built $output"
