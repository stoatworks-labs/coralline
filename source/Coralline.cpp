#include "Coralline.h"

#include "Diag.h"
#include "GLState.h"
#include "Model.h"
#include "Shaders.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

using namespace ffglex;

namespace coralline
{
namespace
{
constexpr double kPi = 3.14159265358979323846;

std::string glStringOrUnknown( GLenum name )
{
	const GLubyte* value = glGetString( name );
	return value ? reinterpret_cast< const char* >( value ) : "unknown";
}

double wallSeconds()
{
	using namespace std::chrono;
	static const steady_clock::time_point start = steady_clock::now();
	return duration_cast< duration< double > >( steady_clock::now() - start ).count();
}

constexpr int kClockVotes = 4;
/// Host seconds. A bigger forward step, or any backward one, is a jump -- a
/// clip trigger or a scrub -- and no time passes across it.
constexpr double kMaxFrameDelta = 1.0;
/// A fresh seed blob (Seed on Beat, Drip): radius in cells.
constexpr double kBlobRadius = 5.0;
/// Blobs dropped on each beat (or bar).
constexpr int kBeatBlobs = 3;
constexpr int kMaxBlobs  = 8;
/// The smallest grid side: below it there is no room for a pattern.
constexpr int kMinGrid = 8;
/// Relief: a cell at t = 1 stands this many cells tall.
constexpr double kReliefCells = 4.0;
/// Feed From Clip at 1: how much a change of luma of 1 a frame moves a cell
/// to the seed state.
constexpr double kFeedGain = 8.0;


uint32_t hashU32( uint32_t v )
{
	uint32_t state = v * 747796405u + 2891336453u;
	uint32_t word  = ( ( state >> ( ( state >> 28u ) + 4u ) ) ^ state ) * 277803737u;
	return ( word >> 22u ) ^ word;
}
double hash01( uint32_t v )
{
	return hashU32( v ) / 4294967296.0;
}

GLint location( FFGLShader& shader, const char* name )
{
	return glGetUniformLocation( shader.GetGLID(), name );
}
void setInt( FFGLShader& shader, const char* name, int value )
{
	glUniform1i( location( shader, name ), value );
}
void setUint( FFGLShader& shader, const char* name, unsigned int value )
{
	glUniform1ui( location( shader, name ), value );
}
void setFloat( FFGLShader& shader, const char* name, double value )
{
	glUniform1f( location( shader, name ), static_cast< float >( value ) );
}
void setVec2( FFGLShader& shader, const char* name, double x, double y )
{
	glUniform2f( location( shader, name ), static_cast< float >( x ), static_cast< float >( y ) );
}
void setIvec2( FFGLShader& shader, const char* name, int x, int y )
{
	glUniform2i( location( shader, name ), x, y );
}
void setVec3( FFGLShader& shader, const char* name, double x, double y, double z )
{
	glUniform3f( location( shader, name ), static_cast< float >( x ), static_cast< float >( y ), static_cast< float >( z ) );
}
void setVec4( FFGLShader& shader, const char* name, double x, double y, double z, double w )
{
	glUniform4f( location( shader, name ), static_cast< float >( x ), static_cast< float >( y ), static_cast< float >( z ),
	             static_cast< float >( w ) );
}
void setColour( FFGLShader& shader, const char* name, const Rgb& c )
{
	setVec3( shader, name, c.r, c.g, c.b );
}

void bindUnit( int unit, GLuint texture )
{
	glActiveTexture( static_cast< GLenum >( GL_TEXTURE0 + unit ) );
	glBindTexture( GL_TEXTURE_2D, texture );
	glActiveTexture( GL_TEXTURE0 );
}

/// Unbind units 0 .. count-1 and leave unit 0 active: the host gets its
/// context back with none of our textures in it.
void unbindUnits( int count )
{
	for( int unit = count - 1; unit >= 0; --unit )
	{
		glActiveTexture( static_cast< GLenum >( GL_TEXTURE0 + unit ) );
		glBindTexture( GL_TEXTURE_2D, 0 );
	}
	glActiveTexture( GL_TEXTURE0 );
}

void drawInto( PassBuffer& buffer )
{
	glBindFramebuffer( GL_FRAMEBUFFER, buffer.GetGLID() );
	glViewport( 0, 0, static_cast< GLsizei >( buffer.GetWidth() ), static_cast< GLsizei >( buffer.GetHeight() ) );
}
} // namespace

static_assert( PT_COUNT - PT_ABOUT_TEXT == stoatworks::about::kParamCount,
               "the About run no longer matches StoatworksAbout.h" );

//---------------------------------------------------------------------------
CorallinePlugin::CorallinePlugin( bool effect ) :
	isEffect( effect ),
	hostOrder( HostOrder( effect ) )
{
	SetMinInputs( isEffect ? 1 : 0 );
	SetMaxInputs( isEffect ? 1 : 0 );
	SetTimeSupported( true );

	std::fill( std::begin( idToHost ), std::end( idToHost ), -1 );
	for( size_t i = 0; i < hostOrder.size(); ++i )
		idToHost[ hostOrder[ i ] ] = static_cast< int >( i );

	//-------------------------------------------------------------------
	// Defaults FIRST, every one, before a single declaration: the SDK's
	// instantiate sweep pushes the DECLARED defaults into every instance.
	//
	// The source: Coral from scattered seeds, in relief, the Coral palette.
	// The Over: the clip's luma between Mitosis (dark) and Coral (light),
	// its motion feeding V, in ink over the clip.
	//-------------------------------------------------------------------
	params[ PT_PATTERN ]       = static_cast< float >( Pattern::Coral );
	params[ PT_FINE_FEED ]     = ParamFromFine( 0.0 );
	params[ PT_FINE_KILL ]     = ParamFromFine( 0.0 );
	params[ PT_MAP ]           = static_cast< float >( isEffect ? Map::ClipLuma : Map::Uniform );
	params[ PT_MAP_AMOUNT ]    = 1.0f;
	params[ PT_MAP_ANGLE ]     = ParamFromMapAngle( 0.0 );
	params[ PT_SPEED ]         = ParamFromSpeed( 1500.0 );
	params[ PT_SIM_RES ]       = static_cast< float >( SimRes::Half );
	params[ PT_SCALE ]         = ParamFromScale( 1.0 );
	params[ PT_SEED ]          = static_cast< float >( Seed::RandomDots );
	params[ PT_RESET ]         = 0.0f;
	params[ PT_SEED_ON_BEAT ]  = static_cast< float >( Beat::Off );
	params[ PT_DRIP ]          = ParamFromDrip( 0.0 );
	params[ PT_LOOK ]          = static_cast< float >( isEffect ? Look::Ink : Look::Relief );
	params[ PT_PALETTE ]       = static_cast< float >( Palette::Coral );
	params[ PT_HUE ]           = 0.0f;
	params[ PT_EDGE ]          = 0.3f;
	params[ PT_LAMP_ANGLE ]    = ParamFromLampAngle( 135.0 );
	params[ PT_LAMP_HEIGHT ]   = ParamFromLampHeight( 40.0 );
	params[ PT_CONTOURS ]      = 8.0f;
	params[ PT_INVERT ]        = 0.0f;
	params[ PT_PATTERN_DARK ]  = static_cast< float >( Pattern::Mitosis );
	params[ PT_PATTERN_LIGHT ] = static_cast< float >( Pattern::Coral );
	params[ PT_FEED_FROM_CLIP ] = 0.3f;
	params[ PT_BLUR ]          = ParamFromBlur( 0.01 );
	params[ PT_TINT ]          = isEffect ? 1.0f : 0.0f;
	params[ PT_MIX ]           = 1.0f;

	auto option = [ this ]( unsigned int host, const char* name, float value, int count, auto nameOf ) {
		SetOptionParamInfo( host, name, static_cast< unsigned int >( count ), value );
		for( int i = 0; i < count; ++i )
			SetParamElementInfo( host, static_cast< unsigned int >( i ), nameOf( i ), static_cast< float >( i ) );
	};
	for( unsigned int host = 0; host < hostOrder.size(); ++host )
	{
		const unsigned int id = hostOrder[ host ];
		const char* name      = NameOf( id );
		switch( id )
		{
		case PT_PATTERN:
		case PT_PATTERN_DARK:
		case PT_PATTERN_LIGHT: option( host, name, params[ id ], static_cast< int >( Pattern::Count ), PatternName ); break;
		case PT_MAP: option( host, name, params[ id ], MapCount( isEffect ), MapName ); break;
		case PT_SIM_RES: option( host, name, params[ id ], static_cast< int >( SimRes::Count ), SimResName ); break;
		case PT_SEED: option( host, name, params[ id ], static_cast< int >( Seed::Count ), SeedName ); break;
		case PT_SEED_ON_BEAT: option( host, name, params[ id ], static_cast< int >( Beat::Count ), BeatName ); break;
		case PT_LOOK: option( host, name, params[ id ], static_cast< int >( Look::Count ), LookName ); break;
		case PT_PALETTE: option( host, name, params[ id ], static_cast< int >( Palette::Count ), PaletteName ); break;
		case PT_CONTOURS:
			//Only FF_TYPE_STANDARD has its default clamped into 0..1, so an
			//integer is declared with its real default and range.
			SetParamInfo( host, name, FF_TYPE_INTEGER, params[ id ] );
			SetParamRange( host, static_cast< float >( kMinContours ), static_cast< float >( kMaxContours ) );
			break;
		case PT_RESET: SetParamInfo( host, name, FF_TYPE_EVENT, false ); break;
		case PT_INVERT:
		case PT_TINT: SetParamInfo( host, name, FF_TYPE_BOOLEAN, params[ id ] > 0.5f ); break;
		case PT_ABOUT_TEXT: SetParamInfo( host, "About", FF_TYPE_TEXT, stoatworks::about::defaultText() ); break;
		default:
			if( id > PT_ABOUT_TEXT )
				SetParamInfo( host, stoatworks::about::buttons()[ id - PT_ABOUT_TEXT - 1 ].label, FF_TYPE_EVENT, false );
			else
				SetParamInfo( host, name, FF_TYPE_STANDARD, params[ id ] );
			break;
		}
		SetParamGroup( host, GroupOf( id ) );
	}
}

//---------------------------------------------------------------------------
FFResult CorallinePlugin::InitGL( const FFGLViewportStruct* vp )
{
	diag::init();
	diag::info( std::string( "GL vendor=" ) + glStringOrUnknown( GL_VENDOR ) + " renderer="
	            + glStringOrUnknown( GL_RENDERER ) + " version=" + glStringOrUnknown( GL_VERSION ) );

	using namespace shaders;
	const std::string quadVertex = Assemble( false, { kQuadVertex } );
	struct Stage
	{
		FFGLShader* shader;
		std::string fragment;
		const char* name;
		bool needed;
	};
	const Stage stages[] = {
		{ &seedShader, Assemble( false, { kHash, kSeedFragment } ), "seed", true },
		{ &stepShader, Assemble( isEffect, { kStepFragment } ), "step", true },
		{ &stampShader, Assemble( isEffect, { kStampFragment } ), "stamp", true },
		{ &resampleShader, Assemble( false, { kResampleFragment } ), "resample", true },
		{ &renderShader, Assemble( isEffect, { kRenderFragment } ), "render", true },
		{ &lumaShader, Assemble( false, { kLumaFragment } ), "luma", isEffect },
		{ &blurShader, Assemble( false, { kBlurFragment } ), "blur", isEffect },
	};
	for( const Stage& stage : stages )
	{
		if( !stage.needed || stage.shader->Compile( quadVertex.c_str(), stage.fragment.c_str() ) )
			continue;
		diag::error( std::string( "the " ) + stage.name + " shader failed to compile - the plugin will do nothing" );
		FFGLLog::LogToHost( "Coralline: shader failed to compile" );
		DeInitGL();
		return FF_FAIL;
	}
	if( !quad.Initialise() )
	{
		diag::error( "quad geometry failed to initialise" );
		DeInitGL();
		return FF_FAIL;
	}
	seedPending = true;
	lumaValid   = false;
	diag::info( isEffect ? "initialised (Over)" : "initialised (source)" );
	return CFFGLPlugin::InitGL( vp );
}

//---------------------------------------------------------------------------
void CorallinePlugin::UpdateClock()
{
	const double wallNow = wallSeconds();
	if( wallStart < 0.0 )
		wallStart = wallNow;
	const double raw = hostTime;

	//Resolume sends milliseconds through SetTime and harnesses send seconds:
	//vote on the unit against the wall clock (rosette's code, via fanfold),
	//and run on the wall clock until it is settled.
	if( clockScale == 0.0 && raw >= 0.0 && lastRawTime >= 0.0 && lastWallTime >= 0.0 )
	{
		const double hostDelta = raw - lastRawTime;
		const double wallDelta = wallNow - lastWallTime;
		if( hostDelta > 0.0 && wallDelta >= 0.0005 )
		{
			const double ratio = hostDelta / wallDelta;
			if( ratio > 0.1 && ratio < 10.0 )
				++secondsVotes;
			else if( ratio > 100.0 && ratio < 10000.0 )
				++millisVotes;
			if( secondsVotes >= kClockVotes || millisVotes >= kClockVotes )
			{
				clockScale  = millisVotes > secondsVotes ? 0.001 : 1.0;
				settledJump = true;
				diag::info( clockScale < 1.0 ? "host clock is in milliseconds" : "host clock is in seconds" );
			}
		}
	}
	if( raw >= 0.0 )
		lastRawTime = raw;
	lastWallTime = wallNow;
	now          = ( raw >= 0.0 && clockScale != 0.0 ) ? raw * clockScale : wallNow - wallStart;
}

double CorallinePlugin::StepDt() const
{
	return ( testFlags & kTestDoubleDt ) != 0 ? 2.0 * model::kDt : model::kDt;
}

void CorallinePlugin::CurrentFK( int pattern, double& F, double& k ) const
{
	PatternPoint( pattern, F, k );
	if( ( testFlags & kTestSwapFK ) != 0 )
		std::swap( F, k );
}

//---------------------------------------------------------------------------
// The grid. A new size resamples the old state into it -- a resize or a Sim
// Res change keeps the pattern -- and never clears the buffer that holds it
// (photofinish's trap).
//---------------------------------------------------------------------------
bool CorallinePlugin::EnsureGrid( int w, int h )
{
	const bool have = state[ cur ].IsValid();
	if( have && w == gridW && h == gridH )
	{
		if( !isEffect )
			return true;
		return lumaRaw.Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Linear )
		       && lumaTmp.Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Linear )
		       && luma[ 0 ].Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Linear )
		       && luma[ 1 ].Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Linear );
	}
	if( have && ( testFlags & kTestClearOnResize ) == 0 )
	{
		if( !spare.Ensure( w, h, GL_RG32F, PassBuffer::Sampling::Linear, PassBuffer::Wrap::Repeat ) )
			return false;
		drawInto( spare );
		{
			ScopedShaderBinding bind( resampleShader.GetGLID() );
			bindUnit( 0, state[ cur ].TextureID() );
			setInt( resampleShader, "Old", 0 );
			quad.Draw();
			unbindUnits( 1 );
		}
		std::swap( state[ cur ], spare );
		spare.Destroy();
	}
	else
	{
		seedPending = true;
		if( !state[ cur ].Ensure( w, h, GL_RG32F, PassBuffer::Sampling::Linear, PassBuffer::Wrap::Repeat ) )
			return false;
	}
	if( !state[ 1 - cur ].Ensure( w, h, GL_RG32F, PassBuffer::Sampling::Linear, PassBuffer::Wrap::Repeat ) )
		return false;
	gridW     = w;
	gridH     = h;
	lumaValid = false;
	if( !isEffect )
		return true;
	return lumaRaw.Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Linear )
	       && lumaTmp.Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Linear )
	       && luma[ 0 ].Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Linear )
	       && luma[ 1 ].Ensure( w, h, GL_RGBA32F, PassBuffer::Sampling::Linear );
}

