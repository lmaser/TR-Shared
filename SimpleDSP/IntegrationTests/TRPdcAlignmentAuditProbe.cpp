#include <JuceHeader.h>

#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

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

bool hasParameter (juce::AudioProcessor& processor, const juce::String& name)
{
    return findParameter (processor, name) != nullptr;
}

void settle (juce::AudioProcessor& processor, int blocks = 3)
{
    juce::AudioBuffer<float> buffer (2, 256);
    juce::MidiBuffer midi;
    for (int block = 0; block < blocks; ++block)
    {
        buffer.clear();
        processor.processBlock (buffer, midi);
    }
}

void requireEqual (int actual, int expected, const std::string& context)
{
    if (actual != expected)
        throw std::runtime_error (context + ": expected " + std::to_string (expected)
                                  + ", got " + std::to_string (actual));
}

int cleanLatency (double sampleRate)
{
    return std::max (1, static_cast<int> (std::ceil (sampleRate * 0.001)));
}

int truePeakLatency (double sampleRate)
{
    return cleanLatency (sampleRate) + (sampleRate <= 100000.0 ? 31 : 0);
}

std::unique_ptr<juce::AudioPluginInstance> createPlugin (
    juce::AudioPluginFormatManager& manager, const juce::PluginDescription& description,
    double sampleRate)
{
    juce::String error;
    auto plugin = manager.createPluginInstance (description, sampleRate, 256, error);
    if (plugin == nullptr)
        throw std::runtime_error (("Could not instantiate plugin: " + error).toStdString());
    return plugin;
}

void requireNotAutomatable (juce::AudioProcessor& processor, const juce::String& name,
                            const juce::String& parameterName)
{
    auto* parameter = findParameter (processor, parameterName);
    if (parameter == nullptr)
        throw std::runtime_error ((name + " missing latency parameter " + parameterName).toStdString());
    if (parameter->isAutomatable())
        throw std::runtime_error ((name + " exposes " + parameterName + " as automatable").toStdString());
}

void auditParameterContract (juce::AudioProcessor& processor, const juce::String& name,
                             double sampleRate)
{
    requireNotAutomatable (processor, name, "Lim Mode");
    requireNotAutomatable (processor, name, "Lim Quality");

    if (name == "CAB-TR" || name == "SAT-TR")
        requireNotAutomatable (processor, name, "Align");
    if (name == "SAT-TR")
    {
        requireNotAutomatable (processor, name, "Oversampling");
        requireNotAutomatable (processor, name, "Route");

        if (sampleRate == 48000.0)
        {
            auto* route = findParameter (processor, "Route");
            setParameter (processor, "Route", 0.6f);
            juce::MemoryBlock state;
            processor.getStateInformation (state);
            setParameter (processor, "Route", 0.0f);
            processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
            if (route->getValue() < 0.5f)
                throw std::runtime_error ("SAT-TR did not restore stored Route state");
            setParameter (processor, "Route", 0.0f);
            std::cout << "STATE_ROUTE plugin=SAT-TR nonautomatable=1 stored_restored=1\n";
        }
    }

    if (name == "FREQ-TR" || name == "STRE-TR")
    {
        requireNotAutomatable (processor, name, "Align");
        requireNotAutomatable (processor, name, "PDC");
        requireNotAutomatable (processor, name, "Max Window");

        auto* align = findParameter (processor, "Align");
        auto* pdc = findParameter (processor, "PDC");
        if (align->getValue() < 0.5f || pdc->getValue() < 0.5f)
            throw std::runtime_error ((name + " new instance is not compensated by default").toStdString());

        if (sampleRate == 48000.0)
        {
            setParameter (processor, "Align", 0.0f);
            setParameter (processor, "PDC", 0.0f);
            juce::MemoryBlock state;
            processor.getStateInformation (state);
            setParameter (processor, "Align", 1.0f);
            setParameter (processor, "PDC", 1.0f);
            processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
            if (align->getValue() >= 0.5f || pdc->getValue() >= 0.5f)
                throw std::runtime_error ((name + " did not restore stored uncompensated state").toStdString());
            setParameter (processor, "Align", 1.0f);
            setParameter (processor, "PDC", 1.0f);
            std::cout << "STATE_DEFAULT plugin=" << name
                      << " new_align=1 new_pdc=1 stored_off_restored=1\n";
        }
    }
}

void configureSatOversamplingPath (juce::AudioProcessor& processor)
{
    setParameter (processor, "Oversampling", 0.25f); // x2
    setParameter (processor, "Route", 0.0f);         // A>B>C
    for (const auto suffix : { "A", "B", "C" })
    {
        setParameter (processor, "Enable " + juce::String (suffix), 1.0f);
        setParameter (processor, "Mix " + juce::String (suffix), 1.0f);
        setParameter (processor, "Sat Type " + juce::String (suffix), 1.0f / 8.0f); // Tape
    }
}

