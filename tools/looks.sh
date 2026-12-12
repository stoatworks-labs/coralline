#!/usr/bin/env bash
#
# Render the looks in docs/looks/ with the harness: the real plugin, offline.
# The --set lines here are the ones the README lists. Each runs the model
# --warm steps past the first frame (20 000 by default: 13 s at the default
# 1500 steps a second), so the picture is the pattern grown, not its seeds.
#
#     tools/looks.sh [BUILD_DIR]
#
set -euo pipefail
REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CLTEST="${1:-$REPO/build}/cltest"
OUT="$REPO/docs/looks"
mkdir -p "$OUT"

look() {
	local name="$1" size="$2"
	shift 2
	local args=( --warm 20000 )
	local setting
	for setting in "$@"; do
		case "$setting" in
			--*) args+=( "$setting" ) ;;
			[0-9]*) args+=( "$setting" ) ;;
			*)   args+=( --set "$setting" ) ;;
		esac
	done
	"$CLTEST" --size "$size" --frames 3 --out "$OUT/$name.png" "${args[@]}" >/dev/null
	printf '   %-28s %s\n' "$name.png" "$size"
}

# SW Coralline, the source: its defaults (Coral, Relief, the Coral palette).
look defaults                1280x720

# Every named Pattern, from Random Dots, in Relief.
look pattern-mitosis         1280x720 "Pattern=Mitosis" "Palette=Cyanotype"
look pattern-coral           1280x720 "Pattern=Coral"
look pattern-fingerprint     1280x720 "Pattern=Fingerprint" "Palette=Ink"
look pattern-spots           1280x720 "Pattern=Spots" "Palette=Heat"
look pattern-worms           1280x720 "Pattern=Worms" "Palette=Verdigris"
look pattern-holes           1280x720 "Pattern=Holes" "Palette=Bone"
look pattern-chaos           1280x720 "Pattern=Chaos" "Palette=Heat"
look pattern-waves           1280x720 "Pattern=Waves" "Palette=Cyanotype"

# Every Look, on one Fingerprint.
look look-ink                1280x720 "Pattern=Fingerprint" "Look=Ink" "Palette=Ink"
look look-relief             1280x720 "Pattern=Fingerprint" "Look=Relief" "Palette=Bone" "Lamp Angle=0.15" "Lamp Height=0.3"
look look-contour            1280x720 "Pattern=Fingerprint" "Look=Contour" "Palette=Cyanotype" "Contours=6"

# The maps: Pearson's whole (F, k) plane at once, and a Radial sweep.
look map-pearson-plane       1280x720 "Map=Pearson Plane" "Sim Res=Full" "Look=Ink" "Palette=Heat" "Seed=Noise Field" --warm 40000
look map-radial              720x1280 "Pattern=Mitosis" "Map=Radial" "Palette=Verdigris"

# SW Coral Over, on the harness's synthetic portrait (made in code, see
# portrait() in tools/cltest/main.cpp). Mix 0 is the portrait itself.
look over-input              1280x720 --over "Mix=0"
look over-defaults           1280x720 --over
look over-cover-relief       1280x720 --over "Tint=0" "Look=Relief" "Palette=Bone" "Pattern Light=Holes"
look over-input-portrait     720x1280 --over "Mix=0"
look over-portrait-contour   720x1280 --over "Look=Contour" "Palette=Cyanotype" "Tint=0" "Pattern Light=Holes" "Pattern Dark=Spots"
