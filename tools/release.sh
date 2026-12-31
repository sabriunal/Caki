#!/bin/sh
# Prepares and publishes a release. Look at the changes between the two steps.
#
# Usage: tools/release.sh prepare VERSION [--screenshots | --no-screenshots]
#        tools/release.sh publish VERSION
#
#   prepare  sets the version, builds, runs all tests and takes the screenshots.
#            Without an option it takes them if the version ends with .0 or if
#            CHANGELOG.md has a "New tool" in it.
#   publish  commits, signs the tag with your GPG key, pushes and publishes the release on GitHub, whose workflow
#            then builds the Flatpak repository and the web page
#
# Write the <release> in the metainfo and its translations before "prepare".
set -e

command=$1
version=$2
option=$3
usage() { sed -n '/^# Usage/,/^set/s/^# \{0,1\}//p' "$0" >&2; exit 2; }
fail() { echo "$0: $*" >&2; exit 1; }
case $version in *[!0-9.]* | '') usage ;; esac
cd "$(dirname "$0")/.."
metainfo=data/io.github.sabriunal.Caki.metainfo.xml.in

# What the changelog has below the heading of the version
notes() { awk -v heading="## $version " 'index($0, "## ") == 1 { inside = index($0, heading) == 1; next } inside' CHANGELOG.md; }

[ "$(git branch --show-current)" = master ] || fail "not on the branch master"
git fetch -q --tags origin
[ -z "$(git tag -l "$version")" ] || fail "$version is released already"
git merge-base --is-ancestor origin/master HEAD || fail "GitHub has commits that are missing here"
grep -q "<release version=\"$version\" date=\"$(date +%F)\">" "$metainfo" || fail "no <release> for $version of today in $metainfo"

case $command in
prepare)
    sed -i "s/^  version: '.*',$/  version: '$version',/" meson.build
    sed -i "s/^## Unreleased$/## $version – $(date +%F)/" CHANGELOG.md
    [ -n "$(notes)" ] || fail "CHANGELOG.md has nothing for $version"

    tests=$PWD/_release/tests-6.12 # not one of another SDK
    mkdir -p _release
    flatpak run --filesystem="$PWD" --share=network --command=sh --devel org.kde.Sdk//6.12 -c '
        set -e
        [ -d "$1" ] || meson setup "$1" --prefix=/app -Dui_tests=true
        meson compile -C "$1"
        meson test -C "$1" --print-errorlogs' sh "$tests"
    tools/flatpak-release.sh build

    if [ -z "$option" ]; then
        option=--no-screenshots
        case $version in *.0) option=--screenshots ;; esac
        ! notes | grep -q '^- New tool' || option=--screenshots
    fi
    if [ "$option" = --screenshots ]; then
        APP_REPO=_release/repo tools/screenshots.sh "$tests"
    else
        echo "The screenshots stay as they are."
    fi
    git status --short
    ;;
publish)
    grep -q "^  version: '$version',$" meson.build && [ -n "$(notes)" ] || fail "run \"prepare $version\" first"
    [ -z "$(git ls-files --others --exclude-standard)" ] || fail "there are files that git does not know"
    git diff --quiet HEAD || git commit -qam "${MESSAGE:-Caki $version}"
    git tag -s "$version" -m "Caki $version" # asks for the passphrase of the key
    git push --atomic origin master "$version"
    {
        notes
        printf '\n## Installing\n\n```sh\nflatpak install --user %s\n```\n' \
            https://sabriunal.github.io/Caki/io.github.sabriunal.Caki.flatpakref
    } | gh release create "$version" --verify-tag --title "Caki $version" --notes-file -
    ;;
*) usage ;;
esac