void auditLimiterContract (juce::AudioProcessor& processor, const juce::String& name,
                           double sampleRate)
{
    if (name == "FREQ-TR")
        setParameter (processor, "PDC", 0.0f);
    else if (name == "STRE-TR")
    {
        setParameter (processor, "Engine", 0.0f); // Stretch has no reported engine latency.
        setParameter (processor, "PDC", 0.0f);
    }

    setParameter (processor, "Lim Mode", 0.0f);    // None
    setParameter (processor, "Lim Quality", 1.0f); // True Peak selected but inactive
    settle (processor);
    const int ownLatency = processor.getLatencySamples();

    setParameter (processor, "Lim Mode", 0.5f); // Wet: always Fast
    settle (processor);
    requireEqual (processor.getLatencySamples(), ownLatency,
                  name.toStdString() + " Wet must not report quality latency");

    setParameter (processor, "Lim Mode", 1.0f);    // Global
    setParameter (processor, "Lim Quality", 0.0f); // Fast
    settle (processor);
    requireEqual (processor.getLatencySamples(), ownLatency,
                  name.toStdString() + " Global Fast latency");

    setParameter (processor, "Lim Quality", 0.5f); // Clean
    settle (processor);
    requireEqual (processor.getLatencySamples(), ownLatency + cleanLatency (sampleRate),
                  name.toStdString() + " Global Clean latency");

    setParameter (processor, "Lim Quality", 1.0f); // True Peak
    settle (processor);
    requireEqual (processor.getLatencySamples(), ownLatency + truePeakLatency (sampleRate),
                  name.toStdString() + " Global True Peak latency");

    std::cout << "LIMITER plugin=" << name << " sample_rate=" << sampleRate
              << " own=" << ownLatency
              << " clean=" << ownLatency + cleanLatency (sampleRate)
              << " true_peak=" << ownLatency + truePeakLatency (sampleRate) << '\n';
}

void auditAlignPdcMatrix (juce::AudioProcessor& processor, const juce::String& name,
                          double sampleRate)
{
    if (! hasParameter (processor, "PDC") || ! hasParameter (processor, "Align"))
        return;

    setParameter (processor, "Lim Mode", 1.0f);
    setParameter (processor, "Lim Quality", 0.0f);
    if (name == "STRE-TR")
        setParameter (processor, "Engine", 2.0f / 3.0f); // FFT1

    int pdcLatency = 0;
    for (int align = 0; align <= 1; ++align)
    {
        for (int pdc = 0; pdc <= 1; ++pdc)
        {
            setParameter (processor, "Align", static_cast<float> (align));
            setParameter (processor, "PDC", static_cast<float> (pdc));
            settle (processor);
            const int latency = processor.getLatencySamples();
            if (pdc == 0)
                requireEqual (latency, 0, name.toStdString() + " PDC off latency");
            else if (pdcLatency == 0)
                pdcLatency = latency;
            else
                requireEqual (latency, pdcLatency,
                              name.toStdString() + " Align must not change host latency");

            std::cout << "ALIGN_PDC plugin=" << name << " sample_rate=" << sampleRate
                      << " align=" << align << " pdc=" << pdc
                      << " reported=" << latency << '\n';
        }
    }

    if (pdcLatency <= 0)
        throw std::runtime_error (name.toStdString() + " did not report engine PDC latency");

    setParameter (processor, "Align", 1.0f);
    setParameter (processor, "PDC", 1.0f);
    setParameter (processor, "Lim Quality", 1.0f);
    settle (processor);
    requireEqual (processor.getLatencySamples(), pdcLatency + truePeakLatency (sampleRate),
                  name.toStdString() + " engine PDC plus True Peak latency");

    if (name == "STRE-TR")
    {
        setParameter (processor, "Engine", 0.0f); // Stretch
        settle (processor);
        requireEqual (processor.getLatencySamples(), truePeakLatency (sampleRate),
                      "STRE non-FFT engine must remove FFT PDC but retain limiter latency");
    }
}

int renderDryImpulse (juce::AudioProcessor& processor, double sampleRate,
                      int maximumSamples)
{
    processor.releaseResources();
    processor.prepareToPlay (sampleRate, 256);
    juce::MidiBuffer midi;
    int firstOutput = -1;
    for (int offset = 0; offset < maximumSamples; offset += 256)
    {
        juce::AudioBuffer<float> buffer (2, 256);
        buffer.clear();
        if (offset == 0)
            buffer.setSample (0, 0, 0.25f), buffer.setSample (1, 0, 0.25f);
        processor.processBlock (buffer, midi);
        for (int sample = 0; sample < buffer.getNumSamples(); ++sample)
        {
            const float magnitude = std::max (std::abs (buffer.getSample (0, sample)),
                                              std::abs (buffer.getSample (1, sample)));
            if (magnitude > 1.0e-5f)
            {
                firstOutput = offset + sample;
                return firstOutput;
            }
        }
    }
    return firstOutput;
}

