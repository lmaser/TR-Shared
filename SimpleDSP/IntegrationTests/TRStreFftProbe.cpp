#include <JuceHeader.h>

#include <cmath>
#include <iostream>

namespace
{
juce::AudioProcessorParameter* findParameter (juce::AudioProcessor& processor, const juce::String& name)
{
    for (auto* parameter : processor.getParameters())
        if (parameter != nullptr && parameter->getName (128).equalsIgnoreCase (name))
            return parameter;
    return nullptr;
}

bool setNormalised (juce::AudioProcessor& processor, const juce::String& name, float value)
{
    auto* parameter = findParameter (processor, name);
    if (parameter == nullptr)
    {
        std::cerr << "Missing parameter: " << name << '\n';
        return false;
    }
    parameter->setValueNotifyingHost (value);
    return true;
}

bool setText (juce::AudioProcessor& processor, const juce::String& name, const juce::String& text)
{
    auto* parameter = findParameter (processor, name);
    if (parameter == nullptr)
    {
        std::cerr << "Missing parameter: " << name << '\n';
        return false;
    }
    parameter->setValueNotifyingHost (parameter->getValueForText (text));
    return true;
}

bool processSignal (juce::AudioProcessor& processor, double sampleRate, int blockSize,
                    double& phase, float& maxAbs)
{
    juce::AudioBuffer<float> buffer (2, blockSize);
    juce::MidiBuffer midi;
    const double phaseStep = juce::MathConstants<double>::twoPi * 997.0 / sampleRate;
    for (int sample = 0; sample < blockSize; ++sample)
    {
        const float value = 0.2f * (float) std::sin (phase);
        phase += phaseStep;
        if (phase >= juce::MathConstants<double>::twoPi)
            phase -= juce::MathConstants<double>::twoPi;
        buffer.setSample (0, sample, value);
        buffer.setSample (1, sample, value * 0.71f);
    }

    processor.processBlock (buffer, midi);
    for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
    {
        const auto* samples = buffer.getReadPointer (channel);
        for (int sample = 0; sample < blockSize; ++sample)
        {
            if (! std::isfinite (samples[sample]))
                return false;
            maxAbs = juce::jmax (maxAbs, std::abs (samples[sample]));
        }
    }
    return true;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    if (argc != 2)
    {
        std::cerr << "Usage: TRStreFftProbe <STRE-TR.vst3>\n";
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

    constexpr double sampleRates[] { 44100.0, 48000.0, 96000.0, 192000.0 };
    constexpr int fftWindows[] { 64, 8192, 128, 4096, 256, 2048, 512, 1024 };
    constexpr int blockSizes[] { 64, 256, 1024 };
    bool ok = true;

    juce::AudioPluginFormatManager manager;
    manager.addDefaultFormats();
    for (const double sampleRate : sampleRates)
    {
        juce::String error;
        auto plugin = manager.createPluginInstance (*descriptions[0], sampleRate, 1024, error);
        if (plugin == nullptr)
        {
            std::cerr << "Could not instantiate STRE-TR at " << sampleRate << " Hz: " << error << '\n';
            return 1;
        }

        plugin->prepareToPlay (sampleRate, 1024);
        ok = setNormalised (*plugin, "PDC", 1.0f) && ok;
        ok = setText (*plugin, "Max Window", "8192") && ok;
        ok = setNormalised (*plugin, "Arm", 1.0f) && ok;
        double phase = 0.0;
        float maxAbs = 0.0f;

        for (const float engine : { 2.0f / 3.0f, 1.0f })
        {
            ok = setNormalised (*plugin, "Engine", engine) && ok;
            for (const int fftWindow : fftWindows)
            {
                ok = setText (*plugin, "Window", juce::String (fftWindow)) && ok;
                for (const int blockSize : blockSizes)
                    for (int block = 0; block < 8; ++block)
                        ok = processSignal (*plugin, sampleRate, blockSize, phase, maxAbs) && ok;
            }
        }

        const int latency = plugin->getLatencySamples();
        const int expectedLatency = 8192 + 8192 / 4;
        ok = latency == expectedLatency && ok;
        ok = maxAbs < 32.0f && ok;
        std::cout << "sample_rate=" << (int) sampleRate
                  << " latency=" << latency
                  << " max_abs=" << maxAbs << '\n';
        plugin->releaseResources();
    }

    if (! ok)
    {
        std::cerr << "FAIL: STRE FFT multirate/window transition contract\n";
        return 1;
    }

    std::cout << "PASS: STRE FFT1/FFT2 windows and multirate transition contract\n";
    return 0;
}
