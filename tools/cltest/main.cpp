/**
    cltest -- render Coralline offline, and measure what its reaction does.

    It drives the REAL plugin class, through the same ProcessOpenGL a host
    calls, with the shaders the plugin compiles. A test that exercises a
    reimplementation tests the reimplementation.

        cltest --out /tmp/frame.png        the source
        cltest --over --out /tmp/over.png  the Over, on the harness's portrait
        cltest --list [--over]             every parameter, kind and default
        cltest --set "Pattern=Holes"       by name; an option by its element's name
        cltest --warm N                    N steps of the model before the frames
        cltest [--over] --pipe             raw RGBA frames in on stdin, out on stdout
        cltest [--over] --film N           N frames, raw RGBA on stdout

    `--script` is the fleet's cue format for --pipe/--film: `frame  Name  value`,
    ramped between cues (options, booleans and events step).

    The claims:

        --offline    no GL: names, mappings, the grid constants, the step plan
        --steady     (1, 0) is a fixed point bit for bit over 10 000 steps; the
                     closed-form non-trivial fixed point holds within its bound
        --ode        a uniform field follows the reaction ODE (double RK4)
                     within a bound derived from Euler's local error
        --diffusion  a spike spreads with variance 2 D t per axis, U and V, ratio 2
        --stability  dt is under the explicit bound at every Sim Res and Speed,
                     and a noise field stays in [0, 1] for every regime
        --pearson    every named regime, from its standard seed, is classified as
                     itself; its wavelength is held
        --fps        10 s at 60, 118 and 144 fps: the same steps, the same pattern
        --flat       Relief of a flat field is the palette's colour, any lamp
        --resize     a resize mid-run resamples the pattern, never reseeds it
        --sync       Seed on Beat seeds on the host's beats, counted
        --state      the GL state the host hands over is the state it gets back
        --mix0       (the Over) Mix 0 is the clip, exactly

        --negative   every check above against a wrong model, each must FAIL
        --bench      ms a frame at 720p, 1080p and 4K, both plugins

    The checks that read the grid run at two rasters, 640x360 and CI's 320x180.
    CLTEST_RENDERER=software runs on Apple's software renderer.
*/

#include "Controls.h"
#include "Coralline.h"
#include "Model.h"

#include <OpenGL/OpenGL.h>
#include <OpenGL/gl3.h>
#include <zlib.h>

#include <unistd.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <csignal>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <map>
#include <numeric>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace coralline;

namespace
{
constexpr double kPi  = 3.14159265358979323846;
constexpr double kEps = 1.0 / 16777216.0;///< one float ULP at 1 is 2 kEps; this is half of it

using Floats = std::vector< float >;
using Bytes  = std::vector< unsigned char >;

int g_failures = 0;

std::string fmt( const char* format, ... )
{
	char buffer[ 1024 ];
	va_list args;
	va_start( args, format );
	std::vsnprintf( buffer, sizeof( buffer ), format, args );
	va_end( args );
	return buffer;
}

void Check( bool condition, const std::string& message )
{
	std::printf( "  %s  %s\n", condition ? "ok  " : "FAIL", message.c_str() );
	std::fflush( stdout );
	if( !condition )
		++g_failures;
}

/**
    Deliberate errors for --negative. `flags` make the PLUGIN wrong
    (Coralline.h, TestFlag); the rest make a check expect the wrong thing.
*/
struct Perturb
{
	int flags          = 0;
	double flatSlack   = 0.0;///< --flat expects the colour plus this
	double mixSlack    = 0.0;///< --mix0 expects the clip plus this
	int extraBeats     = 0;  ///< --sync expects this many more beats
};

const std::pair< int, int > kRasters[] = { { 640, 360 }, { 320, 180 } };
//---------------------------------------------------------------------------
// A PNG writer. zlib ships with the OS.
//---------------------------------------------------------------------------
void putU32( Bytes& out, uint32_t value )
{
	for( int shift = 24; shift >= 0; shift -= 8 )
		out.push_back( static_cast< unsigned char >( value >> shift ) );
}

void putChunk( Bytes& out, const char* type, const Bytes& data )
{
	putU32( out, static_cast< uint32_t >( data.size() ) );
	const size_t start = out.size();
	out.insert( out.end(), type, type + 4 );
	out.insert( out.end(), data.begin(), data.end() );
	uLong crc = crc32( 0L, Z_NULL, 0 );
	crc       = crc32( crc, out.data() + start, static_cast< uInt >( 4 + data.size() ) );
	putU32( out, static_cast< uint32_t >( crc ) );
}

/// `rgba` is floats, row 0 at the BOTTOM (GL's order); the file is written
/// top row first, which is the only place anything here flips.
bool writePng( const std::string& path, int width, int height, const Floats& rgba )
{
	Bytes raw;
	raw.reserve( static_cast< size_t >( height ) * ( 1 + static_cast< size_t >( width ) * 4 ) );
	for( int y = height - 1; y >= 0; --y )
	{
		raw.push_back( 0 );
		for( int x = 0; x < width; ++x )
			for( int c = 0; c < 4; ++c )
			{
				const float v = rgba[ ( static_cast< size_t >( y ) * width + x ) * 4 + c ];
				raw.push_back( static_cast< unsigned char >( std::lround( std::clamp( v, 0.0f, 1.0f ) * 255.0f ) ) );
			}
	}
	uLongf compressedSize = compressBound( static_cast< uLong >( raw.size() ) );
	Bytes compressed( compressedSize );
	if( compress2( compressed.data(), &compressedSize, raw.data(), static_cast< uLong >( raw.size() ), 6 ) != Z_OK )
		return false;
	compressed.resize( compressedSize );

	Bytes png = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n' };
	Bytes ihdr;
	putU32( ihdr, static_cast< uint32_t >( width ) );
	putU32( ihdr, static_cast< uint32_t >( height ) );
	ihdr.insert( ihdr.end(), { 8, 6, 0, 0, 0 } );
	putChunk( png, "IHDR", ihdr );
	putChunk( png, "IDAT", compressed );
	putChunk( png, "IEND", {} );

	FILE* file = fopen( path.c_str(), "wb" );
	if( file == nullptr )
		return false;
	const size_t written = fwrite( png.data(), 1, png.size(), file );
	fclose( file );
	return written == png.size();
}

//---------------------------------------------------------------------------
// Test pictures for the Over. Rows are y = 0 first, as GL stores them.
//---------------------------------------------------------------------------
double smoothstepd( double a, double b, double x )
{
	const double t = std::clamp( ( x - a ) / ( b - a ), 0.0, 1.0 );
	return t * t * ( 3.0 - 2.0 * t );
}

/// A portrait, synthetic: a lit head and shoulders against a graded wall, a
/// darker brow, eyes and mouth, a warm skin and a blue shirt. Smooth, like a
/// camera's picture after a little blur, with structure at three scales.
/// Alpha is 1 except a soft vignette in the corners, so Mix's alpha is seen.
Floats portrait( int width, int height, double shift = 0.0 )
{
	Floats out( static_cast< size_t >( width ) * height * 4 );
	const double aspect = static_cast< double >( width ) / height;
	for( int j = 0; j < height; ++j )
		for( int i = 0; i < width; ++i )
		{
			const double x = ( i + 0.5 ) / height - 0.5 * aspect - shift, y = ( j + 0.5 ) / height - 0.5;
			//The wall: a gradient, lighter top left.
			double r = 0.25 + 0.18 * ( 0.5 + y ) - 0.08 * x;
			double g = r * 0.95, b = r * 1.05;
			//Shoulders: a wide soft ellipse low in the frame.
			const double sx = x / 0.42, sy = ( y + 0.62 ) / 0.3;
			const double shoulders = 1.0 - smoothstepd( 0.85, 1.05, std::sqrt( sx * sx + sy * sy ) );
			//The head: an ellipse, lit from the upper left.
			const double hx = x / 0.17, hy = ( y - 0.05 ) / 0.23;
			const double hr = std::sqrt( hx * hx + hy * hy );
			const double head = 1.0 - smoothstepd( 0.9, 1.04, hr );
			const double neck = ( 1.0 - smoothstepd( 0.06, 0.08, std::fabs( x ) ) ) * ( y < -0.1 && y > -0.38 ? 1.0 : 0.0 );
			double skin = 0.55 + 0.35 * ( 1.0 - hr * hr ) - 0.25 * x - 0.1 * y;
			//Brow shadow, eyes, nose and mouth.
			auto blob = [ & ]( double cx, double cy, double rx, double ry ) {
				const double dx = ( x - cx ) / rx, dy = ( y - cy ) / ry;
				return std::exp( -( dx * dx + dy * dy ) );
			};
			skin -= 0.22 * blob( 0.0, 0.11, 0.13, 0.03 );
			skin -= 0.35 * blob( -0.06, 0.07, 0.03, 0.017 ) + 0.35 * blob( 0.06, 0.07, 0.03, 0.017 );
			skin += 0.12 * blob( 0.0, 0.01, 0.015, 0.05 );
			skin -= 0.3 * blob( 0.0, -0.09, 0.05, 0.014 );
			const double hair = smoothstepd( 0.1, 0.2, y ) * head * ( hr > 0.55 ? 1.0 : 0.0 );
			const double sr = 0.95 * skin, sg = 0.72 * skin, sb = 0.6 * skin;
			const double shirt = 0.35 - 0.3 * ( y + 0.5 );
			const double body  = std::max( shoulders, neck );
			r = r + ( shirt * 0.35 - r ) * shoulders;
			g = g + ( shirt * 0.55 - g ) * shoulders;
			b = b + ( shirt * 0.95 - b ) * shoulders;
			const double face = std::max( head, neck * ( 1.0 - shoulders ) );
			r += ( sr - r ) * face;
			g += ( sg - g ) * face;
			b += ( sb - b ) * face;
			r += ( 0.12 - r ) * hair;
			g += ( 0.08 - g ) * hair;
			b += ( 0.06 - b ) * hair;
			(void)body;
			const double corner = std::sqrt( x * x / ( aspect * aspect * 0.25 ) + y * y / 0.25 );
			const size_t o = ( static_cast< size_t >( j ) * width + i ) * 4;
			out[ o + 0 ]   = static_cast< float >( std::clamp( r, 0.0, 1.0 ) );
			out[ o + 1 ]   = static_cast< float >( std::clamp( g, 0.0, 1.0 ) );
			out[ o + 2 ]   = static_cast< float >( std::clamp( b, 0.0, 1.0 ) );
			out[ o + 3 ]   = static_cast< float >( 1.0 - 0.5 * smoothstepd( 1.1, 1.4, corner ) );
		}
	return out;
}

Floats uniformGrey( int width, int height, float value )
{
	Floats out( static_cast< size_t >( width ) * height * 4, value );
	for( size_t i = 3; i < out.size(); i += 4 )
		out[ i ] = 1.0f;
	return out;
}

/// Grey, 0 at the left edge to 1 at the right, at pixel centres: (x + 1/2) / W.
Floats lumaRamp( int width, int height )
{
	Floats out( static_cast< size_t >( width ) * height * 4 );
	for( int j = 0; j < height; ++j )
		for( int i = 0; i < width; ++i )
		{
			const size_t o = ( static_cast< size_t >( j ) * width + i ) * 4;
			const float v  = static_cast< float >( ( i + 0.5 ) / width );
			out[ o ] = out[ o + 1 ] = out[ o + 2 ] = v;
			out[ o + 3 ] = 1.0f;
		}
	return out;
}

//---------------------------------------------------------------------------
// GL plumbing.
//---------------------------------------------------------------------------
CGLContextObj createContext()
{
	const CGLPixelFormatAttribute accelerated[] = {
		kCGLPFAOpenGLProfile, static_cast< CGLPixelFormatAttribute >( kCGLOGLPVersion_GL4_Core ),
		kCGLPFAAccelerated,
		kCGLPFAColorSize, static_cast< CGLPixelFormatAttribute >( 24 ),
		kCGLPFAAlphaSize, static_cast< CGLPixelFormatAttribute >( 8 ),
		static_cast< CGLPixelFormatAttribute >( 0 )
	};
	const CGLPixelFormatAttribute generic[] = {
		kCGLPFAOpenGLProfile, static_cast< CGLPixelFormatAttribute >( kCGLOGLPVersion_GL4_Core ),
		kCGLPFARendererID, static_cast< CGLPixelFormatAttribute >( kCGLRendererGenericFloatID ),
		kCGLPFAColorSize, static_cast< CGLPixelFormatAttribute >( 24 ),
		kCGLPFAAlphaSize, static_cast< CGLPixelFormatAttribute >( 8 ),
		static_cast< CGLPixelFormatAttribute >( 0 )
	};
	const char* renderer = std::getenv( "CLTEST_RENDERER" );
	const bool software  = renderer != nullptr && std::strcmp( renderer, "software" ) == 0;
	CGLPixelFormatObj format = nullptr;
	GLint formatCount        = 0;
	if( CGLChoosePixelFormat( software ? generic : accelerated, &format, &formatCount ) != kCGLNoError || format == nullptr )
	{
		if( software || CGLChoosePixelFormat( generic, &format, &formatCount ) != kCGLNoError || format == nullptr )
			return nullptr;
	}
	CGLContextObj context = nullptr;
	const CGLError error  = CGLCreateContext( format, nullptr, &context );
	CGLDestroyPixelFormat( format );
	if( error != kCGLNoError )
		return nullptr;
	CGLSetCurrentContext( context );
	return context;
}

GLuint makeTexture( int width, int height, const float* pixels )
{
	GLuint texture = 0;
	glGenTextures( 1, &texture );
	glBindTexture( GL_TEXTURE_2D, texture );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA32F, width, height, 0, GL_RGBA, GL_FLOAT, pixels );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return texture;
}

