#include "../../AudioAnalysis/SpectrumAnalyser.h"

namespace TR::AudioAnalysis
{
void SimpleSpectrumFifo::setEnabled(bool shouldCapture) noexcept
{
    const auto previous = enabled.exchange(shouldCapture, std::memory_order_acq_rel);
    if (shouldCapture && ! previous)
    {
        readPosition.store(writePosition.load(std::memory_order_acquire), std::memory_order_release);
        hasPublishedWindow.store(false, std::memory_order_release);
    }
    else if (! shouldCapture)
    {
        hasPublishedWindow.store(false, std::memory_order_release);
    }
}

void SimpleSpectrumFifo::pushMono(const juce::AudioBuffer<float>& buffer) noexcept
{
    if (! enabled.load(std::memory_order_acquire) || buffer.getNumSamples() <= 0)
        return;

    const auto channels = juce::jmin(2, buffer.getNumChannels());
    if (channels <= 0)
        return;

    auto write = writePosition.load(std::memory_order_relaxed);
    const auto read = readPosition.load(std::memory_order_acquire);
    const auto freeSamples = static_cast<uint32_t>(capacity) - (write - read);
    const auto toWrite = juce::jmin(static_cast<uint32_t>(buffer.getNumSamples()), freeSamples);

    for (uint32_t sample = 0; sample < toWrite; ++sample)
    {
        auto mono = buffer.getSample(0, static_cast<int>(sample));
        if (channels == 2)
            mono = 0.5f * (mono + buffer.getSample(1, static_cast<int>(sample)));
        samples[static_cast<size_t>((write + sample) & (capacity - 1))] = mono;
    }

    writePosition.store(write + toWrite, std::memory_order_release);
}

bool SimpleSpectrumFifo::copyLatest(float* destination, int sampleCount,
                                    int minimumAdvance) noexcept
{
    if (destination == nullptr || sampleCount <= 0 || sampleCount > capacity)
        return false;

    if (minimumAdvance <= 0)
        minimumAdvance = sampleCount;
    minimumAdvance = juce::jlimit(1, sampleCount, minimumAdvance);

    const auto write = writePosition.load(std::memory_order_acquire);
    const auto read = readPosition.load(std::memory_order_relaxed);
    const auto available = write - read;
    const auto firstWindow = ! hasPublishedWindow.load(std::memory_order_acquire);
    if (available < static_cast<uint32_t>(firstWindow ? sampleCount : minimumAdvance))
        return false;

    const auto start = write - static_cast<uint32_t>(sampleCount);
    for (int sample = 0; sample < sampleCount; ++sample)
        destination[sample] = samples[static_cast<size_t>((start + static_cast<uint32_t>(sample))
                                                          & (capacity - 1))];

    readPosition.store(write, std::memory_order_release);
    hasPublishedWindow.store(true, std::memory_order_release);
    return true;
}

SimpleSpectrumAnalyser::SimpleSpectrumAnalyser()
{
    reset();
}

void SimpleSpectrumAnalyser::reset() noexcept
{
    fftData.fill(0.0f);
    currentFrame.decibels.fill(-100.0f);
    currentFrame.valid = false;
}

float SimpleSpectrumAnalyser::interpolateDecibels(const Frame& frame,
                                                   float exactPoint) noexcept
{
    if (! std::isfinite(exactPoint))
        return -100.0f;

    exactPoint = juce::jlimit(0.0f, static_cast<float>(pointCount - 1), exactPoint);
    const auto index = static_cast<int>(std::floor(exactPoint));
    if (index >= pointCount - 1)
        return frame.decibels.back();

    const auto sample = [&frame](int candidate)
    {
        return frame.decibels[static_cast<size_t>(juce::jlimit(0, pointCount - 1,
                                                               candidate))];
    };
    const auto y0 = sample(index - 1);
    const auto y1 = sample(index);
    const auto y2 = sample(index + 1);
    const auto y3 = sample(index + 2);
    const auto d0 = y1 - y0;
    const auto d1 = y2 - y1;
    const auto d2 = y3 - y2;
    const auto monotoneSlope = [](float left, float right)
    {
        if (left * right <= 0.0f || std::abs(left + right) < 1.0e-7f)
            return 0.0f;
        return 2.0f * left * right / (left + right);
    };
    const auto m1 = index == 0 ? d1 : monotoneSlope(d0, d1);
    const auto m2 = index + 1 == pointCount - 1 ? d1 : monotoneSlope(d1, d2);
    const auto t = exactPoint - static_cast<float>(index);
    const auto t2 = t * t;
    const auto t3 = t2 * t;
    const auto interpolated = (2.0f * t3 - 3.0f * t2 + 1.0f) * y1
                            + (t3 - 2.0f * t2 + t) * m1
                            + (-2.0f * t3 + 3.0f * t2) * y2
                            + (t3 - t2) * m2;
    return juce::jlimit(juce::jmin(y1, y2), juce::jmax(y1, y2), interpolated);
}

bool SimpleSpectrumAnalyser::update(SimpleSpectrumFifo& fifo, double sampleRate,
                                    int minimumAdvance, double elapsedSeconds) noexcept
{
    if (sampleRate <= 0.0 || ! fifo.copyLatest(fftData.data(), fftSize, minimumAdvance))
        return false;

    std::fill(fftData.begin() + fftSize, fftData.end(), 0.0f);
    window.multiplyWithWindowingTable(fftData.data(), fftSize);
    fft.performFrequencyOnlyForwardTransform(fftData.data());

    constexpr auto minimumFrequency = 10.0;
    const auto maximumFrequency = juce::jmin(30000.0, sampleRate * 0.475);
    const auto normalisation = 2.0f / static_cast<float>(fftSize);

    std::array<float, pointCount> measuredPoints {};
    for (int point = 0; point < pointCount; ++point)
    {
        const auto unit = static_cast<double>(point) / static_cast<double>(pointCount - 1);
        const auto frequency = minimumFrequency * std::pow(maximumFrequency / minimumFrequency, unit);
        const auto exactBin = frequency * static_cast<double>(fftSize) / sampleRate;
        const auto lower = juce::jlimit(1, fftSize / 2, static_cast<int>(std::floor(exactBin)));
        const auto upper = juce::jmin(fftSize / 2, lower + 1);
        const auto fraction = static_cast<float>(exactBin - std::floor(exactBin));
        const auto magnitude = juce::jmap(fraction,
                                          fftData[static_cast<size_t>(lower)],
                                          fftData[static_cast<size_t>(upper)]) * normalisation;
        measuredPoints[static_cast<size_t>(point)]
            = juce::Decibels::gainToDecibels(magnitude, -100.0f);
    }

    for (int point = 0; point < pointCount; ++point)
    {
        const auto previousPoint = measuredPoints[static_cast<size_t>(juce::jmax(0, point - 1))];
        const auto measured = measuredPoints[static_cast<size_t>(point)] * 0.64f
                            + previousPoint * 0.18f
                            + measuredPoints[static_cast<size_t>(juce::jmin(pointCount - 1,
                                                                            point + 1))] * 0.18f;
        const auto previous = currentFrame.decibels[static_cast<size_t>(point)];
        const auto seconds = elapsedSeconds > 0.0 ? elapsedSeconds
                                                  : static_cast<double>(fftSize) / sampleRate;
        constexpr auto attackSeconds = 0.067;
        constexpr auto releaseSeconds = 0.259;
        const auto timeConstant = measured > previous ? attackSeconds : releaseSeconds;
        const auto coefficient = static_cast<float>(1.0 - std::exp(-seconds / timeConstant));
        currentFrame.decibels[static_cast<size_t>(point)] = previous
                                                          + coefficient * (measured - previous);
    }

    currentFrame.valid = true;
    return true;
}

SimpleSpectrumWorker::SimpleSpectrumWorker(SimpleSpectrumFifo& input,
                                           SimpleSpectrumFifo& output)
    : juce::Thread("TR spectrum analysis"), inputFifo(input), outputFifo(output)
{
    startThread(juce::Thread::Priority::low);
}

SimpleSpectrumWorker::~SimpleSpectrumWorker()
{
    signalThreadShouldExit();
    notify();
    stopThread(2000);
}

void SimpleSpectrumWorker::configure(bool analyseInput, bool analyseOutput,
                                     double sampleRate) noexcept
{
    inputEnabled.store(analyseInput, std::memory_order_release);
    outputEnabled.store(analyseOutput, std::memory_order_release);
    if (sampleRate > 0.0)
        currentSampleRate.store(sampleRate, std::memory_order_release);
    notify();
}

void SimpleSpectrumWorker::requestAnalysis() noexcept
{
    analysisRequested.store(true, std::memory_order_release);
    notify();
}

bool SimpleSpectrumWorker::copyLatest(Frame& input, Frame& output,
                                      std::uint64_t& inputSequence,
                                      std::uint64_t& outputSequence) const noexcept
{
    const juce::SpinLock::ScopedLockType lock(publicationLock);
    const auto changed = inputSequence != publishedInputSequence
                      || outputSequence != publishedOutputSequence;
    input = publishedInput;
    output = publishedOutput;
    inputSequence = publishedInputSequence;
    outputSequence = publishedOutputSequence;
    return changed;
}

void SimpleSpectrumWorker::publish(bool inputLayer, const Frame& frame) noexcept
{
    const juce::SpinLock::ScopedLockType lock(publicationLock);
    if (inputLayer)
    {
        publishedInput = frame;
        ++publishedInputSequence;
    }
    else
    {
        publishedOutput = frame;
        ++publishedOutputSequence;
    }
}

void SimpleSpectrumWorker::clearPublished(bool inputLayer) noexcept
{
    Frame empty;
    empty.decibels.fill(-100.0f);
    empty.valid = false;
    publish(inputLayer, empty);
}

void SimpleSpectrumWorker::run()
{
    bool inputWasEnabled = false;
    bool outputWasEnabled = false;
    auto lastInputMs = juce::Time::getMillisecondCounterHiRes();
    auto lastOutputMs = lastInputMs;

    while (! threadShouldExit())
    {
        wait(-1);
        if (threadShouldExit())
            break;

        const auto analyseInput = inputEnabled.load(std::memory_order_acquire);
        const auto analyseOutput = outputEnabled.load(std::memory_order_acquire);
        const auto sampleRate = currentSampleRate.load(std::memory_order_acquire);

        if (! analyseInput && inputWasEnabled)
        {
            inputAnalyser.reset();
            clearPublished(true);
        }
        if (! analyseOutput && outputWasEnabled)
        {
            outputAnalyser.reset();
            clearPublished(false);
        }
        inputWasEnabled = analyseInput;
        outputWasEnabled = analyseOutput;

        if (! analyseInput && ! analyseOutput)
            continue;
        if (! analysisRequested.exchange(false, std::memory_order_acq_rel))
            continue;

        const auto cycleStartMs = juce::Time::getMillisecondCounterHiRes();
        // Keep the 4096-sample frequency-resolution window, but require only about
        // 20 ms of new audio before the next 30 Hz worker tick. A 33 ms hop can sit
        // just above the samples delivered by three host blocks and alias to 15 Hz.
        const auto hopSamples = juce::jlimit(256, SimpleSpectrumAnalyser::fftSize,
                                             juce::roundToInt(sampleRate / 50.0));
        if (analyseInput)
        {
            const auto elapsed = juce::jmax(0.001, (cycleStartMs - lastInputMs) / 1000.0);
            if (inputAnalyser.update(inputFifo, sampleRate, hopSamples, elapsed))
            {
                publish(true, inputAnalyser.frame());
                lastInputMs = cycleStartMs;
            }
        }
        if (analyseOutput)
        {
            const auto elapsed = juce::jmax(0.001, (cycleStartMs - lastOutputMs) / 1000.0);
            if (outputAnalyser.update(outputFifo, sampleRate, hopSamples, elapsed))
            {
                publish(false, outputAnalyser.frame());
                lastOutputMs = cycleStartMs;
            }
        }

        const auto elapsedMs = juce::Time::getMillisecondCounterHiRes() - cycleStartMs;
        analysisMilliseconds.store(elapsedMs, std::memory_order_release);
    }
}
}
