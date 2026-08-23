#include <JuceHeader.h>

#include <algorithm>
#include <cmath>
#include <complex>
#include <functional>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <vector>

namespace
{
constexpr int kChannels = 2;
constexpr int kBlockSize = 256;

enum class SignalKind { impulse, tone, chirp, program };

struct RenderResult
{
    std::vector<float> source;
    std::vector<float> output;
    std::vector<int> boundaries;
    int latency = 0;
    bool finite = true;
};

struct Stats
{
    double peak = 0.0;
    double rms = 0.0;
    double dc = 0.0;
    double maxDelta = 0.0;
    double p99Delta = 0.0;
};

juce::AudioProcessorParameter* findParameter (juce::AudioProcessor& processor,
                                               const juce::String& name)
{
    for (auto* parameter : processor.getParameters())
        if (parameter != nullptr && parameter->getName (128).equalsIgnoreCase (name))
            return parameter;
    return nullptr;
}

bool setNormalised (juce::AudioProcessor& processor, const juce::String& name, float value)
{
    if (auto* parameter = findParameter (processor, name))
    {
        parameter->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, value));
        return true;
    }
    std::cerr << "MISSING_PARAMETER name=" << name << '\n';
    return false;
}

bool setText (juce::AudioProcessor& processor, const juce::String& name,
              const juce::String& text)
{
    if (auto* parameter = findParameter (processor, name))
    {
        parameter->setValueNotifyingHost (parameter->getValueForText (text));
        return true;
    }
    std::cerr << "MISSING_PARAMETER name=" << name << '\n';
    return false;
}

bool setStateProperty (juce::AudioProcessor& processor, const juce::Identifier& property,
                       const juce::var& value)
{
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    if (xml == nullptr)
        return false;
    auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.isValid())
        return false;
    tree.setProperty (property, value, nullptr);
    auto updatedXml = tree.createXml();
    juce::MemoryBlock updated;
    juce::AudioProcessor::copyXmlToBinary (*updatedXml, updated);
    processor.setStateInformation (updated.getData(), (int) updated.getSize());
    return true;
}

int getStateIntProperty (juce::AudioProcessor& processor, const juce::Identifier& property,
                         int fallback)
{
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    if (xml == nullptr)
        return fallback;
    const auto tree = juce::ValueTree::fromXml (*xml);
    if (! tree.isValid() || ! tree.hasProperty (property))
        return fallback;
    return (int) tree.getProperty (property);
}

void setCommonState (juce::AudioProcessor& processor)
{
    setText (processor, "Input", "0");
    setText (processor, "Output", "0");
    setNormalised (processor, "Mix", 1.0f);
    setNormalised (processor, "Lim Mode", 0.0f);
    setNormalised (processor, "Lim Quality", 0.0f);
    setNormalised (processor, "Sidechain", 0.0f);
    setNormalised (processor, "Chaos Filter", 0.0f);
    setNormalised (processor, "Chaos Delay", 0.0f);
    setText (processor, "Jitter", "0");
    setNormalised (processor, "Filter HP On", 0.0f);
    setNormalised (processor, "Filter LP On", 0.0f);
    setText (processor, "Pan", "0.5");
}

std::unique_ptr<juce::AudioPluginInstance> loadPlugin (
    juce::AudioPluginFormatManager& manager, const juce::String& path,
    double sampleRate, juce::String& name)
{
    juce::VST3PluginFormat scanner;
    juce::OwnedArray<juce::PluginDescription> descriptions;
    scanner.findAllTypesForFile (descriptions, path);
    if (descriptions.isEmpty())
        return {};
    juce::String error;
    auto plugin = manager.createPluginInstance (*descriptions[0], sampleRate, kBlockSize, error);
    if (plugin == nullptr)
        std::cerr << "LOAD_ERROR path=" << path << " error=" << error << '\n';
    else
        name = descriptions[0]->name;
    return plugin;
}

float bandLimitedNoise (double time, int channel, bool bright) noexcept
{
    constexpr double broad[] { 431.0, 683.0, 1051.0, 1597.0, 2371.0, 3461.0,
                               4877.0, 6427.0, 8231.0, 10333.0, 12601.0, 14939.0 };
    constexpr double high[] { 4217.0, 5039.0, 6079.0, 7211.0, 8461.0, 9857.0,
                              11351.0, 12919.0, 14621.0, 16273.0, 17681.0, 19301.0 };
    const auto& frequencies = bright ? high : broad;
    double sum = 0.0;
    for (int index = 0; index < 12; ++index)
    {
        const double phase = 0.731 * (double) (index + 1) * (double) (index + 3)
                           + 0.173 * (double) channel * (double) (index + 1);
        sum += std::sin (juce::MathConstants<double>::twoPi * frequencies[index] * time + phase);
    }
    return (float) (sum / std::sqrt (12.0));
}

float makeProgramSample (int channel, int sample, double sampleRate) noexcept
{
    const double time = (double) sample / sampleRate;
    const double beatSeconds = 0.5;
    const double beatPhase = std::fmod (time, beatSeconds);
    const int beat = (int) std::floor (time / beatSeconds);

    const double kickFreq = 46.0 + 62.0 * std::exp (-beatPhase * 22.0);
    const float kick = beatPhase < 0.24
        ? 0.34f * (float) std::exp (-beatPhase * 17.0)
            * (float) std::sin (juce::MathConstants<double>::twoPi * kickFreq * beatPhase)
        : 0.0f;

    const double snareTime = std::fmod (time + 0.5, 1.0);
    const float snare = snareTime < 0.18
        ? 0.13f * (float) std::exp (-snareTime * 25.0)
            * bandLimitedNoise (time, channel, false)
        : 0.0f;

    const double hatTime = std::fmod (time, 0.25);
    const float hat = hatTime < 0.055
        ? 0.035f * (float) std::exp (-hatTime * 75.0)
            * bandLimitedNoise (time, channel, true)
        : 0.0f;

    constexpr double notes[] { 55.0, 65.406, 73.416, 82.407 };
    const double bassFreq = notes[(beat / 2) & 3];
    const double notePhase = std::fmod (time, 1.0);
    const float bassEnv = (float) ((1.0 - std::exp (-notePhase * 35.0)) * std::exp (-notePhase * 1.8));
    float bass = 0.0f;
    for (int harmonic = 1; harmonic <= 5; ++harmonic)
        bass += (0.12f / (float) harmonic) * bassEnv
              * (float) std::sin (juce::MathConstants<double>::twoPi
                                  * bassFreq * (double) harmonic * time);

    const double voiceFundamental = 175.0 + 8.0 * std::sin (juce::MathConstants<double>::twoPi * 0.23 * time);
    const float voiceEnv = 0.45f + 0.55f * (float) std::sin (
        juce::MathConstants<double>::twoPi * 0.37 * time) * 0.5f + 0.275f;
    float voice = 0.0f;
    for (int harmonic = 1; harmonic <= 12; ++harmonic)
    {
        const double frequency = voiceFundamental * harmonic;
        const double formant = std::exp (-0.5 * std::pow ((frequency - 850.0) / 380.0, 2.0))
                             + 0.65 * std::exp (-0.5 * std::pow ((frequency - 1900.0) / 620.0, 2.0));
        voice += 0.018f * voiceEnv * (float) (formant / std::sqrt ((double) harmonic))
               * (float) std::sin (juce::MathConstants<double>::twoPi * frequency * time
                                   + channel * 0.07 * harmonic);
    }

    const float stereo = channel == 0 ? 1.0f : 0.94f;
    return stereo * (kick + snare + hat + bass + voice);
}