//---------------------------------------------------------------------------
// Parameters by name.
//---------------------------------------------------------------------------
struct NamedParameter
{
	std::string name;
	unsigned int index;
	unsigned int type;
	float value;
};

const char* kindName( unsigned int type )
{
	switch( type )
	{
	case FF_TYPE_BOOLEAN: return "bool";
	case FF_TYPE_EVENT: return "event";
	case FF_TYPE_RED: return "red";
	case FF_TYPE_GREEN: return "green";
	case FF_TYPE_BLUE: return "blue";
	case FF_TYPE_OPTION: return "option";
	case FF_TYPE_INTEGER: return "integer";
	case FF_TYPE_STANDARD: return "standard";
	case FF_TYPE_TEXT: return "text";
	default: return "other";
	}
}

std::vector< NamedParameter > listParameters( CorallinePlugin& plugin )
{
	std::vector< NamedParameter > list;
	for( unsigned int i = 0; i < plugin.ParamCount(); ++i )
	{
		const char* name = plugin.GetParamName( i );
		list.push_back( { name ? name : "?", i, plugin.GetParamType( i ), plugin.GetFloatParameter( i ) } );
	}
	return list;
}

/// A --set: a number, or an option's element by name. Anything else is
/// refused, never read as 0 (polyhedral's trap).
bool applySetting( CorallinePlugin& plugin, const std::string& assignment, std::string& error )
{
	const size_t equals = assignment.find( '=' );
	if( equals == std::string::npos )
	{
		error = "expected Name=Value";
		return false;
	}
	const std::string name  = assignment.substr( 0, equals );
	const std::string value = assignment.substr( equals + 1 );
	for( const NamedParameter& parameter : listParameters( plugin ) )
		if( parameter.name == name )
		{
			if( parameter.type == FF_TYPE_OPTION )
			{
				const unsigned int count = plugin.GetNumParamElements( parameter.index );
				for( unsigned int e = 0; e < count; ++e )
					if( value == plugin.GetParamElementName( parameter.index, e ) )
					{
						plugin.SetFloatParameter( parameter.index, static_cast< float >( e ) );
						return true;
					}
			}
			char* end       = nullptr;
			const float got = std::strtof( value.c_str(), &end );
			if( value.empty() || end == nullptr || *end != '\0' )
			{
				error = "'" + value + "' is not a number" + ( parameter.type == FF_TYPE_OPTION ? " or an option of " + name : "" );
				return false;
			}
			plugin.SetFloatParameter( parameter.index, got );
			return true;
		}
	error = "no parameter called '" + name + "'";
	return false;
}

//---------------------------------------------------------------------------
// A rig: the real plugin, a float input (the Over's), a float output, at one
// size, on a synthetic clock in seconds at `fps`.
//---------------------------------------------------------------------------
struct Rig
{
	CorallinePlugin plugin;
	int width = 0, height = 0;
	GLuint inputTexture = 0, outputTexture = 0, outputFBO = 0;
	int frame     = 0;
	double fps    = 60.0;
	bool beat     = false;///< feed a 120 BPM transport
	double bpm    = 0.0;  ///< feed a transport at this tempo (0: --beat's 120, if set)
	bool moving   = false;///< the Over's portrait sways from side to side

	ProcessOpenGLStruct process    = {};
	FFGLTextureStruct inputStruct  = {};
	FFGLTextureStruct* inputs[ 1 ] = { nullptr };

	explicit Rig( bool over ) :
		plugin( over )
	{
	}
	~Rig()
	{
		plugin.DeInitGL();
		release();
		if( inputTexture )
			glDeleteTextures( 1, &inputTexture );
	}

	void release()
	{
		if( outputFBO )
			glDeleteFramebuffers( 1, &outputFBO );
		if( outputTexture )
			glDeleteTextures( 1, &outputTexture );
		outputFBO = outputTexture = 0;
	}

	bool allocate( int w, int h )
	{
		release();
		width         = w;
		height        = h;
		outputTexture = makeTexture( width, height, nullptr );
		glGenFramebuffers( 1, &outputFBO );
		glBindFramebuffer( GL_FRAMEBUFFER, outputFBO );
		glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTexture, 0 );
		return glCheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
	}

	bool Init( int w, int h, const Floats* picture = nullptr )
	{
		FFGLViewportStruct viewport = {};
		viewport.width              = static_cast< FFUInt32 >( w );
		viewport.height             = static_cast< FFUInt32 >( h );
		if( plugin.InitGL( &viewport ) != FF_SUCCESS )
		{
			std::fprintf( stderr, "InitGL failed -- see the diagnostics log for which shader\n" );
			return false;
		}
		plugin.SetClockScaleForTest( 1.0 );
		if( !allocate( w, h ) )
			return false;
		if( plugin.IsEffect() )
			SetInput( picture ? *picture : portrait( w, h ), w, h );
		process.HostFBO = outputFBO;
		return true;
	}

	void SetInput( const Floats& picture, int w, int h )
	{
		if( inputTexture )
			glDeleteTextures( 1, &inputTexture );
		inputTexture      = makeTexture( w, h, picture.data() );
		inputStruct.Width = inputStruct.HardwareWidth = static_cast< FFUInt32 >( w );
		inputStruct.Height = inputStruct.HardwareHeight = static_cast< FFUInt32 >( h );
		inputStruct.Handle                              = inputTexture;
		inputs[ 0 ]                                     = &inputStruct;
		process.numInputTextures                        = 1;
		process.inputTextures                           = inputs;
	}

	/// A new picture into the Over's input texture, same size (--pipe).
	void Upload( const Floats& picture )
	{
		glBindTexture( GL_TEXTURE_2D, inputTexture );
		glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_FLOAT, picture.data() );
		glBindTexture( GL_TEXTURE_2D, 0 );
	}

	/// A new raster mid-run, as a host does it. The plugin is NOT re-initialised.
	bool Resize( int w, int h )
	{
		if( !allocate( w, h ) )
			return false;
		process.HostFBO = outputFBO;
		if( plugin.IsEffect() )
			SetInput( portrait( w, h ), w, h );
		return true;
	}

	void Set( unsigned int id, float value )
	{
		plugin.SetById( id, value );
	}

	/// What most checks start from: frozen (Speed 0), one cell a pixel, no
	/// fresh seeds, the Uniform map, the clip feeding nothing.
	void Quiet()
	{
		Set( PT_SPEED, 0.0f );
		Set( PT_SIM_RES, static_cast< float >( SimRes::Full ) );
		Set( PT_SCALE, ParamFromScale( 1.0 ) );
		Set( PT_SEED_ON_BEAT, static_cast< float >( Beat::Off ) );
		Set( PT_DRIP, 0.0f );
		Set( PT_MAP, static_cast< float >( Map::Uniform ) );
		Set( PT_FINE_FEED, ParamFromFine( 0.0 ) );
		Set( PT_FINE_KILL, ParamFromFine( 0.0 ) );
		Set( PT_HUE, 0.0f );
		Set( PT_FEED_FROM_CLIP, 0.0f );
		Set( PT_MIX, 1.0f );
	}

	bool Render( int frames = 1 )
	{
		for( int i = 0; i < frames; ++i )
		{
			const double seconds = static_cast< double >( frame ) / fps;
			plugin.SetTime( seconds );
			if( beat || bpm > 0.0 )
			{
				const double tempo = bpm > 0.0 ? bpm : 120.0;
				plugin.SetBeatInfo( static_cast< float >( tempo ), static_cast< float >( std::fmod( seconds * tempo / 240.0, 1.0 ) ) );
			}
			if( moving && plugin.IsEffect() )
				SetInput( portrait( width, height, 0.08 * std::sin( 2.0 * kPi * seconds ) ), width, height );
			++frame;
			glBindFramebuffer( GL_FRAMEBUFFER, outputFBO );
			glViewport( 0, 0, width, height );
			glClearColor( 0.0f, 0.0f, 0.0f, 0.0f );
			glClear( GL_COLOR_BUFFER_BIT );
			if( plugin.ProcessOpenGL( &process ) != FF_SUCCESS )
			{
				std::fprintf( stderr, "ProcessOpenGL failed\n" );
				return false;
			}
		}
		return true;
	}

	Floats Output() const
	{
		Floats pixels( static_cast< size_t >( width ) * height * 4 );
		glBindFramebuffer( GL_FRAMEBUFFER, outputFBO );
		glPixelStorei( GL_PACK_ALIGNMENT, 1 );
		glReadPixels( 0, 0, width, height, GL_RGBA, GL_FLOAT, pixels.data() );
		return pixels;
	}

	int GridW() const
	{
		return plugin.LastFrame().gridWidth;
	}
	int GridH() const
	{
		return plugin.LastFrame().gridHeight;
	}
	Floats State()
	{
		return plugin.ReadStateForTest();
	}
	bool Advance( int steps )
	{
		const bool ok = plugin.AdvanceForTest( steps );
		glFinish();
		return ok;
	}
};

