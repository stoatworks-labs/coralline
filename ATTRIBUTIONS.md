# Attributions

coralline is built on other people's work. This file lists what that work is,
who did it, and what it is doing here.

> **Provisional.** Across the fleet this file is generated from master lists in
> `stoatworks-backend` by `scripts/sync-attributions.py`. coralline is not yet
> registered there, so this copy is hand-written. Registering it and re-running
> the sync is the fix.

## Third-party code this project uses

### Resolume FFGL SDK

<https://github.com/resolume/ffgl>
Licence: BSD-3-Clause
Copyright: FreeFrame

Vendored as a git submodule at `external/ffgl`, pinned to `b1afaf9`.

The plugin ABI itself. An FFGL plugin is defined by this SDK's headers -- there
is no other way to be loadable by Resolume Arena and Avenue.

### GLEW -- the OpenGL Extension Wrangler Library

<https://github.com/nigels-com/glew>
Licence: BSD-3-Clause (with Mesa 3-D and Khronos components)
Copyright: Milan Ikits, Marcelo E. Magallon and Lev Povalahev

Windows only, from vcpkg, statically linked. macOS uses the system OpenGL
framework instead.

### zlib

<https://zlib.net>
Licence: zlib
Copyright: Jean-loup Gailly and Mark Adler

Ships with macOS. The offline harness links it to deflate its PNG output.
Nothing in the shipped plugins uses it.

## Work from elsewhere in the fleet

### fanfold, honeydew, tinsel, isohypse

<https://github.com/stoatworks-labs>
Licence: MIT
Copyright: Stoatworks Labs

`PassBuffer`, `GLState.h`, `Diag`, the About block, the harness plumbing
(PNG writer, rig, `--list`/`--set`, `--pipe`/`--film`/`--script`),
`tools/sweep.py`, `tools/verify.sh`, `tools/mutate.sh`, `tools/glslc.sh`, the
workflows and `scripts/release-lib.sh`, by way of fanfold; the ping-pong state
and fixed-step accumulator shape from honeydew; the host-clock unit vote and
the two-registration shape from isohypse.

## Method

Described in papers and on public pages, not copied from anyone's source:

- The Gray-Scott model (P. Gray and S. K. Scott, 1983-84), in the form and
  units of J. E. Pearson, "Complex Patterns in a Simple System", *Science*
  261 (1993) 189-192: Du = 2e-5, Dv = 1e-5 on a 2.5 x 2.5 domain of 256
  cells, forward Euler at dt = 1, and his map of the (F, k) plane. The named
  points are read off that map and Robert Munafo's catalogue of it
  (<https://mrob.com/pub/comp/xmorphia/>), then checked at this grid's
  constants by `cltest --pearson`; two were moved (README, AGENTS.md).
- The five-point Laplacian on a periodic grid and its explicit stability
  bound; the heat kernel's variance 2 D t; classical fourth-order Runge-Kutta
  as the ODE reference.
- Lambert shading of a heightfield; Rec. 709 luma; separable Gaussian blur;
  PCG hashing (M. E. O'Neill, 2014) for the seeds; Rodrigues' rotation about
  the grey axis for Hue.

## Getting this wrong

If your work is here and the description is inaccurate, the licence is wrong, or
you would rather not be listed -- open an issue and it will be fixed.