float sourceSample (SignalKind kind, int channel, int sample, double sampleRate,
                    double toneFrequency) noexcept
{
    const double time = (double) sample / sampleRate;
    if (kind == SignalKind::impulse)
        return sample == (int) std::lround (sampleRate * 0.1) ? (channel == 0 ? 0.5f : 0.41f) : 0.0f;
    if (kind == SignalKind::tone)
        return 0.2f * (float) std::sin (juce::MathConstants<double>::twoPi
                                       * toneFrequency * time);
    if (kind == SignalKind::chirp)
    {
        const double duration = 4.0;
        const double f0 = 30.0;
        const double f1 = juce::jmin (18000.0, sampleRate * 0.43);
        const double k = std::log (f1 / f0) / duration;
        const double phase = juce::MathConstants<double>::twoPi * f0 * (std::exp (k * time) - 1.0) / k;
        return 0.18f * (float) std::sin (phase + channel * 0.1);
    }
    return makeProgramSample (channel, sample, sampleRate);
}

using Automation = std::function<bool (juce::AudioProcessor&, int)>;

RenderResult render (juce::AudioProcessor& processor, double sampleRate, double seconds,
                     SignalKind kind, double toneFrequency = 997.0,
                     const Automation& automation = {})
{
    const int totalSamples = juce::jmax (1, (int) std::lround (sampleRate * seconds));
    RenderResult result;
    result.source.resize ((size_t) totalSamples * kChannels);
    result.output.resize ((size_t) totalSamples * kChannels);
    result.latency = processor.getLatencySamples();
    juce::MidiBuffer midi;
    for (int start = 0; start < totalSamples; start += kBlockSize)
    {
        const int count = juce::jmin (kBlockSize, totalSamples - start);
        if (automation && automation (processor, start))
            result.boundaries.push_back (start);
        juce::AudioBuffer<float> block (kChannels, count);
        for (int channel = 0; channel < kChannels; ++channel)
            for (int sample = 0; sample < count; ++sample)
            {
                const float value = sourceSample (kind, channel, start + sample,
                                                  sampleRate, toneFrequency);
                result.source[(size_t) (start + sample) * kChannels + (size_t) channel] = value;
                block.setSample (channel, sample, value);
            }
        processor.processBlock (block, midi);
        for (int channel = 0; channel < kChannels; ++channel)
            for (int sample = 0; sample < count; ++sample)
            {
                const float value = block.getSample (channel, sample);
                result.output[(size_t) (start + sample) * kChannels + (size_t) channel] = value;
                result.finite = result.finite && std::isfinite (value);
            }
    }
    result.latency = processor.getLatencySamples();
    return result;
}

Stats analyse (const std::vector<float>& signal, int startFrame = 0)
{
    Stats stats;
    const int frames = (int) signal.size() / kChannels;
    startFrame = juce::jlimit (0, frames, startFrame);
    std::vector<double> deltas;
    deltas.reserve ((size_t) juce::jmax (0, frames - startFrame) * kChannels);
    double sum = 0.0;
    double sumSquares = 0.0;
    size_t count = 0;
    for (int frame = startFrame; frame < frames; ++frame)
        for (int channel = 0; channel < kChannels; ++channel)
        {
            const double value = signal[(size_t) frame * kChannels + (size_t) channel];
            stats.peak = juce::jmax (stats.peak, std::abs (value));
            sum += value;
            sumSquares += value * value;
            ++count;
            if (frame > startFrame)
            {
                const double previous = signal[(size_t) (frame - 1) * kChannels + (size_t) channel];
                const double delta = std::abs (value - previous);
                stats.maxDelta = juce::jmax (stats.maxDelta, delta);
                deltas.push_back (delta);
            }
        }
    if (count > 0)
    {
        stats.rms = std::sqrt (sumSquares / (double) count);
        stats.dc = sum / (double) count;
    }
    if (! deltas.empty())
    {
        const size_t index = (deltas.size() * 99u) / 100u;
        std::nth_element (deltas.begin(), deltas.begin() + (ptrdiff_t) index, deltas.end());
        stats.p99Delta = deltas[index];
    }
    return stats;
}

double energy (const std::vector<float>& signal)
{
    return std::accumulate (signal.begin(), signal.end(), 0.0,
        [] (double sum, float value) { return sum + (double) value * value; });
}

double rmsRange (const std::vector<float>& signal, int startFrame, int endFrame)
{
    const int frames = (int) signal.size() / kChannels;
    startFrame = juce::jlimit (0, frames, startFrame);
    endFrame = juce::jlimit (startFrame, frames, endFrame);
    double sum = 0.0;
    size_t count = 0;
    for (int frame = startFrame; frame < endFrame; ++frame)
        for (int channel = 0; channel < kChannels; ++channel)
        {
            const double value = signal[(size_t) frame * kChannels + (size_t) channel];
            sum += value * value;
            ++count;
        }
    return count > 0 ? std::sqrt (sum / (double) count) : 0.0;
}

double differenceRms (const std::vector<float>& a, const std::vector<float>& b,
                      int startFrame)
{
    const int frames = juce::jmin ((int) a.size(), (int) b.size()) / kChannels;
    startFrame = juce::jlimit (0, frames, startFrame);
    double sum = 0.0;
    size_t count = 0;
    for (int frame = startFrame; frame < frames; ++frame)
        for (int channel = 0; channel < kChannels; ++channel)
        {
            const size_t index = (size_t) frame * kChannels + (size_t) channel;
            const double delta = (double) a[index] - (double) b[index];
            sum += delta * delta;
            ++count;
        }
    return count > 0 ? std::sqrt (sum / (double) count) : 0.0;
}

double toneAmplitude (const std::vector<float>& signal, double sampleRate, double frequency,
                      int startFrame, int endFrame)
{
    const int frames = (int) signal.size() / kChannels;
    startFrame = juce::jlimit (0, frames, startFrame);
    endFrame = juce::jlimit (startFrame, frames, endFrame);
    std::complex<double> sum {};
    for (int frame = startFrame; frame < endFrame; ++frame)
    {
        const double mono = 0.5 * ((double) signal[(size_t) frame * 2u]
                                + (double) signal[(size_t) frame * 2u + 1u]);
        const double phase = -juce::MathConstants<double>::twoPi * frequency
                           * (double) frame / sampleRate;
        sum += mono * std::complex<double> (std::cos (phase), std::sin (phase));
    }
    const int count = endFrame - startFrame;
    return count > 0 ? 2.0 * std::abs (sum) / (double) count : 0.0;
}

struct SpectralPeak
{
    double frequency = 0.0;
    double magnitude = 0.0;
};

struct SpectrumSummary
{
    double centroidHz = 0.0;
    double lowRatio = 0.0;
    double midRatio = 0.0;
    double highRatio = 0.0;
};

