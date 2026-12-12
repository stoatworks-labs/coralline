# coralline

Gray–Scott reaction-diffusion for Resolume Arena/Avenue, as FFGL plugins: two
chemicals on a periodic grid in Pearson's (1993) units, stepped by forward Euler
on the GPU (ping-pong RG32F), rendered as Ink, Relief or Contour. Two
registrations from one core:

| display name | id | type | bundle |
| --- | --- | --- | --- |
| `SW Coralline` | `GS01` | source | `Coralline.bundle`, `com.stoatworks.ffgl.coralline` |
| `SW Coral Over` | `GS02` | effect | `Coralline Over.bundle`, `com.stoatworks.ffgl.coralline-over` |

The Over maps the clip's blurred luma to (F, k) between Pattern Dark and Pattern
Light, and its motion seeds V. C++17 + GLSL 4.10, CMake MODULE → universal
`.bundle` (macOS) + Windows `.dll`. MIT. **Never loaded into Resolume.**

Read `AGENTS.md` before touching the grid constants, the step plan, the named
(F, k) points or the classifier in `cltest --pearson`.

## Commands (CMake)
- Configure: `cmake -B build -DCMAKE_BUILD_TYPE=Release` (fast dev build: add `-DCMAKE_OSX_ARCHITECTURES=arm64`)
- Build: `cmake --build build`. `cmake --install build` copies both bundles into
  Resolume's Extra Effects -- don't run it from an agent session.
- Render offline: `./build/cltest --warm 20000 --out /tmp/frame.png --set "Pattern=Holes" --set "Palette=Bone"`
  (`--warm N` runs N model steps after the first frame: without it you see seeds)
- The Over, on the harness's synthetic portrait: `./build/cltest --over --warm 20000 --out /tmp/over.png`
- List parameters: `./build/cltest --list [--over]`
- Video frames (the fleet's format): `./build/cltest [--over] --pipe [--script cues] < clip.rgba > out.rgba`,
  or `--film N`; raw RGBA, top row first, 60 fps, a transport at `--bpm` (120).
- The looks in `docs/looks/`: `tools/looks.sh` (about 15 s)

## Verify
- Everything: `tools/verify.sh` (fresh universal Release build in `build-verify/`,
  every check at 640x360 and 320x180, the software renderer, --set refusals, the
  pipe, the sweep, negatives, mutants, bench; about 4 minutes).
  `OXBOW=/path/to/oxbow` for the host probe (found at `~/dev/fanfold-tools/oxbow-build/oxbow`).
- Model: `--offline --steady --ode --diffusion --stability --pearson --fps`
- Picture and host: `--flat --resize --sync --state --mix0`
- `--negative` (15 wrong models, all must fail), `--bench` (720p/1080p/4K)
- `python3 tools/sweep.py` (both plugins; `--no-context` to check the table)
- `tools/mutate.sh` (14 one-character mutants), `tools/glslc.sh` (11 shaders)
- `CLTEST_RENDERER=software ./build/cltest --flat` runs on Apple's software renderer.

## Notes
- Defaults are assigned before any `SetParamInfo` (the SDK pushes declared
  defaults into every instance). Contours is FF_TYPE_INTEGER, declared with its
  real range and default.
- The state is never cleared on a resize: `EnsureGrid` resamples it into a new
  buffer and swaps (`--resize`).
- Speed is steps a second through `model::PlanSteps` (double accumulator, cap
  128 a frame, the rest dropped). Drip and Seed on Beat count time too.
- The clip under a pixel is `texelFetch`ed, never filtered: Mix 0 is the clip on
  any rasteriser.
- GitHub Actions: `ci.yml` and `release.yml` are written but have never run. The
  repo has no remote. If it is ever pushed private, delete them first.

## Not done yet
- Never loaded into Resolume; never built on Windows.
- U-Skate (no glider found at this grid's constants: AGENTS.md), Relief specular.

## Diagnostics
- `~/Library/Logs/coralline/coralline.log` (or `CORALLINE_LOG_DIR`): GL vendor,
  shader compile failures, the host clock's unit once voted.