/// V of a state, one value a cell.
Floats channel( const Floats& state, int c )
{
	Floats out( state.size() / 2 );
	for( size_t i = 0; i < out.size(); ++i )
		out[ i ] = state[ i * 2 + c ];
	return out;
}

//---------------------------------------------------------------------------
// Statistics of a V field on the periodic grid.
//---------------------------------------------------------------------------
struct Components
{
	int count = 0;
	std::vector< int > sizes;
};

/// Connected components of the cells where `mask` holds, four-connected,
/// across the periodic edges.
Components components( const std::vector< char >& mask, int W, int H )
{
	std::vector< int > parent( mask.size() );
	std::iota( parent.begin(), parent.end(), 0 );
	std::function< int( int ) > find = [ & ]( int a ) {
		while( parent[ a ] != a )
		{
			parent[ a ] = parent[ parent[ a ] ];
			a           = parent[ a ];
		}
		return a;
	};
	auto join = [ & ]( int a, int b ) {
		a = find( a );
		b = find( b );
		if( a != b )
			parent[ a ] = b;
	};
	for( int y = 0; y < H; ++y )
		for( int x = 0; x < W; ++x )
		{
			const int i = y * W + x;
			if( !mask[ i ] )
				continue;
			const int r = y * W + ( x + 1 ) % W, u = ( ( y + 1 ) % H ) * W + x;
			if( mask[ r ] )
				join( i, r );
			if( mask[ u ] )
				join( i, u );
		}
	std::map< int, int > size;
	for( size_t i = 0; i < mask.size(); ++i )
		if( mask[ i ] )
			++size[ find( static_cast< int >( i ) ) ];
	Components c;
	for( const auto& s : size )
		c.sizes.push_back( s.second );
	std::sort( c.sizes.begin(), c.sizes.end() );
	c.count = static_cast< int >( c.sizes.size() );
	return c;
}

/// The dominant wavelength in cells: the peak of the radially binned power
/// spectrum (a separable DFT, any grid size), refined by a parabola through
/// the peak bin and its neighbours. Wavelengths over 80 cells are ignored.
/// `binWidth` gets the bin's width in cells at the peak: the resolution.
double wavelength( const Floats& v, int W, int H, double* resolution = nullptr )
{
	using C = std::complex< double >;
	double mean = 0.0;
	for( float x : v )
		mean += x;
	mean /= static_cast< double >( v.size() );
	std::vector< C > a( v.size() );
	for( size_t i = 0; i < v.size(); ++i )
		a[ i ] = v[ i ] - mean;
	auto dft = [ & ]( int n, int count, int stride, int step ) {
		std::vector< C > tw( static_cast< size_t >( n ) ), line( static_cast< size_t >( n ) ), out( static_cast< size_t >( n ) );
		for( int k = 0; k < n; ++k )
			tw[ k ] = std::polar( 1.0, -2.0 * kPi * k / n );
		for( int c = 0; c < count; ++c )
		{
			for( int i = 0; i < n; ++i )
				line[ i ] = a[ static_cast< size_t >( c ) * stride + static_cast< size_t >( i ) * step ];
			for( int k = 0; k < n; ++k )
			{
				C sum = 0.0;
				for( int i = 0; i < n; ++i )
					sum += line[ i ] * tw[ ( static_cast< long long >( k ) * i ) % n ];
				out[ k ] = sum;
			}
			for( int k = 0; k < n; ++k )
				a[ static_cast< size_t >( c ) * stride + static_cast< size_t >( k ) * step ] = out[ k ];
		}
	};
	dft( W, H, W, 1 );//rows
	dft( H, W, 1, W );//columns
	const double dk = 1.0 / std::max( W, H );
	const int bins  = static_cast< int >( 0.75 / dk ) + 2;
	std::vector< double > power( static_cast< size_t >( bins ), 0.0 );
	for( int y = 0; y < H; ++y )
		for( int x = 0; x < W; ++x )
		{
			const double fx = ( x <= W / 2 ? x : x - W ) / static_cast< double >( W );
			const double fy = ( y <= H / 2 ? y : y - H ) / static_cast< double >( H );
			const int b     = static_cast< int >( std::lround( std::sqrt( fx * fx + fy * fy ) / dk ) );
			if( b < bins )
				power[ b ] += std::norm( a[ static_cast< size_t >( y ) * W + x ] );
		}
	const int first = static_cast< int >( std::ceil( ( 1.0 / 80.0 ) / dk ) );
	int peak        = first;
	for( int b = first; b < bins - 1; ++b )
		if( power[ b ] > power[ peak ] )
			peak = b;
	double offset = 0.0;
	if( peak > first )
	{
		const double l = power[ peak - 1 ], c = power[ peak ], r = power[ peak + 1 ];
		const double d = l - 2.0 * c + r;
		if( d < 0.0 )
			offset = std::clamp( 0.5 * ( l - r ) / d, -0.5, 0.5 );
	}
	const double k = ( peak + offset ) * dk;
	if( resolution )
		*resolution = dk / ( k * k );
	return 1.0 / k;
}

struct Stats
{
	double area = 0.0;   ///< the fraction of cells with v > 0.2
	int spots = 0;       ///< components of v > 0.2
	int holes = 0;       ///< components of v <= 0.2
	double medianSpot = 0.0, largestSpot = 0.0;///< cells
	double meanV = 0.0;
};

constexpr float kOn = 0.2f;///< V above this is "pattern"; the seed's 0.25 is

Stats stats( const Floats& v, int W, int H )
{
	std::vector< char > on( v.size() ), off( v.size() );
	Stats s;
	for( size_t i = 0; i < v.size(); ++i )
	{
		on[ i ]  = v[ i ] > kOn;
		off[ i ] = !on[ i ];
		s.area += on[ i ];
		s.meanV += v[ i ];
	}
	s.area /= static_cast< double >( v.size() );
	s.meanV /= static_cast< double >( v.size() );
	const Components a = components( on, W, H ), b = components( off, W, H );
	s.spots = a.count;
	s.holes = b.count;
	if( a.count > 0 )
	{
		s.medianSpot  = a.sizes[ a.sizes.size() / 2 ];
		s.largestSpot = a.sizes.back();
	}
	return s;
}

/// The mean |dv| a cell between two fields.
double change( const Floats& a, const Floats& b )
{
	double sum = 0.0;
	for( size_t i = 0; i < a.size(); ++i )
		sum += std::fabs( a[ i ] - b[ i ] );
	return sum / static_cast< double >( a.size() );
}

bool finiteIn( const Floats& s, double low, double high, double* lo = nullptr, double* hi = nullptr )
{
	double mn = 1e30, mx = -1e30;
	bool ok   = true;
	for( float x : s )
	{
		if( !std::isfinite( x ) )
			ok = false;
		mn = std::min( mn, static_cast< double >( x ) );
		mx = std::max( mx, static_cast< double >( x ) );
	}
	if( lo )
		*lo = mn;
	if( hi )
		*hi = mx;
	return ok && mn >= low && mx <= high;
}

//===========================================================================
// --offline: everything that needs no GL.
//===========================================================================
int runStabilityOffline( const Perturb& perturb );

int runOffline( const Perturb& perturb )
{
	std::printf( "\n=== offline: names, mappings, the grid constants, the step plan\n" );
	for( bool over : { false, true } )
	{
		CorallinePlugin plugin( over );
		std::set< std::string > seen;
		size_t longest = 0;
		bool unique    = true;
		for( const NamedParameter& p : listParameters( plugin ) )
		{
			longest = std::max( longest, p.name.size() );
			unique  = unique && seen.insert( p.name ).second;
			if( p.type == FF_TYPE_OPTION )
				for( unsigned int e = 0; e < plugin.GetNumParamElements( p.index ); ++e )
					longest = std::max( longest, std::strlen( plugin.GetParamElementName( p.index, e ) ) );
		}
		Check( longest <= 16 && unique,
		       fmt( "%s: %u parameters, every name and option within 16 characters (longest %zu), all unique",
		            over ? "Over" : "source", plugin.ParamCount(), longest ) );
	}
	struct Mapping
	{
		const char* name;
		double ( *to )( float );
		float ( *from )( double );
	};
	const Mapping maps[] = {
		{ "Fine", FineFromParam, ParamFromFine }, { "Map Angle", MapAngleFromParam, ParamFromMapAngle },
		{ "Speed", SpeedFromParam, ParamFromSpeed }, { "Scale", ScaleFromParam, ParamFromScale },
		{ "Drip", DripFromParam, ParamFromDrip }, { "Lamp Angle", LampAngleFromParam, ParamFromLampAngle },
		{ "Lamp Height", LampHeightFromParam, ParamFromLampHeight }, { "Blur", BlurFromParam, ParamFromBlur },
	};
	double worst = 0.0;
	for( const Mapping& m : maps )
		for( float v : { 0.0f, 0.37f, 0.81f, 1.0f } )
			worst = std::max( worst, static_cast< double >( std::fabs( m.from( m.to( v ) ) - v ) ) );
	Check( worst < 1.0e-5, fmt( "%zu mappings invert to %.1e (float)", sizeof( maps ) / sizeof( maps[ 0 ] ), worst ) );

	//The grid constants, from Pearson's 2.5 x 2.5 domain on 256 cells.
	Check( std::fabs( model::kDu - 0.2097152 ) < 1e-15 && std::fabs( model::kDv - 0.1048576 ) < 1e-15 && model::kDu == 2.0 * model::kDv,
	       fmt( "Du = 2e-5 / (2.5/256)^2 = %.7f, Dv = %.7f cells^2 per unit time, ratio exactly 2", model::kDu, model::kDv ) );

	//The step plan: Speed is steps a second, whatever the frame rate.
	bool even = true;
	std::string detail;
	for( double rate : { 600.0, 1500.0, 6000.0 } )
		for( double fps : { 60.0, 118.0, 144.0 } )
		{
			double owed = 0.0;
			long long total = 0;
			const int frames = static_cast< int >( std::lround( 10.0 * fps ) );
			for( int i = 1; i <= frames; ++i )
			{
				const double dt = i / fps - ( i - 1 ) / fps;
				total += model::PlanSteps( owed, dt, rate, kMaxStepsPerFrame ).steps;
			}
			const long long want = static_cast< long long >( rate * 10.0 );
			even = even && std::llabs( total - want ) <= 1;
			if( rate == 1500.0 )
				detail += fmt( " %lld at %.0f fps;", total, fps );
		}
	Check( even, fmt( "10 s of frames at 60, 118 and 144 fps take rate x 10 steps (+-1) at 600, 1500 and 6000 steps/s:%s", detail.c_str() ) );
	double owed               = 0.0;
	const model::StepPlan cap = model::PlanSteps( owed, 1.0, 6000.0, kMaxStepsPerFrame );
	Check( cap.steps == kMaxStepsPerFrame && cap.dropped == 6000 - kMaxStepsPerFrame && owed == 0.0,
	       fmt( "a one-second frame at 6000 steps/s takes the cap (%d) and drops %d, banking nothing", cap.steps, cap.dropped ) );

	double u = 0.0, v = 0.0, du = 1.0, dv = 1.0;
	const bool exists = model::UniformFixedPoint( 0.05, 0.06, u, v );
	if( exists )
		model::Reaction( u, v, 0.05, 0.06, du, dv );
	Check( exists && std::fabs( du ) < 1e-15 && std::fabs( dv ) < 1e-15 && !model::UniformFixedPoint( 0.02, 0.06, u, v ),
	       fmt( "the closed-form fixed point at (0.05, 0.06) zeroes the reaction (%.1e, %.1e); (0.02, 0.06) has none", du, dv ) );
	runStabilityOffline( perturb );
	return 0;
}

