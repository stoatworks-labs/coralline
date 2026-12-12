#include "Controls.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace coralline
{
namespace
{
double clamp01( float v )
{
	return std::clamp( static_cast< double >( v ), 0.0, 1.0 );
}
double linear( float v, double low, double high )
{
	return low + ( high - low ) * clamp01( v );
}
float unlinear( double x, double low, double high )
{
	return static_cast< float >( std::clamp( ( x - low ) / ( high - low ), 0.0, 1.0 ) );
}
double geometric( float v, double low, double high )
{
	return low * std::pow( high / low, clamp01( v ) );
}
float ungeometric( double x, double low, double high )
{
	return static_cast< float >( std::clamp( std::log( x / low ) / std::log( high / low ), 0.0, 1.0 ) );
}
double squared( float v, double top )
{
	return top * clamp01( v ) * clamp01( v );
}
float unsquared( double x, double top )
{
	return static_cast< float >( std::sqrt( std::clamp( x / top, 0.0, 1.0 ) ) );
}
} // namespace

const std::vector< unsigned int >& HostOrder( bool effect )
{
	auto build = []( bool over ) {
		std::vector< unsigned int > order;
		for( unsigned int id = PT_PATTERN; id <= PT_INVERT; ++id )
			order.push_back( id );
		if( over )
			for( unsigned int id = PT_PATTERN_DARK; id <= PT_MIX; ++id )
				order.push_back( id );
		for( unsigned int id = PT_ABOUT_TEXT; id < PT_COUNT; ++id )
			order.push_back( id );
		return order;
	};
	static const std::vector< unsigned int > source = build( false ), over = build( true );
	return effect ? over : source;
}

const char* GroupOf( unsigned int id )
{
	if( id <= PT_MAP_ANGLE )
		return "Pattern";
	if( id <= PT_SCALE )
		return "Time";
	if( id <= PT_DRIP )
		return "Seed";
	if( id <= PT_INVERT )
		return "Look";
	if( id <= PT_MIX )
		return "Clip";
	return "About";
}

const char* NameOf( unsigned int id )
{
	switch( id )
	{
	case PT_PATTERN: return "Pattern";
	case PT_FINE_FEED: return "Fine Feed";
	case PT_FINE_KILL: return "Fine Kill";
	case PT_MAP: return "Map";
	case PT_MAP_AMOUNT: return "Map Amount";
	case PT_MAP_ANGLE: return "Map Angle";
	case PT_SPEED: return "Speed";
	case PT_SIM_RES: return "Sim Res";
	case PT_SCALE: return "Scale";
	case PT_SEED: return "Seed";
	case PT_RESET: return "Reset";
	case PT_SEED_ON_BEAT: return "Seed on Beat";
	case PT_DRIP: return "Drip";
	case PT_LOOK: return "Look";
	case PT_PALETTE: return "Palette";
	case PT_HUE: return "Hue";
	case PT_EDGE: return "Edge";
	case PT_LAMP_ANGLE: return "Lamp Angle";
	case PT_LAMP_HEIGHT: return "Lamp Height";
	case PT_CONTOURS: return "Contours";
	case PT_INVERT: return "Invert";
	case PT_PATTERN_DARK: return "Pattern Dark";
	case PT_PATTERN_LIGHT: return "Pattern Light";
	case PT_FEED_FROM_CLIP: return "Feed From Clip";
	case PT_BLUR: return "Blur";
	case PT_TINT: return "Tint";
	case PT_MIX: return "Mix";
	default: return "?";
	}
}

const char* PatternName( int index )
{
	static const char* const names[] = { "Mitosis", "Coral", "Fingerprint", "Spots", "Worms", "Holes", "Chaos", "Waves" };
	return names[ std::clamp( index, 0, static_cast< int >( Pattern::Count ) - 1 ) ];
}

void PatternPoint( int index, double& F, double& k )
{
	//Pearson's (1993) map with the published named points, checked at this
	//grid's constants by cltest --pearson (AGENTS.md has the search). Waves is
	//moved from the 0.014/0.045 often quoted, which dies here, to 0.012/0.047;
	//Chaos from 0.026/0.051, a near-uniform V of 0.25 with a few slow pockets
	//here, to 0.018/0.051, which churns.
	struct Point
	{
		double F, k;
	};
	static const Point points[] = {
		{ 0.0367, 0.0649 },//Mitosis
		{ 0.0545, 0.0620 },//Coral
		{ 0.0370, 0.0600 },//Fingerprint
		{ 0.0460, 0.0670 },//Spots
		{ 0.0580, 0.0650 },//Worms
		{ 0.0390, 0.0580 },//Holes
		{ 0.0180, 0.0510 },//Chaos
		{ 0.0120, 0.0470 },//Waves
	};
	static_assert( sizeof( points ) / sizeof( points[ 0 ] ) == static_cast< size_t >( Pattern::Count ), "one point per pattern" );
	const Point& p = points[ std::clamp( index, 0, static_cast< int >( Pattern::Count ) - 1 ) ];
	F              = p.F;
	k              = p.k;
}

int MapCount( bool effect )
{
	return effect ? static_cast< int >( Map::Count ) : static_cast< int >( Map::ClipLuma );
}

const char* MapName( int index )
{
	static const char* const names[] = { "Uniform", "Horizontal", "Radial", "Pearson Plane", "Clip Luma" };
	return names[ std::clamp( index, 0, static_cast< int >( Map::Count ) - 1 ) ];
}

const char* SeedName( int index )
{
	static const char* const names[] = { "Random Dots", "Centre", "Ring", "Grid", "Noise Field" };
	return names[ std::clamp( index, 0, static_cast< int >( Seed::Count ) - 1 ) ];
}

const char* BeatName( int index )
{
	static const char* const names[] = { "Off", "Beats", "Bars" };
	return names[ std::clamp( index, 0, static_cast< int >( Beat::Count ) - 1 ) ];
}

const char* LookName( int index )
{
	static const char* const names[] = { "Ink", "Relief", "Contour" };
	return names[ std::clamp( index, 0, static_cast< int >( Look::Count ) - 1 ) ];
}

const char* PaletteName( int index )
{
	static const char* const names[] = { "Coral", "Bone", "Ink", "Cyanotype", "Heat", "Verdigris" };
	return names[ std::clamp( index, 0, static_cast< int >( Palette::Count ) - 1 ) ];
}

const char* SimResName( int index )
{
	static const char* const names[] = { "Full", "Half", "Quarter", "Eighth" };
	return names[ std::clamp( index, 0, static_cast< int >( SimRes::Count ) - 1 ) ];
}

int SimResDivisor( int index )
{
	return 1 << std::clamp( index, 0, static_cast< int >( SimRes::Count ) - 1 );
}

namespace
{
constexpr Rgb hex( unsigned value )
{
	return { ( ( value >> 16 ) & 255 ) / 255.0f, ( ( value >> 8 ) & 255 ) / 255.0f, ( value & 255 ) / 255.0f };
}
} // namespace

PaletteStops Stops( int palette )
{
	//In sRGB as a designer writes them.
	static const PaletteStops palettes[] = {
		{ hex( 0x0b2236 ), hex( 0xe8614f ), hex( 0xffd9c4 ) },//Coral: deep sea, coral, shell pink
		{ hex( 0x1a1714 ), hex( 0x9c9079 ), hex( 0xf4efe4 ) },//Bone
		{ hex( 0xf2ede3 ), hex( 0x6e6a63 ), hex( 0x121212 ) },//Ink: black on paper
		{ hex( 0x0f3b73 ), hex( 0x3f7cc0 ), hex( 0xeef4f8 ) },//Cyanotype: Prussian blue, white
		{ hex( 0x050003 ), hex( 0xc2271b ), hex( 0xffe38a ) },//Heat
		{ hex( 0x1d2b26 ), hex( 0x3f9e8a ), hex( 0xbdebd8 ) },//Verdigris
	};
	static_assert( sizeof( palettes ) / sizeof( palettes[ 0 ] ) == static_cast< size_t >( Palette::Count ), "one row per palette" );
	return palettes[ std::clamp( palette, 0, static_cast< int >( Palette::Count ) - 1 ) ];
}

int OptionIndex( float value, int count )
{
	return std::clamp( static_cast< int >( std::lround( value ) ), 0, count - 1 );
}

double FineFromParam( float v ) { return linear( v, -0.01, 0.01 ); }
float ParamFromFine( double offset ) { return unlinear( offset, -0.01, 0.01 ); }
double MapAmountFromParam( float v ) { return clamp01( v ); }
double MapAngleFromParam( float v ) { return linear( v, 0.0, 360.0 ); }
float ParamFromMapAngle( double degrees ) { return unlinear( degrees, 0.0, 360.0 ); }

double SpeedFromParam( float v ) { return squared( v, kMaxStepsPerSecond ); }
float ParamFromSpeed( double stepsPerSecond ) { return unsquared( stepsPerSecond, kMaxStepsPerSecond ); }
double ScaleFromParam( float v ) { return geometric( v, 0.5, 4.0 ); }
float ParamFromScale( double scale ) { return ungeometric( scale, 0.5, 4.0 ); }
double DripFromParam( float v ) { return squared( v, 20.0 ); }
float ParamFromDrip( double perSecond ) { return unsquared( perSecond, 20.0 ); }

double HueFromParam( float v ) { return linear( v, 0.0, 360.0 ); }
double EdgeFromParam( float v ) { return clamp01( v ); }
double LampAngleFromParam( float v ) { return linear( v, 0.0, 360.0 ); }
float ParamFromLampAngle( double degrees ) { return unlinear( degrees, 0.0, 360.0 ); }
double LampHeightFromParam( float v ) { return linear( v, 5.0, 85.0 ); }
float ParamFromLampHeight( double degrees ) { return unlinear( degrees, 5.0, 85.0 ); }

double FeedFromClipFromParam( float v ) { return clamp01( v ); }
double BlurFromParam( float v ) { return linear( v, 0.0, 0.05 ); }
float ParamFromBlur( double sigma ) { return unlinear( sigma, 0.0, 0.05 ); }

std::string DisplayOf( unsigned int id, float v )
{
	char buffer[ 48 ] = {};
	switch( id )
	{
	case PT_FINE_FEED:
	case PT_FINE_KILL: std::snprintf( buffer, sizeof( buffer ), "%+.4f", FineFromParam( v ) ); break;
	case PT_MAP_ANGLE: std::snprintf( buffer, sizeof( buffer ), "%.0f\xC2\xB0", MapAngleFromParam( v ) ); break;
	case PT_SPEED: std::snprintf( buffer, sizeof( buffer ), "%.0f steps/s", SpeedFromParam( v ) ); break;
	case PT_SCALE: std::snprintf( buffer, sizeof( buffer ), "%.2fx", ScaleFromParam( v ) ); break;
	case PT_DRIP: std::snprintf( buffer, sizeof( buffer ), "%.1f /s", DripFromParam( v ) ); break;
	case PT_HUE: std::snprintf( buffer, sizeof( buffer ), "%.0f\xC2\xB0", HueFromParam( v ) ); break;
	case PT_LAMP_ANGLE: std::snprintf( buffer, sizeof( buffer ), "%.0f\xC2\xB0", LampAngleFromParam( v ) ); break;
	case PT_LAMP_HEIGHT: std::snprintf( buffer, sizeof( buffer ), "%.0f\xC2\xB0", LampHeightFromParam( v ) ); break;
	case PT_BLUR: std::snprintf( buffer, sizeof( buffer ), "%.4f", BlurFromParam( v ) ); break;
	default: return {};
	}
	return buffer;
}

} // namespace coralline