void CorallinePlugin::Seed( int kind )
{
	drawInto( state[ cur ] );
	ScopedShaderBinding bind( seedShader.GetGLID() );
	setIvec2( seedShader, "Grid", gridW, gridH );
	setInt( seedShader, "SeedKind", kind );
	setUint( seedShader, "Salt", seedSalt * 1000u + 1u );
	quad.Draw();
	++seedSalt;
	++frameState.seeds;
	stepsOwed = 0.0;
}

void CorallinePlugin::Stamp( const std::vector< float >& blobs, bool feed )
{
	ScopedShaderBinding bind( stampShader.GetGLID() );
	FFGLShader& s = stampShader;
	const int count = static_cast< int >( blobs.size() / 3 );
	setIvec2( s, "Grid", gridW, gridH );
	setInt( s, "State", 0 );
	setInt( s, "BlobCount", count );
	if( count > 0 )
		glUniform3fv( location( s, "Blobs" ), count, blobs.data() );
	if( isEffect )
	{
		bindUnit( 1, luma[ lumaCur ].TextureID() );
		bindUnit( 2, luma[ 1 - lumaCur ].TextureID() );
		setInt( s, "LumaNow", 1 );
		setInt( s, "LumaPrev", 2 );
		setFloat( s, "FeedGain", feed ? kFeedGain * FeedFromClipFromParam( params[ PT_FEED_FROM_CLIP ] ) : 0.0 );
	}
	bindUnit( 0, state[ cur ].TextureID() );
	drawInto( state[ 1 - cur ] );
	quad.Draw();
	SwapState();
	unbindUnits( isEffect ? 3 : 1 );
	frameState.blobsStamped += count;
}