int runStabilityOffline( const Perturb& perturb )
{
	//dt is fixed, so the bound is one number -- but the plugin is asked, at
	//every Sim Res and Speed, through StepDt(), which the --negative model
	//doubles.
	CorallinePlugin plugin( false );
	plugin.SetTestFlagsForTest( perturb.flags );
	double worst = 0.0;
	for( int res = 0; res < static_cast< int >( SimRes::Count ); ++res )
		for( float speed : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f } )
		{
			plugin.SetById( PT_SIM_RES, static_cast< float >( res ) );
			plugin.SetById( PT_SPEED, speed );
			worst = std::max( worst, plugin.StepDt() * model::kDu * 4.0 );
		}
	Check( worst < 1.0, fmt( "dt Du 4 = %.7f < 1 at all 4 Sim Res and 5 Speeds (the explicit five-point bound)", worst ) );
	return 0;
}

//===========================================================================
// Shared set-ups.
//===========================================================================

/// A rig on a frozen, one-cell-a-pixel grid, seeded once, ready for Load.
bool frozenRig( Rig& rig, int w, int h, const Perturb& perturb )
{
	if( !rig.Init( w, h ) )
		return false;
	rig.plugin.SetTestFlagsForTest( perturb.flags );
	rig.Quiet();
	return rig.Render( 1 );
}

Floats uniformState( int W, int H, float u, float v )
{
	Floats s( static_cast< size_t >( W ) * H * 2 );
	for( size_t i = 0; i < s.size(); i += 2 )
	{
		s[ i ]     = u;
		s[ i + 1 ] = v;
	}
	return s;
}

double norm2( const std::array< double, 4 >& m )
{
	//The largest singular value of [[a, b], [c, d]].
	const double a = m[ 0 ], b = m[ 1 ], c = m[ 2 ], d = m[ 3 ];
	const double s = a * a + b * b + c * c + d * d, det = a * d - b * c;
	return std::sqrt( 0.5 * ( s + std::sqrt( std::max( 0.0, s * s - 4.0 * det * det ) ) ) );
}

/// I + dt J, the Euler map's Jacobian, at (u, v).
std::array< double, 4 > eulerJacobian( double u, double v, double F, double k, double dt )
{
	return { 1.0 + dt * ( -v * v - F ), dt * ( -2.0 * u * v ), dt * ( v * v ), 1.0 + dt * ( 2.0 * u * v - ( F + k ) ) };
}

std::array< double, 4 > multiply( const std::array< double, 4 >& x, const std::array< double, 4 >& y )
{
	return { x[ 0 ] * y[ 0 ] + x[ 1 ] * y[ 2 ], x[ 0 ] * y[ 1 ] + x[ 1 ] * y[ 3 ], x[ 2 ] * y[ 0 ] + x[ 3 ] * y[ 2 ],
		     x[ 2 ] * y[ 1 ] + x[ 3 ] * y[ 3 ] };
}

//===========================================================================
// --steady
//===========================================================================
int runSteady( const Perturb& perturb )
{
	std::printf( "\n=== steady: the uniform fixed points\n" );
	const double ulp = 2.0 * kEps;
	for( const auto& size : kRasters )
	{
		Rig rig( false );
		if( !frozenRig( rig, size.first, size.second, perturb ) )
			return 1;
		const int W = rig.GridW(), H = rig.GridH();
		rig.plugin.LoadStateForTest( uniformState( W, H, 1.0f, 0.0f ) );
		rig.Set( PT_PATTERN, static_cast< float >( Pattern::Coral ) );
		rig.Advance( 10000 );
		const Floats s = rig.State();
		size_t moved   = 0;
		for( size_t i = 0; i < s.size(); i += 2 )
			moved += ( s[ i ] != 1.0f || s[ i + 1 ] != 0.0f );
		Check( moved == 0, fmt( "%dx%d: (1, 0) at Coral's (F, k): %zu of %d cells moved in 10 000 steps (bound: none, bit for bit)",
		                        W, H, moved, W * H ) );

		//The non-trivial fixed point, stable at (0.05, 0.06). Its bound: the
		//float rounding of the start, and six roundings a step, carried by
		//the Euler map's Jacobian A = I + J: d0 max ||A^n|| + rho sum ||A^n||.
		const double F = 0.05, k = 0.06;
		double u0 = 0.0, v0 = 0.0;
		model::UniformFixedPoint( F, k, u0, v0 );
		rig.plugin.SetFeedKillOverrideForTest( true, F, k );
		const float uf = static_cast< float >( u0 ), vf = static_cast< float >( v0 );
		rig.plugin.LoadStateForTest( uniformState( W, H, uf, vf ) );
		const std::array< double, 4 > A = eulerJacobian( u0, v0, F, k, model::kDt );
		std::array< double, 4 > power   = { 1.0, 0.0, 0.0, 1.0 };
		double sum = 0.0, peak = 0.0;
		for( int n = 0; n < 10000; ++n )
		{
			const double norm = norm2( power );
			sum += norm;
			peak  = std::max( peak, norm );
			power = multiply( power, A );
		}
		const double d0    = std::hypot( uf - u0, vf - v0 );
		const double rho   = 6.0 * ulp;
		const double bound = d0 * peak + rho * sum;
		double worst       = 0.0;
		for( int chunk = 0; chunk < 10; ++chunk )
		{
			rig.Advance( 1000 );
			const Floats t = rig.State();
			for( size_t i = 0; i < t.size(); i += 2 )
				worst = std::max( worst, std::hypot( t[ i ] - u0, t[ i + 1 ] - v0 ) );
		}
		Check( worst <= bound,
		       fmt( "%dx%d: (u*, v*) = (%.6f, %.6f) at (0.05, 0.06): worst %.2e from it over 10 000 steps (bound %.2e: "
		            "%.1e x %.2f + 6 ULP x %.1f)", W, H, u0, v0, worst, bound, d0, peak, sum ) );
	}
	return 0;
}

//===========================================================================
// --ode
//===========================================================================
int runOde( const Perturb& perturb )
{
	std::printf( "\n=== ode: a uniform field follows the reaction; double RK4 at dt/32 the reference\n" );
	//The bound is the triangle inequality: |plugin - RK4| <= |Euler - RK4|
	//+ |plugin - Euler|. The first term is Euler's own discretisation error
	//at dt = 1, computed here in double along the same start. The second is
	//float rounding: at most 8 ULP a step (six operations, values under 1),
	//carried forward by the products of the Euler map's Jacobians A = I + J
	//along the double trajectory -- sum over m of ||A(n-1) ... A(m)|| 8 ULP.
	const double rho = 8.0 * 2.0 * kEps;
	struct Start
	{
		int pattern;
		double u, v;
	};
	const Start starts[] = { { static_cast< int >( Pattern::Coral ), 0.6, 0.3 }, { static_cast< int >( Pattern::Chaos ), 0.5, 0.25 } };
	const int N = 2000, every = 50;
	for( const Start& start : starts )
	{
		double F = 0.0, k = 0.0;
		PatternPoint( start.pattern, F, k );
		auto rk4 = [ & ]( double& u, double& v, double h ) {
			auto f = [ & ]( double a, double b, double& da, double& db ) { model::Reaction( a, b, F, k, da, db ); };
			double a1, b1, a2, b2, a3, b3, a4, b4;
			f( u, v, a1, b1 );
			f( u + 0.5 * h * a1, v + 0.5 * h * b1, a2, b2 );
			f( u + 0.5 * h * a2, v + 0.5 * h * b2, a3, b3 );
			f( u + h * a3, v + h * b3, a4, b4 );
			u += h * ( a1 + 2.0 * a2 + 2.0 * a3 + a4 ) / 6.0;
			v += h * ( b1 + 2.0 * b2 + 2.0 * b3 + b4 ) / 6.0;
		};
		const float u0 = static_cast< float >( start.u ), v0 = static_cast< float >( start.v );
		std::vector< double > refU( N + 1 ), refV( N + 1 ), eulerU( N + 1 ), eulerV( N + 1 ), rounding( N + 1, 0.0 );
		refU[ 0 ] = eulerU[ 0 ] = u0;
		refV[ 0 ] = eulerV[ 0 ] = v0;
		std::vector< std::array< double, 4 > > carried;//A(n-1) ... A(m), one for every m < n
		double eulerGap = 0.0;
		for( int n = 0; n < N; ++n )
		{
			double u = refU[ n ], v = refV[ n ];
			for( int i = 0; i < 32; ++i )
				rk4( u, v, model::kDt / 32.0 );
			refU[ n + 1 ] = u;
			refV[ n + 1 ] = v;
			double du, dv;
			model::Reaction( eulerU[ n ], eulerV[ n ], F, k, du, dv );
			eulerU[ n + 1 ] = eulerU[ n ] + model::kDt * du;
			eulerV[ n + 1 ] = eulerV[ n ] + model::kDt * dv;
			const std::array< double, 4 > A = eulerJacobian( eulerU[ n ], eulerV[ n ], F, k, model::kDt );
			carried.push_back( { 1.0, 0.0, 0.0, 1.0 } );
			double sum = 0.0;
			for( auto& m : carried )
			{
				m = multiply( A, m );
				sum += norm2( m );
			}
			rounding[ n + 1 ] = rho * sum;
			eulerGap          = std::max( eulerGap, std::hypot( eulerU[ n + 1 ] - u, eulerV[ n + 1 ] - v ) );
		}
		for( const auto& size : kRasters )
		{
			Rig rig( false );
			if( !frozenRig( rig, size.first, size.second, perturb ) )
				return 1;
			const int W = rig.GridW(), H = rig.GridH();
			rig.Set( PT_PATTERN, static_cast< float >( start.pattern ) );
			rig.plugin.LoadStateForTest( uniformState( W, H, u0, v0 ) );
			double worstRatio = 0.0, worstError = 0.0, boundThere = 0.0, worstRound = 0.0, roundBound = 0.0, spread = 0.0;
			bool finite = true;
			for( int n = every; n <= N; n += every )
			{
				rig.Advance( every );
				const Floats s = rig.State();
				double lo = 1e9, hi = -1e9;
				for( size_t i = 0; i < s.size(); i += 2 )
				{
					lo = std::min( lo, static_cast< double >( s[ i + 1 ] ) );
					hi = std::max( hi, static_cast< double >( s[ i + 1 ] ) );
				}
				spread             = std::max( spread, hi - lo );
				finite             = finite && std::isfinite( s[ 0 ] ) && std::isfinite( s[ 1 ] );
				const double gap   = std::hypot( eulerU[ n ] - refU[ n ], eulerV[ n ] - refV[ n ] );
				const double bound = gap + rounding[ n ];
				const double err   = std::hypot( s[ 0 ] - refU[ n ], s[ 1 ] - refV[ n ] );
				const double round = std::hypot( s[ 0 ] - eulerU[ n ], s[ 1 ] - eulerV[ n ] );
				if( !( err <= bound ) )
					finite = false;
				if( err / bound > worstRatio )
				{
					worstRatio = err / bound;
					worstError = err;
					boundThere = bound;
				}
				worstRound = std::max( worstRound, round );
				roundBound = std::max( roundBound, rounding[ n ] );
			}
			Check( finite && worstRatio <= 1.0 && spread == 0.0 && std::isfinite( roundBound ),
			       fmt( "%dx%d %s from (%.2f, %.2f): worst %.2e from RK4 against a bound of %.2e; from double Euler %.1e "
			            "(rounding bound %.1e); the field uniform to the bit",
			            W, H, PatternName( start.pattern ), start.u, start.v, worstError, boundThere, worstRound, roundBound ) );
		}
		std::printf( "  (%s: Euler at dt = 1 itself is up to %.3f from RK4; both end at (%.4f, %.2g))\n", PatternName( start.pattern ),
		             eulerGap, refU[ N ], refV[ N ] );
	}
	return 0;
}

