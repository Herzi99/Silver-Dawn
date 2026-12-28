#!/bin/sh
# Plays the European and the American release headless and checks Silver
# Dawn's features in both (tools/release_smoke.py): to be passed before every
# release (docs/DEVELOPMENT.md, "Both releases").
#
#   tools/check_both_releases.sh --binary build/silver-dawn \
#       --eu path/to/BO5P.nds --us path/to/BO5E.nds --save path/to/field.sav \
#       [--battle-save path/to/worldmap.sav] [--settings settings.txt] \
#       [--user-data ~/.local/share/silver-dawn] [--out release-check]
#
# First, that the translator translates the same code of both releases
# (tools/gamebuilder/compare_releases.py, a few minutes), so that neither
# release leaves more of the game to the interpreter.
#
# The code check of the same rule, without a ROM, runs in CI:
# tools/ci/check_both_releases.py.
here=$(dirname "$0")
python3 "$here/ci/check_both_releases.py" || exit 1
python3 "$here/gamebuilder/compare_releases.py" "$@" || exit 1
exec python3 "$here/release_smoke.py" "$@"
