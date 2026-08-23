#include <JuceHeader.h>

#include <cmath>
#include <fstream>
#include <functional>
#include <iostream>
#include <memory>
#include <vector>

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 256;
constexpr int totalSamples = 240000;

struct Fixture
{
    std::vector<float> mainL, mainR, sideL, sideR;
};

Fixture makeFixture()
{
    Fixture result;
    for (auto* values : { &result.mainL, &result.mainR, &result.sideL, &result.sideR })
        values->resize(totalSamples);

    for (int sample = 0; sample < totalSamples; ++sample)
    {
        const auto time = static_cast<double>(sample) / sampleRate;
        const auto sawPhase = std::fmod(130.8128 * time, 1.0);
        const auto gate = std::fmod(time, 0.25) < 0.085 ? 1.0f : 0.0f;
        result.mainL[static_cast<std::size_t>(sample)] =
            0.22f * (2.0f * static_cast<float>(sawPhase) - 1.0f)
            + 0.08f * std::sin(juce::MathConstants<double>::twoPi * 523.251 * time);
        result.mainR[static_cast<std::size_t>(sample)] =
            0.91f * result.mainL[static_cast<std::size_t>(sample)];
        result.sideL[static_cast<std::size_t>(sample)] =
            gate * (0.82f * std::sin(juce::MathConstants<double>::twoPi * 61.735 * time));
        result.sideR[static_cast<std::size_t>(sample)] =
            gate * (0.76f * std::sin(juce::MathConstants<double>::twoPi * 67.0 * time));
    }
    return result;
}

juce::AudioProcessorParameter* parameterNamed(juce::AudioProcessor& processor,
                                               const juce::String& name)
{
    for (auto* parameter : processor.getParameters())
        if (parameter != nullptr && parameter->getName(128).equalsIgnoreCase(name))
            return parameter;
    return nullptr;
}

void setParameter(juce::AudioProcessor& processor, const juce::String& name, float value)
{
    if (auto* parameter = parameterNamed(processor, name))
        parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, value));
}

std::unique_ptr<juce::AudioPluginInstance> loadPlugin(juce::AudioPluginFormatManager& manager,
                                                       const juce::String& path)
{
    juce::VST3PluginFormat scanner;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    scanner.findAllTypesForFile(descriptions, path);
    if (descriptions.isEmpty())
        return {};
    juce::String error;
    auto plugin = manager.createPluginInstance(*descriptions[0], sampleRate, blockSize, error);
    if (plugin == nullptr)
        std::cerr << "LOAD_ERROR path=" << path << " error=" << error << '\n';
    return plugin;
}

void writeWav(const juce::File& file, const std::vector<float>& left,
              const std::vector<float>& right)
{
    file.getParentDirectory().createDirectory();
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> writer(
        format.createWriterFor(stream.get(), sampleRate, 2, 24, {}, 0));
    if (writer == nullptr)
        throw std::runtime_error("Could not create WAV writer");
    stream.release();
    juce::AudioBuffer<float> audio(2, static_cast<int>(left.size()));
    audio.copyFrom(0, 0, left.data(), static_cast<int>(left.size()));
    audio.copyFrom(1, 0, right.data(), static_cast<int>(right.size()));
    writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
}

