#include "Coralline.h"

/**
    The Over: the same reaction, with the clip choosing the chemistry. Its
    blurred luma sets (F, k) between Pattern Dark and Pattern Light in every
    cell, and its motion feeds fresh V.

    Listed directly in the CorallineEffect target, not in coralline_core (see
    SourcePlugin.cpp). `SW Coralline Over` would be seventeen characters, one
    over the FFGL name field's sixteen, so the display name is `SW Coral Over`.
*/
namespace
{
class CorallineOver : public coralline::CorallinePlugin
{
public:
	CorallineOver() :
		CorallinePlugin( true )
	{
	}
};
} // namespace

static CFFGLPluginInfo PluginInfo(
	PluginFactory< CorallineOver >,// Create method
	"GS02",                        // Plugin unique ID of maximum length 4
	"SW Coral Over",               // Plugin name
	2,                             // API major version number
	1,                             // API minor version number
	0,                             // Plugin major version number
	1,                             // Plugin minor version number
	FF_EFFECT,                     // Plugin type
	"Reaction-diffusion grown on the clip. Its brightness, blurred, picks the chemistry in every cell: Pattern "
	"Dark where the picture is dark, Pattern Light where it is bright, so a face grows coral in the light and "
	"dividing cells in the shadow. Feed From Clip lets the clip's motion seed fresh growth.\n\n"
	"Mix 0 is the clip untouched; Tint multiplies the clip by the pattern instead of covering it.",
	"Coralline Over FFGL effect"   // About
);

extern "C" const char* CorallineOverBuildStamp()
{
	return "coralline " CORALLINE_VERSION " Over, built " __DATE__ " " __TIME__;
}
