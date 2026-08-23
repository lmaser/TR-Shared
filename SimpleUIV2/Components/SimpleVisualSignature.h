#pragma once

#include "../Runtime/SimpleJuceBackend.h"

#include <JuceHeader.h>
#include <array>

namespace TR::SimpleUIV2
{
class SimpleVisualSignature final : public juce::Component,
                                    public juce::SettableTooltipClient
{
public:
    SimpleVisualSignature(const SimplePluginDefinition& definition, SimpleJuceBackend& backend);

    void setAppearance(const EffectiveAppearance& appearance);
    void refresh(const ParameterSnapshot& values);
    void paint(juce::Graphics&) override;
    bool hitTest(int x, int y) override;
    void mouseDown(const juce::MouseEvent&) override;

    static juce::Rectangle<float> plotBounds(juce::Rectangle<int> componentBounds,
                                             bool hasHeaderActions) noexcept;

private:
    float semanticValue(const std::string& role, const ParameterSnapshot& values) const;
    void updateTemporalSpectrum();
    void updateMeters();

    const SimplePluginDefinition& definition;
    SimpleJuceBackend& backend;
    EffectiveAppearance appearance;
    std::array<float, 12> semanticValues {};
    SignatureAudioSnapshot audioSnapshot;
    bool hasAudioSnapshot = false;
    static constexpr int spectrumFftOrder = 9;
    static constexpr int spectrumFftSize = 1 << spectrumFftOrder;
    static constexpr std::size_t spectrumBandCount = 64;
    juce::dsp::FFT spectrumFft { spectrumFftOrder };
    std::array<float, spectrumFftSize * 2> spectrumFftData {};
    std::array<float, spectrumBandCount> spectrum {};
    std::array<float, spectrumBandCount> previousSpectrum {};
    std::array<float, spectrumBandCount> olderSpectrum {};
    std::uint64_t lastSpectrumSequence = 0;
    int lastSpectrumEngine = -1;
    bool spectrumValid = false;
    bool previousSpectrumValid = false;
    bool olderSpectrumValid = false;
    float responseEnvelope = 0.0f;
    float inputLevel = 0.0f;
    float outputLevel = 0.0f;
    float inputMeterPeak = 0.0f;
    float outputMeterPeak = 0.0f;
    int inputHoldFrames = 0;
    int outputHoldFrames = 0;
    bool inputClipped = false;
    bool outputClipped = false;
    bool valuesInitialised = false;
};
}
