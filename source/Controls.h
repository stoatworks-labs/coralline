#pragma once

#include "StoatworksAboutLinks.h"

#include <string>
#include <vector>

/**
    The host's parameters, and what they mean in the model's units.

    Every ranged parameter the host sees is 0..1, because `SetParamInfo` clamps
    an `FF_TYPE_STANDARD` default into 0..1 before `SetParamRange` could widen
    it. The conversions live in Controls.cpp, one function per control, and
    both plugins use the same ones. Option parameters hold the element's index
    (an option's range reads back 0..1 whatever its count, so nothing here
    trusts the range); Contours is a real integer (`FF_TYPE_INTEGER`).

    Units. F and k are Pearson's dimensionless feed and kill. A CELL is one
    cell of the simulation grid (the frame divided by Sim Res). Time is the
    model's own, one Euler step being one unit; Speed is steps a second of
    WALL time, never steps a frame.
*/
namespace coralline
{
/**
    Every control either plugin has, by what it is -- NOT by the index a host
    sees. Each plugin declares its own subset, densely, in the order of
    `HostOrder()`, with the About block LAST in both.

    Resolume stores a saved parameter by NAME, so the order here may change; a
    NAME may not. Option ELEMENTS are stored by index and are append-only.
*/
enum ParamId : unsigned int
{
	// -- Pattern -------------------------------------------------------------
	PT_PATTERN = 0,
	PT_FINE_FEED,
	PT_FINE_KILL,
	PT_MAP,
	PT_MAP_AMOUNT,
	PT_MAP_ANGLE,

	// -- Time ----------------------------------------------------------------
	PT_SPEED,
	PT_SIM_RES,
	PT_SCALE,

	// -- Seed ----------------------------------------------------------------
	PT_SEED,
	PT_RESET,
	PT_SEED_ON_BEAT,
	PT_DRIP,

	// -- Look ----------------------------------------------------------------
	PT_LOOK,
	PT_PALETTE,
	PT_HUE,
	PT_EDGE,
	PT_LAMP_ANGLE,
	PT_LAMP_HEIGHT,
	PT_CONTOURS,
	PT_INVERT,

	// -- Clip (Over only) ----------------------------------------------------
	PT_PATTERN_DARK,
	PT_PATTERN_LIGHT,
	PT_FEED_FROM_CLIP,
	PT_BLUR,
	PT_TINT,
	PT_MIX,