SpectralPeak dominantFrequency (const std::vector<float>& signal, double sampleRate,
                                int startFrame, int endFrame,
                                double minimumHz = 80.0, double maximumHz = 1000.0)
{
    const int frames = (int) signal.size() / kChannels;
    startFrame = juce::jlimit (0, frames, startFrame);
    endFrame = juce::jlimit (startFrame, frames, endFrame);
    const int available = endFrame - startFrame;
    if (available < 32)
        return {};

    int order = 0;
    while ((1 << (order + 1)) <= available && order < 18)
        ++order;
    const int fftSize = 1 << order;
    std::vector<float> data ((size_t) fftSize * 2u, 0.0f);
    double windowSum = 0.0;
    const int analysisStart = endFrame - fftSize;
    for (int index = 0; index < fftSize; ++index)
    {
        const double window = 0.5 - 0.5 * std::cos (
            juce::MathConstants<double>::twoPi * (double) index / (double) (fftSize - 1));
        const int frame = analysisStart + index;
        data[(size_t) index] = (float) (window * 0.5
            * ((double) signal[(size_t) frame * 2u]
             + (double) signal[(size_t) frame * 2u + 1u]));
        windowSum += window;
    }

    juce::dsp::FFT fft (order);
    fft.performFrequencyOnlyForwardTransform (data.data());
    const int firstBin = juce::jlimit (1, fftSize / 2,
        (int) std::ceil (minimumHz * fftSize / sampleRate));
    const int lastBin = juce::jlimit (firstBin, fftSize / 2,
        (int) std::floor (maximumHz * fftSize / sampleRate));
    int peakBin = firstBin;
    for (int bin = firstBin + 1; bin <= lastBin; ++bin)
        if (data[(size_t) bin] > data[(size_t) peakBin])
            peakBin = bin;

    double offset = 0.0;
    if (peakBin > firstBin && peakBin < lastBin)
    {
        const double left = std::log (juce::jmax (1.0e-20f, data[(size_t) peakBin - 1u]));
        const double centre = std::log (juce::jmax (1.0e-20f, data[(size_t) peakBin]));
        const double right = std::log (juce::jmax (1.0e-20f, data[(size_t) peakBin + 1u]));
        const double denominator = left - 2.0 * centre + right;
        if (std::abs (denominator) > 1.0e-20)
            offset = juce::jlimit (-0.5, 0.5, 0.5 * (left - right) / denominator);
    }
    return { ((double) peakBin + offset) * sampleRate / (double) fftSize,
             windowSum > 0.0 ? 2.0 * data[(size_t) peakBin] / windowSum : 0.0 };
}

SpectrumSummary spectrumSummary (const std::vector<float>& signal, double sampleRate,
                                 int startFrame, int endFrame)
{
    const int frames = (int) signal.size() / kChannels;
    startFrame = juce::jlimit (0, frames, startFrame);
    endFrame = juce::jlimit (startFrame, frames, endFrame);
    const int available = endFrame - startFrame;
    if (available < 32)
        return {};

    int order = 0;
    while ((1 << (order + 1)) <= available && order < 19)
        ++order;
    const int fftSize = 1 << order;
    std::vector<float> data ((size_t) fftSize * 2u, 0.0f);
    const int analysisStart = endFrame - fftSize;
    for (int index = 0; index < fftSize; ++index)
    {
        const double window = 0.5 - 0.5 * std::cos (
            juce::MathConstants<double>::twoPi * (double) index / (double) (fftSize - 1));
        const int frame = analysisStart + index;
        data[(size_t) index] = (float) (window * 0.5
            * ((double) signal[(size_t) frame * 2u]
             + (double) signal[(size_t) frame * 2u + 1u]));
    }

    juce::dsp::FFT fft (order);
    fft.performFrequencyOnlyForwardTransform (data.data());
    double total = 1.0e-30;
    double weighted = 0.0;
    double low = 0.0, mid = 0.0, high = 0.0;
    for (int bin = 1; bin <= fftSize / 2; ++bin)
    {
        const double frequency = (double) bin * sampleRate / (double) fftSize;
        const double power = (double) data[(size_t) bin] * (double) data[(size_t) bin];
        total += power;
        weighted += power * frequency;
        if (frequency < 250.0) low += power;
        else if (frequency < 4000.0) mid += power;
        else high += power;
    }
    return { weighted / total, low / total, mid / total, high / total };
}

double boundaryMaxDelta (const RenderResult& result)
{
    double maximum = 0.0;
    for (const int frame : result.boundaries)
        if (frame > 0)
            for (int channel = 0; channel < kChannels; ++channel)
                maximum = juce::jmax (maximum, std::abs (
                    (double) result.output[(size_t) frame * kChannels + (size_t) channel]
                  - (double) result.output[(size_t) (frame - 1) * kChannels + (size_t) channel]));
    return maximum;
}

void impulseMetrics (const RenderResult& result, double sampleRate,
                     double& energyRatio, double& centroidMs, double& tailMs)
{
    const int frames = (int) result.output.size() / kChannels;
    const int impulseFrame = (int) std::lround (sampleRate * 0.1);
    const double sourceEnergy = juce::jmax (1.0e-30, energy (result.source));
    energyRatio = energy (result.output) / sourceEnergy;
    double weighted = 0.0;
    double outputEnergy = 0.0;
    double peak = 0.0;
    for (int frame = impulseFrame; frame < frames; ++frame)
    {
        const double l = result.output[(size_t) frame * 2u];
        const double r = result.output[(size_t) frame * 2u + 1u];
        const double e = l * l + r * r;
        outputEnergy += e;
        weighted += (double) (frame - impulseFrame) * e;
        peak = juce::jmax (peak, juce::jmax (std::abs (l), std::abs (r)));
    }
    centroidMs = outputEnergy > 0.0 ? 1000.0 * weighted / outputEnergy / sampleRate : 0.0;
    int last = impulseFrame;
    const double threshold = peak * 0.001;
    for (int frame = impulseFrame; frame < frames; ++frame)
        if (std::abs (result.output[(size_t) frame * 2u]) > threshold
            || std::abs (result.output[(size_t) frame * 2u + 1u]) > threshold)
            last = frame;
    tailMs = 1000.0 * (double) (last - impulseFrame) / sampleRate;
}

double alignedErrorRms (const RenderResult& result, int ignoreFrames)
{
    const int frames = (int) result.output.size() / kChannels;
    const int latency = juce::jmax (0, result.latency);
    const int start = juce::jmax (ignoreFrames, latency);
    double sum = 0.0;
    size_t count = 0;
    for (int frame = start; frame < frames; ++frame)
        for (int channel = 0; channel < kChannels; ++channel)
        {
            const int sourceFrame = frame - latency;
            const double error = result.output[(size_t) frame * kChannels + (size_t) channel]
                               - result.source[(size_t) sourceFrame * kChannels + (size_t) channel];
            sum += error * error;
            ++count;
        }
    return count > 0 ? std::sqrt (sum / (double) count) : 0.0;
}

void writeWav (const juce::File& file, const std::vector<float>& interleaved, double sampleRate)
{
    file.deleteFile();
    auto stream = std::unique_ptr<juce::FileOutputStream> (file.createOutputStream());
    if (stream == nullptr)
        return;
    juce::WavAudioFormat format;
    auto writer = std::unique_ptr<juce::AudioFormatWriter> (
        format.createWriterFor (stream.release(), sampleRate, kChannels, 24, {}, 0));
    if (writer == nullptr)
        return;
    const int frames = (int) interleaved.size() / kChannels;
    juce::AudioBuffer<float> buffer (kChannels, frames);
    for (int frame = 0; frame < frames; ++frame)
        for (int channel = 0; channel < kChannels; ++channel)
            buffer.setSample (channel, frame,
                interleaved[(size_t) frame * kChannels + (size_t) channel]);
    writer->writeFromAudioSampleBuffer (buffer, 0, frames);
}

bool configureDisp (juce::AudioProcessor& plugin, int stages, int series,
                    float frequency, float shape, float feedback)
{
    setCommonState (plugin);
    return setText (plugin, "Stages", juce::String (stages))
        && setText (plugin, "Series", juce::String (series))
        && setText (plugin, "Frequency", juce::String (frequency, 3))
        && setText (plugin, "Shape", juce::String (shape, 4))
        && setText (plugin, "Feedback", juce::String (feedback, 4));
}

bool configureFreq (juce::AudioProcessor& plugin, int mode, int window,
                    float shiftHz, float feedback = 0.0f)
{
    setCommonState (plugin);
    const bool ok = setText (plugin, "Engine", "1")
        && setText (plugin, "Frequency", juce::String (shiftHz, 3))
        && setText (plugin, "Harm", "0")
        && setText (plugin, "Feedback", juce::String (feedback, 4))
        && setText (plugin, "Window", juce::String (window))
        && setText (plugin, "Max Window", juce::String (window))
        && setNormalised (plugin, "Align", 1.0f)
        && setNormalised (plugin, "PDC", 1.0f);
    juce::ignoreUnused (mode);
    return ok;
}

