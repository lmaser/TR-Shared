#include <JuceHeader.h>

#include <cmath>
#include <iostream>

namespace
{
juce::AudioProcessorParameter* findParameter (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* parameter : processor.getParameters())
    {
        if (auto* parameterWithID = dynamic_cast<juce::HostedAudioProcessorParameter*> (parameter))
            if (parameterWithID->getParameterID() == id)
                return parameter;
        if (parameter != nullptr && parameter->getName (128).equalsIgnoreCase (id))
            return parameter;
    }
    return nullptr;
}

bool setParameter (juce::AudioProcessor& processor, const juce::String& id, float normalisedValue)
{
    auto* parameter = findParameter (processor, id);
    if (parameter == nullptr)
    {
        std::cerr << "Missing parameter: " << id << '\n';
        return false;
    }
    parameter->setValueNotifyingHost (normalisedValue);
    return true;
}

void processSilence (juce::AudioProcessor& processor, int numSamples = 256)
{
    juce::AudioBuffer<float> buffer (2, numSamples);
    juce::MidiBuffer midi;
    buffer.clear();
    processor.processBlock (buffer, midi);
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    if (argc != 2)
    {
        std::cerr << "Usage: TRPluginLatencyProbe <plugin.vst3>\n";
        return 2;
    }

    const juce::String pluginPath = juce::String::fromUTF8 (argv[1]);
    juce::VST3PluginFormat scanner;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    scanner.findAllTypesForFile (descriptions, pluginPath);
    if (descriptions.isEmpty())
    {
        std::cerr << "No VST3 type found at " << pluginPath << '\n';
        return 1;
    }

    juce::AudioPluginFormatManager manager;
    manager.addDefaultFormats();
    juce::String error;
    auto plugin = manager.createPluginInstance (*descriptions[0], 48000.0, 256, error);
    if (plugin == nullptr)
    {
        std::cerr << "Could not instantiate plugin: " << error << '\n';
        return 1;
    }

    bool ok = true;
    ok = setParameter (*plugin, "Lim Mode", 1.0f) && ok;
    ok = setParameter (*plugin, "Lim Quality", 0.0f) && ok;
    if (descriptions[0]->name == "FREQ-TR")
        ok = setParameter (*plugin, "PDC", 1.0f) && ok;
    else if (descriptions[0]->name == "SAT-TR")
        ok = setParameter (*plugin, "Oversampling", 0.25f) && ok;
    else if (descriptions[0]->name == "STRE-TR")
    {
        ok = setParameter (*plugin, "Engine", 2.0f / 3.0f) && ok;
        ok = setParameter (*plugin, "PDC", 1.0f) && ok;
    }
    if (! ok)
        return 1;

    plugin->prepareToPlay (48000.0, 256);
    processSilence (*plugin);
    const int baseLatency = plugin->getLatencySamples();

    setParameter (*plugin, "Lim Quality", 0.5f);
    processSilence (*plugin);
    const int cleanLatency = plugin->getLatencySamples();
    ok = cleanLatency == baseLatency + 48 && ok;
    juce::MemoryBlock cleanState;
    plugin->getStateInformation (cleanState);

    setParameter (*plugin, "Lim Quality", 1.0f);
    processSilence (*plugin);
    const int truePeakLatency = plugin->getLatencySamples();
    ok = truePeakLatency == baseLatency + 79 && ok;

    setParameter (*plugin, "Lim Quality", 0.0f);
    processSilence (*plugin);
    const int restoredFastLatency = plugin->getLatencySamples();
    ok = restoredFastLatency == baseLatency && ok;

    plugin->setStateInformation (cleanState.getData(), static_cast<int> (cleanState.getSize()));
    processSilence (*plugin);
    const int stateRestoredCleanLatency = plugin->getLatencySamples();
    ok = stateRestoredCleanLatency == baseLatency + 48 && ok;

    plugin->releaseResources();
    std::cout << "plugin=" << descriptions[0]->name << '\n';
    std::cout << "base_fast_latency_samples=" << baseLatency << '\n';
    std::cout << "clean_latency_samples=" << cleanLatency << '\n';
    std::cout << "true_peak_latency_samples=" << truePeakLatency << '\n';
    std::cout << "restored_fast_latency_samples=" << restoredFastLatency << '\n';
    std::cout << "state_restored_clean_latency_samples=" << stateRestoredCleanLatency << '\n';

    if (! ok)
    {
        std::cerr << "FAIL: plugin quality/PDC contract\n";
        return 1;
    }

    std::cout << "PASS: VST3 Fast/Clean/True Peak latency contract\n";
    return 0;
}