//===========================================================================
// --diffusion
//===========================================================================
int runDiffusion( const Perturb& perturb )
{
	std::printf( "\n=== diffusion: F = k = 0, a one-cell spike spreads with variance 2 D t per axis\n" );
	const int n      = 200;
	const double ulp = 2.0 * kEps;
	//Each step rounds each cell about six times; the variance is a sum over
	//the cells, so its relative error grows at most like n x 6 ULP, doubled
	//for the second moment.
	const double tolerance = 2.0 * n * 6.0 * ulp;
	for( const auto& size : kRasters )
	{
		double var[ 2 ] = { 0.0, 0.0 };
		for( int c = 0; c < 2; ++c )
		{
			Rig rig( false );
			if( !frozenRig( rig, size.first, size.second, perturb ) )
				return 1;
			const int W = rig.GridW(), H = rig.GridH();
			rig.plugin.SetFeedKillOverrideForTest( true, 0.0, 0.0 );
			Floats s( static_cast< size_t >( W ) * H * 2, 0.0f );
			const int cx = W / 2, cy = H / 2;
			s[ ( static_cast< size_t >( cy ) * W + cx ) * 2 + c ] = 1.0f;
			rig.plugin.LoadStateForTest( s );
			rig.Advance( n );
			const Floats t = channel( rig.State(), c );
			double mass = 0.0, mx = 0.0, my = 0.0, vx = 0.0, vy = 0.0;
			bool finite = true;
			for( int y = 0; y < H; ++y )
				for( int x = 0; x < W; ++x )
				{
					const double m = t[ static_cast< size_t >( y ) * W + x ];
					finite         = finite && std::isfinite( m );
					mass += m;
					mx += m * ( x - cx );
					my += m * ( y - cy );
					vx += m * ( x - cx ) * ( x - cx );
					vy += m * ( y - cy ) * ( y - cy );
				}
			mx /= mass;
			my /= mass;
			vx = vx / mass - mx * mx;
			vy = vy / mass - my * my;
			const double D    = c == 0 ? model::kDu : model::kDv;
			const double want = 2.0 * D * model::kDt * n;
			const double ex = std::fabs( vx / want - 1.0 ), ey = std::fabs( vy / want - 1.0 );
			Check( finite && std::fabs( mass - 1.0 ) <= n * 6.0 * ulp && ex <= tolerance && ey <= tolerance,
			       fmt( "%dx%d %s: mass %.7f, variance x %.4f y %.4f against 2 D t = %.4f (%.1e, %.1e; tolerance %.1e)", W, H,
			            c == 0 ? "U" : "V", mass, vx, vy, want, ex, ey, tolerance ) );
			var[ c ] = 0.5 * ( vx + vy );
		}
		const double ratio = var[ 0 ] / var[ 1 ];
		Check( std::fabs( ratio - 2.0 ) <= 4.0 * tolerance,
		       fmt( "%dx%d: variance U / V = %.6f (Pearson's Du / Dv = 2; tolerance %.1e)", size.first, size.second, ratio, 4.0 * tolerance ) );
	}
	return 0;
}

//===========================================================================
// --stability
//===========================================================================
int runStability( const Perturb& perturb )
{
	std::printf( "\n=== stability: under the explicit bound, and bounded in [0, 1]\n" );
	runStabilityOffline( perturb );
	//The invariant region: with 1 - 4 Du - F >= 0 the U update is a convex
	//average plus F(1 - u) - u v^2, so u <= 1 is kept exactly; v >= 0 is kept
	//because v multiplies every term that can lower it. Allowed: one ULP.
	const double ulp = 2.0 * kEps;
	for( const auto& size : kRasters )
	{
		bool all = true;
		double lo = 1e9, hi = -1e9;
		for( int p = 0; p < static_cast< int >( Pattern::Count ); ++p )
		{
			Rig rig( false );
			if( !frozenRig( rig, size.first, size.second, perturb ) )
				return 1;
			rig.Set( PT_PATTERN, static_cast< float >( p ) );
			rig.Set( PT_SEED, static_cast< float >( Seed::NoiseField ) );
			rig.Render( 1 );//the Seed changed: a new field
			rig.Advance( 3000 );
			double l = 0.0, h = 0.0;
			const bool ok = finiteIn( rig.State(), -ulp, 1.0 + ulp, &l, &h );
			all           = all && ok;
			lo            = std::min( lo, l );
			hi            = std::max( hi, h );
			if( !ok )
				std::printf( "     %s: %.3e .. %.3e\n", PatternName( p ), l, h );
		}
		Check( all, fmt( "%dx%d: every regime from a noise field, 3000 steps: every value finite, in %.3g .. %.7g (bound 0 .. 1, one ULP)",
		                 size.first, size.second, lo, hi ) );
	}
	return 0;
}

//===========================================================================
// --fps
//===========================================================================
int runFps( const Perturb& perturb )
{
	std::printf( "\n=== fps: 10 s of a host at 60, 118 and 144 fps, Coral from the centre at 600 steps/s\n" );
	for( const auto& size : kRasters )
	{
		std::vector< long long > steps;
		std::vector< Stats > got;
		std::vector< Floats > fields;
		for( double fps : { 60.0, 118.0, 144.0 } )
		{
			Rig rig( false );
			if( !rig.Init( size.first, size.second ) )
				return 1;
			rig.plugin.SetTestFlagsForTest( perturb.flags );
			rig.Quiet();
			rig.fps = fps;
			rig.Set( PT_PATTERN, static_cast< float >( Pattern::Coral ) );
			rig.Set( PT_SEED, static_cast< float >( Seed::Centre ) );
			rig.Set( PT_SPEED, ParamFromSpeed( 600.0 ) );
			rig.Render( static_cast< int >( std::lround( 10.0 * fps ) ) + 1 );
			steps.push_back( rig.plugin.LastFrame().stepsTotal );
			fields.push_back( channel( rig.State(), 1 ) );
			got.push_back( stats( fields.back(), rig.GridW(), rig.GridH() ) );
		}
		long long lo = *std::min_element( steps.begin(), steps.end() ), hi = *std::max_element( steps.begin(), steps.end() );
		double areaSpread = 0.0, worst = 0.0;
		for( size_t i = 1; i < got.size(); ++i )
		{
			areaSpread = std::max( areaSpread, std::fabs( got[ i ].area / got[ 0 ].area - 1.0 ) );
			for( size_t c = 0; c < fields[ 0 ].size(); ++c )
				worst = std::max( worst, static_cast< double >( std::fabs( fields[ i ][ c ] - fields[ 0 ][ c ] ) ) );
		}
		//One step either way is the plan's rounding; the coral front moves
		//about 0.01 cells a step, so a step is far under 1% of the area.
		Check( hi - lo <= 1 && std::llabs( lo - 6000 ) <= 1 && areaSpread <= 0.01,
		       fmt( "%dx%d: steps %lld / %lld / %lld; V area %.4f / %.4f / %.4f (spread %.2f%%, bound 1%%), worst cell %.1e",
		            size.first, size.second, steps[ 0 ], steps[ 1 ], steps[ 2 ], got[ 0 ].area, got[ 1 ].area, got[ 2 ].area,
		            100.0 * areaSpread, worst ) );
	}
	return 0;
}

//===========================================================================
// --flat
//===========================================================================
int runFlat( const Perturb& perturb )
{
	std::printf( "\n=== flat: Relief of a flat field is the palette's own colour, under any lamp\n" );
	//On a GPU the palette's colour is two float mixes and the shade of a flat
	//field is 1 to within inversesqrt and a division: a few ULP (4.5e-8
	//measured here). Apple's software renderer is looser (2.2e-6 measured:
	//its inversesqrt is an estimate), and another rasteriser may be looser
	//still, so the bound is set by what a viewer can see: 1/4096, an eighth
	//of the half 8-bit step that would change a pixel -- and every 8-bit
	//value must be equal.
	const double bound = 1.0 / 4096.0;
	for( const auto& size : kRasters )
	{
		double worst  = 0.0;
		bool eightBit = true;
		int cases     = 0;
		Rig rig( false );
		if( !frozenRig( rig, size.first, size.second, perturb ) )
			return 1;
		const int W = rig.GridW(), H = rig.GridH();
		rig.Set( PT_LOOK, static_cast< float >( Look::Relief ) );
		for( int palette = 0; palette < static_cast< int >( Palette::Count ); ++palette )
			for( float v : { 0.0f, 0.07f, 0.2f, 0.33f } )
				for( const auto& lamp : { std::pair< double, double > { 135.0, 40.0 }, { 0.0, 5.0 }, { 250.0, 85.0 } } )
				{
					rig.Set( PT_PALETTE, static_cast< float >( palette ) );
					rig.Set( PT_LAMP_ANGLE, ParamFromLampAngle( lamp.first ) );
					rig.Set( PT_LAMP_HEIGHT, ParamFromLampHeight( lamp.second ) );
					rig.plugin.LoadStateForTest( uniformState( W, H, 0.5f, v ) );
					rig.Render( 1 );
					const PaletteStops p = Stops( palette );
					const double t       = std::clamp( static_cast< double >( v ) / 0.35, 0.0, 1.0 );
					auto stop            = [ & ]( const Rgb& a, const Rgb& b, double x, int c ) {
                        const double ca = c == 0 ? a.r : c == 1 ? a.g : a.b, cb = c == 0 ? b.r : c == 1 ? b.g : b.b;
                        return ca + ( cb - ca ) * x;
					};
					double want[ 3 ];
					for( int c = 0; c < 3; ++c )
						want[ c ] = ( t < 0.5 ? stop( p.bg, p.mid, 2.0 * t, c ) : stop( p.mid, p.ink, 2.0 * t - 1.0, c ) ) + perturb.flatSlack;
					const Floats out = rig.Output();
					for( size_t i = 0; i < out.size(); i += 4 )
						for( int c = 0; c < 3; ++c )
						{
							worst = std::max( worst, std::fabs( out[ i + c ] - want[ c ] ) );
							eightBit = eightBit && std::lround( out[ i + c ] * 255.0 ) == std::lround( want[ c ] * 255.0 );
						}
					++cases;
				}
		Check( worst <= bound && eightBit,
		       fmt( "%dx%d: %d fields (6 palettes, 4 levels of V, 3 lamps): worst %.2e from the palette (bound %.2e), "
		            "8-bit values %s", W, H, cases, worst, bound, eightBit ? "all equal" : "NOT all equal" ) );
	}
	return 0;
}