bool applyFreqMode (juce::AudioProcessor& plugin, int mode)
{
    auto* parameter = findParameter (plugin, "Hilbert Mode");
    if (parameter == nullptr)
        return false;
    parameter->setValueNotifyingHost (mode == 0 ? 0.0f : 1.0f);
    return std::abs (parameter->getValue() - (mode == 0 ? 0.0f : 1.0f)) < 0.001f;
}

bool configureStre (juce::AudioProcessor& plugin, int engine, float amount,
                    float pitch, int window)
{
    setCommonState (plugin);
    return setText (plugin, "Engine", juce::String (engine))
        && setText (plugin, "Amount", juce::String (amount, 2))
        && setText (plugin, "Pitch", juce::String (pitch, 4))
        && setText (plugin, "Grain", "80")
        && setText (plugin, "Window", juce::String (window))
        && setText (plugin, "Max Window", "8192")
        && setNormalised (plugin, "Align", 1.0f)
        && setNormalised (plugin, "PDC", 1.0f)
        && setNormalised (plugin, "Arm", 1.0f);
}

int timeMatchedPowerOfTwoWindow (int referenceWindow, double sampleRate)
{
    const double target = (double) referenceWindow * sampleRate / 48000.0;
    int lower = 64;
    while ((double) (lower * 2) <= target && lower < 8192)
        lower *= 2;
    const int upper = juce::jmin (8192, lower * 2);
    return std::abs (target - lower) <= std::abs (upper - target) ? lower : upper;
}

bool runDisp (juce::AudioPluginFormatManager& manager, const juce::String& path,
              const juce::File& outputDir, double sampleRate)
{
    bool ok = true;
    for (const auto& config : { std::tuple<const char*, int, int, float, float> { "moderate", 32, 1, 1000.0f, 0.0f },
                                { "deep", 128, 4, 350.0f, 0.75f } })
    {
        juce::String name;
        auto plugin = loadPlugin (manager, path, sampleRate, name);
        ok = plugin != nullptr && ok;
        if (plugin == nullptr) continue;
        configureDisp (*plugin, std::get<1> (config), std::get<2> (config),
                       std::get<3> (config), std::get<4> (config), 0.0f);
        plugin->prepareToPlay (sampleRate, kBlockSize);
        const auto result = render (*plugin, sampleRate, 2.5, SignalKind::impulse);
        double energyRatio = 0.0, centroidMs = 0.0, tailMs = 0.0;
        impulseMetrics (result, sampleRate, energyRatio, centroidMs, tailMs);
        const auto stats = analyse (result.output);
        std::cout << "DISP_IMPULSE sr=" << (int) sampleRate
                  << " config=" << std::get<0> (config)
                  << " energy_ratio=" << energyRatio
                  << " centroid_ms=" << centroidMs
                  << " tail_ms=" << tailMs
                  << " peak=" << stats.peak
                  << " finite=" << (result.finite ? 1 : 0) << '\n';
        ok = result.finite && stats.peak < 16.0
            && tailMs > centroidMs * 2.0 && stats.peak < 0.49 && ok;
        plugin->releaseResources();
    }

    for (const float feedback : { 0.95f, -0.95f, 1.0f, -1.0f })
    {
        juce::String name;
        auto plugin = loadPlugin (manager, path, sampleRate, name);
        if (plugin == nullptr) { ok = false; continue; }
        configureDisp (*plugin, 64, 2, 750.0f, 0.4f, feedback);
        plugin->prepareToPlay (sampleRate, kBlockSize);
        const auto result = render (*plugin, sampleRate, 5.0, SignalKind::impulse);
        const int frames = (int) result.output.size() / kChannels;
        const double tailRms = rmsRange (result.output, frames - (int) sampleRate, frames);
        const auto stats = analyse (result.output);
        std::cout << "DISP_FEEDBACK sr=" << (int) sampleRate
                  << " feedback=" << feedback
                  << " peak=" << stats.peak
                  << " final_rms=" << tailRms
                  << " finite=" << (result.finite ? 1 : 0) << '\n';
        ok = result.finite && stats.peak < 16.0 && ok;
        plugin->releaseResources();
    }

    juce::String name;
    auto automationPlugin = loadPlugin (manager, path, sampleRate, name);
    if (automationPlugin != nullptr)
    {
        configureDisp (*automationPlugin, 96, 3, 200.0f, 0.65f, 0.4f);
        automationPlugin->prepareToPlay (sampleRate, kBlockSize);
        int nextEvent = 1;
        const float values[] { 200.0f, 4200.0f, 80.0f, 1600.0f };
        auto automation = [&] (juce::AudioProcessor& processor, int start)
        {
            const int target = (int) std::lround (sampleRate * (double) nextEvent);
            if (nextEvent <= 3 && start >= target)
            {
                setText (processor, "Frequency", juce::String (values[nextEvent], 2));
                ++nextEvent;
                return true;
            }
            return false;
        };
        const auto result = render (*automationPlugin, sampleRate, 4.0, SignalKind::program, 997.0, automation);
        const auto stats = analyse (result.output, (int) sampleRate / 2);
        const double boundary = boundaryMaxDelta (result);
        std::cout << "DISP_AUTOMATION sr=" << (int) sampleRate
                  << " boundary_delta=" << boundary
                  << " p99_delta=" << stats.p99Delta
                  << " max_delta=" << stats.maxDelta
                  << " ratio=" << boundary / juce::jmax (1.0e-12, stats.p99Delta)
                  << " finite=" << (result.finite ? 1 : 0) << '\n';
        if ((int) sampleRate == 48000)
        {
            writeWav (outputDir.getChildFile ("source-program-48k.wav"), result.source, sampleRate);
            writeWav (outputDir.getChildFile ("DISP-deep-automation-48k.wav"), result.output, sampleRate);
        }
        ok = result.finite && stats.peak < 16.0 && ok;
        automationPlugin->releaseResources();
    }
    return ok;
}