void CorallinePlugin::Steps( int count )
{
	if( count <= 0 )
		return;
	ScopedShaderBinding bind( stepShader.GetGLID() );
	FFGLShader& s = stepShader;
	setIvec2( s, "Grid", gridW, gridH );
	setInt( s, "State", 0 );
	setFloat( s, "Du", model::kDu );
	setFloat( s, "Dv", ( testFlags & kTestDuEqualsDv ) != 0 ? model::kDu : model::kDv );
	setFloat( s, "Dt", StepDt() );
	setFloat( s, "LapCentre", ( testFlags & kTestWrongLaplacian ) != 0 ? -3.5 : -4.0 );
	setFloat( s, "FeedScale", ( testFlags & kTestNoFeed ) != 0 ? 0.0 : 1.0 );
	setFloat( s, "SweepSpan", kSweepSpanF );
	setVec4( s, "Plane", kPlaneFLow, kPlaneFHigh, kPlaneKLow, kPlaneKHigh );

	double F = 0.0, k = 0.0;
	if( overrideFK )
	{
		F = overrideF;
		k = overrideK;
		if( ( testFlags & kTestSwapFK ) != 0 )
			std::swap( F, k );
		setInt( s, "MapMode", 0 );
		setFloat( s, "MapAmount", 0.0 );
		setVec2( s, "MapDir", 1.0, 0.0 );
		setVec2( s, "FineFK", 0.0, 0.0 );
		setVec4( s, "Limits", 0.0, 1.0, 0.0, 1.0 );
	}
	else
	{
		CurrentFK( OptionIndex( params[ PT_PATTERN ], static_cast< int >( Pattern::Count ) ), F, k );
		const double angle = MapAngleFromParam( params[ PT_MAP_ANGLE ] ) * kPi / 180.0;
		setInt( s, "MapMode", OptionIndex( params[ PT_MAP ], MapCount( isEffect ) ) );
		setFloat( s, "MapAmount", MapAmountFromParam( params[ PT_MAP_AMOUNT ] ) );
		setVec2( s, "MapDir", std::cos( angle ), std::sin( angle ) );
		setVec2( s, "FineFK", FineFromParam( params[ PT_FINE_FEED ] ), FineFromParam( params[ PT_FINE_KILL ] ) );
		setVec4( s, "Limits", kMinF, kMaxF, kMinK, kMaxK );
	}
	setVec2( s, "BaseFK", F, k );
	frameState.F = F;
	frameState.k = k;
	if( isEffect )
	{
		double dF, dk, lF, lk;
		CurrentFK( OptionIndex( params[ PT_PATTERN_DARK ], static_cast< int >( Pattern::Count ) ), dF, dk );
		CurrentFK( OptionIndex( params[ PT_PATTERN_LIGHT ], static_cast< int >( Pattern::Count ) ), lF, lk );
		setVec2( s, "DarkFK", dF, dk );
		setVec2( s, "LightFK", lF, lk );
		bindUnit( 1, luma[ lumaCur ].TextureID() );
		setInt( s, "Luma", 1 );
	}
	for( int i = 0; i < count; ++i )
	{
		bindUnit( 0, state[ cur ].TextureID() );
		drawInto( state[ 1 - cur ] );
		quad.Draw();
		SwapState();
	}
	unbindUnits( isEffect ? 2 : 1 );
	frameState.stepsTotal += count;
}