	// -- The Stoatworks About block: a text line, then one button per link.
	PT_ABOUT_TEXT,
	PT_COUNT = PT_ABOUT_TEXT + 1 + stoatworks::about::kButtonCount
};

/// The ids a plugin declares, in the order the host sees them.
const std::vector< unsigned int >& HostOrder( bool effect );
const char* GroupOf( unsigned int id );
const char* NameOf( unsigned int id );

//---------------------------------------------------------------------------
// The options. Append-only: a composition stores the element's index.
//---------------------------------------------------------------------------

/// Pearson's named regimes, each a point (F, k).
enum class Pattern
{
	Mitosis = 0,///< spots that grow and divide until they fill the frame
	Coral,      ///< a labyrinth that grows outwards from a seed in branches
	Fingerprint,///< stripes: a labyrinth with a single wavelength
	Spots,      ///< stationary spots: one per seed, they neither divide nor die
	Worms,      ///< isolated stripes that lengthen and wander
	Holes,      ///< the negative of spots: V everywhere, round holes in it
	Chaos,      ///< never settles
	Waves,      ///< fronts and spirals that keep travelling
	Count       ///< (no U-Skate in 0.1.0: see AGENTS.md)
};
const char* PatternName( int index );
/// The regime's (F, k), as this plugin's grid constants need them (AGENTS.md
/// says which were moved from the published points and why).
void PatternPoint( int index, double& F, double& k );

enum class Map
{
	Uniform = 0,///< (F, k) the same everywhere
	Horizontal, ///< F swept across the frame along Map Angle: regimes side by side
	Radial,     ///< F swept from the centre out
	Plane,      ///< F up the frame, k across it: Pearson's whole map at once
	ClipLuma,   ///< the Over only: the clip's luma between Pattern Dark and Light
	Count
};
int MapCount( bool effect );
const char* MapName( int index );

enum class Seed
{
	RandomDots = 0,///< Pearson patches scattered on a jittered lattice
	Centre,        ///< Pearson's own: one 20 x 20 cell square in the middle
	Ring,          ///< an annulus
	Grid,          ///< a regular lattice of dots
	NoiseField,    ///< thresholded value noise over the whole frame
	Count
};
const char* SeedName( int index );

enum class Beat
{
	Off = 0,
	Beats,///< fresh V on every beat of the host's tempo
	Bars, ///< ... on every bar
	Count
};
const char* BeatName( int index );

enum class Look
{
	Ink = 0,///< a three-stop palette on V, with a soft threshold (Edge)
	Relief, ///< V as height, lit by a lamp, normalised to the flat field
	Contour,///< iso-lines of V, a topographic plot
	Count
};
const char* LookName( int index );

enum class Palette
{
	Coral = 0,
	Bone,
	Ink,
	Cyanotype,
	Heat,
	Verdigris,
	Count
};
const char* PaletteName( int index );
struct Rgb
{
	float r, g, b;
};
/// A palette's three stops in sRGB values: the background (no V), the middle
/// and the ink (the most V). t in 0..1 runs bg -> mid -> ink piecewise linearly.
struct PaletteStops
{
	Rgb bg, mid, ink;
};
PaletteStops Stops( int palette );

enum class SimRes
{
	Full = 0,
	Half,
	Quarter,
	Eighth,
	Count
};
const char* SimResName( int index );
int SimResDivisor( int index );

int OptionIndex( float value, int count );

//---------------------------------------------------------------------------
// The mappings. Each Param... is the inverse of its ...FromParam, for the
// defaults and the harness.
//---------------------------------------------------------------------------

/// Fine Feed, Fine Kill: -0.01 to +0.01 added to the regime's F and k.
double FineFromParam( float v );
float ParamFromFine( double offset );
/// Map Amount: 0 to 1.
double MapAmountFromParam( float v );
/// Map Angle: 0 to 360 degrees.
double MapAngleFromParam( float v );
float ParamFromMapAngle( double degrees );
/// The spans the maps sweep at Amount 1.
constexpr double kSweepSpanF = 0.05;///< Horizontal and Radial: F +-0.025
constexpr double kPlaneFLow = 0.010, kPlaneFHigh = 0.080;
constexpr double kPlaneKLow = 0.045, kPlaneKHigh = 0.070;
/// Where any map's (F, k) is clamped: the plane Pearson charted, a little wider.
constexpr double kMinF = 0.002, kMaxF = 0.11, kMinK = 0.030, kMaxK = 0.075;

/// Speed: 0 to 6000 steps a second of wall time, squared so the slow end has
/// room. 0 freezes the pattern.
constexpr double kMaxStepsPerSecond = 6000.0;
double SpeedFromParam( float v );
float ParamFromSpeed( double stepsPerSecond );
/// The most steps one frame takes; beyond it the frame's steps are dropped.
constexpr int kMaxStepsPerFrame = 128;

/// Scale: 0.5 to 4, geometrically: the display's zoom on the simulation. 1
/// fills the frame; below 1 the periodic domain tiles.
double ScaleFromParam( float v );
float ParamFromScale( double scale );

/// Drip: 0 to 20 fresh seeds a second, squared.
double DripFromParam( float v );
float ParamFromDrip( double perSecond );

/// Hue: 0 to 360 degrees of hue rotation.
double HueFromParam( float v );
/// Edge: 0 to 1. Ink: the threshold's softness. Contour: the line's width.
double EdgeFromParam( float v );
/// Lamp Angle: 0 to 360 degrees, 0 a lamp to the right, 90 above.
double LampAngleFromParam( float v );
float ParamFromLampAngle( double degrees );
/// Lamp Height: 5 to 85 degrees above the field.
double LampHeightFromParam( float v );
float ParamFromLampHeight( double degrees );
constexpr int kMinContours = 2, kMaxContours = 24;

/// Feed From Clip (Over): 0 to 1, how strongly the clip's motion seeds V.
double FeedFromClipFromParam( float v );
/// Blur (Over): the luma's Gaussian sigma, 0 to 0.05 frame heights.
double BlurFromParam( float v );
float ParamFromBlur( double sigma );

/// What the host shows in the slider instead of a bare 0..1, where the value
/// has a unit. Empty when it has none.
std::string DisplayOf( unsigned int id, float value );

} // namespace coralline