void auditPhysicalAlignment (juce::AudioProcessor& processor, const juce::String& name,
                             double sampleRate)
{
    if (sampleRate != 48000.0 || (name != "FREQ-TR" && name != "STRE-TR"))
        return;

    setParameter (processor, "Lim Mode", 0.0f);
    setParameter (processor, "Mix", 0.0f);
    setParameter (processor, "PDC", 0.0f);
    if (name == "FREQ-TR")
        setParameter (processor, "Engine", 1.0f);
    else
        setParameter (processor, "Engine", 2.0f / 3.0f);

    setParameter (processor, "Align", 0.0f);
    const int unalignedImpulse = renderDryImpulse (processor, sampleRate, 8192);
    requireEqual (unalignedImpulse, 0, name.toStdString() + " unaligned dry impulse");

    setParameter (processor, "Align", 1.0f);
    const int alignedImpulse = renderDryImpulse (processor, sampleRate, 8192);
    const int expectedAligned = name == "FREQ-TR" ? 255 : 2560;
    requireEqual (alignedImpulse, expectedAligned, name.toStdString() + " aligned dry impulse");

    std::cout << "PHYSICAL_ALIGN plugin=" << name << " sample_rate=" << sampleRate
              << " align_off_first=" << unalignedImpulse
              << " align_on_first=" << alignedImpulse << '\n';
}

void reportLatencyParameterAutomation (juce::AudioProcessor& processor,
                                       const juce::String& name, double sampleRate)
{
    if (sampleRate != 48000.0)
        return;
    for (const auto* parameterName : { "Lim Mode", "Lim Quality", "PDC", "Align",
                                       "Max Window", "Oversampling", "Route" })
    {
        if (auto* parameter = findParameter (processor, parameterName))
            std::cout << "LATENCY_PARAM plugin=" << name << " parameter=" << parameterName
                      << " automatable=" << (parameter->isAutomatable() ? 1 : 0) << '\n';
    }
}

void auditSatAdditiveLatency (juce::AudioProcessor& processor, double sampleRate)
{
    configureSatOversamplingPath (processor);
    setParameter (processor, "Lim Mode", 1.0f);
    setParameter (processor, "Lim Quality", 0.0f);
    settle (processor);
    const int oversamplingLatency = processor.getLatencySamples();
    if (oversamplingLatency <= 0)
        throw std::runtime_error ("SAT oversampling path did not report latency");

    setParameter (processor, "Lim Quality", 1.0f);
    settle (processor);
    requireEqual (processor.getLatencySamples(), oversamplingLatency + truePeakLatency (sampleRate),
                  "SAT oversampling plus True Peak latency");
    std::cout << "SAT_ADDITIVE sample_rate=" << sampleRate
              << " oversampling=" << oversamplingLatency
              << " with_true_peak=" << processor.getLatencySamples() << '\n';
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    try
    {
        if (argc != 2)
            throw std::runtime_error ("Usage: TRPdcAlignmentAuditProbe <plugin.vst3>");

        juce::VST3PluginFormat scanner;
        juce::OwnedArray<juce::PluginDescription> descriptions;
        scanner.findAllTypesForFile (descriptions, juce::String::fromUTF8 (argv[1]));
        if (descriptions.isEmpty())
            throw std::runtime_error ("VST3 was not found");

        juce::AudioPluginFormatManager manager;
        manager.addDefaultFormats();
        constexpr std::array<double, 4> sampleRates { 44100.0, 48000.0, 96000.0, 192000.0 };

        for (const auto sampleRate : sampleRates)
        {
            auto plugin = createPlugin (manager, *descriptions[0], sampleRate);
            auditParameterContract (*plugin, descriptions[0]->name, sampleRate);
            plugin->prepareToPlay (sampleRate, 256);
            const auto name = descriptions[0]->name;
            auditLimiterContract (*plugin, name, sampleRate);
            auditAlignPdcMatrix (*plugin, name, sampleRate);
            auditPhysicalAlignment (*plugin, name, sampleRate);
            reportLatencyParameterAutomation (*plugin, name, sampleRate);
            if (name == "SAT-TR")
                auditSatAdditiveLatency (*plugin, sampleRate);
            plugin->releaseResources();
        }

        std::cout << "PASS: PDC/alignment/limiter latency audit for "
                  << descriptions[0]->name << '\n';
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "FAIL: " << exception.what() << '\n';
        return 1;
    }
}