bool runFreq (juce::AudioPluginFormatManager& manager, const juce::String& path,
              const juce::File& outputDir, double sampleRate)
{
    bool ok = true;
    constexpr double inputFrequency = 1000.0;
    constexpr double shift = 200.0;
    for (const auto& config : { std::tuple<const char*, int, int> { "linear128", 0, 128 },
                                { "linear512", 0, 512 },
                                { "linear2048", 0, 2048 },
                                { "allpass", 1, 512 } })
    {
        juce::String name;
        auto plugin = loadPlugin (manager, path, sampleRate, name);
        if (plugin == nullptr) { ok = false; continue; }
        configureFreq (*plugin, std::get<1> (config), std::get<2> (config), (float) shift);
        plugin->prepareToPlay (sampleRate, kBlockSize);
        const bool modeApplied = applyFreqMode (*plugin, std::get<1> (config));
        const auto result = render (*plugin, sampleRate, 2.5, SignalKind::tone, inputFrequency);
        const int frames = (int) result.output.size() / kChannels;
        const int start = frames - (int) sampleRate;
        const double desired = toneAmplitude (result.output, sampleRate, inputFrequency + shift, start, frames);
        const double image = toneAmplitude (result.output, sampleRate, inputFrequency - shift, start, frames);
        const double rejection = 20.0 * std::log10 (juce::jmax (1.0e-15, desired)
                                                   / juce::jmax (1.0e-15, image));
        const auto stats = analyse (result.output, start);
        std::cout << "FREQ_SIDEBAND sr=" << (int) sampleRate
                  << " config=" << std::get<0> (config)
                  << " mode_applied=" << (modeApplied ? 1 : 0)
                  << " desired=" << desired
                  << " image=" << image
                  << " rejection_db=" << rejection
                  << " latency=" << result.latency
                  << " peak=" << stats.peak
                  << " finite=" << (result.finite ? 1 : 0) << '\n';
        ok = modeApplied && result.finite && stats.peak < 16.0 && ok;
        plugin->releaseResources();
    }

    for (const int mode : { 0, 1 })
    {
        juce::String name;
        auto plugin = loadPlugin (manager, path, sampleRate, name);
        if (plugin == nullptr) { ok = false; continue; }
        configureFreq (*plugin, mode, 512, 0.0f);
        plugin->prepareToPlay (sampleRate, kBlockSize);
        const bool modeApplied = applyFreqMode (*plugin, mode);
        const auto result = render (*plugin, sampleRate, 2.0, SignalKind::tone, inputFrequency);
        const double error = alignedErrorRms (result, (int) sampleRate / 2);
        const int frames = (int) result.output.size() / kChannels;
        const double inputAmp = toneAmplitude (result.source, sampleRate, inputFrequency,
                                               frames - (int) sampleRate, frames);
        const double outputAmp = toneAmplitude (result.output, sampleRate, inputFrequency,
                                                frames - (int) sampleRate, frames);
        std::cout << "FREQ_ZERO sr=" << (int) sampleRate
                  << " mode=" << (mode == 0 ? "linear" : "allpass")
                  << " mode_applied=" << (modeApplied ? 1 : 0)
                  << " latency=" << result.latency
                  << " aligned_error_rms=" << error
                  << " amplitude_ratio=" << outputAmp / juce::jmax (1.0e-15, inputAmp)
                  << " finite=" << (result.finite ? 1 : 0) << '\n';
        ok = modeApplied && result.finite && ok;
        plugin->releaseResources();
    }

    for (const float feedback : { 1.0f, -1.0f })
    {
        juce::String name;
        auto plugin = loadPlugin (manager, path, sampleRate, name);
        if (plugin == nullptr) { ok = false; continue; }
        configureFreq (*plugin, 0, 512, 200.0f, feedback);
        plugin->prepareToPlay (sampleRate, kBlockSize);
        const bool modeApplied = applyFreqMode (*plugin, 0);
        const auto result = render (*plugin, sampleRate, 4.0, SignalKind::impulse);
        const auto stats = analyse (result.output);
        const int frames = (int) result.output.size() / kChannels;
        const double finalRms = rmsRange (result.output, frames - (int) sampleRate, frames);
        std::cout << "FREQ_FEEDBACK sr=" << (int) sampleRate
                  << " feedback=" << feedback
                  << " peak=" << stats.peak
                  << " final_rms=" << finalRms
                  << " finite=" << (result.finite ? 1 : 0) << '\n';
        ok = modeApplied && result.finite && stats.peak < 32.0 && ok;
        plugin->releaseResources();
    }

    if ((int) sampleRate == 48000)
        for (const int mode : { 0, 1 })
        {
            juce::String name;
            auto plugin = loadPlugin (manager, path, sampleRate, name);
            if (plugin == nullptr) { ok = false; continue; }
            configureFreq (*plugin, mode, 512, 200.0f);
            plugin->prepareToPlay (sampleRate, kBlockSize);
            ok = applyFreqMode (*plugin, mode) && ok;
            const auto result = render (*plugin, sampleRate, 4.0, SignalKind::program);
            writeWav (outputDir.getChildFile (mode == 0 ? "FREQ-linear512-48k.wav"
                                                       : "FREQ-allpass-48k.wav"),
                      result.output, sampleRate);
            plugin->releaseResources();
        }
    return ok;
}

bool runStre (juce::AudioPluginFormatManager& manager, const juce::String& path,
              const juce::File& outputDir, double sampleRate)
{
    bool ok = true;
    const char* engineNames[] { "stretch", "grain", "fft1", "fft2" };
    for (int engine = 0; engine < 4; ++engine)
    {
        juce::String name;
        auto plugin = loadPlugin (manager, path, sampleRate, name);
        if (plugin == nullptr) { ok = false; continue; }
        configureStre (*plugin, engine, 55.0f, 0.5f, engine < 2 ? 512 : 1024);
        plugin->prepareToPlay (sampleRate, kBlockSize);
        const auto result = render (*plugin, sampleRate, 4.0, SignalKind::program);
        const auto sourceStats = analyse (result.source, (int) sampleRate);
        const auto outputStats = analyse (result.output, (int) sampleRate);
        std::cout << "STRE_PROGRAM sr=" << (int) sampleRate
                  << " engine=" << engineNames[engine]
                  << " latency=" << result.latency
                  << " rms_ratio=" << outputStats.rms / juce::jmax (1.0e-15, sourceStats.rms)
                  << " peak=" << outputStats.peak
                  << " max_delta=" << outputStats.maxDelta
                  << " p99_delta=" << outputStats.p99Delta
                  << " finite=" << (result.finite ? 1 : 0) << '\n';
        if ((int) sampleRate == 48000)
            writeWav (outputDir.getChildFile (juce::String ("STRE-") + engineNames[engine] + "-48k.wav"),
                      result.output, sampleRate);
        ok = result.finite && outputStats.peak < 16.0 && ok;
        plugin->releaseResources();

        auto pitchPlugin = loadPlugin (manager, path, sampleRate, name);
        if (pitchPlugin == nullptr) { ok = false; continue; }
        configureStre (*pitchPlugin, engine, 35.0f, 0.75f, engine < 2 ? 512 : 1024);
        pitchPlugin->prepareToPlay (sampleRate, kBlockSize);
        const auto pitchResult = render (*pitchPlugin, sampleRate, 3.5, SignalKind::tone, 220.0);
        const int frames = (int) pitchResult.output.size() / kChannels;
        const int start = frames - (int) sampleRate;
        const double expected = toneAmplitude (pitchResult.output, sampleRate, 440.0, start, frames);
        const double residual = toneAmplitude (pitchResult.output, sampleRate, 220.0, start, frames);
        const auto pitchStats = analyse (pitchResult.output, start);
        const auto spectralPeak = dominantFrequency (pitchResult.output, sampleRate, start, frames);
        std::cout << "STRE_PITCH sr=" << (int) sampleRate
                  << " engine=" << engineNames[engine]
                  << " latency=" << pitchResult.latency
                  << " output_rms=" << pitchStats.rms
                  << " dominant_hz=" << spectralPeak.frequency
                  << " dominant_amp=" << spectralPeak.magnitude
                  << " expected440=" << expected
                  << " residual220=" << residual
                  << " ratio_db=" << 20.0 * std::log10 (juce::jmax (1.0e-15, expected)
                                                        / juce::jmax (1.0e-15, residual))
                  << " finite=" << (pitchResult.finite ? 1 : 0) << '\n';
        ok = pitchResult.finite && ok;
        pitchPlugin->releaseResources();

        if (engine != 1)
        {
            const int referenceWindow = engine == 0 ? 512 : 1024;
            const int matchedWindow = timeMatchedPowerOfTwoWindow (referenceWindow, sampleRate);
            auto matchedPlugin = loadPlugin (manager, path, sampleRate, name);
            if (matchedPlugin == nullptr) { ok = false; continue; }
            configureStre (*matchedPlugin, engine, 35.0f, 0.75f, matchedWindow);
            matchedPlugin->prepareToPlay (sampleRate, kBlockSize);
            const auto matched = render (*matchedPlugin, sampleRate, 3.5, SignalKind::tone, 220.0);
            const int matchedFrames = (int) matched.output.size() / kChannels;
            const int matchedStart = matchedFrames - (int) sampleRate;
            const double matchedExpected = toneAmplitude (matched.output, sampleRate, 440.0,
                                                          matchedStart, matchedFrames);
            const double matchedResidual = toneAmplitude (matched.output, sampleRate, 220.0,
                                                          matchedStart, matchedFrames);
            const auto matchedStats = analyse (matched.output, matchedStart);
            const auto matchedPeak = dominantFrequency (matched.output, sampleRate,
                                                        matchedStart, matchedFrames);
            std::cout << "STRE_PITCH_TIME_MATCHED sr=" << (int) sampleRate
                      << " engine=" << engineNames[engine]
                      << " window=" << matchedWindow
                      << " latency=" << matched.latency
                      << " output_rms=" << matchedStats.rms
                      << " dominant_hz=" << matchedPeak.frequency
                      << " dominant_amp=" << matchedPeak.magnitude
                      << " expected440=" << matchedExpected
                      << " residual220=" << matchedResidual
                      << " ratio_db=" << 20.0 * std::log10 (
                          juce::jmax (1.0e-15, matchedExpected)
                          / juce::jmax (1.0e-15, matchedResidual))
                      << " finite=" << (matched.finite ? 1 : 0) << '\n';
            ok = matched.finite && ok;
            matchedPlugin->releaseResources();
        }
    }

    for (const int engine : { 2, 3 })
    {
        juce::String name;
        auto plugin = loadPlugin (manager, path, sampleRate, name);
        if (plugin == nullptr) { ok = false; continue; }
        configureStre (*plugin, engine, 55.0f, 0.5f, 256);
        plugin->prepareToPlay (sampleRate, kBlockSize);
        int nextEvent = 1;
        const int windows[] { 256, 2048, 512, 4096 };
        auto automation = [&] (juce::AudioProcessor& processor, int start)
        {
            const int target = (int) std::lround (sampleRate * (double) nextEvent);
            if (nextEvent <= 3 && start >= target)
            {
                setText (processor, "Window", juce::String (windows[nextEvent]));
                ++nextEvent;
                return true;
            }
            return false;
        };
        const auto result = render (*plugin, sampleRate, 5.0, SignalKind::program, 997.0, automation);
        const auto stats = analyse (result.output, (int) sampleRate / 2);
        const double boundary = boundaryMaxDelta (result);
        std::cout << "STRE_WINDOW sr=" << (int) sampleRate
                  << " engine=" << engineNames[engine]
                  << " boundary_delta=" << boundary
                  << " p99_delta=" << stats.p99Delta
                  << " max_delta=" << stats.maxDelta
                  << " max_to_p99=" << stats.maxDelta / juce::jmax (1.0e-12, stats.p99Delta)
                  << " finite=" << (result.finite ? 1 : 0) << '\n';
        ok = result.finite && stats.peak < 16.0 && ok;
        plugin->releaseResources();
    }
    return ok;
}

