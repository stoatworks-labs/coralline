#include "Shaders.h"

namespace coralline::shaders
{
const char* const kVersion = "#version 410 core\n";

const char* const kOverDefine = "#define CORALLINE_OVER 1\n";

const char* const kQuadVertex = R"(
layout( location = 0 ) in vec4 vPosition;
layout( location = 1 ) in vec2 vUV;
out vec2 uv;
void main()
{
	gl_Position = vPosition;
	uv          = vUV;
}
)";

//===========================================================================
// Integer hashing (the PCG output mix): exact in 32 bits on any GPU, never
// fract( sin( ... ) ).
//===========================================================================
const char* const kHash = R"(
uint pcg( uint v )
{
	uint state = v * 747796405u + 2891336453u;
	uint word  = ( ( state >> ( ( state >> 28u ) + 4u ) ) ^ state ) * 277803737u;
	return ( word >> 22u ) ^ word;
}

float hash01( ivec2 c, uint salt )
{
	return float( pcg( uint( c.x ) + pcg( uint( c.y ) + pcg( salt ) ) ) ) * ( 1.0 / 4294967295.0 );
}
)";

//===========================================================================
// Seed: the whole state. Everywhere the trivial state (1, 0), a fixed point;
// patches at Pearson's (1/2, 1/4), each value perturbed by +-1% of itself to
// break the lattice's symmetry (Pearson's own recipe). Never a uniform state.
//===========================================================================
const char* const kSeedFragment = R"(
uniform ivec2 Grid;
uniform int SeedKind;  //0 Random Dots, 1 Centre, 2 Ring, 3 Grid, 4 Noise Field
uniform uint Salt;
out vec4 fragColour;

const float kDotSpacing = 40.0;//Random Dots: one lattice cell a dot, at most
const float kDotRadius  = 5.0; //a disc of Pearson's 10 x 10 square's area, near enough

float smoothNoise( vec2 x )
{
	vec2 i = floor( x );
	vec2 f = x - i;
	vec2 w = f * f * ( 3.0 - 2.0 * f );
	ivec2 c = ivec2( i );
	float a = hash01( c, Salt ), b = hash01( c + ivec2( 1, 0 ), Salt );
	float d = hash01( c + ivec2( 0, 1 ), Salt ), e = hash01( c + ivec2( 1, 1 ), Salt );
	return mix( mix( a, b, w.x ), mix( d, e, w.x ), w.y );
}

bool seeded( vec2 c )
{
	vec2 g = vec2( Grid );
	if( SeedKind == 1 )
	{
		vec2 d = abs( c - 0.5 * g );
		return d.x < 10.0 && d.y < 10.0;
	}
	if( SeedKind == 2 )
		return abs( length( c - 0.5 * g ) - 0.3 * min( g.x, g.y ) ) < 2.5;
	if( SeedKind == 3 )
		return length( mod( c, 32.0 ) - 16.0 ) < 4.0;
	if( SeedKind == 4 )
		return smoothNoise( c / 10.0 ) > 0.62;
	ivec2 cell = ivec2( floor( c / kDotSpacing ) );
	for( int j = -1; j <= 1; ++j )
		for( int i = -1; i <= 1; ++i )
		{
			ivec2 at = cell + ivec2( i, j );
			if( hash01( at, Salt + 7u ) > 0.6 )
				continue;
			vec2 centre = ( vec2( at ) + 0.15 + 0.7 * vec2( hash01( at, Salt + 11u ), hash01( at, Salt + 13u ) ) ) * kDotSpacing;
			if( length( c - centre ) < kDotRadius )
				return true;
		}
	return false;
}

void main()
{
	ivec2 p = ivec2( gl_FragCoord.xy );
	vec2 c  = vec2( p ) + 0.5;
	if( !seeded( c ) )
	{
		fragColour = vec4( 1.0, 0.0, 0.0, 1.0 );
		return;
	}
	float a    = hash01( p, Salt + 17u ) - 0.5;
	float b    = hash01( p, Salt + 19u ) - 0.5;
	fragColour = vec4( 0.5 * ( 1.0 + 0.02 * a ), 0.25 * ( 1.0 + 0.02 * b ), 0.0, 1.0 );
}
)";

