# Coralline user guide

Coralline is **Gray–Scott reaction-diffusion for [Resolume](https://resolume.com) Arena and
Avenue**, as two FFGL plugins in one download: **SW Coralline**, a source that grows
reaction-diffusion patterns live on the GPU, and **SW Coral Over**, an effect that grows them
on your clip, with the clip's brightness choosing which pattern grows where.

Nothing in it is a stored picture or a texture. It is two chemicals, U and V, on a grid: U is
fed in, V eats U to make more V, and V dies off. V spreads half as fast as U, so a patch of V
grows, starves its surroundings of U and settles at a spacing of its own, about 13 cells. What
it settles into, spots that divide, branching coral, fingerprints, worms or churning chaos, is
set by just two numbers, the feed rate F and the kill rate k. The plugin uses Pearson's 1993
constants exactly, so a cell here is a cell of his grid and his map of (F, k) is its map.

![A dense labyrinth of coral-pink ridges on a deep navy ground, lit from the upper left so every ridge has a bright and a shaded side](looks/defaults.png)

*SW Coralline at its defaults, Coral in Relief with the Coral palette, 20 000 steps in, from
the offline harness, not captured from Resolume.*

> **Before you rely on this:** it's at **v0.1.0**, the first release, and early days. Both
> plugins have been loaded into **Resolume Arena 7.29.0 on a Mac** and driven there over
> Arena's REST API: both register with the right name, id and type, every control is as
> declared with its default, every control changes Arena's own output, the model runs at the
> same steps a second at Arena's ~120 fps as the harness at 60, Seed on Beat follows Arena's
> tempo, the Over at Mix 0 is the clip exactly, and Clip Luma grows the light pattern where the
> clip is light. On Windows, in Arena 7.27.1 on software rendering (the fleet's Arena gate,
> on the release workflow's build of the tagged code), both plugins load and register, every
> control is as declared, both render, the controls move the picture, and Arena's log stays
> clean. Everything else is measured offline on an Apple Silicon Mac,
> by a harness that drives the plugins' own classes in a headless GL context: an empty field
> stays put bit for bit, a uniform field follows the reaction's own solution, a spike of either
> chemical spreads with the heat kernel's variance, U exactly twice as fast as V, every named
> Pattern grows the pattern it's named for at two rasters, and 60, 118 and 144 fps hosts run
> the same number of steps. Fifteen models that are wrong on purpose and fourteen
> one-character changes to the shipped code are all caught, and every control of both plugins
> changes the picture. It hasn't been in front of a live camera, in Avenue, or through a whole
> show. Try it on a spare layer before you put it in a show.
>
> This codebase was created with AI assistance, directed and reviewed by a human author.

---

## Installing

Every download carries both plugins: **SW Coralline**, a source (`Coralline.bundle` on macOS,
`Coralline.dll` on Windows), and **SW Coral Over**, an effect (`Coralline Over.bundle`,
`Coralline Over.dll`). Drop them into Resolume's effects folder and restart Resolume:

```
macOS    ~/Documents/Resolume Arena/Extra Effects/
Windows  %USERPROFILE%\Documents\Resolume Arena\Extra Effects\
```

Avenue uses the same layout under its own folder name. SW Coralline appears among the sources
and SW Coral Over in the effects browser.

The macOS download is a universal build (Apple silicon and Intel), as a `.dmg` or a `.zip`.
It's **Developer ID-signed and notarised**, so the bundles just load. The Windows download is
an x64 installer or a `.zip`. The installer offers Arena's folder above; change it on the
folder page if you use Avenue. It isn't code-signed, so it trips SmartScreen once: **More
info** → **Run anyway**. Or skip the installer and copy the two `.dll` files out of the `.zip`
into the folder by hand.

---

## Start here

1. Put **SW Coralline** in a clip slot and play it. It starts from scattered dots of V and
   grows Coral, a branching labyrinth, lit as Relief. It fills the frame over the first ten to
   twenty seconds at the default Speed.
2. Try **Pattern**. Each is a different point on Pearson's map, and the pattern already on
   screen morphs into the new one rather than starting again. **Reset** starts again.
3. Try **Look**: Ink draws V through the palette, Relief lights it from a lamp, Contour draws
   its level lines. Then **Palette** and **Hue**.
4. Try **Map: Pearson Plane** with **Seed: Noise Field** and a Reset. F runs up the frame and k
   across it, so every regime grows side by side.
5. For your own footage, put **SW Coral Over** on a clip. The clip's brightness picks the
   chemistry, **Pattern Dark** in the shadows and **Pattern Light** in the highlights, and with
   **Tint** on the pattern multiplies the clip rather than covering it. A clip with strong
   light and dark, like Resolume's own `NoHopeJustFear_44`, shows it best.

The source's defaults: Pattern Coral, Fine Feed and Fine Kill 0, Map Uniform, Speed 1500
steps a second, Sim Res Half, Scale 1×, Seed Random Dots, Seed on Beat Off, Drip 0, Look
Relief, Palette Coral, Hue 0°, Edge 0.3, Lamp Angle 135°, Lamp Height 40°, Contours 8, Invert
off. SW Coral Over starts from Map Clip Luma, Look Ink, Pattern Dark Mitosis, Pattern Light
Coral, Feed From Clip 0.3, Blur 0.01 frame heights, Tint on and Mix 1.

---

## The Pattern group

- **Pattern**: one of Pearson's named regimes, each an (F, k) point.
  - *Mitosis*: spots that divide until they fill the frame.
  - *Coral*: a branching labyrinth.
  - *Fingerprint*: stripes.
  - *Spots*: spots that hold still; it keeps the seeds it was given.
  - *Worms*: short, separate worms. It needs fat seeds: tiny dots die.
  - *Holes*: V everywhere but in dots.
  - *Chaos* and *Waves*: they never settle. Chaos churns; Waves sends fronts across the frame.
- **Fine Feed** and **Fine Kill**: move round the chosen point by up to ±0.01 on F and k. Small
  moves matter: a few thousandths is the difference between two regimes.
- **Map**: varies (F, k) across the frame, so regimes meet.
  - *Uniform*: one point everywhere.
  - *Horizontal*: F swept across the frame, in the direction **Map Angle** sets.
  - *Radial*: F swept from the centre out.
  - *Pearson Plane*: his whole map at once, F up the frame and k across, turned by Map Angle.
  - *Clip Luma* (the Over only): the clip's brightness, between Pattern Dark and Pattern Light.
- **Map Amount**: how far the map moves (F, k), 0 to 1. At 0 every map is Uniform.
- **Map Angle**: 0–360°, the Horizontal sweep's direction and the Plane's rotation.

## The Time group

- **Speed**: model steps a second, 0 to 6000. The slider is squared, so the middle is 1500 and
  the fine speeds sit near the bottom. **It's steps a second, never steps a frame**: a host at
  60, 120 or 144 fps grows the same pattern in the same time. At 0 the pattern is frozen.
- **Sim Res**: Full, Half, Quarter or Eighth. A cell is 1, 2, 4 or 8 pixels, so the pattern's
  scale goes with it: Eighth is big, soft blobs; Full is fine detail and costs the most.
- **Scale**: zooms the display, 0.5 to 4×, not the model.

A resize, or a Sim Res change, resamples the pattern into the new grid; it doesn't start again.

## The Seed group

- **Seed**: where V starts: *Random Dots*, *Centre*, *Ring*, *Grid* or a *Noise Field*.
  Changing it seeds afresh.
- **Reset**: seeds again with the current Seed. Random Dots and Grid land in new places each
  time; Centre is the same every time.
- **Seed on Beat**: *Off*, *Beats* or *Bars*. Three fresh blobs of V on each beat or bar of
  Resolume's tempo, or of its own 120 BPM if no tempo arrives.
- **Drip**: fresh blobs at random, 0 to 20 a second (squared slider). It works at Speed 0 too,
  stamping seeds on a frozen pattern.

## The Look group

- **Look**: *Ink* draws V through the palette with a soft edge; *Relief* treats V as a height
  and lights it from a lamp, normalised so a flat field is the palette's own colour;
  *Contour* draws its level lines.
- **Palette**: *Coral*, *Bone*, *Ink*, *Cyanotype*, *Heat* or *Verdigris*. **Hue** turns it
  round the colour wheel, 0–360°.
- **Edge**: Ink's softness, and Contour's line weight.
- **Lamp Angle** (0–360°) and **Lamp Height** (5–85°): where Relief's lamp is.
- **Contours**: how many levels Contour draws, 2 to 24.
- **Invert**: shows U instead of V, so the ground and the pattern swap.

### Flashing

Broadcast and web guidance for photosensitive epilepsy draws the line at three flashes a
second over a large part of the picture. At the defaults Coralline is well under it, and so
are the settled patterns, Mitosis, Coral, Fingerprint, Spots, Worms and Holes, at any Speed.
**Chaos and Waves are another matter**: they never settle, and drawn as **Ink** or
**Contour** their fronts sweep light and dark past a point four times a second or more over a
third of the frame, up to about ten at full Speed. In Relief they stay under the line. Seed on
Beat with Waves at Eighth and full Speed sits right at it. On the Over, the defaults stayed
under the line on Resolume's demo clips (where a clip flashed, the clip did on its own), but
Chaos and Waves at full Speed with Tint off crossed it on every clip, and Feed From Clip at 1
with Tint off reached it on the busiest. If your audience might include people with
photosensitive epilepsy, keep Chaos and Waves in Relief or at a low Speed, and keep Tint on.

## SW Coral Over: your clip chooses the chemistry

The Over takes your clip's brightness, blurs it, and with **Map: Clip Luma** uses it to choose
(F, k) in every cell, between **Pattern Dark** and **Pattern Light**. So the pattern that grows
on a face is not the one that grows on a dark shirt or a black sky. Everything above works the
same; the **Clip** group adds:

- **Pattern Dark** and **Pattern Light**: the regimes at black and at white. In between, the
  chemistry is a mix of the two.
- **Feed From Clip**: the clip's motion seeds fresh V, 0 to 1. A still clip seeds nothing; a
  moving one keeps the pattern growing where things move.
- **Blur**: how much the brightness is blurred first, 0 to 0.05 frame heights. More gives a
  softer boundary between the two patterns.
- **Tint**: on, the pattern multiplies the clip, so the clip's colours show through it; off,
  the pattern covers the clip.
- **Mix**: 0 is your clip exactly; 1 is all pattern.

The other maps work on the Over too, if you want the pattern to ignore the picture and only
take its colour from it.

---

## Recipes

These are the looks the README shows, each the defaults plus the settings named, about 20 000
steps in (around 13 seconds at the default Speed).

- **Dividing cells**: Pattern Mitosis, Palette Cyanotype.
- **Fingerprint in ink**: Pattern Fingerprint, Look Ink, Palette Ink.
- **Heat spots**: Pattern Spots, Palette Heat.
- **Verdigris worms**: Pattern Worms, Palette Verdigris.
- **Bone holes**: Pattern Holes, Palette Bone.
- **Relief in bone**: Pattern Fingerprint, Palette Bone, a low lamp (Lamp Height near the
  bottom).
- **Contour map**: Pattern Fingerprint, Look Contour, Palette Cyanotype, Contours 6.
- **The whole map**: Map Pearson Plane, Sim Res Full, Look Ink, Palette Heat, Seed Noise Field,
  and let it run.
- **Radial mitosis**: Pattern Mitosis, Map Radial, Palette Verdigris.
- **Covered in relief** (the Over): Tint off, Look Relief, Palette Bone, Pattern Light Holes.
- **Portrait contours** (the Over): Look Contour, Palette Cyanotype, Tint off, Pattern Light
  Holes, Pattern Dark Spots.

---

## How it works

The Gray–Scott equations, in Pearson's form:

    ∂u/∂t = Du ∇²u − u v² + F (1 − u)
    ∂v/∂t = Dv ∇²v + u v² − (F + k) v

Pearson's constants are Du = 2·10⁻⁵ and Dv = 10⁻⁵ on a square 2.5 units across cut into 256
cells, stepped by forward Euler at dt = 1. In cells that's Du = 0.2097152 and Dv = 0.1048576 a
step, which is what the plugin uses, so dt·Du·4 = 0.84 and the explicit step is stable at
every setting. The grid is periodic and lives on the GPU in two floating-point buffers that
take turns; each step reads five cells and writes one.

Time is counted on the CPU in double precision: Speed says how many steps are owed, the whole
ones are taken each frame, up to 128, and anything over that is dropped rather than banked, so
a slow host runs slower instead of stalling to catch up. Seeds come from a hashed counter, not
a random number generator.

Relief treats V as a height and shades it by Lambert's law, scaled so a flat field is exactly
the palette's colour. For the Over, the clip's Rec. 709 luma is box-averaged down to the grid,
blurred with a separable Gaussian, and used as the mix between Pattern Dark's and Pattern
Light's (F, k).

---

## Performance

Measured by the offline harness on a Mac (Apple silicon), GPU time per frame:

| | 720p | 1080p | 4K |
| --- | --- | --- | --- |
| SW Coralline, the defaults (Half, 1500 steps a second) | 0.52 ms | 0.47 ms | 1.64 ms |
| SW Coralline, Full, 6000 steps a second | 2.66 ms | 5.42 ms | 27.95 ms |
| SW Coralline, Quarter, Ink | 0.51 ms | 0.47 ms | 0.69 ms |
| SW Coral Over, the defaults | 0.55 ms | 1.08 ms | 6.37 ms |

At 4K, Full resolution at full Speed is 8.3 million cells a step, 100 steps a frame: over a
60 fps frame's budget. Half, the default, is a quarter of the cells; at 4K use Quarter.
Nothing was timed inside Resolume, and nothing was timed on Windows.

---

## If it looks wrong

**Nothing grows; the frame stays the palette's ground.** Speed is 0, or every seed died: some
patterns kill small seeds (Worms needs fat ones). Reset, try another Seed, or raise Drip.

**The frame fills with one flat colour.** The chemistry flooded: Fine Feed and Fine Kill have
moved the point off the patterned part of the map. Set them back to the middle.

**The pattern is too fine, or too coarse.** That's Sim Res: a lower one makes bigger cells.
Scale zooms the display without changing the model.

**It never settles.** Chaos and Waves don't, by design. Everything else settles slowly; Worms
are still growing long after the rest have filled the frame.

**The Over's two patterns barely differ.** The clip has little contrast, or Pattern Dark and
Pattern Light are close on the map. Pick two far apart (Mitosis and Holes), or lower Blur.

**The Over doesn't follow the picture.** Map isn't Clip Luma.

**It runs slowly at 4K.** Sim Res Full at a high Speed is heavy. Use Half or Quarter.

**The plugin draws nothing.** That's what a shader that won't compile looks like. The log has
the error:

```
macOS    ~/Library/Logs/coralline/coralline.YYYY-MM-DD.log
Windows  %LOCALAPPDATA%\coralline\logs\coralline.YYYY-MM-DD.log
```

---

## Known limits

- **Gray–Scott only**, at Pearson's constants: no other reaction-diffusion model, no 3-D, no
  anisotropic diffusion. **U-Skate**, Munafo's gliders, isn't among the Patterns: no glider
  could be found at this grid's constants, so it's left out rather than shipped under a name it
  doesn't live up to.
- **Speed is capped at 128 steps a frame**: above that (6000 steps a second below about 47 fps)
  the rest is dropped, so a slow host runs slower.
- **Random Dots and Grid land differently each Reset**, and a long run diverges with frame
  timing, so two runs of the same settings agree in pattern, not pixel for pixel. Centre is
  the one seed that repeats.
- **The Over's Clip Luma map and Feed From Clip** are placed right and seen to act, but their
  curves aren't measured; **Blur** isn't measured against a Gaussian.
- **Never in front of a live camera**, never in Avenue, never through a whole show.
- **No audio input**, no presets, no specular on Relief, no OpenFX version and no browser demo.
- **The inspector shows slider positions** for some controls; this guide gives the ranges.

---

## About

The last group, **About**, has the plugin's name, version, licence and maker, and buttons that
open the project page, this user guide, the source on GitHub and the support page in your
browser.

## Links

- Project page: [stoatworks-labs.com/software/coralline](https://stoatworks-labs.com/software/coralline/)
- Source: [github.com/stoatworks-labs/coralline](https://github.com/stoatworks-labs/coralline)
- User guide: [stoatworks-labs.com/software/coralline/guide](https://stoatworks-labs.com/software/coralline/guide/)

## Reporting something

If something's wrong, shout at
[github.com/stoatworks-labs/coralline/issues](https://github.com/stoatworks-labs/coralline/issues).
A screenshot, which plugin, the Pattern, Map, Look and Palette, and the log are usually enough.