//===========================================================================
// --resize
//===========================================================================
int runResize( const Perturb& perturb )
{
	std::printf( "\n=== resize: a new raster or Sim Res resamples the pattern, it is not seeded again\n" );
	for( int how = 0; how < 2; ++how )
	{
		Rig rig( false );
		if( !rig.Init( 640, 360 ) )
			return 1;
		rig.plugin.SetTestFlagsForTest( perturb.flags );
		rig.Quiet();
		rig.Set( PT_PATTERN, static_cast< float >( Pattern::Fingerprint ) );
		rig.Render( 1 );
		rig.Advance( 8000 );
		const Floats before = channel( rig.State(), 1 );
		const int W = rig.GridW(), H = rig.GridH();
		const Stats a = stats( before, W, H );
		if( how == 0 )
			rig.Resize( 320, 180 );
		else
			rig.Set( PT_SIM_RES, static_cast< float >( SimRes::Half ) );
		rig.Render( 1 );
		const Floats after = channel( rig.State(), 1 );
		const int w = rig.GridW(), h = rig.GridH();
		//The old field, 2 x 2 means, against the new: a resampled pattern
		//agrees to within the bilinear read's own smoothing.
		double diff = 0.0;
		for( int y = 0; y < h; ++y )
			for( int x = 0; x < w; ++x )
			{
				const double m = 0.25 * ( before[ static_cast< size_t >( 2 * y ) * W + 2 * x ] + before[ static_cast< size_t >( 2 * y ) * W + 2 * x + 1 ]
				                          + before[ static_cast< size_t >( 2 * y + 1 ) * W + 2 * x ]
				                          + before[ static_cast< size_t >( 2 * y + 1 ) * W + 2 * x + 1 ] );
				diff += std::fabs( m - after[ static_cast< size_t >( y ) * w + x ] );
			}
		diff /= static_cast< double >( w * h );
		const int seeds = rig.plugin.LastFrame().seeds;
		Check( w == 320 && h == 180 && seeds == 1 && diff < 0.02,
		       fmt( "%s: %dx%d -> %dx%d cells, seeded %d time(s) (want 1), mean |V - the old field's 2x2 mean| %.4f (bound 0.02; "
		            "V area %.3f before)", how == 0 ? "raster 640x360 -> 320x180" : "Sim Res Full -> Half", W, H, w, h, seeds, diff, a.area ) );
	}
	return 0;
}

//===========================================================================
// --sync
//===========================================================================
int runSync( const Perturb& perturb )
{
	std::printf( "\n=== sync: Seed on Beat seeds on the host's beats, 10 s at 60 fps\n" );
	struct Case
	{
		const char* name;
		Beat mode;
		double bpm;
		long long want;
	};
	const Case cases[] = {
		{ "Beats at 120 BPM", Beat::Beats, 120.0, 20 }, { "Beats at 140 BPM", Beat::Beats, 140.0, 23 },
		{ "Bars at 120 BPM", Beat::Bars, 120.0, 5 },    { "Off at 120 BPM", Beat::Off, 120.0, 0 },
		{ "Beats, no transport (own 120)", Beat::Beats, 0.0, 20 },
	};
	double areaOff = -1.0, areaOn = -1.0;
	for( const Case& c : cases )
	{
		Rig rig( false );
		if( !rig.Init( 320, 180 ) )
			return 1;
		rig.plugin.SetTestFlagsForTest( perturb.flags );
		rig.Quiet();
		rig.Set( PT_SEED, static_cast< float >( Seed::Centre ) );
		rig.Set( PT_SEED_ON_BEAT, static_cast< float >( c.mode ) );
		rig.bpm = c.bpm;
		rig.Render( 601 );
		const FrameState& f = rig.plugin.LastFrame();
		const double area   = stats( channel( rig.State(), 1 ), rig.GridW(), rig.GridH() ).area;
		if( c.mode == Beat::Off )
			areaOff = area;
		if( c.mode == Beat::Beats && c.bpm == 120.0 )
			areaOn = area;
		const long long want = c.want + perturb.extraBeats;
		Check( f.beatsSeeded == want && f.blobsStamped == 3 * want,
		       fmt( "%-30s %lld beats seeded (want %lld), %lld blobs", c.name, f.beatsSeeded, want, f.blobsStamped ) );
	}
	Check( areaOn > areaOff, fmt( "the seeds land: V area %.4f with Beats, %.4f with Off", areaOn, areaOff ) );
	return 0;
}

//===========================================================================
// --state
//===========================================================================
int runState( const Perturb& )
{
	std::printf( "\n=== state: the host's GL state comes back as it went in\n" );
	for( bool over : { false, true } )
	{
		Rig rig( over );
		rig.Init( 320, 180 );
		rig.Set( PT_DRIP, 1.0f );
		GLuint vao = 0, dummy = 0;
		glGenVertexArrays( 1, &vao );
		glBindVertexArray( vao );
		glGenTextures( 1, &dummy );
		bool same = true;
		for( int i = 0; i < 3; ++i )
		{
			//FFGL hands over the default state (nothing bound) and wants it
			//back; a texture on unit 3, which no pass uses, must survive.
			glActiveTexture( GL_TEXTURE0 + 3 );
			glBindTexture( GL_TEXTURE_2D, dummy );
			glActiveTexture( GL_TEXTURE0 );
			glBindTexture( GL_TEXTURE_2D, 0 );
			glClearColor( 0.1f, 0.2f, 0.3f, 0.4f );
			glEnable( GL_BLEND );
			glBlendFunc( GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA );
			rig.plugin.SetTime( rig.frame / 60.0 );
			++rig.frame;
			glBindFramebuffer( GL_FRAMEBUFFER, rig.outputFBO );
			glViewport( 0, 0, 320, 180 );
			rig.plugin.ProcessOpenGL( &rig.process );
			GLint viewport[ 4 ], program, active, fbo, va, unit0, unit1, unit2, unit3, src, dst;
			GLfloat clear[ 4 ];
			glGetIntegerv( GL_VIEWPORT, viewport );
			glGetIntegerv( GL_CURRENT_PROGRAM, &program );
			glGetIntegerv( GL_ACTIVE_TEXTURE, &active );
			glGetIntegerv( GL_FRAMEBUFFER_BINDING, &fbo );
			glGetIntegerv( GL_VERTEX_ARRAY_BINDING, &va );
			glGetFloatv( GL_COLOR_CLEAR_VALUE, clear );
			glGetIntegerv( GL_BLEND_SRC_RGB, &src );
			glGetIntegerv( GL_BLEND_DST_RGB, &dst );
			glGetIntegerv( GL_TEXTURE_BINDING_2D, &unit0 );
			glActiveTexture( GL_TEXTURE1 );
			glGetIntegerv( GL_TEXTURE_BINDING_2D, &unit1 );
			glActiveTexture( GL_TEXTURE2 );
			glGetIntegerv( GL_TEXTURE_BINDING_2D, &unit2 );
			glActiveTexture( GL_TEXTURE3 );
			glGetIntegerv( GL_TEXTURE_BINDING_2D, &unit3 );
			glActiveTexture( GL_TEXTURE0 );
			same = same && viewport[ 2 ] == 320 && viewport[ 3 ] == 180 && program == 0 && active == GL_TEXTURE0
			       && fbo == static_cast< GLint >( rig.outputFBO ) && va == static_cast< GLint >( vao ) && clear[ 2 ] == 0.3f
			       && glIsEnabled( GL_BLEND ) && src == GL_SRC_ALPHA && dst == GL_ONE_MINUS_SRC_ALPHA && unit0 == 0
			       && unit1 == 0 && unit2 == 0 && unit3 == static_cast< GLint >( dummy ) && glGetError() == GL_NO_ERROR;
		}
		Check( same, fmt( "%s, 3 frames: viewport, program, framebuffer, vertex array, clear colour, blend, units 0-2 empty, unit 3 untouched, no GL error",
		                  over ? "Over" : "source" ) );
		glBindVertexArray( 0 );
		glDeleteVertexArrays( 1, &vao );
		glDeleteTextures( 1, &dummy );
	}
	return 0;
}

//===========================================================================
// --mix0
//===========================================================================
int runMix0( const Perturb& perturb )
{
	std::printf( "\n=== mix0: the Over at Mix 0 is the clip, bit for bit (alpha too), Over and Tint\n" );
	for( const auto& size : kRasters )
		for( int tint = 0; tint < 2; ++tint )
		{
			const Floats picture = portrait( size.first, size.second );
			Rig rig( true );
			rig.Init( size.first, size.second, &picture );
			rig.Set( PT_MIX, 0.0f );
			rig.Set( PT_TINT, static_cast< float >( tint ) );
			rig.Render( 5 );
			const Floats out = rig.Output();
			double worst     = 0.0;
			for( size_t i = 0; i < out.size(); ++i )
				worst = std::max( worst, std::fabs( out[ i ] - ( picture[ i ] + perturb.mixSlack ) ) );
			Check( worst == 0.0, fmt( "%dx%d %s: worst %.2e from the clip, every channel (bound 0)", size.first, size.second,
			                          tint ? "Tint" : "Over", worst ) );
		}
	return 0;
}

//===========================================================================
// --pearson: every named regime grows its own pattern.
//===========================================================================
constexpr int kPearsonSteps = 25000;

/// What a field looks like, measured at the half and at the end of a run,
/// and how much it still moves.
struct Regime
{
	Stats early, late;
	double moving = 0.0;///< mean |dv| a cell over the last 500 steps
	double lambda = 0.0, resolution = 0.0;
	int cells = 0;
};

/// The label a field earns: a decision list over the measured quantities.
/// Each threshold sits between regimes as measured at both rasters (the
/// table is in AGENTS.md); a label is one of Pearson's names, or "dead" /
/// "flooded" / "moving".
constexpr double kMovingFloor   = 0.02; ///< mean |dv| over 500 steps: static patterns stay under 0.008, Chaos and Waves over 0.03
constexpr double kChaosSpots    = 12.0; ///< moving fragments a 10 000 cells: Chaos 18-19, Waves' fronts 7
constexpr double kSpotCells     = 200.0;///< a spot regime's largest spot (about 50 cells at a 14-cell wavelength)
constexpr double kMitosisArea   = 0.10; ///< spots that divided fill 0.21 of the grid; spots that only hold their seeds, 0.02
constexpr double kHolesArea     = 0.62; ///< V everywhere but holes: 0.71; labyrinths 0.46-0.53
constexpr double kWormCells     = 5000.0;///< worms stay finite (largest 1300 cells); labyrinths span the grid
constexpr double kCoralArea     = 0.49; ///< Coral's labyrinth fills 0.53, Fingerprint's 0.46

std::string classify( const Regime& r )
{
	const Stats& s = r.late;
	if( s.area < 0.003 )
		return "dead";
	if( s.area > 0.97 )
		return "flooded";
	if( r.moving > kMovingFloor )
		return s.spots * 10000.0 / r.cells > kChaosSpots ? "Chaos" : "Waves";
	if( s.largestSpot < kSpotCells )
		return s.area > kMitosisArea ? "Mitosis" : "Spots";
	if( s.area > kHolesArea && s.spots == 1 )
		return "Holes";
	if( s.largestSpot < kWormCells )
		return "Worms";
	return s.area > kCoralArea ? "Coral" : "Fingerprint";
}