//===========================================================================
// Step: one forward-Euler step, dt = Dt (1, Pearson's), five-point Laplacian
// with periodic neighbours. Written so that a uniform field stays uniform
// bit for bit: (a + b) + (c + d) of four equal values is exactly 4x, and
// LapCentre is -4, so the Laplacian of a uniform field is exactly 0 -- and at
// (1, 0) every reaction term is exactly 0 too: the trivial state is a fixed
// point in float, not just in the maths.
//===========================================================================
const char* const kStepFragment = R"(
uniform sampler2D State;
uniform ivec2 Grid;
uniform float Du;
uniform float Dv;
uniform float Dt;
uniform float LapCentre;  //-4
uniform float FeedScale;  //1: the feed term is there
uniform int MapMode;      //0 Uniform, 1 Horizontal, 2 Radial, 3 Pearson Plane, 4 Clip Luma
uniform float MapAmount;
uniform vec2 MapDir;      //(cos, sin) of Map Angle
uniform vec2 BaseFK;      //the Pattern's (F, k)
uniform vec2 FineFK;      //Fine Feed, Fine Kill
uniform float SweepSpan;  //Horizontal, Radial: F across the whole sweep at Amount 1
uniform vec4 Plane;       //Pearson Plane: F low, F high, k low, k high
uniform vec4 Limits;      //F min, F max, k min, k max
#ifdef CORALLINE_OVER
uniform sampler2D Luma;   //the clip's blurred luma, one texel a cell
uniform vec2 DarkFK;
uniform vec2 LightFK;
#endif
out vec4 fragColour;

ivec2 wrapCell( ivec2 q )
{
	return ( q + Grid ) % Grid;
}

vec2 feedKill( ivec2 p )
{
	vec2 g  = vec2( Grid );
	vec2 x  = ( vec2( p ) + 0.5 ) / g - 0.5;   //-0.5..0.5 across the grid
	vec2 fk = BaseFK;
	if( MapMode == 1 )
	{
		//The position along Map Angle, -0.5..0.5 between the frame's extremes.
		float reach = 0.5 * ( abs( MapDir.x ) + abs( MapDir.y ) );
		fk.x += MapAmount * SweepSpan * 0.5 * dot( x, MapDir ) / reach;
	}
	else if( MapMode == 2 )
	{
		vec2 a  = vec2( g.x / g.y, 1.0 );
		float r = length( x * a ) / length( 0.5 * a );   //0 centre, 1 corner
		fk.x += MapAmount * SweepSpan * ( r - 0.5 );
	}
	else if( MapMode == 3 )
	{
		vec2 t = clamp( vec2( MapDir.x * x.x + MapDir.y * x.y, -MapDir.y * x.x + MapDir.x * x.y ) + 0.5, 0.0, 1.0 );
		fk     = mix( BaseFK, vec2( mix( Plane.x, Plane.y, t.y ), mix( Plane.z, Plane.w, t.x ) ), MapAmount );
	}
#ifdef CORALLINE_OVER
	else if( MapMode == 4 )
	{
		float l = texelFetch( Luma, p, 0 ).r;
		fk      = mix( DarkFK, LightFK, clamp( mix( 0.5, l, MapAmount ), 0.0, 1.0 ) );
	}
#endif
	fk += FineFK;
	return clamp( fk, Limits.xz, Limits.yw );
}

void main()
{
	ivec2 p = ivec2( gl_FragCoord.xy );
	vec2 c  = texelFetch( State, p, 0 ).rg;
	vec2 n  = ( texelFetch( State, wrapCell( p + ivec2( 1, 0 ) ), 0 ).rg + texelFetch( State, wrapCell( p - ivec2( 1, 0 ) ), 0 ).rg )
	        + ( texelFetch( State, wrapCell( p + ivec2( 0, 1 ) ), 0 ).rg + texelFetch( State, wrapCell( p - ivec2( 0, 1 ) ), 0 ).rg );
	vec2 lap  = n + LapCentre * c;
	vec2 fk   = feedKill( p );
	float uvv = c.x * c.y * c.y;
	float du  = Du * lap.x - uvv + FeedScale * fk.x * ( 1.0 - c.x );
	float dv  = Dv * lap.y + uvv - ( fk.x + fk.y ) * c.y;
	fragColour = vec4( c.x + Dt * du, c.y + Dt * dv, 0.0, 1.0 );
}
)";

//===========================================================================
// Stamp: fresh seeds, and the Over's clip feeding V where it moves.
//===========================================================================
const char* const kStampFragment = R"(
uniform sampler2D State;
uniform ivec2 Grid;
uniform vec3 Blobs[ 8 ];  //centre (cells), radius (cells)
uniform int BlobCount;
#ifdef CORALLINE_OVER
uniform sampler2D LumaNow;
uniform sampler2D LumaPrev;
uniform float FeedGain;
#endif
out vec4 fragColour;

