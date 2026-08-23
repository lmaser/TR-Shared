#pragma once

#include "../Contract/SimplePluginDefinition.h"

#include <string>
#include <vector>

namespace TR::SimpleUIV2
{
struct FixtureOptions
{
    unsigned macroCount = 3;
    unsigned directControlCount = 0;
    bool sidechain = false;
    bool independentFilters = false;
    bool modeSubstitution = false;
    bool inspector = false;
    bool contextualAction = false;
    bool macroRoute = false;
};

struct NamedFixture
{
    std::string name;
    SimplePluginDefinition definition;
};

SimplePluginDefinition makeFixtureDefinition(const FixtureOptions& options);
std::vector<NamedFixture> makeContractFixtures();
}