/// The Turing wavelength, where a regime has one: its stationary pattern's
/// spacing. Spots (sparse, the seeds' spacing), Chaos and Waves (moving
/// fronts) are measured and recorded, not held.
bool HasWavelength( int p )
{
	const Pattern q = static_cast< Pattern >( p );
	return q != Pattern::Spots && q != Pattern::Chaos && q != Pattern::Waves;
}
constexpr double kLambdaLow = 11.0, kLambdaHigh = 18.0;
bool LambdaHolds( int p, double lambda )
{
	return !HasWavelength( p ) || ( lambda >= kLambdaLow && lambda <= kLambdaHigh );
}
std::string LambdaBand( int p )
{
	return HasWavelength( p ) ? fmt( "%.0f..%.0f", kLambdaLow, kLambdaHigh ) : std::string( "(recorded, not held)" );
}

Regime grow( int pattern, int w, int h, const Perturb& perturb, Floats* field = nullptr )
{
	Regime r;
	Rig rig( false );
	if( !frozenRig( rig, w, h, perturb ) )
		return r;
	rig.Set( PT_PATTERN, static_cast< float >( pattern ) );
	const int W = rig.GridW(), H = rig.GridH();
	r.cells     = W * H;
	rig.Advance( kPearsonSteps / 2 );
	r.early = stats( channel( rig.State(), 1 ), W, H );
	rig.Advance( kPearsonSteps / 2 - 500 );
	const Floats before = channel( rig.State(), 1 );
	rig.Advance( 500 );
	const Floats v = channel( rig.State(), 1 );
	r.late         = stats( v, W, H );
	r.moving       = change( before, v );
	r.lambda       = wavelength( v, W, H, &r.resolution );
	if( field )
		*field = v;
	return r;
}

int runPearson( const Perturb& perturb )
{
	std::printf( "\n=== pearson: each named regime from Random Dots, %d steps, classified from its V field\n", kPearsonSteps );
	std::printf( "  %-22s %6s %5s %5s %5s %7s %7s %8s %6s  %s\n", "", "area", "early", "spots", "holes", "median", "largest", "moving", "lambda", "label" );
	std::vector< std::vector< double > > lambdas;
	for( const auto& size : kRasters )
	{
		lambdas.emplace_back();
		for( int p = 0; p < static_cast< int >( Pattern::Count ); ++p )
		{
			const Regime r      = grow( p, size.first, size.second, perturb );
			lambdas.back().push_back( r.lambda );
			const std::string l = classify( r );
			std::printf( "  %4dx%-4d %-12s %6.3f %5d %5d %5d %7.0f %7.0f %8.1e %6.1f  %s\n", size.first, size.second, PatternName( p ),
			             r.late.area, r.early.spots, r.late.spots, r.late.holes, r.late.medianSpot, r.late.largestSpot, r.moving, r.lambda, l.c_str() );
			Check( l == PatternName( p ) && LambdaHolds( p, r.lambda ),
			       fmt( "%dx%d %s: classified %s; wavelength %.1f cells (+-%.1f) in %s", size.first, size.second, PatternName( p ),
			            l.c_str(), r.lambda, r.resolution, LambdaBand( p ).c_str() ) );
		}
	}
	double worst = 0.0;
	for( int p = 0; p < static_cast< int >( Pattern::Count ); ++p )
		if( HasWavelength( p ) )
			worst = std::max( worst, std::fabs( lambdas[ 1 ][ p ] / lambdas[ 0 ][ p ] - 1.0 ) );
	Check( worst <= 0.10, fmt( "the wavelength is the model's, not the raster's: 640x360 and 320x180 agree to %.1f%% (bound 10%%)", 100.0 * worst ) );
	return 0;
}

//===========================================================================
// --negative: every check, against a wrong model.
//===========================================================================
int runNegative()
{
	struct Case
	{
		const char* name;
		std::function< int( const Perturb& ) > run;
		Perturb perturb;
		const char* what;
	};
	std::vector< Case > cases;
	auto add = [ & ]( const char* name, std::function< int( const Perturb& ) > run, auto edit, const char* what ) {
		Perturb p;
		edit( p );
		cases.push_back( { name, run, p, what } );
	};
	add( "diffusion", runDiffusion, []( Perturb& p ) { p.flags = kTestDuEqualsDv; }, "the plugin: Dv = Du" );
	add( "pearson", runPearson, []( Perturb& p ) { p.flags = kTestDuEqualsDv; }, "the plugin: Dv = Du (no Turing patterns)" );
	add( "ode", runOde, []( Perturb& p ) { p.flags = kTestSwapFK; }, "the plugin: F and k swapped" );
	add( "pearson", runPearson, []( Perturb& p ) { p.flags = kTestSwapFK; }, "the plugin: F and k swapped" );
	add( "ode", runOde, []( Perturb& p ) { p.flags = kTestNoFeed; }, "the plugin: no feed term" );
	add( "steady", runSteady, []( Perturb& p ) { p.flags = kTestNoFeed; }, "the plugin: no feed term" );
	add( "stability", runStability, []( Perturb& p ) { p.flags = kTestDoubleDt; }, "the plugin: dt doubled" );
	add( "ode", runOde, []( Perturb& p ) { p.flags = kTestDoubleDt; }, "the plugin: dt doubled" );
	add( "steady", runSteady, []( Perturb& p ) { p.flags = kTestWrongLaplacian; }, "the plugin: Laplacian centre -3.5" );
	add( "diffusion", runDiffusion, []( Perturb& p ) { p.flags = kTestWrongLaplacian; }, "the plugin: Laplacian centre -3.5" );
	add( "fps", runFps, []( Perturb& p ) { p.flags = kTestPerFrameSteps; }, "the plugin: Speed in steps a frame (at 60)" );
	add( "resize", runResize, []( Perturb& p ) { p.flags = kTestClearOnResize; }, "the plugin: a resize seeds afresh" );
	add( "flat", runFlat, []( Perturb& p ) { p.flatSlack = 1.0 / 255.0; }, "expect the palette one 8-bit step brighter" );
	add( "mix0", runMix0, []( Perturb& p ) { p.mixSlack = 1.0 / 4096.0; }, "expect the clip 1/4096 brighter" );
	add( "sync", runSync, []( Perturb& p ) { p.extraBeats = 1; }, "expect one more beat" );

	std::printf( "\n=== negative: %zu wrong models, each must FAIL its check\n", cases.size() );
	int caught = 0;
	for( const Case& c : cases )
	{
		const int before = g_failures;
		std::FILE* saved = stdout;
		stdout           = std::fopen( "/dev/null", "w" );
		c.run( c.perturb );
		std::fclose( stdout );
		stdout            = saved;
		const bool failed = g_failures > before;
		g_failures        = before;
		std::printf( "  %s  --%-10s %s\n", failed ? "ok  " : "MISS", c.name, c.what );
		std::fflush( stdout );
		if( failed )
			++caught;
	}
	std::printf( "\n  %d of %zu wrong models caught\n", caught, cases.size() );
	if( caught != static_cast< int >( cases.size() ) )
		++g_failures;
	return 0;
}

//===========================================================================
// --bench
//===========================================================================
int runBench()
{
	std::printf( "\n=== bench: ms a frame, glFinish both sides, 20 warm-up frames then 60 at 60 fps\n" );
	std::printf( "  %-34s %9s %9s %9s\n", "", "720p", "1080p", "4K" );
	struct Row
	{
		const char* name;
		bool over;
		std::vector< std::pair< unsigned int, float > > set;
	};
	const Row rows[] = {
		{ "source, defaults (Half, 25 st/fr)", false, {} },
		{ "source, Full, 6000 st/s (100 st/fr)", false, { { PT_SIM_RES, 0.0f }, { PT_SPEED, 1.0f } } },
		{ "source, Quarter, Ink", false, { { PT_SIM_RES, 2.0f }, { PT_LOOK, 0.0f } } },
		{ "Over, defaults", true, {} },
	};
	for( const Row& row : rows )
	{
		std::printf( "  %-34s", row.name );
		for( const auto& size : { std::pair< int, int > { 1280, 720 }, { 1920, 1080 }, { 3840, 2160 } } )
		{
			Rig rig( row.over );
			rig.Init( size.first, size.second );
			for( const auto& s : row.set )
				rig.Set( s.first, s.second );
			rig.Render( 20 );
			glFinish();
			const auto start = std::chrono::steady_clock::now();
			rig.Render( 60 );
			glFinish();
			const double ms = std::chrono::duration< double, std::milli >( std::chrono::steady_clock::now() - start ).count() / 60.0;
			std::printf( " %9.2f", ms );
			std::fflush( stdout );
		}
		std::printf( "\n" );
	}
	return 0;
}
// through. Raw RGBA, top row first, on the synthetic 60 fps clock, with a
// transport at --bpm (120 unless told otherwise; 0 sends none). --pipe reads
// a frame from stdin for every frame it writes (the Over's clip; the source
// reads it and only keeps the pace); --film N renders N frames (the Over on
// the harness's portrait, swaying).
//===========================================================================
using Track = std::vector< std::pair< int, float > >;

struct Cue
{
	Track track;
	bool ramp = true;
};

bool stepsBetweenCues( unsigned int type )
{
	return type == FF_TYPE_OPTION || type == FF_TYPE_BOOLEAN || type == FF_TYPE_EVENT || type == FF_TYPE_INTEGER;
}

float valueAt( const Track& track, int frame, bool ramp )
{
	if( frame <= track.front().first )
		return track.front().second;
	if( frame >= track.back().first )
		return track.back().second;
	for( size_t i = 0; i + 1 < track.size(); ++i )
	{
		const auto& a = track[ i ];
		const auto& b = track[ i + 1 ];
		if( frame >= a.first && frame < b.first )
		{
			if( !ramp )
				return a.second;
			const float t = static_cast< float >( frame - a.first ) / static_cast< float >( b.first - a.first );
			return a.second + ( b.second - a.second ) * t;
		}
	}
	return track.back().second;
}

/// A cue line is `frame  Name  value`: the name is the longest run of words
/// that is a parameter, the rest its value -- a number, or an option's
/// element by name. Anything else is refused, never read as 0.
bool bindScript( CorallinePlugin& plugin, std::istream& in, const std::string& path, std::map< unsigned int, Cue >& out, std::string& error )
{
	const std::vector< NamedParameter > known = listParameters( plugin );
	std::string line;
	int lineNumber = 0;
	while( std::getline( in, line ) )
	{
		++lineNumber;
		const size_t hash = line.find( '#' );
		if( hash != std::string::npos )
			line.erase( hash );
		std::istringstream words( line );
		int frame = 0;
		if( !( words >> frame ) )
			continue;
		std::vector< std::string > parts;
		std::string word;
		while( words >> word )
			parts.push_back( word );
		const NamedParameter* found = nullptr;
		size_t used                 = 0;
		for( size_t n = parts.size() > 0 ? parts.size() - 1 : 0; n >= 1 && found == nullptr; --n )
		{
			std::string name = parts[ 0 ];
			for( size_t i = 1; i < n; ++i )
				name += " " + parts[ i ];
			for( const NamedParameter& p : known )
				if( p.name == name )
				{
					found = &p;
					used  = n;
				}
		}
		if( found == nullptr )
		{
			error = path + ":" + std::to_string( lineNumber ) + ": names no parameter (try --list)";
			return false;
		}
		std::string value = parts[ used ];
		for( size_t i = used + 1; i < parts.size(); ++i )
			value += " " + parts[ i ];
		float v      = 0.0f;
		bool matched = false;
		if( found->type == FF_TYPE_OPTION )
			for( unsigned int e = 0; e < plugin.GetNumParamElements( found->index ); ++e )
				if( value == plugin.GetParamElementName( found->index, e ) )
				{
					v       = static_cast< float >( e );
					matched = true;
				}
		if( !matched )
		{
			char* end = nullptr;
			v         = std::strtof( value.c_str(), &end );
			if( value.empty() || end == value.c_str() || *end != '\0' )
			{
				error = path + ":" + std::to_string( lineNumber ) + ": '" + value + "' is not a number" +
				        ( found->type == FF_TYPE_OPTION ? " or an option of " + found->name : "" );
				return false;
			}
		}
		Cue& cue = out[ found->index ];
		cue.ramp = !stepsBetweenCues( found->type );
		cue.track.emplace_back( frame, v );
	}
	for( auto& entry : out )
		std::stable_sort( entry.second.track.begin(), entry.second.track.end(),
		                  []( const std::pair< int, float >& a, const std::pair< int, float >& b ) { return a.first < b.first; } );
	return true;
}

