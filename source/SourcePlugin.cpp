#include "Coralline.h"

/**
    The source: Gray-Scott reaction-diffusion on a periodic grid, rendered as
    ink, relief or contours.

    Listed directly in the CorallineSource target, not in coralline_core:
    both plugins share the class and not the `CFFGLPluginInfo` below, and
    putting either registration in the shared library would register both
    plugins into both bundles. The core is an OBJECT library because this
    registers itself from a file-scope constructor nothing references (see
    CMakeLists.txt).

    `SW Coralline` is twelve characters; the FFGL name field is char[ 16 ] and
    not null-terminated. `oxbow probe` reads it back the way a host does.
*/
namespace
{
class CorallineSource : public coralline::CorallinePlugin
{
public:
	CorallineSource() :
		CorallinePlugin( false )
	{
	}
};
} // namespace

static CFFGLPluginInfo PluginInfo(
	PluginFactory< CorallineSource >,// Create method
	"GS01",                          // Plugin unique ID of maximum length 4
	"SW Coralline",                  // Plugin name
	2,                               // API major version number
	1,                               // API minor version number
	0,                               // Plugin major version number
	1,                               // Plugin minor version number
	FF_SOURCE,                       // Plugin type
	"Two chemicals on a grid: U feeds in, V eats U to make more V, V dies off. The Gray-Scott model, in "
	"Pearson's own units, grows coral, dividing cells, fingerprints, worms and holes.\n\n"
	"Pattern picks one of Pearson's named regimes (a feed rate F and a kill rate k); Map varies them across "
	"the frame so the regimes meet. Speed is steps a second, Sim Res the size of a cell. Look draws V as ink, "
	"as a lit relief or as contour lines.",
	"Coralline FFGL source"          // About
);

extern "C" const char* CorallineSourceBuildStamp()
{
	return "coralline " CORALLINE_VERSION " source, built " __DATE__ " " __TIME__;
}