double parameterPlainValue (juce::AudioProcessor& processor, const juce::String& name)
{
    if (auto* parameter = findParameter (processor, name))
        return parameter->getText (parameter->getValue(), 128).getDoubleValue();
    return -1.0;
}

bool runStrePitchSweep (juce::AudioPluginFormatManager& manager, const juce::File& outputDir,
                        const juce::String& path)
{
    bool ok = true;
    outputDir.createDirectory();
    const char* engineNames[] { "stretch", "grain", "fft1", "fft2" };
    for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        for (int engine = 0; engine < 4; ++engine)
            for (const float amount : { 0.0f, 35.0f, 70.0f })
            {
                juce::String name;
                auto plugin = loadPlugin (manager, path, sampleRate, name);
                if (plugin == nullptr) { ok = false; continue; }
                const int referenceWindow = engine < 2 ? 512 : 1024;
                const int window = timeMatchedPowerOfTwoWindow (referenceWindow, sampleRate);
                configureStre (*plugin, engine, amount, 0.75f, window);
                plugin->prepareToPlay (sampleRate, kBlockSize);
                const double actualWindow = parameterPlainValue (*plugin, "Window");
                const double actualGrain = parameterPlainValue (*plugin, "Grain");
                const auto result = render (*plugin, sampleRate, 2.2, SignalKind::tone, 220.0);
                const int frames = (int) result.output.size() / kChannels;
                const int start = frames - (int) std::lround (sampleRate * 0.75);
                const auto stats = analyse (result.output, start);
                const auto peak = dominantFrequency (result.output, sampleRate, start, frames);
                const double amplitude220 = toneAmplitude (result.output, sampleRate, 220.0, start, frames);
                const double amplitude440 = toneAmplitude (result.output, sampleRate, 440.0, start, frames);
                const double cents = peak.frequency > 0.0
                    ? 1200.0 * std::log2 (peak.frequency / 440.0) : -9999.0;
                std::cout << "STRE_SWEEP sr=" << (int) sampleRate
                          << " engine=" << engineNames[engine]
                          << " amount=" << amount
                          << " requested_window=" << window
                          << " parameter_window=" << actualWindow
                          << " parameter_grain_ms=" << actualGrain
                          << " dominant_hz=" << peak.frequency
                          << " cents_error=" << cents
                          << " output_rms=" << stats.rms
                          << " peak=" << stats.peak
                          << " amplitude220=" << amplitude220
                          << " amplitude440=" << amplitude440
                          << " finite=" << (result.finite ? 1 : 0) << '\n';
                if (engine == 0)
                    writeWav (outputDir.getChildFile ("STRE-stretch-" + juce::String ((int) sampleRate)
                                                      + "-amount" + juce::String ((int) amount) + ".wav"),
                              result.output, sampleRate);
                ok = result.finite && stats.peak < 16.0 && ok;
                plugin->releaseResources();
            }

    for (const int window : { 128, 256, 512, 1024 })
        for (const float grainMs : { 20.0f, 40.0f, 80.0f, 160.0f })
        {
            constexpr double sampleRate = 48000.0;
            juce::String name;
            auto plugin = loadPlugin (manager, path, sampleRate, name);
            if (plugin == nullptr) { ok = false; continue; }
            configureStre (*plugin, 1, 35.0f, 0.75f, window);
            setText (*plugin, "Grain", juce::String (grainMs, 2));
            plugin->prepareToPlay (sampleRate, kBlockSize);
            const auto result = render (*plugin, sampleRate, 2.2, SignalKind::tone, 220.0);
            const int frames = (int) result.output.size() / kChannels;
            const int start = frames - (int) std::lround (sampleRate * 0.75);
            const auto stats = analyse (result.output, start);
            const auto peak = dominantFrequency (result.output, sampleRate, start, frames);
            std::cout << "STRE_GRAIN_GRID window=" << window
                      << " grain_ms=" << grainMs
                      << " parameter_window=" << parameterPlainValue (*plugin, "Window")
                      << " parameter_grain_ms=" << parameterPlainValue (*plugin, "Grain")
                      << " dominant_hz=" << peak.frequency
                      << " output_rms=" << stats.rms
                      << " peak=" << stats.peak
                      << " finite=" << (result.finite ? 1 : 0) << '\n';
            ok = result.finite && stats.peak < 16.0 && ok;
            plugin->releaseResources();
        }

    for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        for (const int window : { 256, 512, 1024, 2048 })
        {
            juce::String name;
            auto plugin = loadPlugin (manager, path, sampleRate, name);
            if (plugin == nullptr) { ok = false; continue; }
            configureStre (*plugin, 0, 0.0f, 0.75f, window);
            plugin->prepareToPlay (sampleRate, kBlockSize);
            const auto result = render (*plugin, sampleRate, 2.2, SignalKind::tone, 220.0);
            const int frames = (int) result.output.size() / kChannels;
            const int start = frames - (int) std::lround (sampleRate * 0.75);
            const auto stats = analyse (result.output, start);
            const auto peak = dominantFrequency (result.output, sampleRate, start, frames);
            std::cout << "STRE_STRETCH_WINDOW_GRID sr=" << (int) sampleRate
                      << " window=" << window
                      << " parameter_window=" << parameterPlainValue (*plugin, "Window")
                      << " dominant_hz=" << peak.frequency
                      << " cents_error=" << (peak.frequency > 0.0
                          ? 1200.0 * std::log2 (peak.frequency / 440.0) : -9999.0)
                      << " output_rms=" << stats.rms
                      << " peak=" << stats.peak
                      << " finite=" << (result.finite ? 1 : 0) << '\n';
            ok = result.finite && stats.peak < 16.0 && ok;
            plugin->releaseResources();
        }

    for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        for (const double inputHz : { 220.0, 440.0 })
            for (const double ratio : { 0.25, 0.5, 2.0, 4.0 })
                for (const float amount : { 0.0f, 35.0f, 70.0f })
                {
                    juce::String name;
                    auto plugin = loadPlugin (manager, path, sampleRate, name);
                    if (plugin == nullptr) { ok = false; continue; }
                    const int window = timeMatchedPowerOfTwoWindow (512, sampleRate);
                    const float pitchControl = (float) (0.5 + std::log2 (ratio) * 0.25);
                    configureStre (*plugin, 0, amount, pitchControl, window);
                    plugin->prepareToPlay (sampleRate, kBlockSize);
                    const auto result = render (*plugin, sampleRate, 2.2, SignalKind::tone, inputHz);
                    const int frames = (int) result.output.size() / kChannels;
                    const int start = frames - (int) std::lround (sampleRate * 0.75);
                    const auto stats = analyse (result.output, start);
                    const double expectedHz = inputHz * ratio;
                    const auto peak = dominantFrequency (result.output, sampleRate, start, frames,
                                                         juce::jmax (10.0, expectedHz * 0.55),
                                                         juce::jmin (sampleRate * 0.45, expectedHz * 1.8));
                    const double cents = peak.frequency > 0.0
                        ? 1200.0 * std::log2 (peak.frequency / expectedHz) : -9999.0;
                    const int overlap = juce::jmin (window - 1,
                        juce::jmin (window / 4, (int) std::lround (sampleRate * 0.005)));
                    const double segmentRateHz = sampleRate / (double) juce::jmax (1, window - overlap);
                    const double expectedAmplitude = toneAmplitude (result.output, sampleRate,
                                                                     expectedHz, start, frames);
                    const double segmentAmplitude = toneAmplitude (result.output, sampleRate,
                                                                    segmentRateHz, start, frames);
                    std::cout << "STRE_STRETCH_PITCH_MATRIX sr=" << (int) sampleRate
                              << " input_hz=" << inputHz
                              << " ratio=" << ratio
                              << " amount=" << amount
                              << " window=" << window
                              << " expected_hz=" << expectedHz
                              << " dominant_hz=" << peak.frequency
                              << " cents_error=" << cents
                              << " expected_amplitude=" << expectedAmplitude
                              << " segment_rate_hz=" << segmentRateHz
                              << " segment_amplitude=" << segmentAmplitude
                              << " output_rms=" << stats.rms
                              << " peak=" << stats.peak
                              << " finite=" << (result.finite ? 1 : 0) << '\n';
                    ok = result.finite && stats.peak < 16.0 && stats.rms > 1.0e-4
                        && std::abs (cents) <= 10.0 && ok;
                    plugin->releaseResources();
                }

    for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        for (const double inputHz : { 220.0, 440.0 })
            for (const double ratio : { 0.25, 0.5, 2.0, 4.0 })
                for (const float amount : { 0.0f, 35.0f, 70.0f })
                {
                    juce::String name;
                    auto plugin = loadPlugin (manager, path, sampleRate, name);
                    if (plugin == nullptr) { ok = false; continue; }
                    const int window = timeMatchedPowerOfTwoWindow (512, sampleRate);
                    const float pitchControl = (float) (0.5 + std::log2 (ratio) * 0.25);
                    configureStre (*plugin, 1, amount, pitchControl, window);
                    plugin->prepareToPlay (sampleRate, kBlockSize);
                    const auto result = render (*plugin, sampleRate, 2.2, SignalKind::tone, inputHz);
                    const int frames = (int) result.output.size() / kChannels;
                    const int start = frames - (int) std::lround (sampleRate * 0.75);
                    const auto stats = analyse (result.output, start);
                    const double expectedHz = inputHz * ratio;
                    const auto peak = dominantFrequency (result.output, sampleRate, start, frames,
                                                         juce::jmax (10.0, expectedHz * 0.55),
                                                         juce::jmin (sampleRate * 0.45, expectedHz * 1.8));
                    const double cents = peak.frequency > 0.0
                        ? 1200.0 * std::log2 (peak.frequency / expectedHz) : -9999.0;
                    std::cout << "STRE_GRAIN_PITCH_MATRIX sr=" << (int) sampleRate
                              << " input_hz=" << inputHz
                              << " ratio=" << ratio
                              << " amount=" << amount
                              << " window=" << window
                              << " expected_hz=" << expectedHz
                              << " dominant_hz=" << peak.frequency
                              << " cents_error=" << cents
                              << " output_rms=" << stats.rms
                              << " peak=" << stats.peak
                              << " finite=" << (result.finite ? 1 : 0) << '\n';
                    ok = result.finite && stats.peak < 1.0 && stats.rms > 0.02
                        && std::abs (cents) <= 10.0 && ok;
                    plugin->releaseResources();
                }

    for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        for (const int grainMs : { 20, 80 })
            for (const float amount : { 35.0f, 70.0f })
            {
                juce::String name;
                auto plugin = loadPlugin (manager, path, sampleRate, name);
                if (plugin == nullptr) { ok = false; continue; }
                const int window = timeMatchedPowerOfTwoWindow (512, sampleRate);
                configureStre (*plugin, 1, amount, 0.75f, window);
                setText (*plugin, "Grain", juce::String (grainMs));
                setText (*plugin, "Jitter", "35");
                plugin->prepareToPlay (sampleRate, kBlockSize);
                const auto result = render (*plugin, sampleRate, 2.2, SignalKind::tone, 220.0);
                const int frames = (int) result.output.size() / kChannels;
                const int start = frames - (int) std::lround (sampleRate * 0.75);
                const auto stats = analyse (result.output, start);
                const auto peak = dominantFrequency (result.output, sampleRate, start, frames, 300.0, 600.0);
                const double cents = peak.frequency > 0.0
                    ? 1200.0 * std::log2 (peak.frequency / 440.0) : -9999.0;
                std::cout << "STRE_GRAIN_JITTER_MATRIX sr=" << (int) sampleRate
                          << " grain_ms=" << grainMs
                          << " amount=" << amount
                          << " dominant_hz=" << peak.frequency
                          << " cents_error=" << cents
                          << " output_rms=" << stats.rms
                          << " peak=" << stats.peak
                          << " finite=" << (result.finite ? 1 : 0) << '\n';
                ok = result.finite && stats.peak < 1.0 && stats.rms > 0.05
                    && std::abs (cents) <= 30.0 && ok;
                plugin->releaseResources();
            }
    return ok;
}

