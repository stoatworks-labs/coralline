# coralline

> **AI-assisted project.** This codebase was created with [Claude](https://claude.com/claude-code)
> (Anthropic), directed and reviewed by a human author. It has been run in
> **Resolume Arena 7.29.0 on macOS** once (2026-12-13, driven over REST; see
> [Status](#status)): both plugins register, every control acts in Arena's output,
> the model steps by the clock at Arena's ~120 fps, beat seeds follow Arena's
> tempo, and the Over at Mix 0 is the clip in every pixel. On Windows it compiles
> in CI, and in Arena 7.27.1 on software rendering (the fleet's gate, on the
> tagged build) both plugins load, register and render. Never in Avenue. Everything else below is measured by an offline harness that drives the real plugin class in a headless
> GL context, and by a host-shaped loader (oxbow) that reads both registrations
> back the way a host does and renders through them. `cltest --steady` requires
> the empty field to stay put bit for bit; `--ode` holds a uniform field to the
> reaction's own solution; `--diffusion` requires a spike to spread with the heat
> kernel's variance, U twice as fast as V; `--pearson` grows every named pattern
> and classifies it from measured statistics; `--fps` requires the same pattern
> at 60, 118 and 144 fps; `--flat` requires the Relief look of a flat field to be
> the palette's colour; `--mix0` requires the Over at Mix 0 to be the clip.
> `cltest --negative` re-runs the checks against deliberately wrong models and
> fails if any of them *passes*; `tools/mutate.sh` changes one character of the
> shipped code at a time and fails if no check notices. A control sweep fails if
> any parameter of either plugin does nothing.

Gray–Scott reaction-diffusion for Resolume Arena/Avenue, as two FFGL plugins
from one core: **SW Coralline**, a source, and **SW Coral Over**, an effect that
grows the pattern on the picture.

![A dense labyrinth of coral-pink ridges on a deep navy ground, lit from the upper left so every ridge has a bright and a shaded side](docs/looks/defaults.png)

<sub>SW Coralline at its defaults: Coral, Relief, the Coral palette, 20 000 steps
in. Rendered by the plugin's offline harness (`cltest`), not captured from
Resolume.</sub>

<!-- downloads:start -->

## Download

**[v0.1.0](https://github.com/stoatworks-labs/coralline/releases/tag/v0.1.0)** — prebuilt for macOS and Windows. Pick your platform:

<details>
<summary><b>macOS</b> — Universal (Apple Silicon + Intel)</summary>

| Build | Download | Size |
| --- | --- | --- |
| Universal (Apple Silicon + Intel) · .dmg disk image | [`coralline-0.1.0-macos-universal.dmg`](https://github.com/stoatworks-labs/coralline/releases/download/v0.1.0/coralline-0.1.0-macos-universal.dmg) | 430 KB |
| Universal (Apple Silicon + Intel) · .zip archive | [`coralline-macos-universal.zip`](https://github.com/stoatworks-labs/coralline/releases/latest/download/coralline-macos-universal.zip) | 376 KB |

</details>

<details>
<summary><b>Windows</b> — x64</summary>

| Build | Download | Size |
| --- | --- | --- |
| x64 · .exe installer | [`coralline-0.1.0-windows-x86_64-setup.exe`](https://github.com/stoatworks-labs/coralline/releases/download/v0.1.0/coralline-0.1.0-windows-x86_64-setup.exe) | 255 KB |
| x64 · .zip archive | [`coralline-windows-x86_64.zip`](https://github.com/stoatworks-labs/coralline/releases/latest/download/coralline-windows-x86_64.zip) | 232 KB |

</details>

All builds, checksums and release notes: [github.com/stoatworks-labs/coralline/releases](https://github.com/stoatworks-labs/coralline/releases).

macOS builds are signed and notarised and open normally. The Windows builds are unsigned, so SmartScreen warns once.

<!-- downloads:end -->

## Video

> **Photosensitivity warning:** at some settings these plugins can sweep light and dark fronts
> past fast enough to flash. Measured frame by frame, nothing in the video goes over three
> flashes a second.

[![Coralline: Gray-Scott reaction-diffusion, for Resolume](docs/video-thumb.png)](https://www.youtube.com/watch?v=FDQ02Qoduuw)

## The one idea

**Two chemicals, U and V, on a grid: U feeds in, V eats U to make more V, V
dies off.** The Gray–Scott equations, in Pearson's (1993) form:

    ∂u/∂t = Du ∇²u − u v² + F (1 − u)
    ∂v/∂t = Dv ∇²v + u v² − (F + k) v

Pearson's constants are Du = 2·10⁻⁵ and Dv = 10⁻⁵ on a square 2.5 units across,
cut into 256 cells, stepped by forward Euler at dt = 1. In cells, that is
Du = 2·10⁻⁵ / (2.5/256)² = **0.2097152** and Dv = **0.1048576** a step: the plugin
uses those numbers exactly, so a cell here is a cell of Pearson's grid. V
diffuses half as fast as U, and that difference is the whole trick: a patch of
V grows, starves its surroundings of U, and settles at a spacing of its own,
about **13 cells**. What happens next is set by the feed rate F and the kill
rate k alone:

- **Pattern** picks one of Pearson's named regimes, an (F, k) point: Mitosis
  (spots that divide until they fill the frame), Coral (a branching labyrinth),
  Fingerprint (stripes), Spots (spots that hold still), Worms, Holes (V
  everywhere but in dots), Chaos and Waves (they never settle). Fine Feed and
  Fine Kill move around the point by up to ±0.01.
- **Map** varies (F, k) across the frame, so the regimes meet: a Horizontal or
  Radial sweep of F, or Pearson's whole plane at once (F up the frame, k
  across). The Over adds **Clip Luma**: the clip's brightness, blurred, picks
  the chemistry in every cell, between Pattern Dark and Pattern Light.
- **Speed is steps a second, never steps a frame.** A host at 60, 118 or 144
  fps runs the same number of steps in the same time and grows the same
  pattern (Arena on this Mac runs at ~120 fps).
- **The field is a height.** Ink draws V through a palette with a soft edge,
  Relief lights it from a lamp (normalised so flat V is the palette's own
  colour), Contour draws its level lines.

![The harness's synthetic portrait, its face grown over with coral and its dark shirt with dividing spots, the clip's colours showing through](docs/looks/over-defaults.png)

<sub>SW Coral Over at its defaults on the harness's synthetic portrait (made in
code: no photograph is involved): Mitosis in the dark, Coral in the light, Tint
on. Rendered by `cltest`.</sub>

## Looks

Rendered by `tools/looks.sh`, which holds these lines. Each is the defaults plus
the `--set` values shown, 20 000 model steps in
(`./build/cltest --size WxH --warm 20000 --set "Name=value" ...`).

| look | size | settings |
| --- | --- | --- |
| [defaults](docs/looks/defaults.png) | 1280x720 | (none: Coral) |
| [pattern-mitosis](docs/looks/pattern-mitosis.png) | 1280x720 | `Pattern=Mitosis` `Palette=Cyanotype` |
| [pattern-coral](docs/looks/pattern-coral.png) | 1280x720 | `Pattern=Coral` |
| [pattern-fingerprint](docs/looks/pattern-fingerprint.png) | 1280x720 | `Pattern=Fingerprint` `Palette=Ink` |
| [pattern-spots](docs/looks/pattern-spots.png) | 1280x720 | `Pattern=Spots` `Palette=Heat` |
| [pattern-worms](docs/looks/pattern-worms.png) | 1280x720 | `Pattern=Worms` `Palette=Verdigris` |
| [pattern-holes](docs/looks/pattern-holes.png) | 1280x720 | `Pattern=Holes` `Palette=Bone` |
| [pattern-chaos](docs/looks/pattern-chaos.png) | 1280x720 | `Pattern=Chaos` `Palette=Heat` |
| [pattern-waves](docs/looks/pattern-waves.png) | 1280x720 | `Pattern=Waves` `Palette=Cyanotype` |
| [look-ink](docs/looks/look-ink.png) | 1280x720 | `Pattern=Fingerprint` `Look=Ink` `Palette=Ink` |
| [look-relief](docs/looks/look-relief.png) | 1280x720 | `Pattern=Fingerprint` `Look=Relief` `Palette=Bone` `Lamp Angle=0.15` `Lamp Height=0.3` |
| [look-contour](docs/looks/look-contour.png) | 1280x720 | `Pattern=Fingerprint` `Look=Contour` `Palette=Cyanotype` `Contours=6` |
| [map-pearson-plane](docs/looks/map-pearson-plane.png) | 1280x720 | `Map=Pearson Plane` `Sim Res=Full` `Look=Ink` `Palette=Heat` `Seed=Noise Field`, 40 000 steps |
| [map-radial](docs/looks/map-radial.png) | 720x1280 | `Pattern=Mitosis` `Map=Radial` `Palette=Verdigris` |

The Over, add `--over`; the input is the harness's synthetic portrait
([landscape](docs/looks/over-input.png), [portrait](docs/looks/over-input-portrait.png)):

| look | size | settings |
| --- | --- | --- |
| [over-defaults](docs/looks/over-defaults.png) | 1280x720 | (none) |
| [over-cover-relief](docs/looks/over-cover-relief.png) | 1280x720 | `Tint=0` `Look=Relief` `Palette=Bone` `Pattern Light=Holes` |
| [over-portrait-contour](docs/looks/over-portrait-contour.png) | 720x1280 | `Look=Contour` `Palette=Cyanotype` `Tint=0` `Pattern Light=Holes` `Pattern Dark=Spots` |

Values are the host's 0..1 slider positions; options and integers take their
names and counts.

## Controls

- **Pattern:** Pattern (*Mitosis, Coral, Fingerprint, Spots, Worms, Holes,
  Chaos, Waves*), Fine Feed and Fine Kill (±0.01 on F and k), Map (*Uniform,
  Horizontal, Radial, Pearson Plane*; the Over adds *Clip Luma*), Map Amount,
  Map Angle (0–360°: the Horizontal sweep's direction, the Plane's rotation).
- **Time:** Speed (0–6000 steps a second, square-law; 1500 at the default),
  Sim Res (*Full, Half, Quarter, Eighth*: a cell is 1, 2, 4 or 8 pixels, so the
  pattern's scale goes with it), Scale (0.5–4×, zooms the display, not the
  model).
- **Seed:** Seed (*Random Dots, Centre, Ring, Grid, Noise Field*; changing it
  seeds afresh), Reset, Seed on Beat (*Off, Beats, Bars*: three fresh blobs of V
  on each, on the host's tempo, or on its own 120 BPM without one), Drip (0–20
  blobs a second, square-law).
- **Look:** Look (*Ink, Relief, Contour*), Palette (*Coral, Bone, Ink,
  Cyanotype, Heat, Verdigris*), Hue (0–360°), Edge (Ink's softness; Contour's
  line weight), Lamp Angle and Lamp Height (5–85°, Relief), Contours (2–24),
  Invert (show U instead of V).
- **Clip** (the Over only): Pattern Dark, Pattern Light, Feed From Clip (the
  clip's motion seeds fresh V), Blur (of the luma, 0–0.05 frame heights), Tint
  (multiply the clip by the pattern instead of covering it), Mix (0 is the clip
  exactly).

A resize, or a Sim Res change, resamples the pattern into the new grid; it does
not start again.

## Status

**v0.1.0, 2026-12-13, and honestly early.** Run in Resolume Arena 7.29.0 on
macOS once (below); on Windows, built by the release workflow (windows-2022, x64)
and run through the fleet's Arena gate (below); never in Avenue. A host-shaped loader
(oxbow) reads both plugins' names, ids and types from the universal bundles and
renders through them. Everything below was built and measured on macOS (Apple
Silicon).

### In Resolume Arena 7.29.0, on macOS (2026-12-13)

The 0.1.0 universal bundles, in Arena 7.29.0 on an Apple M4 Max at about 120 fps
(a 120 Hz display), driven over Arena's REST API and read back with full-resolution
(1920x1080) monitor snapshots:

- **Registration.** `SW Coralline` (GS01, source) and `SW Coral Over` (GS02,
  effect) load and register. All 25 and 31 parameters arrive as declared, with
  every default as `cltest --list` gives it (the Over gains Arena's own Opacity);
  the release has 26 and 32, the About block's User guide button added at
  registration.
  Nothing from either plugin in Arena's log.
- **Speed is steps per second, not per frame.** From the Centre seed (which
  repeats exactly), Arena ran at Speed 0.2 (240 steps/s) for 5.005 s, then was
  frozen. The harness, stepping an exact count from the same seed at 1920x1080,
  matches Arena's picture best at **1 200 steps** (mean difference 0.003 levels,
  one pixel off by more than 8) against 1 201 expected; 1 190 and 1 210 are three
  to four times further off, and 2 400 (what a per-frame clock would have done at
  120 fps) is nowhere near.
- **Speed 0 is frozen**: snapshots are identical, bit for bit, at any setting.
- **Every control acts in Arena's output.** Rendering controls on a frozen
  pattern, against a noise floor of exactly zero: Look, Palette, Hue, Lamp Angle,
  Lamp Height (Relief), Edge (Ink), Contours (Contour), Invert, Scale, Sim Res;
  on the Over also Tint, Mix and Opacity. Model controls, regrown from the
  Centre seed for 4 s against a repeat floor of 0.51 levels: Pattern, Fine Feed
  (both ways), Fine Kill, Map, Map Amount and Map Angle (Horizontal), 1.9–4.5
  levels each. Seed reseeds at once (all four other kinds); Drip 0.5 stamps
  seeds at Speed 0, Drip 0 nothing.
- **Seed on Beat follows Arena's tempo**: 16 seeding events in 8 s at Beats,
  120 BPM; 8 at 60 BPM; 4 at Bars, 120 BPM; 0 Off; gaps 0.5, 1 and 2 s.
- **The Over at Mix 0 is the clip**: all 2 073 600 pixels identical to the bare
  clip (Resolume's `Beat 001.mov`, paused).
- **Clip Luma lands where the clip is.** On a card white only in its top-left
  quadrant (Pattern Dark Mitosis, Pattern Light Holes, Tint off), the pattern
  covers **0.77** of the white quadrant and **0.24** of each black one. Pattern
  Light → Coral moved only the white quadrant (0.58); Pattern Dark → Worms only
  the black (0.39); Blur 0.9 widened the boundary between the two patterns to
  160 px, against 25–68 px across repeats and Blur 0. Feed From Clip 0.3 on the
  playing clip at Speed 0 changes the field (mean 59 levels in 2 s); Feed 0
  leaves it bit-still.
- Not tried in Arena on macOS: Avenue, a live camera, other GPUs, 4K output.

### In Resolume Arena 7.27.1, on Windows (2026-12-13)

The release workflow's x64 DLLs from the v0.1.0 tag, through the fleet's Arena gate
(plugin-bench's arenaprobe, on a Windows VM with software rendering, 320x240 grabs):
15 checks passed, none failed, one skipped. Both plugins load and register as GS01
source and GS02 effect; all 26 and 33 controls arrive with the declared name, order,
type, range and default; both render; 12 of the source's controls and 22 of the Over's
move the picture, most of them measured with Speed 0 so the field holds still (the
rest read inconclusive against a picture that grows on its own, not dead); Arena's log
stays clean and Arena survives the run. Feed From Clip was skipped: the gate's clip is
a still, and Feed reads motion. Nothing on a Windows GPU, and nothing was timed.

What is measured, on this machine. Every check that reads the grid runs at two
rasters, 640x360 and 320x180 (one cell a pixel), and its tolerance is derived:

| | |
| --- | --- |
| steady | (u, v) = (1, 0) at Coral: **0** of 230 400 cells moved in 10 000 steps, bit for bit. The closed-form fixed point at (F, k) = (0.05, 0.06), (0.410557, 0.267929): held to **1.1e-8** over 10 000 steps (bound 6.0e-4, rounding carried by the Euler map's Jacobian) |
| ODE | a uniform field from (0.6, 0.3) at Coral, 2 000 steps: **2.02e-2** from double RK4 against a bound of 2.03e-2 (Euler's own error at dt = 1, 0.045 at worst, plus rounding); **5.4e-7** from the same Euler map in double. Chaos from (0.5, 0.25): 7.7e-3 against 7.8e-3 |
| diffusion | F = k = 0, a one-cell spike, 200 steps: variance **83.8861** per axis for U and **41.9430** for V against 2 D t = 83.8861 and 41.9430 (to 3e-8; bound 2.9e-4); the ratio **2.000000**. Mass 1 to 1e-7 |
| stability | dt·Du·4 = **0.8388608** < 1 at every Sim Res and Speed; every regime from a noise field, 3 000 steps: every value finite and in [0, 1] |
| Pearson | every regime from Random Dots, 25 000 steps, classified as itself at both rasters (table below); the wavelengths agree between the rasters to **7.2%** |
| fps | 10 s at 60, 118 and 144 fps, 600 steps a second: **5999** steps each (the plan's rounding: ±1), the V area identical to the bit |
| flat | Relief of a flat field, 6 palettes × 4 levels × 3 lamps: the palette's colour to **4.5e-8** (2.2e-6 on the software renderer; bound 1/4096), every 8-bit value equal |
| resize | 640x360 → 320x180 mid-run, and Sim Res Full → Half: seeded once, never again; the new field **is** the old one's 2×2 means (difference 0.0000) |
| sync | 10 s: **20** beats seeded at 120 BPM, 23 at 140, 5 bars, 0 Off, 20 on its own clock with no transport; 3 blobs each |
| GL state | viewport, program, framebuffer, vertex array, clear colour, blend, units 0–2 empty and unit 3 untouched, both plugins |
| Over, Mix 0 | the clip **exactly** (0 difference), alpha too, covering and Tint, on the GPU and the software renderer |
| software renderer | Apple's (what a GPU-less runner falls back to): diffusion, flat, GL state and Mix 0 pass there too |
| negative controls | **15** deliberately wrong models, **all 15** detected |
| mutants | **14** one-character changes to the shipped code, **all 14** caught |
| dead controls | **20** source and **26** Over parameters, all live |
| host probe | oxbow reads `SW Coralline` GS01 source and `SW Coral Over` GS02 effect from the universal bundles, and its selftest renders through both |

The regimes, as `cltest --pearson` measures them at 640x360 (V > 0.2 is
"pattern"; *moving* is the mean |Δv| a cell over the last 500 steps; λ the peak
of the radial power spectrum, in cells):

| Pattern | F, k | area | spots | holes | moving | λ | classified |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Mitosis | 0.0367, 0.0649 | 0.209 | 997 | 1 | 1.3e-3 | **14.3** | Mitosis |
| Coral | 0.0545, 0.0620 | 0.526 | 13 | 205 | 3.2e-3 | **13.3** | Coral |
| Fingerprint | 0.0370, 0.0600 | 0.456 | 14 | 69 | 3.2e-3 | **12.8** | Fingerprint |
| Spots | 0.0460, 0.0670 | 0.019 | 93 | 1 | 1.5e-5 | (39.8) | Spots |
| Worms | 0.0580, 0.0650 | 0.316 | 93 | 1 | 7.0e-3 | **16.4** | Worms |
| Holes | 0.0390, 0.0580 | 0.714 | 1 | 1031 | 7.6e-4 | **13.9** | Holes |
| Chaos | 0.0180, 0.0510 | 0.199 | 436 | 5 | 1.0e-1 | (22.1) | Chaos |
| Waves | 0.0120, 0.0470 | 0.112 | 159 | 3 | 8.8e-2 | (57.7) | Waves |

λ is held in 11–18 cells where a regime has a Turing wavelength; Spots (the seeds'
spacing), Chaos and Waves (moving fronts) are recorded, not held. Spots keeps
exactly the 93 spots it was seeded with; Mitosis divides them to 997.

Render cost (`cltest --bench`, ms a frame on Apple Silicon at 60 fps, glFinish
both sides):

| | 720p | 1080p | 4K |
| --- | --- | --- | --- |
| SW Coralline, defaults (Half, 1500 steps/s: 25 a frame) | 0.52 | 0.47 | 1.64 |
| SW Coralline, Full, 6000 steps/s (100 a frame) | 2.66 | 5.42 | 27.95 |
| SW Coralline, Quarter, Ink | 0.51 | 0.47 | 0.69 |
| SW Coral Over, defaults | 0.55 | 1.08 | 6.37 |

At 4K, Full resolution and full Speed is 8.3 million cells a step, 100 steps a
frame: over a 60 fps frame's budget. Half (the default) is a quarter of the
cells; Quarter is what 4K wants.

What is **not** verified, and is the honest limit of this release:

- **Not in Avenue**, not in front of a live camera, not through a whole show;
  on Windows only in the fleet's software-rendered gate.
- **The Over's Clip Luma map and Feed From Clip** are swept (they change the
  picture) and looked at, but no check holds their numbers.
- **The Blur** is not measured against a Gaussian; **Scale** and **Hue** are
  swept, not measured.
- **Speed is capped at 128 steps a frame**: above it (6000 steps/s below 47 fps)
  the rest is dropped, not banked, so a slow host runs slower rather than
  stalling to catch up.

Not in 0.1.0, and why:

- **U-Skate**, Munafo's gliders (F = 0.062, k = 0.0609). A search over F 0.060–0.064,
  k 0.0600–0.0615, from V blobs, crescents and U holes at one and two cells a
  grid step, found holes that stand still and blobs that die or flood, never a
  glider. Rather than ship a Pattern that does not do what its name says, it is
  left out.
- **Specular** on Relief (the spec's "optional").
- Other reaction-diffusion models (FitzHugh–Nagumo, Brusselator), 3-D,
  anisotropic diffusion, audio drive, a browser demo.

The [user guide](docs/USER-GUIDE.md) ([on the site](https://stoatworks-labs.com/software/coralline/guide/))
covers every control, the Over, recipes, flashing, and what to do when it looks wrong.

## Build

C++17 + GLSL 4.10, CMake, FFGL 2.1 (SDK vendored as a submodule). macOS builds
are universal (arm64 + x86_64); Windows needs GLEW via vcpkg.

    git clone --recursive https://github.com/stoatworks-labs/coralline
    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build
    cmake --install build          # both bundles into Resolume's Extra Effects

## Building and testing

    ./build/cltest --out /tmp/frame.png             the source, at its defaults
    ./build/cltest --warm 20000 --out /tmp/a.png    ... with the pattern grown
    ./build/cltest --over --out /tmp/over.png       the Over, on the harness's portrait
    ./build/cltest --list [--over]                  every control, kind and default
    ./build/cltest --offline                        names, mappings, constants, the step plan (no GL)
    ./build/cltest --steady                         the uniform fixed points hold
    ./build/cltest --ode                            a uniform field follows the reaction
    ./build/cltest --diffusion                      a spike spreads as 2 D t, U twice V
    ./build/cltest --stability                      under the explicit bound, in [0, 1]
    ./build/cltest --pearson                        every regime grows its own pattern
    ./build/cltest --fps                            the same steps at 60, 118 and 144 fps
    ./build/cltest --flat                           Relief of a flat field is the palette
    ./build/cltest --resize                         a resize resamples, never reseeds
    ./build/cltest --sync                           Seed on Beat counts the host's beats
    ./build/cltest --state                          the host's GL state comes back as it went in
    ./build/cltest --mix0                           the Over at Mix 0 is the clip
    ./build/cltest --negative                       the checks, against wrong models
    ./build/cltest --bench                          ms a frame, 720p to 4K
    python3 tools/sweep.py                          no control of either plugin is dead
    tools/mutate.sh                                 one-character mutants, each must be caught
    tools/verify.sh                                 all of it, from a fresh universal build

<!-- attributions:start -->
This project is built on other people's work — see [ATTRIBUTIONS.md](ATTRIBUTIONS.md).
<!-- attributions:end -->

## Licence

MIT.

The model is Gray and Scott's, in Pearson's units and on his map of (F, k); the
named points are read off it and Munafo's catalogue and checked here. Nothing is
copied from anyone's source.
