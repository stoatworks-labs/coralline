#pragma once

/**
    The Gray-Scott model, as this plugin discretises it. No GL, so
    `cltest --offline` checks every number here.

        du/dt = Du lap(u) - u v^2 + F (1 - u)
        dv/dt = Dv lap(v) + u v^2 - (F + k) v

    **The grid constants, derived from Pearson (1993).** Pearson's domain is
    2.5 x 2.5 on a 256 x 256 mesh with periodic boundaries, Du = 2e-5 and
    Dv = 1e-5, forward Euler with dt = 1. So one cell is h = 2.5/256 =
    0.009765625, and in cells

        Du = 2e-5 / h^2 = 0.2097152     Dv = 1e-5 / h^2 = 0.1048576

    per cell^2 per unit time. (The spec said "a unit domain"; Pearson's is 2.5
    on a side, and only 2.5 gives the 0.2097 the spec itself quotes.) The
    Laplacian is the five-point stencil, the step forward Euler with dt = 1:
    Pearson's own scheme, so his (F, k) map applies here cell for cell.

    **Stability.** The explicit five-point step needs dt Du 4 < 1 (the
    checkerboard mode's amplification 1 - 8 D dt must stay above -1, and the
    centre weight 1 - 4 D dt non-negative keeps the diffusion a convex
    average). dt Du 4 = 0.8388608. dt is the same at every Sim Res and every
    Speed: Speed is how many steps a second of wall time, never a bigger step.

    A pattern's wavelength is therefore a number of cells (12 to 22, measured
    per regime by `cltest --pearson`), and Sim Res, which sets how many
    pixels a cell is, sets the pattern's scale on screen.
*/
namespace coralline::model
{
constexpr double kPearsonDu    = 2.0e-5;
constexpr double kPearsonDv    = 1.0e-5;
constexpr double kPearsonSide  = 2.5;
constexpr int kPearsonCells    = 256;
constexpr double kCell         = kPearsonSide / kPearsonCells;
constexpr double kDu           = kPearsonDu / ( kCell * kCell );
constexpr double kDv           = kPearsonDv / ( kCell * kCell );
constexpr double kDt           = 1.0;
/// dt Du 4: below 1 or the explicit step is unstable.
constexpr double kStabilityRatio = kDt * kDu * 4.0;
static_assert( kStabilityRatio < 1.0, "the explicit five-point step is unstable at this dt" );
static_assert( kDu == 2.0 * kDv, "Pearson's ratio is 2" );

/// The trivial state, a fixed point at every (F, k).
constexpr double kTrivialU = 1.0, kTrivialV = 0.0;
/// What a seed sets a patch to: Pearson's (1/2, 1/4).
constexpr double kSeedU = 0.5, kSeedV = 0.25;

/// The reaction's rates (no diffusion).
void Reaction( double u, double v, double F, double k, double& du, double& dv );

/// The uniform non-trivial fixed point, the branch with the larger v (the
/// one that can be stable), when it exists: F >= 4 (F + k)^2.
bool UniformFixedPoint( double F, double k, double& u, double& v );

/// Steps a second of wall time, and the steps a frame takes. `owed` carries
/// the fraction over to the next frame; what a frame cannot take under the
/// cap is dropped, never banked (a stalled host does not earn a burst).
struct StepPlan
{
	int steps   = 0;
	int dropped = 0;
};
StepPlan PlanSteps( double& owed, double seconds, double stepsPerSecond, int cap );

} // namespace coralline::model
