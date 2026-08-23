#include "SimpleGlobalSettings.h"

namespace TR::SimpleUIV2
{
namespace
{
constexpr const char* styleKey = "visualStyle";
constexpr const char* inputSpectrumKey = "showInputSpectrum";
constexpr const char* outputSpectrumKey = "showOutputSpectrum";
}

SimpleGlobalSettings::SimpleGlobalSettings()
{
    juce::PropertiesFile::Options options;
    options.applicationName = "TR Plugins";
    options.filenameSuffix = "settings";
    options.folderName = "TR";
    options.osxLibrarySubFolder = "Application Support";
    options.storageFormat = juce::PropertiesFile::storeAsXML;
    options.millisecondsBeforeSaving = 250;
    properties.setStorageParameters(options);
}

SimpleGlobalSettings::~SimpleGlobalSettings()
{
    properties.saveIfNeeded();
    properties.closeFiles();
}

GlobalSettings SimpleGlobalSettings::load()
{
    GlobalSettings result;
    if (const auto* settings = properties.getUserSettings())
    {
        // Legacy values were BASE=0, DARK=1, LIGHT=2. BASE now migrates to
        // the approved LIGHT default while DARK remains stable.
        const auto rawStyle = settings->getIntValue(styleKey, 0);
        result.style = rawStyle == 1 ? VisualStyle::dark : VisualStyle::light;
        result.showInputSpectrum = settings->getBoolValue(inputSpectrumKey, result.showInputSpectrum);
        result.showOutputSpectrum = settings->getBoolValue(outputSpectrumKey, result.showOutputSpectrum);
    }
    return result;
}

void SimpleGlobalSettings::save(const GlobalSettings& settings)
{
    if (auto* file = properties.getUserSettings())
    {
        file->setValue(styleKey, settings.style == VisualStyle::dark ? 1 : 0);
        file->setValue(inputSpectrumKey, settings.showInputSpectrum);
        file->setValue(outputSpectrumKey, settings.showOutputSpectrum);
        file->saveIfNeeded();
    }
}

juce::File SimpleGlobalSettings::settingsFile()
{
    if (const auto* file = properties.getUserSettings())
        return file->getFile();
    return {};
}
}