//---------------------------------------------------------------------------
FFResult CorallinePlugin::ProcessOpenGL( ProcessOpenGLStruct* pgl )
{
	if( pgl == nullptr || !renderShader.IsReady() )
		return FF_FAIL;
	const FFGLTextureStruct* input = nullptr;
	if( isEffect )
	{
		if( pgl->numInputTextures < 1 || pgl->inputTextures[ 0 ] == nullptr )
			return FF_FAIL;
		input = pgl->inputTextures[ 0 ];
	}

	ScopedGLState restore;
	const GLint* hostViewport = restore.saved.viewport;
	const int width           = input ? static_cast< int >( input->Width ) : hostViewport[ 2 ];
	const int height          = input ? static_cast< int >( input->Height ) : hostViewport[ 3 ];
	if( width <= 0 || height <= 0 )
		return FF_FAIL;
	glDisable( GL_BLEND );

	//-------------------------------------------------------------------
	// Time: the host's, as real elapsed seconds, frame to frame, in double.
	//-------------------------------------------------------------------
	UpdateClock();
	if( settledJump )
	{
		lastNow     = -1.0;
		settledJump = false;
	}
	double dt = 0.0;
	if( lastNow >= 0.0 )
	{
		const double step = now - lastNow;
		if( step >= 0.0 && step <= kMaxFrameDelta )
			dt = step;
	}
	lastNow = now;

	//-------------------------------------------------------------------
	// The grid, every buffer allocated before anything is bound (the SDK's
	// scoped bindings clear what they touch).
	//-------------------------------------------------------------------
	const int divisor = SimResDivisor( OptionIndex( params[ PT_SIM_RES ], static_cast< int >( SimRes::Count ) ) );
	const int gw      = std::max( kMinGrid, ( width + divisor - 1 ) / divisor );
	const int gh      = std::max( kMinGrid, ( height + divisor - 1 ) / divisor );
	if( !EnsureGrid( gw, gh ) )
		return FF_FAIL;
	frameState.width          = width;
	frameState.height         = height;
	frameState.gridWidth      = gw;
	frameState.gridHeight     = gh;
	frameState.stepsThisFrame = 0;

	//-------------------------------------------------------------------
	// A whole-field seed: the first frame, Reset pressed, the Seed changed.
	//-------------------------------------------------------------------
	const int seedKind = OptionIndex( params[ PT_SEED ], static_cast< int >( Seed::Count ) );
	if( params[ PT_RESET ] > 0.5f && lastReset <= 0.5f )
		seedPending = true;
	lastReset = params[ PT_RESET ];
	if( lastSeedKind >= 0 && seedKind != lastSeedKind )
		seedPending = true;
	lastSeedKind = seedKind;
	if( seedPending )
	{
		Seed( seedKind );
		seedPending = false;
	}

	//-------------------------------------------------------------------
	// The Over: the clip's luma at the grid's size, blurred; the last
	// frame's kept for the motion that feeds V.
	//-------------------------------------------------------------------
	if( isEffect )
	{
		const float maxU   = input->HardwareWidth > 0 ? static_cast< float >( input->Width ) / input->HardwareWidth : 1.0f;
		const float maxV   = input->HardwareHeight > 0 ? static_cast< float >( input->Height ) / input->HardwareHeight : 1.0f;
		const double sigma = BlurFromParam( params[ PT_BLUR ] ) * gh;//cells
		const int radius   = sigma < 0.25 ? 0 : static_cast< int >( std::ceil( 3.0 * sigma ) );
		drawInto( lumaRaw );
		{
			ScopedShaderBinding bind( lumaShader.GetGLID() );
			bindUnit( 0, input->Handle );
			setInt( lumaShader, "ClipIn", 0 );
			setVec2( lumaShader, "ClipMaxUV", maxU, maxV );
			setInt( lumaShader, "Box", divisor > 1 ? divisor / 2 : 0 );
			setVec2( lumaShader, "ClipTexel", maxU / std::max( 1u, input->Width ), maxV / std::max( 1u, input->Height ) );
			quad.Draw();
			unbindUnits( 1 );
		}
		auto blur = [ & ]( PassBuffer& from, PassBuffer& to, double sx, double sy ) {
			drawInto( to );
			ScopedShaderBinding bind( blurShader.GetGLID() );
			bindUnit( 0, from.TextureID() );
			setInt( blurShader, "Source", 0 );
			setVec2( blurShader, "Step", sx, sy );
			setInt( blurShader, "Radius", radius );
			setFloat( blurShader, "Sigma", std::max( sigma, 1.0e-3 ) );
			quad.Draw();
			unbindUnits( 1 );
		};
		const int next = 1 - lumaCur;
		blur( lumaRaw, lumaTmp, 1.0 / gw, 0.0 );
		blur( lumaTmp, luma[ next ], 0.0, 1.0 / gh );
		if( !lumaValid )
			blur( lumaTmp, luma[ lumaCur ], 0.0, 1.0 / gh );//no motion on the first frame
		lumaCur   = next;
		lumaValid = true;
	}

	//-------------------------------------------------------------------
	// Fresh seeds: beats (or bars) of the host's tempo, and Drip, both
	// counted in time, never in frames.
	//-------------------------------------------------------------------
	std::vector< float > blobs;
	auto addBlob = [ & ]() {
		const uint32_t n = blobCounter++;
		if( static_cast< int >( blobs.size() / 3 ) >= kMaxBlobs )
			return;
		blobs.push_back( static_cast< float >( hash01( 2u * n + 0x9e37u ) * gw ) );
		blobs.push_back( static_cast< float >( hash01( 2u * n + 0x79b9u ) * gh ) );
		blobs.push_back( static_cast< float >( kBlobRadius ) );
	};
	ownBeats += dt * ( beatSeen ? hostBpm : 120.0 ) / 60.0;
	const Beat beatMode = static_cast< Beat >( OptionIndex( params[ PT_SEED_ON_BEAT ], static_cast< int >( Beat::Count ) ) );
	if( beatMode == Beat::Off )
		lastBeatCount = -1.0;
	else
	{
		const double beats = beatSeen ? 4.0 * ( barsCounted + hostBarPhase ) : ownBeats;
		const double count = std::floor( beatMode == Beat::Bars ? beats / 4.0 : beats );
		if( lastBeatCount >= 0.0 && count > lastBeatCount )
		{
			const int crossings = static_cast< int >( std::min( count - lastBeatCount, 4.0 ) );
			for( int c = 0; c < crossings; ++c )
				for( int b = 0; b < kBeatBlobs; ++b )
					addBlob();
			frameState.beatsSeeded += crossings;
		}
		lastBeatCount = count;
	}
	dripOwed += dt * DripFromParam( params[ PT_DRIP ] );
	while( dripOwed >= 1.0 )
	{
		dripOwed -= 1.0;
		addBlob();
		++frameState.drips;
	}
	const bool feed = isEffect && params[ PT_FEED_FROM_CLIP ] > 0.0f;
	if( !blobs.empty() || feed )
		Stamp( blobs, feed );

	//-------------------------------------------------------------------
	// The steps: Speed steps a second of host time.
	//-------------------------------------------------------------------
	const double rate = SpeedFromParam( params[ PT_SPEED ] );
	int steps         = 0;
	if( ( testFlags & kTestPerFrameSteps ) != 0 )
		steps = dt > 0.0 ? static_cast< int >( std::lround( rate / 60.0 ) ) : 0;//the bug: a frame is 1/60 s
	else
	{
		const model::StepPlan plan = model::PlanSteps( stepsOwed, dt, rate, kMaxStepsPerFrame );
		steps                      = plan.steps;
		frameState.stepsDropped += plan.dropped;
	}
	Steps( steps );
	frameState.stepsThisFrame = steps;

	//-------------------------------------------------------------------
	// The picture, into the host's framebuffer.
	//-------------------------------------------------------------------
	glBindFramebuffer( GL_FRAMEBUFFER, pgl->HostFBO );
	glViewport( hostViewport[ 0 ], hostViewport[ 1 ], hostViewport[ 2 ], hostViewport[ 3 ] );
	{
		ScopedShaderBinding bind( renderShader.GetGLID() );
		FFGLShader& s = renderShader;
		const PaletteStops p = Stops( OptionIndex( params[ PT_PALETTE ], static_cast< int >( Palette::Count ) ) );
		const double az   = LampAngleFromParam( params[ PT_LAMP_ANGLE ] ) * kPi / 180.0;
		const double el   = LampHeightFromParam( params[ PT_LAMP_HEIGHT ] ) * kPi / 180.0;
		bindUnit( 0, state[ cur ].TextureID() );
		setInt( s, "State", 0 );
		setVec2( s, "Raster", width, height );
		setVec2( s, "ViewOrigin", hostViewport[ 0 ], hostViewport[ 1 ] );
		setVec2( s, "GridSize", gw, gh );
		setFloat( s, "Scale", ScaleFromParam( params[ PT_SCALE ] ) );
		setInt( s, "Look", OptionIndex( params[ PT_LOOK ], static_cast< int >( Look::Count ) ) );
		setColour( s, "Bg", p.bg );
		setColour( s, "Mid", p.mid );
		setColour( s, "InkColour", p.ink );
		setFloat( s, "HueTurn", HueFromParam( params[ PT_HUE ] ) * kPi / 180.0 );
		setFloat( s, "Edge", EdgeFromParam( params[ PT_EDGE ] ) );
		setVec3( s, "Lamp", std::cos( el ) * std::cos( az ), std::cos( el ) * std::sin( az ), std::sin( el ) );
		setFloat( s, "ReliefCells", kReliefCells );
		setInt( s, "Contours", std::clamp( static_cast< int >( std::lround( params[ PT_CONTOURS ] ) ), kMinContours, kMaxContours ) );
		setInt( s, "ShowU", params[ PT_INVERT ] > 0.5f ? 1 : 0 );
		setInt( s, "TestView", testView );
		if( isEffect )
		{
			bindUnit( 1, input->Handle );
			setInt( s, "ClipIn", 1 );
			setVec2( s, "ClipSize", input->Width, input->Height );
			setFloat( s, "MixAmount", std::clamp( params[ PT_MIX ], 0.0f, 1.0f ) );
			setInt( s, "TintMode", params[ PT_TINT ] > 0.5f ? 1 : 0 );
		}
		quad.Draw();
		unbindUnits( isEffect ? 2 : 1 );
	}
	return FF_SUCCESS;
}

