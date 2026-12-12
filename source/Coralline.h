#pragma once

#include "Controls.h"
#include "PassBuffer.h"

#include <FFGLSDK.h>

// After FFGLSDK.h, which is where FFUInt32 comes from.
#include "StoatworksAboutParams.h"

#include <string>
#include <vector>

namespace coralline
{
/// What a frame did, for the harness and the log.
struct FrameState
{
	int width = 0, height = 0;
	int gridWidth = 0, gridHeight = 0;
	int stepsThisFrame  = 0;
	long long stepsTotal = 0;
	long long stepsDropped = 0;
	long long beatsSeeded = 0;///< beat (or bar) crossings that seeded
	long long blobsStamped = 0;
	long long drips = 0;
	int seeds = 0;            ///< whole-field seeds so far (first frame, Reset, Seed changes)
	double F = 0.0, k = 0.0;  ///< the Uniform map's (F, k) this frame
};

/// Test flags (harness only). Each makes the plugin wrong on purpose: the
/// --negative models.
enum TestFlag : int
{
	kTestPerFrameSteps = 1,  ///< Speed as steps a FRAME at 60 fps, not a second: the fps bug
	kTestDuEqualsDv    = 2,  ///< Dv = Du: no Turing instability
	kTestSwapFK        = 4,  ///< F and k swapped
	kTestNoFeed        = 8,  ///< the F (1 - u) term dropped
	kTestDoubleDt      = 16, ///< dt = 2: past the explicit bound
	kTestWrongLaplacian = 32,///< centre weight -3.5, not -4
	kTestClearOnResize = 64, ///< a resize reseeds instead of resampling
};

/**
    The plugin: the source (`isEffect` false), Gray-Scott on a periodic grid
    the size of the frame over Sim Res, rendered as ink, relief or contours;
    and the Over (`isEffect` true), the same with (F, k) set per cell by the
    clip's luma and the clip's motion feeding V. One class, two
    registrations; see SourcePlugin.cpp and EffectPlugin.cpp.

    Host indices are NOT ParamIds: each plugin declares its own dense list,
    `HostOrder( isEffect )`. The host-facing calls translate; everything
    inside works in ParamIds.

    Time is the host's, frame to frame in double. Speed is steps a second of
    that time, so the pattern evolves at the same rate at 60 fps and at
    Arena's ~120 (delayline's lesson); the step itself (dt) never changes.
*/
class CorallinePlugin : public CFFGLPlugin
{
public:
	explicit CorallinePlugin( bool isEffect );
	~CorallinePlugin() override = default;

	FFResult InitGL( const FFGLViewportStruct* viewport ) override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* input ) override;
	FFResult DeInitGL() override;

	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float GetFloatParameter( unsigned int index ) override;
	char* GetTextParameter( unsigned int index ) override;
	/// The base class's stub fails, and a failed default deletes the instance
	/// -- so without this no real host can load the plugin.
	FFResult SetTextParameter( unsigned int index, const char* value ) override;
	char* GetParameterDisplay( unsigned int index ) override;
	FFResult SetTime( double time ) override;
	void SetBeatInfo( float bpm, float barPhase ) override;

	bool IsEffect() const
	{
		return isEffect;
	}
	unsigned int ParamCount() const
	{
		return static_cast< unsigned int >( hostOrder.size() );
	}
	int HostIndexOf( unsigned int id ) const
	{
		return id < PT_COUNT ? idToHost[ id ] : -1;
	}
	void SetById( unsigned int id, float value );
	float GetById( unsigned int id ) const
	{
		return id < PT_COUNT ? params[ id ] : 0.0f;
	}

	//-------------------------------------------------------------------
	// For the harness. Nothing in the plugin's own operation calls these.
	//-------------------------------------------------------------------
	void SetClockScaleForTest( double scale )
	{
		clockScale = scale;
	}
	void SetTestFlagsForTest( int flags )
	{
		testFlags = flags;
	}
	void SetTestViewForTest( int view )
	{
		testView = view;
	}
	/// (F, k) the same in every cell, bypassing the Map, Fine and the limits.
	void SetFeedKillOverrideForTest( bool on, double F = 0.0, double k = 0.0 )
	{
		overrideFK = on;
		overrideF  = F;
		overrideK  = k;
	}
	/// The state, (u, v) a cell, row 0 at the bottom. Valid after a frame.
	std::vector< float > ReadStateForTest();
	bool LoadStateForTest( const std::vector< float >& uv );
	/// `steps` steps now, outside any frame (the GL context must be current).
	bool AdvanceForTest( int steps );
	/// The dt and Laplacian weight a step uses, after the test flags.
	double StepDt() const;
	const FrameState& LastFrame() const
	{
		return frameState;
	}

private:
	void UpdateClock();
	bool EnsureGrid( int gridWidth, int gridHeight );
	void Seed( int kind );
	void Steps( int count );
	void Stamp( const std::vector< float >& blobs, bool feed );
	void SwapState()
	{
		cur = 1 - cur;
	}
	void CurrentFK( int pattern, double& F, double& k ) const;

	const bool isEffect;
	const std::vector< unsigned int >& hostOrder;
	int idToHost[ PT_COUNT ];
	float params[ PT_COUNT ] = {};
	std::string displayValue;

	ffglex::FFGLShader seedShader, stepShader, stampShader, resampleShader, renderShader, lumaShader, blurShader;
	ffglex::FFGLScreenQuad quad;
	PassBuffer state[ 2 ], spare;
	PassBuffer lumaRaw, lumaTmp, luma[ 2 ];
	int cur = 0, lumaCur = 0;
	bool lumaValid = false;
	int gridW = 0, gridH = 0;
	bool seedPending = true;
	int lastSeedKind = -1;
	unsigned int seedSalt = 0;
	float lastReset = 0.0f;

	double stepsOwed = 0.0, dripOwed = 0.0;
	unsigned int blobCounter = 0;

	//The host's tempo: its bars counted from the bar phase wrapping.
	bool beatSeen       = false;
	float hostBpm       = 120.0f;
	double lastBarPhase = -1.0;
	double barsCounted  = 0.0;
	double hostBarPhase = 0.0;
	double ownBeats     = 0.0;
	double lastBeatCount = -1.0;

	//Time. Resolume sends milliseconds, harnesses seconds: voted on.
	double hostTime = -1.0, lastRawTime = -1.0, lastWallTime = -1.0, wallStart = -1.0;
	double clockScale = 0.0;
	int secondsVotes = 0, millisVotes = 0;
	double now = 0.0, lastNow = -1.0;
	bool settledJump = false;

	FrameState frameState;
	int testFlags = 0;
	int testView  = 0;
	bool overrideFK = false;
	double overrideF = 0.0, overrideK = 0.0;
};

} // namespace coralline