int runPipe( bool over, int width, int height, double bpm, const std::string& scriptPath, int count, bool readStdin,
             const std::vector< std::string >& settings )
{
	Rig rig( over );
	if( !rig.Init( width, height ) )
		return 1;
	rig.bpm    = bpm;
	rig.moving = over && !readStdin;
	for( const std::string& setting : settings )
	{
		std::string error;
		if( !applySetting( rig.plugin, setting, error ) )
		{
			std::fprintf( stderr, "--set %s: %s\n", setting.c_str(), error.c_str() );
			return 2;
		}
	}
	std::map< unsigned int, Cue > automation;
	if( !scriptPath.empty() )
	{
		std::ifstream file( scriptPath );
		std::string error;
		if( !file )
			error = "cannot open " + scriptPath;
		else
			bindScript( rig.plugin, file, scriptPath, automation, error );
		if( !error.empty() )
		{
			std::fprintf( stderr, "%s\n", error.c_str() );
			return 2;
		}
	}

	Bytes in( static_cast< size_t >( width ) * height * 4 );
	Floats picture( in.size() );
	for( int index = 0; readStdin || index < count; ++index )
	{
		if( readStdin )
		{
			size_t filled = 0;
			while( filled < in.size() )
			{
				const ssize_t got = read( STDIN_FILENO, in.data() + filled, in.size() - filled );
				if( got <= 0 )
					break;
				filled += static_cast< size_t >( got );
			}
			//A partial frame is the end of the stream, never a frame.
			if( filled < in.size() )
			{
				if( filled > 0 )
					std::fprintf( stderr, "partial frame at the end (%zu of %zu bytes): dropped\n", filled, in.size() );
				break;
			}
			if( over )
			{
				for( int y = 0; y < height; ++y )
					for( int x = 0; x < width * 4; ++x )
						picture[ static_cast< size_t >( height - 1 - y ) * width * 4 + x ] = in[ static_cast< size_t >( y ) * width * 4 + x ] / 255.0f;
				rig.Upload( picture );
			}
		}
		//A track does nothing before its first key: a press cued at frame 30
		//must not be held from frame 0.
		for( const auto& cue : automation )
			if( index >= cue.second.track.front().first || cue.second.ramp )
				rig.plugin.SetFloatParameter( cue.first, valueAt( cue.second.track, index, cue.second.ramp ) );
		if( !rig.Render( 1 ) )
			return 1;

		const Floats out = rig.Output();
		Bytes bytes( in.size() );
		for( int y = 0; y < height; ++y )
			for( int x = 0; x < width * 4; ++x )
				bytes[ static_cast< size_t >( y ) * width * 4 + x ] = static_cast< unsigned char >(
					std::lround( std::clamp( out[ static_cast< size_t >( height - 1 - y ) * width * 4 + x ], 0.0f, 1.0f ) * 255.0f ) );
		size_t written = 0;
		while( written < bytes.size() )
		{
			const ssize_t put = write( STDOUT_FILENO, bytes.data() + written, bytes.size() - written );
			//The reader has gone. SIGPIPE is ignored in main(), so this is
			//EPIPE and not a silent 141: say so and stop.
			if( put <= 0 )
			{
				std::fprintf( stderr, "stdout closed at frame %d\n", index );
				return 1;
			}
			written += static_cast< size_t >( put );
		}
	}
	return 0;
}


} // namespace

int main( int argc, char** argv )
{
	std::string outPath = "/tmp/coralline.png";
	std::vector< std::string > settings;
	int width = 1280, height = 720, frames = 3, warm = 0;
	bool over = false, beat = false, moving = false;
	double bpm = 120.0;
	int filmFrames = 0;
	std::string mode, scriptPath;

	for( int i = 1; i < argc; ++i )
	{
		const std::string argument = argv[ i ];
		const bool hasNext         = i + 1 < argc;
		if( argument == "--help" || argument == "-h" )
		{
			std::printf( "cltest -- render Coralline offline and measure its reaction\n\n"
			             "  --out PATH        render and write a PNG here (default /tmp/coralline.png)\n"
			             "  --over            the Over (SW Coral Over), on the harness's portrait\n"
			             "  --size WxH        render size (default 1280x720)\n"
			             "  --frames N        frames before reading back (default 3), at 60 fps\n"
			             "  --warm N          N steps of the model after the first frame, before the rest\n"
			             "  --beat            drive a 120 BPM transport\n"
			             "  --moving          the Over's portrait sways side to side, once a second\n"
			             "  --set \"Name=V\"    a parameter by name; an option by number or element name\n"
			             "  --list            every parameter, kind and default, then exit\n"
			             "  --pipe            raw RGBA frames in on stdin, out on stdout (the Over's clip)\n"
			             "  --film N          N frames, raw RGBA on stdout (the Over on its swaying portrait)\n"
			             "  --script PATH     cues for --pipe/--film: 'frame Name value', ramped (options step)\n"
			             "  --bpm N           --pipe/--film's transport (default 120; 0 sends none)\n\n"
			             "  --offline --steady --ode --diffusion --stability --pearson --fps --flat --resize\n"
			             "  --sync --state --mix0 --negative --bench\n" );
			return 0;
		}
		else if( argument == "--out" && hasNext )
			outPath = argv[ ++i ];
		else if( argument == "--set" && hasNext )
			settings.push_back( argv[ ++i ] );
		else if( argument == "--frames" && hasNext )
			frames = std::max( 1, std::atoi( argv[ ++i ] ) );
		else if( argument == "--warm" && hasNext )
			warm = std::max( 0, std::atoi( argv[ ++i ] ) );
		else if( argument == "--over" )
			over = true;
		else if( argument == "--beat" )
			beat = true;
		else if( argument == "--moving" )
			moving = true;
		else if( argument == "--list" )
			mode = "list";
		else if( argument == "--pipe" )
			mode = "pipe";
		else if( argument == "--film" && hasNext )
		{
			mode       = "film";
			filmFrames = std::max( 1, std::atoi( argv[ ++i ] ) );
		}
		else if( argument == "--script" && hasNext )
			scriptPath = argv[ ++i ];
		else if( argument == "--bpm" && hasNext )
			bpm = std::strtod( argv[ ++i ], nullptr );
		else if( argument == "--size" && hasNext )
		{
			const std::string value = argv[ ++i ];
			const size_t cross      = value.find( 'x' );
			if( cross == std::string::npos || std::sscanf( value.c_str(), "%dx%d", &width, &height ) != 2 || width <= 0 || height <= 0 )
			{
				std::fprintf( stderr, "--size wants WxH, not '%s'\n", value.c_str() );
				return 2;
			}
		}
		else if( argument.rfind( "--", 0 ) == 0
		         && std::set< std::string > { "offline", "steady", "ode", "diffusion", "stability", "pearson", "fps", "flat", "resize",
		                                      "sync", "state", "mix0", "negative", "bench" }
		                .count( argument.substr( 2 ) ) )
			mode = argument.substr( 2 );
		else
		{
			std::fprintf( stderr, "unknown argument '%s' (try --help)\n", argument.c_str() );
			return 2;
		}
	}

	if( mode == "list" )
	{
		CorallinePlugin plugin( over );
		std::printf( "%-3s %-16s %-9s %s\n", "id", "name", "kind", "default" );
		for( const NamedParameter& p : listParameters( plugin ) )
		{
			std::string extra;
			if( p.type == FF_TYPE_OPTION )
			{
				extra = "  (";
				for( unsigned int e = 0; e < plugin.GetNumParamElements( p.index ); ++e )
					extra += std::string( e ? ", " : "" ) + plugin.GetParamElementName( p.index, e );
				extra += ")";
			}
			const char* display = plugin.GetParameterDisplay( p.index );
			std::printf( "%-3u %-16s %-9s %.4f  %s%s\n", p.index, p.name.c_str(), kindName( p.type ), p.value,
			             display && p.type != FF_TYPE_TEXT ? display : "", extra.c_str() );
		}
		return 0;
	}
	if( mode == "offline" )
	{
		runOffline( Perturb {} );
		std::printf( "\n  %s\n", g_failures == 0 ? "PASS" : "FAIL" );
		return g_failures == 0 ? 0 : 1;
	}

	//A reader that hangs up must end --pipe/--film with exit 1 and a message,
	//not SIGPIPE's silent 141: ignored here, the write fails with EPIPE.
	std::signal( SIGPIPE, SIG_IGN );

	CGLContextObj context = createContext();
	if( context == nullptr )
	{
		std::fprintf( stderr, "could not create an OpenGL 4.1 core context\n" );
		return 1;
	}

	int result = 0;
	const Perturb none;
	if( mode == "pipe" || mode == "film" )
		result = runPipe( over, width, height, bpm, scriptPath, mode == "film" ? filmFrames : 0, mode == "pipe", settings );
	else if( mode.empty() )
	{
		Rig rig( over );
		if( !rig.Init( width, height ) )
			result = 1;
		else
		{
			rig.beat   = beat;
			rig.moving = moving;
			for( const std::string& setting : settings )
			{
				std::string error;
				if( !applySetting( rig.plugin, setting, error ) )
				{
					std::fprintf( stderr, "--set %s: %s\n", setting.c_str(), error.c_str() );
					return 2;
				}
			}
			if( !rig.Render( 1 ) || ( warm > 0 && !rig.Advance( warm ) ) || ( frames > 1 && !rig.Render( frames - 1 ) ) )
				result = 1;
			else if( writePng( outPath, width, height, rig.Output() ) )
				std::printf( "wrote %s -- %s, %dx%d, %d frames\n", outPath.c_str(), over ? "Over" : "source", width, height, frames );
			else
				result = 1;
		}
	}
	else
	{
		static const std::map< std::string, int ( * )( const Perturb& ) > checks = {
			{ "steady", runSteady }, { "ode", runOde }, { "diffusion", runDiffusion }, { "stability", runStability },
			{ "pearson", runPearson }, { "fps", runFps }, { "flat", runFlat }, { "resize", runResize },
			{ "sync", runSync }, { "state", runState }, { "mix0", runMix0 },
		};
		if( checks.count( mode ) )
			checks.at( mode )( none );
		else if( mode == "negative" )
			runNegative();
		else if( mode == "bench" )
			runBench();
		if( mode != "bench" )
			std::printf( "\n  %s\n", g_failures == 0 ? "PASS" : "FAIL" );
		result = g_failures == 0 ? 0 : 1;
	}

	CGLSetCurrentContext( nullptr );
	CGLDestroyContext( context );
	return result;
}