//---------------------------------------------------------------------------
std::vector< float > CorallinePlugin::ReadStateForTest()
{
	std::vector< float > data( static_cast< size_t >( gridW ) * gridH * 2 );
	if( !state[ cur ].IsValid() )
		return {};
	glBindTexture( GL_TEXTURE_2D, state[ cur ].TextureID() );
	glPixelStorei( GL_PACK_ALIGNMENT, 1 );
	glGetTexImage( GL_TEXTURE_2D, 0, GL_RG, GL_FLOAT, data.data() );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return data;
}

bool CorallinePlugin::LoadStateForTest( const std::vector< float >& uv )
{
	if( !state[ cur ].IsValid() || uv.size() != static_cast< size_t >( gridW ) * gridH * 2 )
		return false;
	glBindTexture( GL_TEXTURE_2D, state[ cur ].TextureID() );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
	glTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, gridW, gridH, GL_RG, GL_FLOAT, uv.data() );
	glBindTexture( GL_TEXTURE_2D, 0 );
	return true;
}

bool CorallinePlugin::AdvanceForTest( int steps )
{
	if( !state[ cur ].IsValid() || !stepShader.IsReady() )
		return false;
	GLint viewport[ 4 ], fbo = 0;
	glGetIntegerv( GL_VIEWPORT, viewport );
	glGetIntegerv( GL_FRAMEBUFFER_BINDING, &fbo );
	Steps( steps );
	glBindFramebuffer( GL_FRAMEBUFFER, static_cast< GLuint >( fbo ) );
	glViewport( viewport[ 0 ], viewport[ 1 ], viewport[ 2 ], viewport[ 3 ] );
	return true;
}

