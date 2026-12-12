#pragma once

#include <initializer_list>
#include <string>

/**
    The passes, as GLSL source.

    The state is one RG32F texture pair, ping-ponged: r is U, g is V, one
    texel a cell, periodic (every neighbour index wraps; the render reads it
    with GL_REPEAT, so a zoomed-out display tiles without a seam).

        seed      the whole state, from the Seed choice (Reset, first frame)
        stamp     fresh V blobs (Seed on Beat, Drip) and, in the Over, the
                  clip's motion feeding V; once a frame, not once a step
        step      one forward-Euler step of Gray-Scott, five-point Laplacian,
                  (F, k) per cell from the Map; run Speed x dt times a frame
        resample  the state into a new grid (resize, Sim Res), by uv
        render    V (or U) as Ink, Relief or Contour, into the host's frame

    The Over adds the clip's luma at the grid's size (box mean, then a
    separable Gaussian) and compiles step, stamp and render with
    `CORALLINE_OVER` defined.

    Every literal is under 15,000 bytes (MSVC C2026).
*/
namespace coralline::shaders
{
extern const char* const kVersion;
extern const char* const kOverDefine;
extern const char* const kQuadVertex;
extern const char* const kHash;
extern const char* const kSeedFragment;
extern const char* const kStepFragment;
extern const char* const kStampFragment;
extern const char* const kResampleFragment;
extern const char* const kRenderFragment;
extern const char* const kLumaFragment;
extern const char* const kBlurFragment;

/// kVersion, the Over's define when asked, then the pieces.
std::string Assemble( bool over, std::initializer_list< const char* > pieces );

} // namespace coralline::shaders
