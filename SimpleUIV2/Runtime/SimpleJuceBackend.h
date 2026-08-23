#pragma once

#include "SimpleUiRuntime.h"
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace TR::SimpleUIV2
{
struct SignatureAudioSnapshot
{
    static constexpr std::size_t capacity = 2048;
    std::array<float, capacity> samples {};
    std::size_t sampleCount = 0;
    std::uint64_t sequence = 0;
    float sampleRate = 44100.0f;
    int engine = 0;
    bool triggerActive = false;
};

class SimpleJuceBackend
{
public:
    virtual ~SimpleJuceBackend() = default;
    virtual juce::AudioProcessorValueTreeState& parameters() const noexcept = 0;
    virtual ParameterSnapshot parameterSnapshot() const = 0;
    virtual void updateParameterSnapshot(ParameterSnapshot& destination) const
    {
        destination = parameterSnapshot();
    }
    virtual void prepareForUiRefresh() {}
    virtual std::optional<ControlValuePolicy> controlValuePolicy(std::string_view,
                                                                 std::string_view) const
    {
        return std::nullopt;
    }
    virtual std::optional<juce::String> formatControlValue(std::string_view, double) const
    {
        return std::nullopt;
    }
    virtual std::optional<juce::String> formatControlValue(std::string_view controlId,
                                                           double value,
                                                           bool userIsInteracting) const
    {
        juce::ignoreUnused(userIsInteracting);
        return formatControlValue(controlId, value);
    }
    virtual std::optional<double> parseControlValue(std::string_view, const juce::String&) const
    {
        return std::nullopt;
    }
    virtual std::string resolveControlParameter(std::string_view controlId,
                                                std::string_view declaredParameter) const
    {
        const bool isContextualMix = controlId == "macro-mix" || controlId == "global-mix";
        if (isContextualMix && declaredParameter == "mix")
            if (const auto* mode = parameters().getRawParameterValue("mix_mode");
                mode != nullptr && mode->load(std::memory_order_relaxed) > 0.5f)
                return "wet_level";
        return std::string(declaredParameter);
    }
    virtual std::string resolveControlLabel(std::string_view controlId,
                                            std::string_view declaredLabel,
                                            std::string_view activeParameter) const
    {
        if ((controlId == "macro-mix" || controlId == "global-mix")
            && activeParameter == "wet_level")
            return "WET";
        return std::string(declaredLabel);
    }
    virtual std::optional<float> signatureSemanticValue(std::string_view) const { return std::nullopt; }
    virtual const SignatureAudioSnapshot* signatureAudioSnapshot() const noexcept { return nullptr; }
    virtual bool invokeContextualAction(std::string_view) { return false; }
    virtual std::optional<int> contextualChoiceIndex(std::string_view) const
    {
        return std::nullopt;
    }
    virtual bool isControlAvailable(std::string_view, std::string_view) const { return true; }
    virtual float inputMeterPeak() const noexcept = 0;
    virtual float outputMeterPeak() const noexcept = 0;
    virtual MusicalState readMusicalState() const = 0;
    virtual MusicalState defaultMusicalState() const = 0;
    virtual bool validateMusicalState(const MusicalState& state) const noexcept = 0;
    virtual void writeMusicalState(const MusicalState& state) = 0;
    virtual void writeMusicalStateValue(std::string_view id, double value)
    {
        auto state = readMusicalState();
        state.values[std::string(id)] = value;
        writeMusicalState(state);
    }
    virtual UiInstanceState readUiInstanceState() const = 0;
    virtual void writeUiInstanceState(const UiInstanceState& state) = 0;
    virtual void setMacroName(int index, const juce::String& name) { juce::ignoreUnused(index, name); }
};
}