void main()
{
	ivec2 p = ivec2( gl_FragCoord.xy );
	vec2 c  = texelFetch( State, p, 0 ).rg;
	vec2 at = vec2( p ) + 0.5;
	vec2 g  = vec2( Grid );
	for( int i = 0; i < BlobCount; ++i )
	{
		vec2 d = abs( at - Blobs[ i ].xy );
		d      = min( d, g - d );   //periodic: a blob over the edge comes in at the other side
		if( length( d ) < Blobs[ i ].z )
			c = vec2( 0.5, 0.25 );
	}
#ifdef CORALLINE_OVER
	float moved = abs( texelFetch( LumaNow, p, 0 ).r - texelFetch( LumaPrev, p, 0 ).r );
	c = mix( c, vec2( 0.5, 0.25 ), clamp( FeedGain * moved, 0.0, 1.0 ) );
#endif
	fragColour = vec4( c, 0.0, 1.0 );
}
)";

//The state into a new grid, by uv: a resize or a Sim Res change keeps the
//pattern (resampled) rather than starting again.
const char* const kResampleFragment = R"(
uniform sampler2D Old;
in vec2 uv;
out vec4 fragColour;
void main()
{
	fragColour = vec4( texture( Old, uv ).rg, 0.0, 1.0 );
}
)";

//===========================================================================
// Render: the field as a picture.
//===========================================================================
const char* const kRenderFragment = R"(
uniform sampler2D State;
uniform vec2 Raster;     //the picture in pixels
uniform vec2 ViewOrigin; //where it starts in the framebuffer
uniform vec2 GridSize;
uniform float Scale;
uniform int Look;        //0 Ink, 1 Relief, 2 Contour
uniform vec3 Bg;
uniform vec3 Mid;
uniform vec3 InkColour;
uniform float HueTurn;   //radians
uniform float Edge;
uniform vec3 Lamp;       //unit, z up
uniform float ReliefCells;
uniform int Contours;
uniform int ShowU;
uniform int TestView;    //0 the picture; 1 (u, v, t, 1); 2 (base colour, shade)
#ifdef CORALLINE_OVER
uniform sampler2D ClipIn;
uniform vec2 ClipSize;   //the clip's own size in texels (the host's is usually the raster's)
uniform float MixAmount;
uniform int TintMode;
#endif
out vec4 fragColour;

//The field t in 0..1: V over 0.35 (the most any regime holds), or with
//Invert, U from 0.2 to 1 -- the feed chemical, the pattern's negative.
float fieldAt( vec2 at )
{
	vec2 s = texture( State, at ).rg;
	return ShowU != 0 ? clamp( ( s.x - 0.2 ) / 0.8, 0.0, 1.0 ) : clamp( s.y / 0.35, 0.0, 1.0 );
}

vec3 palette( float t )
{
	return t < 0.5 ? mix( Bg, Mid, 2.0 * t ) : mix( Mid, InkColour, 2.0 * t - 1.0 );
}

//Rotation about the grey axis (Rodrigues).
vec3 hueTurn( vec3 c, float a )
{
	const vec3 k = vec3( 0.57735026919 );
	float co = cos( a ), si = sin( a );
	return c * co + cross( k, c ) * si + k * dot( k, c ) * ( 1.0 - co );
}

