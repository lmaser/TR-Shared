#pragma once

#include "../State/TRModulationState.h"

#include <algorithm>
#include <initializer_list>

namespace TR::Modulation::Recipes
{
inline void removeRoutesTo(State& state,
                           std::initializer_list<juce::String> destinationIds)
{
    state.routes.erase(std::remove_if(state.routes.begin(), state.routes.end(),
        [&](const Route& route)
        {
            return std::find(destinationIds.begin(), destinationIds.end(),
                             route.destinationId) != destinationIds.end();
        }), state.routes.end());
}
}
