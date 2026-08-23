#pragma once

#include "SimpleUiRuntime.h"

#include <JuceHeader.h>

namespace TR::SimpleUIV2
{
class SimpleGlobalSettings
{
public:
    SimpleGlobalSettings();
    ~SimpleGlobalSettings();

    GlobalSettings load();
    void save(const GlobalSettings& settings);
    juce::File settingsFile();

private:
    juce::ApplicationProperties properties;
};
}
