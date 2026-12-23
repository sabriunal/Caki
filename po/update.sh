#!/bin/sh
# Extracts the strings of the files in POTFILES into caki.pot and merges them
# into *.po. Does the same as `meson compile caki-update-po`, without Meson.
set -e
cd "$(dirname "$0")/.."
xgettext --files-from=po/POTFILES --from-code=UTF-8 --keyword=_ --keyword=ngettext:1,2 --keyword=i18n \
    --add-comments=Translators --package-name=caki -o po/caki.pot
for lang in $(cat po/LINGUAS); do
    msgmerge --quiet --no-fuzzy-matching --update --backup=none "po/$lang.po" po/caki.pot
done
