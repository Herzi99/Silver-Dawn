#!/bin/sh
# Plays the European and the American release headless and checks Silver
# Dawn's features in both (tools/release_smoke.py): to be passed before every
# release (docs/DEVELOPMENT.md, "Both releases").
#
#   tools/check_both_releases.sh --binary build/silver-dawn \
#       --eu path/to/BO5P.nds --us path/to/BO5E.nds --save path/to/field.sav \
#       [--battle-save path/to/worldmap.sav] [--settings settings.txt] \
#       [--user-data ~/.local/share/silver-dawn] [--out release-check] \
#       [--full --stations my-stations.txt]
#
# First, that the translator translates the same code of both releases
# (tools/gamebuilder/compare_releases.py, a few minutes), so that neither
# release leaves more of the game to the interpreter.
#
# With --full, then the playthrough of the stations of a run through the
# whole game (tools/playthrough/stations.py; the list of stations and saves
# is your own file, given by --stations) with both ROMs, into OUT/stations:
# every step must pass in both releases, with the same results (about an
# hour and a quarter, with the processor's 3D).
#
# The code check of the same rule, without a ROM, runs in CI:
# tools/ci/check_both_releases.py.
here=$(dirname "$0")

# The options of the full mode are taken out; the others are passed on, and
# those the stations need are noted.
full=0 stations="" binary="" eu="" us="" settings="" user_data="" out=release-check
n=$#
while [ "$n" -gt 0 ]; do
  a=$1
  shift
  n=$((n - 1))
  case $a in
    --full) full=1; continue ;;
    --stations) stations=$1; shift; n=$((n - 1)); continue ;;
    --binary) binary=$1 ;;
    --eu) eu=$1 ;;
    --us) us=$1 ;;
    --settings) settings=$1 ;;
    --user-data) user_data=$1 ;;
    --out) out=$1 ;;
  esac
  set -- "$@" "$a"
done
if [ "$full" = 1 ] && [ -z "$stations" ]; then
  echo "--full needs --stations LIST (a station and its save a line: tools/playthrough/README.md)"
  exit 2
fi

python3 "$here/ci/check_both_releases.py" || exit 1
python3 "$here/gamebuilder/compare_releases.py" "$@" || exit 1
python3 "$here/release_smoke.py" "$@" || exit 1
[ "$full" = 1 ] || exit 0

set -- run --list "$stations" --binary "$binary" --rom-eu "$eu" --rom-us "$us" --out "$out/stations"
[ -n "$settings" ] && set -- "$@" --settings "$settings"
[ -n "$user_data" ] && set -- "$@" --user-data "$user_data"
exec python3 "$here/playthrough/stations.py" "$@"
