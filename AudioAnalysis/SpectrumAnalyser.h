#pragma once

#include <JuceHeader.h>

#include <array>
#include <atomic>
#include <cstdint>

namespace TR::AudioAnalysis
{
class SimpleSpectrumFifo
{
public:
    static constexpr int capacity = 32768;
    void setEnabled(bool shouldCapture) noexcept;
    bool isEnabled() const noexcept { return enabled.load(std::memory_order_acquire); }
    void pushMono(const juce::AudioBuffer<float>&) noexcept;
    bool copyLatest(float* destination, int sampleCount, int minimumAdvance = 0) noexcept;

private:
    static_assert((capacity & (capacity - 1)) == 0);
    std::array<float, capacity> samples {};
    std::atomic<uint32_t> readPosition { 0 };
    std::atomic<uint32_t> writePosition { 0 };
    std::atomic<bool> enabled { false };
    std::atomic<bool> hasPublishedWindow { false };
};

class SimpleSpectrumAnalyser
{
public:
    static constexpr int fftOrder = 13;
    static constexpr int fftSize = 1 << fftOrder;
    static constexpr int pointCount = 320;
    struct Frame
    {
        std::array<float, pointCount> decibels {};
        bool valid = false;
    };
    SimpleSpectrumAnalyser();
    bool update(SimpleSpectrumFifo&, double sampleRate,
                int minimumAdvance = fftSize, double elapsedSeconds = 0.0) noexcept;
    void reset() noexcept;
    const Frame& frame() const noexcept { return currentFrame; }
    static float interpolateDecibels(const Frame&, float exactPoint) noexcept;

private:
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window {
        fftSize, juce::dsp::WindowingFunction<float>::hann, false
    };
    std::array<float, fftSize * 2> fftData {};
    Frame currentFrame;
};

class SimpleSpectrumWorker final : private juce::Thread
{
public:
    using Frame = SimpleSpectrumAnalyser::Frame;
    SimpleSpectrumWorker(SimpleSpectrumFifo& input, SimpleSpectrumFifo& output);
    ~SimpleSpectrumWorker() override;
    void configure(bool analyseInput, bool analyseOutput, double sampleRate) noexcept;
    void requestAnalysis() noexcept;
    bool copyLatest(Frame& input, Frame& output,
                    std::uint64_t& inputSequence,
                    std::uint64_t& outputSequence) const noexcept;
    double latestAnalysisMilliseconds() const noexcept
    {
        return analysisMilliseconds.load(std::memory_order_acquire);
    }

private:
    void run() override;
    void publish(bool inputLayer, const Frame&) noexcept;
    void clearPublished(bool inputLayer) noexcept;
    SimpleSpectrumFifo& inputFifo;
    SimpleSpectrumFifo& outputFifo;
    std::atomic<bool> inputEnabled { false };
    std::atomic<bool> outputEnabled { false };
    std::atomic<double> currentSampleRate { 48000.0 };
    std::atomic<double> analysisMilliseconds { 0.0 };
    std::atomic<bool> analysisRequested { false };
    SimpleSpectrumAnalyser inputAnalyser;
    SimpleSpectrumAnalyser outputAnalyser;
    mutable juce::SpinLock publicationLock;
    Frame publishedInput;
    Frame publishedOutput;
    std::uint64_t publishedInputSequence = 0;
    std::uint64_t publishedOutputSequence = 0;
};
}