//---------------------------------------------------------------------------
FFResult CorallinePlugin::DeInitGL()
{
	for( FFGLShader* shader : { &seedShader, &stepShader, &stampShader, &resampleShader, &renderShader, &lumaShader, &blurShader } )
		shader->FreeGLResources();
	quad.Release();
	for( PassBuffer* buffer : { &state[ 0 ], &state[ 1 ], &spare, &lumaRaw, &lumaTmp, &luma[ 0 ], &luma[ 1 ] } )
		buffer->Destroy();
	gridW = gridH = 0;
	lumaValid     = false;
	seedPending   = true;
	return FF_SUCCESS;
}

//---------------------------------------------------------------------------
FFResult CorallinePlugin::SetTime( double time )
{
	hostTime = time;
	return FF_SUCCESS;
}

void CorallinePlugin::SetBeatInfo( float newBpm, float newBarPhase )
{
	CFFGLPlugin::SetBeatInfo( newBpm, newBarPhase );
	if( newBpm > 0.0f )
	{
		beatSeen = true;
		hostBpm  = newBpm;
	}
	const double phase = std::clamp( static_cast< double >( newBarPhase ), 0.0, 1.0 );
	//The phase wraps at every downbeat: a fall of more than half a bar is
	//one, a small step back is the host's jitter.
	if( lastBarPhase >= 0.0 && phase < lastBarPhase - 0.5 )
		barsCounted += 1.0;
	lastBarPhase = phase;
	hostBarPhase = phase;
}

