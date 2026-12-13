# AGENTS.md -- coralline

What the code assumes, what was decided and why, what was hit, and what is
verified against what is only assumed. Read before touching `source/Model.*`,
the named points in `source/Controls.cpp`, the step shader or `cltest --pearson`.

## The model

Gray–Scott in Pearson's form (`source/Model.h`):

    u' = Du ∇²u − u v² + F (1 − u)
    v' = Dv ∇²v + u v² − (F + k) v

**The grid constants, derived.** Pearson (Science 261, 1993) used Du = 2·10⁻⁵,
Dv = 10⁻⁵ on a domain **2.5** units on a side, 256 × 256 cells, forward Euler at
dt = 1. (The spec said "a unit domain, h = 1/256"; that gives Du = 1.31 per
cell², which is unstable at dt = 1 and is not Pearson's. His paper says 2.5.)
So h = 2.5/256 = 0.009765625 and, in cells:

    Du = 2e-5 / h² = 0.2097152      Dv = 1e-5 / h² = 0.1048576      dt = 1

`kDu`, `kDv`, `kDt` are those numbers, exact in binary to the digits shown.
`static_assert`s hold Du = 2 Dv and the stability bound.

**Stability.** The explicit five-point step's worst mode is the checkerboard,
amplified by 1 − 8 D dt; it stays inside (−1, 1) while dt · D · 4 < 1. Here
dt · Du · 4 = **0.8388608**. dt = 2 gives 1.68 and blows up (the `--negative`
"dt doubled" model). dt does not change with Speed or Sim Res: Speed changes the
number of steps a second, Sim Res the size of a cell in pixels; a step is always
Pearson's step.

**The step.** `kStepFragment`: five `texelFetch`es with a periodic wrap
(`(q + Grid) % Grid`), Laplacian `(a + b) + (c + d) − 4c`, Euler. On a uniform
(1, 0) field every term is exactly 0 in float, so `--steady` can demand bit-for-bit.

**Fixed points.** (1, 0) always, and stable (J = diag(−F, −(F + k))). The upper
non-trivial uniform point, where it exists (F ≥ 4 (F + k)²):

    v* = (1 + √(1 − 4 (F + k)² / F)) / (2 (F + k) / F),   u* = (F + k) / v*

At (0.05, 0.06): (0.410557, 0.267929), stable to uniform perturbation
(`UniformFixedPoint`, `--steady`).

**Time.** `model::PlanSteps(owed, seconds, stepsPerSecond, cap)`: steps owed
accumulate in double, the whole part is taken, at most `kMaxStepsPerFrame` = 128
a frame, the rest **dropped** (not banked: a slow host runs slow instead of
stalling to catch up). Speed is 6000·v² steps a second (1500 at the default 0.5).
Drip is 20·v² blobs a second through its own accumulator; Seed on Beat counts
beats (or bars) from `SetBeatInfo`'s bar phase, or from its own 120 BPM clock when
the host sends no tempo. Blob positions are a hashed counter, never `rand()`.
The host clock: the fleet's unit vote (Resolume sends milliseconds, harnesses
seconds), a jump over 1 s or backwards passes no time.

### The named points

Read off Pearson's map and Munafo's catalogue, then grown here from Random Dots
for 25 000 steps at both rasters and kept only if they make what the name says
(`cltest --pearson`, and the gallery, looked at):

| Pattern | F | k | note |
| --- | --- | --- | --- |
| Mitosis | 0.0367 | 0.0649 | Munafo's λ |
| Coral | 0.0545 | 0.0620 | |
| Fingerprint | 0.0370 | 0.0600 | Pearson's labyrinth |
| Spots | 0.0460 | 0.0670 | holds its seeds: 93 in, 93 out |
| Worms | 0.0580 | 0.0650 | needs seeds of radius ≥ 5 cells: 6 × 6 dots die |
| Holes | 0.0390 | 0.0580 | |
| Chaos | **0.0180** | 0.0510 | moved: Pearson's 0.026 is here a near-uniform V ≈ 0.25 with a few slow pockets, which read as a smooth salmon wash. 0.018 churns |
| Waves | **0.0120** | **0.0470** | moved: the often-quoted 0.014 / 0.045 dies here |