void describe(juce::AudioProcessor& plugin, std::ostream& output)
{
    output << "inputs=" << plugin.getBusCount(true)
           << " outputs=" << plugin.getBusCount(false)
           << " total_input_channels=" << plugin.getTotalNumInputChannels()
           << " total_output_channels=" << plugin.getTotalNumOutputChannels() << '\n';
    for (bool input : { true, false })
        for (int bus = 0; bus < plugin.getBusCount(input); ++bus)
            output << (input ? "input" : "output") << "_bus=" << bus
                   << " name=" << plugin.getBus(input, bus)->getName()
                   << " enabled=" << plugin.getBus(input, bus)->isEnabled()
                   << " channels=" << plugin.getChannelCountOfBus(input, bus) << '\n';
    for (auto* parameter : plugin.getParameters())
    {
        if (parameter == nullptr || parameter->getName(128).equalsIgnoreCase("MIDI"))
            continue;
        output << "parameter=" << parameter->getName(128);
        for (float value : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
            output << " | " << value << '=' << parameter->getText(value, 64);
        output << '\n';
    }
}

void renderCase(juce::AudioProcessor& plugin, const Fixture& fixture,
                const juce::File& outputDirectory, const juce::String& name)
{
    const auto channels = juce::jmax(plugin.getTotalNumInputChannels(),
                                     plugin.getTotalNumOutputChannels());
    std::vector<float> outputL(totalSamples), outputR(totalSamples);
    for (int offset = 0; offset < totalSamples; offset += blockSize)
    {
        const auto count = juce::jmin(blockSize, totalSamples - offset);
        juce::AudioBuffer<float> block(juce::jmax(2, channels), count);
        block.clear();
        block.copyFrom(0, 0, fixture.mainL.data() + offset, count);
        block.copyFrom(1, 0, fixture.mainR.data() + offset, count);
        if (channels >= 4)
        {
            block.copyFrom(2, 0, fixture.sideL.data() + offset, count);
            block.copyFrom(3, 0, fixture.sideR.data() + offset, count);
        }
        juce::MidiBuffer midi;
        plugin.processBlock(block, midi);
        for (int sample = 0; sample < count; ++sample)
        {
            outputL[static_cast<std::size_t>(offset + sample)] = block.getSample(0, sample);
            outputR[static_cast<std::size_t>(offset + sample)] = block.getSample(1, sample);
        }
    }
    writeWav(outputDirectory.getChildFile(name + ".wav"), outputL, outputR);
}

void renderFresh(juce::AudioPluginFormatManager& manager, const juce::String& path,
                 const Fixture& fixture, const juce::File& outputDirectory,
                 const juce::String& name,
                 const std::function<void(juce::AudioProcessor&)>& configure)
{
    auto plugin = loadPlugin(manager, path);
    if (plugin == nullptr)
        throw std::runtime_error("Reference plugin failed to reload");
    plugin->enableAllBuses();
    configure(*plugin);
    plugin->prepareToPlay(sampleRate, blockSize);
    renderCase(*plugin, fixture, outputDirectory, name);
    plugin->releaseResources();
}

void runReference(juce::AudioPluginFormatManager& manager, const juce::String& path,
                  const juce::File& outputDirectory, bool kilohearts)
{
    auto plugin = loadPlugin(manager, path);
    if (plugin == nullptr)
        throw std::runtime_error("Reference plugin failed to load");
    plugin->enableAllBuses();
    outputDirectory.createDirectory();
    std::ofstream contract(outputDirectory.getChildFile("contract.txt").getFullPathName().toStdString());
    describe(*plugin, contract);
    const auto fixture = makeFixture();

    if (kilohearts)
    {
        for (float rectify : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            renderFresh(manager, path, fixture, outputDirectory,
                "rectify-" + juce::String(static_cast<int>(rectify * 100.0f)),
                [rectify](juce::AudioProcessor& fresh)
                {
                    setParameter(fresh, "Mix", 1.0f);
                    setParameter(fresh, "Spread", 0.0f);
                    setParameter(fresh, "Bias", 0.0f);
                    setParameter(fresh, "Rectify", rectify);
                });
        }
        for (float bias : { 0.0f, 0.5f, 1.0f })
        {
            renderFresh(manager, path, fixture, outputDirectory,
                "bias-" + juce::String(static_cast<int>(bias * 100.0f)),
                [bias](juce::AudioProcessor& fresh)
                {
                    setParameter(fresh, "Mix", 1.0f);
                    setParameter(fresh, "Spread", 0.0f);
                    setParameter(fresh, "Rectify", 0.5f);
                    setParameter(fresh, "Bias", bias);
                });
        }
		for (float bias : { 0.0f, 0.5f, 1.0f })
			for (float rectify : { 0.0f, 0.5f, 1.0f })
			{
				renderFresh(manager, path, fixture, outputDirectory,
					"bias-rectify-" + juce::String(static_cast<int>(bias * 100.0f))
						+ "-" + juce::String(static_cast<int>(rectify * 100.0f)),
					[bias, rectify](juce::AudioProcessor& fresh)
					{
						setParameter(fresh, "Mix", 1.0f);
						setParameter(fresh, "Spread", 0.0f);
						setParameter(fresh, "Bias", bias);
						setParameter(fresh, "Rectify", rectify);
					});
			}
        for (float spread : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
        {
            renderFresh(manager, path, fixture, outputDirectory,
                "spread-" + juce::String(static_cast<int>(spread * 100.0f)),
                [spread](juce::AudioProcessor& fresh)
                {
                    setParameter(fresh, "Mix", 1.0f);
                    setParameter(fresh, "Frequency", 0.5f);
                    setParameter(fresh, "Bias", 0.0f);
                    setParameter(fresh, "Rectify", 0.5f);
                    setParameter(fresh, "Spread", spread);
                });
        }
    }
    else
    {
        for (float release : { 0.0f, 0.25f, 0.5f, 1.0f })
        {
            renderFresh(manager, path, fixture, outputDirectory,
                "release-" + juce::String(static_cast<int>(release * 100.0f)),
                [release](juce::AudioProcessor& fresh)
                {
                    setParameter(fresh, "Bypass", 0.0f);
                    setParameter(fresh, "MergeAux", 0.0f);
                    setParameter(fresh, "Attack", 0.0f);
                    setParameter(fresh, "Release", release);
                    setParameter(fresh, "Gain", 0.0f);
                    setParameter(fresh, "Filter Type", 0.0f);
                });
        }
        for (float filter : { 0.0f, 1.0f })
        {
            renderFresh(manager, path, fixture, outputDirectory,
                filter == 0.0f ? "filter-naive" : "filter-10hz",
                [filter](juce::AudioProcessor& fresh)
                {
                    setParameter(fresh, "Bypass", 0.0f);
                    setParameter(fresh, "MergeAux", 0.0f);
                    setParameter(fresh, "Attack", 0.0f);
                    setParameter(fresh, "Release", 0.0f);
                    setParameter(fresh, "Gain", 0.0f);
                    setParameter(fresh, "Filter Type", filter);
                });
        }
    }
}
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    if (argc != 4)
    {
        std::cerr << "Usage: TRRingModReferenceProbe <output-dir> <kHs Ring Mod.vst3> <RMSC.vst3>\n";
        return 2;
    }
    try
    {
        juce::AudioPluginFormatManager manager;
        manager.addDefaultFormats();
        const juce::File output(juce::String::fromUTF8(argv[1]));
        runReference(manager, juce::String::fromUTF8(argv[2]), output.getChildFile("kHs"), true);
        runReference(manager, juce::String::fromUTF8(argv[3]), output.getChildFile("RMSC"), false);
        std::cout << "PASS: ring-mod reference renders written\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
