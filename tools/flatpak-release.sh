#!/bin/sh
# Builds the Flatpak for a release and makes the web site it is installed
# from: a signed Flatpak repository, a .flatpakref, a .flatpakrepo, a bundle
# and a page. .github/workflows/release.yml runs it and publishes the site on
# GitHub Pages; run it locally to try a release.
#
# Usage: tools/flatpak-release.sh build
#        tools/flatpak-release.sh site KEY-ID [URL]
#
#   build   builds the application into _release/repo, without the key
#   site    signs that repository and makes _release/site from it
#   KEY-ID  the GPG key to sign with, from GNUPGHOME or ~/.gnupg
#   URL     where the site is published; a file:// URL lets it be tried
#
# FLATPAK_BUILDER is the command of flatpak-builder, by default
# "flatpak run org.flatpak.Builder"; BUILDER_ARGS are added to it.
set -e

command=$1
key=$2
url=${3:-https://sabriunal.github.io/Caki}
if [ "$command" != build ] && { [ "$command" != site ] || [ -z "$key" ]; }; then
    sed -n '/^# Usage/,/^# FLATPAK_B/s/^# \{0,1\}//p' "$0" | sed '$d' >&2
    exit 2
fi

APP=io.github.sabriunal.caki
BRANCH=stable
FLATHUB=https://dl.flathub.org/repo/flathub.flatpakrepo

cd "$(dirname "$0")/.."
repo=_release/repo
site=_release/site

if [ "$command" = build ]; then
    rm -rf "$repo"
    mkdir -p _release
    # shellcheck disable=SC2086
    ${FLATPAK_BUILDER:-flatpak run org.flatpak.Builder} $BUILDER_ARGS \
        --default-branch=$BRANCH --force-clean --repo="$repo" _release/build-dir "$APP.yml"
    exit
fi

rm -rf "$site"
homedir=${GNUPGHOME:+--gpg-homedir=$GNUPGHOME}

# The application, its translations and its debugging symbols
for ref in $(cd "$repo/refs/heads" && find app runtime -type f); do
    IFS=/ read -r kind id arch branch <<EOF
$ref
EOF
    runtime=
    [ "$kind" = app ] || runtime=--runtime
    flatpak build-sign $homedir $runtime --arch="$arch" --gpg-sign="$key" "$repo" "$id" "$branch"
done
# These were made without the key; build-update-repo makes them again, signed.
rm -rf "$repo/refs/heads/appstream" "$repo/refs/heads/appstream2"
flatpak build-update-repo $homedir --gpg-sign="$key" --generate-static-deltas --prune \
    --title=Caki --default-branch=$BRANCH "$repo"

# Flatpak refuses commits without a signature, so do not publish any.
for ref in $(cd "$repo/refs/heads" && find . -type f); do
    commit=$(cat "$repo/refs/heads/$ref")
    rest=${commit#??}
    if [ ! -s "$repo/objects/${commit%"$rest"}/$rest.commitmeta" ]; then
        echo "$0: not signed: $ref" >&2
        exit 1
    fi
done

mkdir -p "$site/bundles" "$site/images/tr"
cp -a "$repo" "$site/repo"
cp "data/icons/hicolor/scalable/apps/$APP.svg" "$site/images/icon.svg"
cp data/screenshots/*.png "$site/images/"
cp data/screenshots/tr/*.png "$site/images/tr/"
version=$(sed -n "s/^  version: '\(.*\)',$/\1/p" meson.build)
gpg_key=$(gpg --export "$key" | base64 -w0)
for template in data/flatpak/*.in; do
    sed -e "s|@URL@|$url|g" -e "s|@BRANCH@|$BRANCH|g" -e "s|@FLATHUB@|$FLATHUB|g" \
        -e "s|@VERSION@|$version|g" -e "s|@GPGKEY@|$gpg_key|g" \
        "$template" > "$site/$(basename "$template" .in)"
done
flatpak build-bundle $homedir --gpg-sign="$key" --runtime-repo=$FLATHUB \
    "$repo" "$site/bundles/$APP.flatpak" $APP $BRANCH
ls "$site" "$site/bundles"
