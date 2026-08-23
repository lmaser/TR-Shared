#include <JuceHeader.h>

#include <array>
#include <iostream>
#include <stdexcept>

namespace
{
juce::AudioProcessorParameter* findParameter (juce::AudioProcessor& processor,
                                               const juce::String& name)
{
    for (auto* parameter : processor.getParameters())
    {
        if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (parameter))
            if (hosted->getParameterID() == name)
                return parameter;
        if (parameter != nullptr && parameter->getName (128).equalsIgnoreCase (name))
            return parameter;
    }
    return nullptr;
}

void setParameter (juce::AudioProcessor& processor, const juce::String& name,
                   float normalisedValue)
{
    auto* parameter = findParameter (processor, name);
    if (parameter == nullptr)
        throw std::runtime_error (("Missing parameter: " + name).toStdString());
    parameter->setValueNotifyingHost (normalisedValue);
}

void settle (juce::AudioProcessor& processor)
{
    juce::AudioBuffer<float> buffer (2, 256);
    juce::MidiBuffer midi;
    for (int block = 0; block < 4; ++block)
    {
        buffer.clear();
        processor.processBlock (buffer, midi);
    }
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    try
    {
        if (argc != 2)
            throw std::runtime_error ("Usage: TRSatRouteLatencyProbe <SAT-TR.vst3>");

        juce::VST3PluginFormat scanner;
        juce::OwnedArray<juce::PluginDescription> descriptions;
        scanner.findAllTypesForFile (descriptions, juce::String::fromUTF8 (argv[1]));
        if (descriptions.isEmpty())
            throw std::runtime_error ("SAT-TR VST3 was not found");

        juce::AudioPluginFormatManager manager;
        manager.addDefaultFormats();
        juce::String error;
        auto plugin = manager.createPluginInstance (*descriptions[0], 48000.0, 256, error);
        if (plugin == nullptr)
            throw std::runtime_error (("Could not instantiate SAT-TR: " + error).toStdString());

        setParameter (*plugin, "Lim Mode", 0.0f);
        setParameter (*plugin, "Oversampling", 0.25f); // x2
        for (const auto suffix : { "A", "B", "C" })
        {
            setParameter (*plugin, "Enable " + juce::String (suffix), 1.0f);
            setParameter (*plugin, "Mix " + juce::String (suffix), 1.0f);
            setParameter (*plugin, "Sat Type " + juce::String (suffix), 1.0f / 8.0f); // TAPE
        }

        constexpr std::array<int, 6> expectedDepth { 3, 1, 2, 2, 2, 2 };
        for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            plugin->releaseResources();
            plugin->prepareToPlay (sampleRate, 256);
            int singleStageLatency = 0;
            for (int route = 0; route < 6; ++route)
            {
                setParameter (*plugin, "Route", (float) route / 5.0f);
                settle (*plugin);
                const int latency = plugin->getLatencySamples();
                if (route == 1)
                    singleStageLatency = latency;
                std::cout << "sample_rate=" << sampleRate << " route=" << route
                          << " latency_samples=" << latency << '\n';
            }

            if (singleStageLatency <= 0)
                throw std::runtime_error ("x2 oversampling did not report latency");

            for (int route = 0; route < 6; ++route)
            {
                setParameter (*plugin, "Route", (float) route / 5.0f);
                settle (*plugin);
                const int expected = singleStageLatency * expectedDepth[static_cast<size_t> (route)];
                if (plugin->getLatencySamples() != expected)
                    throw std::runtime_error ("Route latency does not match serial oversampling depth");
            }

            setParameter (*plugin, "Enable B", 0.0f);
            setParameter (*plugin, "Enable C", 0.0f);
            setParameter (*plugin, "Route", 0.0f);
            settle (*plugin);
            if (plugin->getLatencySamples() != singleStageLatency)
                throw std::runtime_error ("Disabled series loaders still contribute latency");
            setParameter (*plugin, "Enable B", 1.0f);
            setParameter (*plugin, "Enable C", 1.0f);
        }

        std::cout << "PASS: SAT route-aware oversampling latency at 44.1/48/96/192 kHz\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "FAIL: " << exception.what() << '\n';
        return 1;
    }
}