char* CorallinePlugin::GetTextParameter( unsigned int index )
{
	if( index < hostOrder.size() && hostOrder[ index ] == PT_ABOUT_TEXT )
	{
		static const std::string text = stoatworks::about::textParam( 0 );
		return const_cast< char* >( text.c_str() );
	}
	return CFFGLPlugin::GetTextParameter( index );
}

FFResult CorallinePlugin::SetTextParameter( unsigned int index, const char* value )
{
	if( index < hostOrder.size() && hostOrder[ index ] == PT_ABOUT_TEXT )
		return FF_SUCCESS;
	return CFFGLPlugin::SetTextParameter( index, value );
}

char* CorallinePlugin::GetParameterDisplay( unsigned int index )
{
	//Never CFFGLPlugin's: it dereferences the host pointer, which an offline
	//harness does not have.
	if( index >= hostOrder.size() )
		return nullptr;
	const unsigned int id = hostOrder[ index ];
	if( id == PT_ABOUT_TEXT )
		return GetTextParameter( index );
	displayValue = DisplayOf( id, params[ id ] );
	if( displayValue.empty() )
	{
		char buffer[ 32 ] = {};
		std::snprintf( buffer, sizeof( buffer ), "%.4g", params[ id ] );
		displayValue = buffer;
	}
	return displayValue.data();
}

FFResult CorallinePlugin::SetFloatParameter( unsigned int index, float value )
{
	if( index >= hostOrder.size() )
		return FF_FAIL;
	const unsigned int id = hostOrder[ index ];
	if( id >= PT_ABOUT_TEXT )
		return stoatworks::about::handleParam( id - PT_ABOUT_TEXT, value ) ? FF_SUCCESS : FF_FAIL;
	params[ id ] = value;
	return FF_SUCCESS;
}

float CorallinePlugin::GetFloatParameter( unsigned int index )
{
	return index < hostOrder.size() ? params[ hostOrder[ index ] ] : 0.0f;
}

void CorallinePlugin::SetById( unsigned int id, float value )
{
	const int host = HostIndexOf( id );
	if( host >= 0 )
		SetFloatParameter( static_cast< unsigned int >( host ), value );
}

} // namespace coralline
