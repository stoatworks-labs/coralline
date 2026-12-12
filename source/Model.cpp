#include "Model.h"

#include <algorithm>
#include <cmath>

namespace coralline::model
{
void Reaction( double u, double v, double F, double k, double& du, double& dv )
{
	const double uvv = u * v * v;
	du               = -uvv + F * ( 1.0 - u );
	dv               = uvv - ( F + k ) * v;
}

bool UniformFixedPoint( double F, double k, double& u, double& v )
{
	//u v = F + k and (F + k) v = F (1 - u) give
	//(F + k)/F v^2 - v + (F + k) = 0.
	const double s    = F + k;
	const double disc = 1.0 - 4.0 * s * s / F;
	if( F <= 0.0 || disc < 0.0 )
		return false;
	v = ( 1.0 + std::sqrt( disc ) ) / ( 2.0 * s / F );
	u = s / v;
	return true;
}

StepPlan PlanSteps( double& owed, double seconds, double stepsPerSecond, int cap )
{
	StepPlan plan;
	if( seconds <= 0.0 || stepsPerSecond <= 0.0 )
		return plan;
	owed += seconds * stepsPerSecond;
	const double whole = std::floor( owed );
	owed -= whole;
	const long long wanted = static_cast< long long >( whole );
	plan.steps             = static_cast< int >( std::min< long long >( wanted, cap ) );
	plan.dropped           = static_cast< int >( wanted - plan.steps );
	return plan;
}

} // namespace coralline::model