bool runStreProgramQualification (juce::AudioPluginFormatManager& manager,
                                  const juce::File& outputDir, const juce::String& path)
{
    bool ok = true;
    outputDir.createDirectory();
    const char* engineNames[] { "stretch", "grain" };
    bool wroteSource = false;

    for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        for (int engine = 0; engine < 2; ++engine)
            for (const double ratio : { 0.25, 0.5, 2.0, 4.0 })
            {
                std::vector<float> amount35Output;
                for (const float amount : { 35.0f, 70.0f })
                {
                    juce::String name;
                    auto plugin = loadPlugin (manager, path, sampleRate, name);
                    if (plugin == nullptr) { ok = false; continue; }
                    const int window = timeMatchedPowerOfTwoWindow (512, sampleRate);
                    const float pitchControl = (float) (0.5 + std::log2 (ratio) * 0.25);
                    configureStre (*plugin, engine, amount, pitchControl, window);
                    plugin->prepareToPlay (sampleRate, kBlockSize);
                    const auto result = render (*plugin, sampleRate, 5.0, SignalKind::program);
                    const int frames = (int) result.output.size() / kChannels;
                    const int start = (int) std::lround (sampleRate);
                    const auto stats = analyse (result.output, start);
                    const auto spectrum = spectrumSummary (result.output, sampleRate, start, frames);
                    const auto sourceSpectrum = spectrumSummary (result.source, sampleRate, start, frames);
                    const double crest = stats.rms > 0.0 ? stats.peak / stats.rms : 0.0;
                    const double sourceHighRatio = juce::jmax (1.0e-30, sourceSpectrum.highRatio);
                    const double highRatioRelative = spectrum.highRatio / sourceHighRatio;
                    double amountPairDiffRms = -1.0;
                    if (amount < 36.0f)
                        amount35Output = result.output;
                    else if (! amount35Output.empty())
                        amountPairDiffRms = differenceRms (amount35Output, result.output, start);
                    std::cout << "STRE_PROGRAM_MATRIX sr=" << (int) sampleRate
                              << " engine=" << engineNames[engine]
                              << " ratio=" << ratio
                              << " amount=" << amount
                              << " rms=" << stats.rms
                              << " peak=" << stats.peak
                              << " crest=" << crest
                              << " dc=" << stats.dc
                              << " max_delta=" << stats.maxDelta
                              << " p99_delta=" << stats.p99Delta
                              << " centroid_hz=" << spectrum.centroidHz
                              << " low_ratio=" << spectrum.lowRatio
                              << " mid_ratio=" << spectrum.midRatio
                              << " high_ratio=" << spectrum.highRatio
                              << " source_centroid_hz=" << sourceSpectrum.centroidHz
                              << " source_high_ratio=" << sourceSpectrum.highRatio
                              << " high_ratio_relative=" << highRatioRelative
                              << " amount_pair_diff_rms=" << amountPairDiffRms
                              << " finite=" << (result.finite ? 1 : 0) << '\n';
                    ok = result.finite && stats.rms > 0.005 && stats.peak < 2.0
                        && std::abs (stats.dc) < 0.02 && stats.maxDelta < 2.0
                        && spectrum.centroidHz > 10.0 && ok;

                    if ((int) sampleRate == 48000 && amount >= 69.0f
                        && (std::abs (ratio - 0.5) < 0.01 || std::abs (ratio - 2.0) < 0.01))
                    {
                        if (! wroteSource)
                        {
                            writeWav (outputDir.getChildFile ("STRE-program-source-48k.wav"),
                                      result.source, sampleRate);
                            wroteSource = true;
                        }
                        const auto filename = juce::String ("STRE-program-") + engineNames[engine]
                            + (ratio < 1.0 ? "-0.5x-48k.wav" : "-2x-48k.wav");
                        writeWav (outputDir.getChildFile (filename), result.output, sampleRate);
                    }
                    plugin->releaseResources();
                }
            }

    for (const double sampleRate : { 48000.0, 96000.0, 192000.0 })
        for (int engine = 0; engine < 2; ++engine)
        {
            juce::String name;
            auto plugin = loadPlugin (manager, path, sampleRate, name);
            if (plugin == nullptr) { ok = false; continue; }
            const int window = timeMatchedPowerOfTwoWindow (512, sampleRate);
            configureStre (*plugin, engine, 20.0f, 0.5f, window);
            plugin->prepareToPlay (sampleRate, kBlockSize);
            int event = 0;
            const float pitchValues[] { 0.25f, 0.75f, 0.0f, 1.0f, 0.5f, 0.75f };
            const float amountValues[] { 35.0f, 70.0f, 20.0f, 80.0f, 50.0f, 35.0f };
            const int grainValues[] { 20, 160, 40, 80, 20, 120 };
            const float jitterValues[] { 0.0f, 35.0f, 0.0f, 70.0f, 20.0f, 35.0f };
            auto automation = [&] (juce::AudioProcessor& processor, int start)
            {
                if (event >= 6 || start < (int) std::lround (sampleRate * (double) (event + 1)))
                    return false;
                setText (processor, "Pitch", juce::String (pitchValues[event], 4));
                setText (processor, "Amount", juce::String (amountValues[event], 2));
                if (engine == 1)
                {
                    setText (processor, "Grain", juce::String (grainValues[event]));
                    setText (processor, "Jitter", juce::String (jitterValues[event], 2));
                }
                ++event;
                return true;
            };
            const auto result = render (*plugin, sampleRate, 8.0, SignalKind::program, 997.0, automation);
            const auto stats = analyse (result.output, (int) std::lround (sampleRate * 0.5));
            const double boundary = boundaryMaxDelta (result);
            const double boundaryRatio = boundary / juce::jmax (1.0e-12, stats.p99Delta);
            std::cout << "STRE_PROGRAM_AUTOMATION sr=" << (int) sampleRate
                      << " engine=" << engineNames[engine]
                      << " events=" << result.boundaries.size()
                      << " rms=" << stats.rms
                      << " peak=" << stats.peak
                      << " boundary_delta=" << boundary
                      << " p99_delta=" << stats.p99Delta
                      << " boundary_ratio=" << boundaryRatio
                      << " max_delta=" << stats.maxDelta
                      << " finite=" << (result.finite ? 1 : 0) << '\n';
            ok = result.finite && result.boundaries.size() == 6 && stats.rms > 0.005
                && stats.peak < 2.0 && boundary < 1.0 && boundaryRatio < 12.0 && ok;
            if ((int) sampleRate == 48000)
                writeWav (outputDir.getChildFile (juce::String ("STRE-program-")
                    + engineNames[engine] + "-automation-48k.wav"), result.output, sampleRate);
            plugin->releaseResources();
        }
    return ok;
}
} // namespace

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;
    std::cout << std::setprecision (9) << std::unitbuf;
    if (argc == 4 && juce::String::fromUTF8 (argv[1]) == "--stre-sweep")
    {
        juce::AudioPluginFormatManager manager;
        manager.addDefaultFormats();
        const bool ok = runStrePitchSweep (manager, juce::File (juce::String::fromUTF8 (argv[2])),
                                           juce::String::fromUTF8 (argv[3]));
        std::cout << (ok ? "PASS" : "FAIL") << ": DQ2 STRE pitch sweep\n";
        return ok ? 0 : 1;
    }
    if (argc == 4 && juce::String::fromUTF8 (argv[1]) == "--stre-program")
    {
        juce::AudioPluginFormatManager manager;
        manager.addDefaultFormats();
        const bool ok = runStreProgramQualification (
            manager, juce::File (juce::String::fromUTF8 (argv[2])),
            juce::String::fromUTF8 (argv[3]));
        std::cout << (ok ? "PASS" : "FAIL") << ": DQ2.4 STRE program qualification\n";
        return ok ? 0 : 1;
    }
    if (argc != 5)
    {
        std::cerr << "Usage: TRDQPhaseSpectralProbe <output-dir> <DISP.vst3> <FREQ.vst3> <STRE.vst3>\n";
        return 2;
    }

    const juce::File outputDir (juce::String::fromUTF8 (argv[1]));
    outputDir.createDirectory();
    juce::AudioPluginFormatManager manager;
    manager.addDefaultFormats();
    bool ok = true;
    for (const double sampleRate : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        ok = runDisp (manager, juce::String::fromUTF8 (argv[2]), outputDir, sampleRate) && ok;
        ok = runFreq (manager, juce::String::fromUTF8 (argv[3]), outputDir, sampleRate) && ok;
        ok = runStre (manager, juce::String::fromUTF8 (argv[4]), outputDir, sampleRate) && ok;
    }
    std::cout << (ok ? "PASS" : "FAIL") << ": DQ2 phase/spectral probe\n";
    return ok ? 0 : 1;
}