**U-Skate (not built).** Munafo's glider point is F = 0.0620, k = 0.0609. Searched
(numpy, this grid's constants): F 0.060–0.064 by 0.001, k 0.0600–0.0615 by
0.0005; seeds of V blobs, V crescents, U holes and half-discs in a non-trivial
background; at 1 and 2 cells a grid step. Every run gave holes that stand still,
or blobs that die or invade. No glider. A Pattern named U-Skate that never
skates would be a lie on the control surface, so the enum has eight entries and
the README says so. The likely missing piece is Munafo's exact seed shape and
grid scale, which his pages do not state.

### The classifier (`cltest --pearson`)

Statistics of V after 25 000 steps (V > 0.2 is "on"): the area fraction,
four-connected periodic components of on (spots) and off (holes), the largest
and median spot, *moving* (mean |Δv| a cell over the last 500 steps), and λ (the
peak of the radially binned power spectrum of a separable DFT, parabola-refined).
A decision list, thresholds placed between the measured regimes:

1. area < 0.003 → dead; area > 0.97 → flooded
2. moving > 0.02 (static patterns ≤ 0.008, Chaos and Waves ≥ 0.08): **Chaos** if
   more than 12 spots per 10 000 cells (Chaos 18–19, Waves 7), else **Waves**
3. largest spot < 200 cells: **Mitosis** if area > 0.10 (0.21: divided to fill),
   else **Spots** (0.02: only the seeds)
4. one spot covering > 0.62 of the grid (0.71) → **Holes**
5. largest spot < 5000 cells (worms reach 1300; labyrinths span the grid) → **Worms**
6. area > 0.49 → **Coral** (0.53), else **Fingerprint** (0.46)

λ is held in 11–18 cells for the regimes with a Turing wavelength (13–16
measured) and must agree between the two rasters to 10% (7.2% measured, Worms
the worst: 16.4 vs 15.3). Coral against Fingerprint is the closest call: 0.53
against 0.46 area at both rasters, the same at 20 000 and 40 000 steps in the
numpy exploration.

### The Over

Per frame: the clip's Rec. 709 luma at the grid's size (a box mean over the
divisor), blurred by a separable Gaussian (Blur in frame heights → cells), kept
in two buffers (this frame and the last). With Map = Clip Luma each cell's
(F, k) is `mix(Pattern Dark, Pattern Light, luma)` (Map Amount pulls it toward
the midpoint). Feed From Clip moves a cell toward the seed state (0.5, 0.25) by
`clamp(8 · Feed · |Δluma|)`: motion seeds V. Output: cover (`mix(clip, colour,
Mix)`, alpha to 1) or Tint (`mix(clip, clip·colour, Mix)`, the clip's alpha).

## Decisions

- **Ids GS01 / GS02.** The spec's CL01 is clamp's. GS = Gray–Scott; checked free
  against every `source/` in `~/Projects/resolume` and `~/dev` on 2026-12-12, and
  the spec header updated.
- **`SW Coral Over`**, not the spec's `SW Coralline Over`: 17 characters, one over
  FFGL's 16-byte name field. Bundle and id as the spec.
- **Feed From Clip seeds V from the clip's motion**, not "the clip's luma feeds U"
  as the spec put it. Feeding U from luma only shifts F, which Clip Luma already
  does; motion seeding is what keeps a moving picture growing. Documented in the
  README.
- **Edge doubles as the Contour line weight** (the spec's Contour "Width"), and
  Contours is the count. Lines only at interior levels 1..N−1: level 0 is the
  bare background and level N the saturated pattern, both flat, where a line
  would fill the whole region.
- **The Relief depth is fixed** (`kReliefCells` = 4 cells at t = 1); no specular.
- **Invert shows U** (`(u − 0.2)/0.8`) instead of V.
- **A Seed change reseeds; a Pattern change does not** (patterns morph into each
  other, which is the point of Map and of automating Pattern).
- **Sim Res is a fraction of the output**, so the pattern's wavelength is ~13
  cells = 13 × divisor pixels: at 4K Half a pattern is half the size, relative
  to the frame, that it is at 1080p Half. Scale zooms the display to compensate.
- **Mix is the Over's only.** The source is opaque.
- **The Over's defaults:** Map = Clip Luma, Mitosis dark, Coral light, Feed From
  Clip 0.3, Ink look, **Tint on**: covering the clip made the face disappear into
  pattern in the first renders; Tint keeps the picture legible.
- **The source's defaults:** Coral, Uniform, Speed 1500 steps/s, Sim Res Half,
  Random Dots, Relief, the Coral palette, lamp 135° / 40°.
- **Seeds** (`kSeedFragment`): patches of (0.5, 0.25) · (1 ± 1% hash) in (1, 0).
  Random Dots: one site every 40 cells, kept with probability 0.6, jittered,
  radius 5. Centre: a 20 × 20 square. Ring: 0.3 of the short side, ±2.5. Grid:
  every 32 cells, radius 4. Noise Field: value noise over 10 cells above 0.62.

## Traps hit here

- **Pearson's domain is 2.5, not 1.** The spec's "unit domain" would have set
  Du six times too high and unstable. The paper is the source.
- **A bound that went to infinity passed.** The first `--ode` bound carried
  Euler's error by ‖I + J‖ plus a nonlinear term 4·dt·e, which explodes through
  the hundred-odd steps where the reaction grows (‖I + J‖ up to 1.3); the bound
  became inf, `err / bound` became 0 and the check said ok. Now: |plugin − RK4|
  ≤ |Euler − RK4| (computed in double: Euler's own error at dt = 1, up to 0.045)
  + rounding carried by the *products* of the Jacobians, and a non-finite bound
  or error fails. Bound 2.03e-2 against 2.02e-2 measured: tight, and the
  negative models land far outside it.
- **The software renderer filters a texel centre inexactly**: Mix 0 read the clip
  through `texture()` and came back 8e-6 off on Apple's software renderer (exact
  on the GPU). The clip is now `texelFetch`ed: exact anywhere.
- **The software renderer's inversesqrt is an estimate**: Relief of a flat field
  was 2.2e-6 off the palette there (4.5e-8 on the GPU). `--flat`'s bound is
  1/4096 plus every 8-bit value equal.
- **The GL-state check bound a texture to unit 2 and expected it back**, but the
  Over uses unit 2 and FFGL's contract is the default state (nothing bound). The
  check now hands over empty units 0–2 and a texture on unit 3, which no pass
  uses, and requires both back.
- **Contour drew level 0**: the flat background sits exactly on it, so the whole
  background became line. Lines are drawn at levels 1..N−1 only.
- **Contour lines in the ink colour vanished on light terraces**: the line takes
  whichever palette end stands off its terrace.
- **Two published points do nothing here** (Waves 0.014/0.045 dies; Chaos 0.026/0.051
  is a smooth wash). Moved, not relabelled (table above).
- **Worms from small seeds die**: 6 × 6 dots vanish at (0.058, 0.065); radius 5
  survives. Random Dots uses radius 5.
- **A mutant the compiler refuses is not a catch.** `mutate.sh` checks the build
  and reports a broken mutant as a failure of the mutant (a mutant of `kDv`
  would trip the `static_assert` and never reach a check).
- Fleet traps followed, not hit: defaults before declaration; SetTextParameter
  overridden for the About text; GetParameterDisplay never calls the base;
  PassBuffer frees FFGLFBO's colour texture; Scoped bindings restore to 0, so the
  viewport and units are put back by hand; every buffer `Ensure`d before
  anything is bound; option ranges read 0..1; no `M_PI`, no reserved words, no
  noise1–4; literals under 15 KB (largest 4.4 KB); resize resamples, never clears;
  the host clock voted for its unit; mutants under `gtimeout`; `--pipe` ignores
  SIGPIPE and exits 1 on a closed stdout.

## Verified (by the harness, on this Mac's GPU, both rasters 640x360 and 320x180)

See the README's Status table for the numbers. Each claim has a wrong model
that must fail (`--negative`, 15 of 15):

| wrong model | check that fails |
| --- | --- |
| Dv = Du | `--diffusion` (ratio 1), `--pearson` (no Turing patterns) |
| F and k swapped | `--ode`, `--pearson` |
| no feed term | `--ode`, `--steady` (the non-trivial point drifts) |
| dt doubled | `--stability` (1.68 > 1), `--ode` |
| Laplacian centre −3.5 | `--steady` ((1, 0) moves), `--diffusion` |
| Speed in steps a frame at 60 fps | `--fps` |
| a resize seeds afresh | `--resize` |
| expect the palette an 8-bit step brighter | `--flat` |
| expect the clip 1/4096 brighter | `--mix0` |
| expect one more beat | `--sync` |

and the code behind them a one-character mutant that must fail
(`tools/mutate.sh`, 14 of 14):

| mutant | check |
| --- | --- |
| U made by the reaction, `- uvv` → `+ uvv` | `--ode` |
| V removed at F − k, not F + k | `--ode` |
| Euler steps U backwards | `--ode` |
| the periodic wrap `(q + Grid)` → `(q − Grid)` | `--steady` |
| the Laplacian's left neighbour is the right one | `--diffusion` |
| Relief normalised `/ Lamp.z` → `* Lamp.z` | `--flat` |
| the palette's lower half `2t` → `3t` | `--flat` |
| V's scale to the palette 0.35 → 0.45 | `--flat` |
| the clip's blue read from its green | `--mix0` |
| `"Du"` uniform name → `"Dv"` (C++) | `--diffusion` |
| the frame's time a sum, not a difference (C++) | `--fps` |
| a resize seeds afresh, `==` → `!=` (C++) | `--resize` |
| beats counted backwards (C++) | `--sync` |
| the steps owed run down (C++) | `--fps` |

`tools/sweep.py` renders every parameter of both plugins at 480x270, 400 model
steps in, and fails on any that changes nothing. Its context table names
exactly the controls that go dead with the table emptied (`--no-context`):
source Map Amount, Map Angle (need Horizontal), Seed on Beat (needs a transport
and 40 frames), Drip (200 frames), Edge (Ink), Contours (Contour); Over Pattern
(needs Map ≠ Clip Luma), Lamp Angle and Lamp Height (Relief), Feed From Clip (a
moving clip) and the same Map Angle, Seed on Beat, Drip and Contours.

The model checks run frozen (Speed 0, `Quiet()`), and step the model directly
through `AdvanceForTest`: no frame timing can leak into a measurement.

## Assumed, not verified

- **Run in Arena 7.29.0 on macOS once (2026-12-13)**, not on Windows or in Avenue:
  registration, parameters and defaults, the clock at ~120 fps (Arena's picture
  matches the harness at 1 200 steps against 1 201 expected), beat seeding against
  Arena's tempo, Mix 0 exact, Clip Luma placement on a quadrant card, every
  control live (README, Status). The Arena trap for anyone repeating it: a Grid
  or Random Dots Reset is salted per reset and Noise Field diverges with step
  jitter, so an A/B of a model control must regrow from the Centre seed, or
  compare statistics, never pixels of a long run.
- **Windows** compiles in CI (`release.yml`, windows-2022, first run 2026-12-13, clean);
  the WIN32 branch of the CMake is fanfold's. Its Arena run is the README's Status.
- **The Over's Clip Luma** is placed right in Arena (a quadrant card) but its
  luma-to-(F, k) curve is not measured; **Feed From Clip** is swept, not measured. The Blur is not measured against a Gaussian.
- **Scale, Hue, Invert, the Ink edge, Contour placement** are swept, not measured.
- **The classifier's thresholds are this model's, at these constants**, measured
  at 25 000 steps from Random Dots. Another seed or a much longer run may move a
  regime across a line (Worms are still growing at 25 000: moving 7e-3).
- The non-trivial fixed point check uses (0.05, 0.06), not a named Pattern:
  Pearson's patterns live where that point is Turing-unstable, so none of them
  has a uniform state that holds.

## Would this hold on another rasteriser, at another raster?

- **Raster.** The model is in cells; every check that reads the grid runs at
  640x360 and 320x180 cells and passes at both, with the wavelength agreeing to
  7.2%. A cell is a pixel times the Sim Res divisor, so the pattern's size in
  frame heights falls as the raster grows (decided, above). Above 640x360 only
  `--bench` and the gallery (960x540 cells) run it.
- **Rasteriser.** The step is adds and multiplies on RG32F; another GPU may fuse
  them differently, so fields differ in the last bits, then (chaotically) in
  detail. What is required to be bit-exact holds under any rounding: (1, 0)
  stays put because every term is exactly zero; Mix 0 is a `texelFetch`. The
  ODE and diffusion bounds are derived from ULPs (8 a step), not from this GPU.
  `--flat` allows 1/4096 because Apple's software renderer needs 2.2e-6.
  The Pearson statistics are distributional and have margins of 1.5–3× between
  regimes; assumed, not shown, to survive another GPU's chaos. The software
  renderer runs diffusion, flat, GL state and Mix 0; the long runs are left to
  the GPU for time.
- **RG32F render targets** are required (GL 4.1 core guarantees them as colour
  attachments). An implementation without float blending is fine: blending is
  off for every pass.
