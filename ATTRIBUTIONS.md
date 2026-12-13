# Attributions

Coralline is built on other people's work. This file lists what that work is, who did
it, and what it is doing here.

It is generated — the master lists live in the `stoatworks-backend` repo and are
pushed out by `scripts/sync-attributions.py`. Edit it there, not here.

## Code we derived from other people's work

Someone else solved this first, and this project would not exist in its current form without their work.

### The plugins' shape, the harness and the tooling — Stoatworks fanfold, honeydew, tinsel and isohypse

<https://github.com/stoatworks-labs/fanfold>  
Licence: MIT  
Copyright: Stoatworks Labs

Two registrations on one core and the host-clock unit vote are isohypse's; the ping-pong state and fixed-step accumulator are honeydew's; the pass buffers, GL state guard, log, About block, the harness's rig, PNG writer, --list/--set and --pipe/--film/--script, tools/verify.sh, tools/mutate.sh, tools/glslc.sh, tools/sweep.py, the CI and release workflows and scripts/release-lib.sh come by way of fanfold (tinsel's and crumple's before it). All adapted.

## Third-party code this project uses

Libraries, SDKs and frameworks the project is built on or bundles.

### Resolume FFGL SDK

<https://github.com/resolume/ffgl>  
Licence: BSD-3-Clause  
Copyright: FreeFrame

Vendored as a git submodule at external/ffgl (third_party/ffgl in oxbow).

The plugin ABI itself. An FFGL effect or source is defined by this SDK's headers — there is no other way to be loadable by Resolume Arena and Avenue.

### GLEW — the OpenGL Extension Wrangler Library

<https://github.com/nigels-com/glew>  
Licence: BSD-3-Clause (with Mesa 3-D and Khronos components)  
Copyright: Milan Ikits, Marcelo E. Magallon and Lev Povalahev

Arrives inside the FFGL submodule at external/ffgl/deps/glew-2.1.0. Not fetched separately.

Resolves OpenGL entry points on Windows, where the system headers stop at OpenGL 1.1.

### libpng

<http://www.libpng.org/pub/png/libpng.html>  
Licence: PNG Reference Library License (libpng)  
Copyright: the PNG Reference Library authors

Arrives inside the FFGL submodule, under the SDK's CustomThumbnail sample.

Part of the upstream SDK tree rather than something these plugins call directly — listed because it is present in the checkout.

## Inspirations

What this set out to be. No code, assets or binaries from any of these were used or examined — the debt is to the idea.

### Robert Munafo's catalogue of the Gray–Scott (F, k) plane

<https://mrob.com/pub/comp/xmorphia/>

The named points were read off Pearson's map and Munafo's catalogue of it, then checked at this grid's constants by cltest --pearson; two were moved. No source was consulted.

## Standards and published specifications

What the implementation is measured against.

- **The Gray–Scott model, in Pearson's units** — P. Gray and S. K. Scott (1983–84), in the form and units of J. E. Pearson, "Complex Patterns in a Simple System", Science 261 (1993): Du = 2e-5, Dv = 1e-5 on a 2.5-unit square of 256 cells, forward Euler at dt = 1. cltest --steady, --ode and --diffusion hold the model to its fixed points, a double RK4 reference and the heat kernel's variance 2 D t.
- **The five-point Laplacian and its explicit stability bound** — On a periodic grid; cltest --stability asserts dt·Du·4 < 1 at every setting.
- **Lambert's cosine law** — Relief's shading of the V field, normalised so a flat field is the palette's colour (cltest --flat).
- **Rec. ITU-R BT.709 luma and a separable Gaussian blur** — The Over's Clip Luma map, the clip's brightness choosing (F, k) in every cell.
- **PCG hashing (M. E. O'Neill, 2014)** — The seeds' positions, a hashed counter rather than rand().

## Getting this wrong

If your work is here and the description is inaccurate, the licence is wrong, or you would rather not be listed — open an issue and it will be fixed.