void main()
{
	vec2 pixel = gl_FragCoord.xy - ViewOrigin;
	vec2 at    = 0.5 + ( pixel / Raster - 0.5 ) / Scale;
	float t    = fieldAt( at );
	vec3 colour;
	float shade = 1.0;
	if( Look == 1 )
	{
		//V as a height of ReliefCells cells at t = 1; its slope per cell by
		//central differences one cell either side. Lambert, normalised by the
		//flat field's n.L = Lamp.z, so a flat field is exactly the base.
		vec2 cell = 1.0 / GridSize;
		vec2 g    = 0.5 * ReliefCells * vec2( fieldAt( at + vec2( cell.x, 0.0 ) ) - fieldAt( at - vec2( cell.x, 0.0 ) ),
		                                      fieldAt( at + vec2( 0.0, cell.y ) ) - fieldAt( at - vec2( 0.0, cell.y ) ) );
		float lit = ( Lamp.z - dot( g, Lamp.xy ) ) * inversesqrt( 1.0 + dot( g, g ) );
		shade     = max( lit, 0.0 ) / Lamp.z;
		vec3 base = palette( t );
		vec3 lo   = 0.22 * base;
		vec3 hi   = mix( base, vec3( 1.0 ), 0.65 );
		colour    = shade <= 1.0 ? mix( lo, base, shade ) : mix( base, hi, clamp( ( shade - 1.0 ) / ( 1.0 / Lamp.z - 1.0 ), 0.0, 1.0 ) );
	}
	else if( Look == 2 )
	{
		float s    = t * float( Contours );
		float d    = abs( fract( s + 0.5 ) - 0.5 ) / max( fwidth( s ), 1.0e-5 );   //pixels from the nearest level
		float w    = 0.75 + 3.0 * Edge;                                            //the line, in pixels
		float level = floor( s + 0.5 );                                            //the nearest level
		//Levels 1 .. N-1 only: level 0 is the bare background and level N the
		//saturated pattern, both flat, where a line would fill the region.
		float line = level >= 1.0 && level <= float( Contours - 1 ) ? 1.0 - smoothstep( 0.5 * w - 0.5, 0.5 * w + 0.5, d ) : 0.0;
		vec3 fill  = mix( Bg, palette( clamp( ( floor( s ) + 0.5 ) / float( Contours ), 0.0, 1.0 ) ), 0.6 );
		//The line in whichever of the palette's ends stands off its terrace:
		//the ink over dark terraces, the background over light ones.
		float fillLuma = dot( fill, vec3( 0.2126, 0.7152, 0.0722 ) );
		float inkLuma  = dot( InkColour, vec3( 0.2126, 0.7152, 0.0722 ) );
		float bgLuma   = dot( Bg, vec3( 0.2126, 0.7152, 0.0722 ) );
		vec3 lineColour = abs( inkLuma - fillLuma ) >= abs( bgLuma - fillLuma ) ? InkColour : Bg;
		colour     = mix( fill, lineColour, line );
	}
	else
	{
		//The soft threshold at the middle of the field; never narrower than
		//the field's change across a pixel, so a hard Edge is antialiased.
		float w = max( 0.5 * Edge, fwidth( t ) );
		colour  = palette( smoothstep( 0.5 - w, 0.5 + w, t ) );
	}
	if( HueTurn != 0.0 )
		colour = hueTurn( colour, HueTurn );
	colour = clamp( colour, 0.0, 1.0 );

	if( TestView == 1 )
	{
		fragColour = vec4( texture( State, at ).rg, t, 1.0 );
		return;
	}
	if( TestView == 2 )
	{
		fragColour = vec4( palette( t ), shade );
		return;
	}

#ifdef CORALLINE_OVER
	//The clip's own texel under this pixel, fetched, not filtered: Mix 0 is
	//then the clip bit for bit on any rasteriser (Apple's software renderer
	//filters a texel centre to within 8e-6, not exactly).
	vec4 clip = texelFetch( ClipIn, ivec2( floor( pixel * ( ClipSize / Raster ) ) ), 0 );
	if( TintMode != 0 )
		fragColour = vec4( mix( clip.rgb, clip.rgb * colour, MixAmount ), clip.a );
	else
		fragColour = vec4( mix( clip.rgb, colour, MixAmount ), mix( clip.a, 1.0, MixAmount ) );
#else
	fragColour = vec4( colour, 1.0 );
#endif
}
)";

//===========================================================================
// The Over's luma, at the grid's size.
//===========================================================================

//Rec. 709 luma of the clip, each grid cell the mean of the Divisor x Divisor
//clip texels under it: Box bilinear taps a side, each on a texel corner, so
//each tap is the exact mean of a 2x2 block. Box 0 reads the clip once.
const char* const kLumaFragment = R"(
uniform sampler2D ClipIn;
uniform vec2 ClipMaxUV;
uniform vec2 ClipTexel;
uniform int Box;
in vec2 uv;
out vec4 fragColour;
void main()
{
	vec2 at = uv * ClipMaxUV;
	vec4 c  = vec4( 0.0 );
	if( Box == 0 )
		c = texture( ClipIn, at );
	else
	{
		for( int j = 0; j < Box; ++j )
			for( int i = 0; i < Box; ++i )
				c += texture( ClipIn, at + ClipTexel * vec2( float( 2 * i + 1 - Box ), float( 2 * j + 1 - Box ) ) );
		c /= float( Box * Box );
	}
	float l    = dot( c.rgb, vec3( 0.2126, 0.7152, 0.0722 ) );
	fragColour = vec4( l, l, l, 1.0 );
}
)";

//One direction of a separable Gaussian. Radius 0 is a copy.
const char* const kBlurFragment = R"(
uniform sampler2D Source;
uniform vec2 Step;
uniform int Radius;
uniform float Sigma;
in vec2 uv;
out vec4 fragColour;
void main()
{
	if( Radius == 0 )
	{
		fragColour = texture( Source, uv );
		return;
	}
	vec4 sum    = vec4( 0.0 );
	float total = 0.0;
	for( int i = -Radius; i <= Radius; ++i )
	{
		float w = exp( -0.5 * float( i * i ) / ( Sigma * Sigma ) );
		sum += w * texture( Source, uv + Step * float( i ) );
		total += w;
	}
	fragColour = sum / total;
}
)";

std::string Assemble( bool over, std::initializer_list< const char* > pieces )
{
	std::string text = kVersion;
	if( over )
		text += kOverDefine;
	for( const char* piece : pieces )
		text += piece;
	return text;
}

} // namespace coralline::shaders
