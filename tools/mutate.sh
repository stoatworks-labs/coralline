#!/usr/bin/env bash
#
# Mutation testing: change ONE character of the shipped code and require that
# a check fails. A check that still passes against a mutant was not looking
# at the code it claims to cover -- and a harness that compiled its own copy
# of the shaders would pass every GLSL mutant here.
#
# Each mutant is a copy of the tree in a temporary directory (the FFGL SDK is
# symlinked, not copied), built arm64-only, with only the named check run,
# under a time limit: a mutant that hangs the GPU or loops is a failure of the
# mutant run, reported, never a pass.
#
#     tools/mutate.sh
#
set -euo pipefail

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# A time limit per check. GNU timeout is not on stock macOS; coreutils'
# gtimeout (Homebrew or MacPorts) is, and without either the checks run
# unbounded and say so.
LIMIT=180
TIMEOUT=""
for candidate in timeout gtimeout /opt/homebrew/bin/gtimeout /opt/local/bin/gtimeout; do
	if command -v "$candidate" >/dev/null 2>&1; then
		TIMEOUT="$candidate"
		break
	fi
done
[[ -n "$TIMEOUT" ]] || printf 'no timeout/gtimeout: the mutants run without a time limit\n'

# file | the exact text | its one-character mutant | the check that must fail | what it is
MUTANTS=(
	"source/Shaders.cpp|float du  = Du * lap.x - uvv|float du  = Du * lap.x + uvv|--ode|GLSL: U made by the reaction instead of eaten, - -> +"
	"source/Shaders.cpp|uvv - ( fk.x + fk.y ) * c.y|uvv - ( fk.x - fk.y ) * c.y|--ode|GLSL: V's removal F - k, not F + k, + -> -"
	"source/Shaders.cpp|vec4( c.x + Dt * du|vec4( c.x - Dt * du|--ode|GLSL: Euler steps U backwards, + -> -"
	"source/Shaders.cpp|return ( q + Grid ) % Grid;|return ( q - Grid ) % Grid;|--steady|GLSL: the periodic wrap reads off the grid at the low edges, + -> -"
	"source/Shaders.cpp|wrapCell( p - ivec2( 1, 0 ) )|wrapCell( p + ivec2( 1, 0 ) )|--diffusion|GLSL: the Laplacian's left neighbour is the right one, - -> +"
	"source/Shaders.cpp|shade     = max( lit, 0.0 ) / Lamp.z;|shade     = max( lit, 0.0 ) * Lamp.z;|--flat|GLSL: Relief normalised by n.L the wrong way, / -> *"
	"source/Shaders.cpp|mix( Bg, Mid, 2.0 * t )|mix( Bg, Mid, 3.0 * t )|--flat|GLSL: the palette's lower half overshoots, 2 -> 3"
	"source/Shaders.cpp|clamp( s.y / 0.35, 0.0, 1.0 )|clamp( s.y / 0.45, 0.0, 1.0 )|--flat|GLSL: V's scale to the palette, 0.35 -> 0.45"
	"source/Shaders.cpp|fragColour = vec4( mix( clip.rgb, colour, MixAmount )|fragColour = vec4( mix( clip.rgg, colour, MixAmount )|--mix0|GLSL: the clip's blue read from its green, b -> g"
	"source/Coralline.cpp|setFloat( s, \"Du\", model::kDu );|setFloat( s, \"Dv\", model::kDu );|--diffusion|C++: Du never set (the uniform name), u -> v"
	"source/Coralline.cpp|const double step = now - lastNow;|const double step = now + lastNow;|--fps|C++: the frame's time a sum, not a difference, - -> +"
	"source/Coralline.cpp|if( have && ( testFlags & kTestClearOnResize ) == 0 )|if( have && ( testFlags & kTestClearOnResize ) != 0 )|--resize|C++: a resize seeds afresh, = -> !"
	"source/Coralline.cpp|if( lastBeatCount >= 0.0 && count > lastBeatCount )|if( lastBeatCount >= 0.0 && count < lastBeatCount )|--sync|C++: beats counted going backwards, > -> <"
	"source/Model.cpp|owed += seconds * stepsPerSecond;|owed -= seconds * stepsPerSecond;|--fps|C++: the steps owed run down, + -> -"
)

caught=0
for entry in "${MUTANTS[@]}"; do
	IFS='|' read -r file original mutant check what <<<"$entry"
	tree="$WORK/tree"
	rm -rf "$tree"
	mkdir -p "$tree/external"
	cp -R "$REPO/source" "$REPO/tools" "$REPO/cmake" "$REPO/CMakeLists.txt" "$tree/"
	ln -s "$REPO/external/ffgl" "$tree/external/ffgl"

	python3 - "$tree/$file" "$original" "$mutant" <<'PY'
import sys, pathlib
path, original, mutant = pathlib.Path(sys.argv[1]), sys.argv[2], sys.argv[3]
text = path.read_text()
if text.count(original) != 1:
    sys.exit(f"mutation target found {text.count(original)} times in {path}: '{original}'")
if sum(a != b for a, b in zip(original, mutant)) != 1 or len(original) != len(mutant):
    sys.exit("a mutant must differ by exactly one character")
path.write_text(text.replace(original, mutant))
PY

	printf '\n== mutant: %s\n' "$what"
	cmake -S "$tree" -B "$tree/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES=arm64 >/dev/null
	if ! cmake --build "$tree/build" --target cltest -j"$(sysctl -n hw.ncpu)" >"$WORK/build.log" 2>&1; then
		# A mutant the compiler refuses is not one a check caught.
		printf '   FAIL  the mutant does not build -- pick one the compiler accepts\n'
		continue
	fi
	status=0
	if [[ -n "$TIMEOUT" ]]; then
		"$TIMEOUT" "$LIMIT" "$tree/build/cltest" "$check" >"$WORK/log" 2>&1 || status=$?
	else
		"$tree/build/cltest" "$check" >"$WORK/log" 2>&1 || status=$?
	fi
	if [[ "$status" -eq 0 ]]; then
		printf '   FAIL  %s still PASSES -- the check does not cover this code\n' "$check"
	elif [[ "$status" -eq 124 ]]; then
		printf '   FAIL  %s ran past %d s against the mutant -- a hang, not a catch\n' "$check" "$LIMIT"
	else
		printf '   ok    %s fails against the mutant:\n' "$check"
		{ grep -E '^  FAIL' "$WORK/log" || true; } | head -2 | cut -c1-160 | sed 's/^/        /'
		caught=$(( caught + 1 ))
	fi
done

printf '\nmutants: %d, caught: %d\n' "${#MUTANTS[@]}" "$caught"
[[ "$caught" -eq "${#MUTANTS[@]}" ]]
