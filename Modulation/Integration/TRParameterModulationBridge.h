#pragma once

#include "../Runtime/TRModulationRuntime.h"

#include <JuceHeader.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace TR::Modulation::Integration
{
inline constexpr const char* presetStateId = "modulation_v1";

struct ParameterDestination
{
    juce::String id;
    juce::String group;
    juce::String label;
    juce::String parameterId;
    float minimum = 0.0f;
    float maximum = 1.0f;
    bool logarithmic = false;
    float smoothingSeconds = 0.02f;
    Runtime::ModulationDomain domain = Runtime::ModulationDomain::blockControl;
    Runtime::SignalRepresentation signalRepresentation =
        Runtime::SignalRepresentation::control;
    bool hasFixedBase = false;
    float fixedBase = 0.0f;
    int motionLane = 0;
};

struct MotionReferenceInput
{
    std::array<float, Runtime::motionReferenceCount> values {};
    std::array<const float*, Runtime::motionReferenceCount> signals {};
    std::array<std::array<float, Runtime::maximumMotionLaneCount>,
               Runtime::motionReferenceCount> laneValues {};
    std::array<std::array<const float*, Runtime::maximumMotionLaneCount>,
               Runtime::motionReferenceCount> laneSignals {};
    std::array<std::uint16_t, Runtime::motionReferenceCount> laneAvailableMasks {};
    std::array<float, Runtime::motionReferenceCount> periodMilliseconds {};
    std::array<const float*, Runtime::motionReferenceCount> periodSignals {};
    std::array<std::array<float, Runtime::maximumMotionLaneCount>,
               Runtime::motionReferenceCount> lanePeriodMilliseconds {};
    std::array<std::array<const float*, Runtime::maximumMotionLaneCount>,
               Runtime::motionReferenceCount> lanePeriodSignals {};
    std::uint8_t periodAvailableMask = 0;
    std::array<std::uint16_t, Runtime::motionReferenceCount>
        lanePeriodAvailableMasks {};
    std::uint8_t availableMask = 0;
};

juce::String macroParameterId(int zeroBasedIndex);
float normaliseMotionPeriodSeconds(float periodSeconds, float shortestSeconds,
                                   float longestSeconds) noexcept;
Runtime::TransportContext captureTransportContext(juce::AudioProcessor&) noexcept;
void appendMacroParameters(
    std::vector<std::unique_ptr<juce::RangedAudioParameter>>& parameters);
Runtime::CompiledAnalysisSource makeLegacyRmsSidechainProfile(
    float gainDb, float smooth, bool highPassEnabled, float highPassHz,
    int highPassSlope, bool lowPassEnabled, float lowPassHz, int lowPassSlope,
    double sampleRate, float calibrationGainDb = 6.0205999f) noexcept;
Runtime::CompiledAnalysisSource makeLegacySatHybridSidechainProfile(
    float gainDb, float smooth, bool highPassEnabled, float highPassHz,
    int highPassSlope, bool lowPassEnabled, float lowPassHz,
    int lowPassSlope) noexcept;
Runtime::CompiledAnalysisSource makeLegacyFreqSidechainProfile(
    float gainDb, float smooth, bool highPassEnabled, float highPassHz,
    int highPassSlope, bool lowPassEnabled, float lowPassHz, int lowPassSlope,
    double sampleRate) noexcept;

class ParameterModulationBridge final
{
public:
    ParameterModulationBridge(juce::AudioProcessorValueTreeState&,
                              std::vector<ParameterDestination>);

    void prepare(double sampleRate, int maximumBlockSize);
    void reset() noexcept;
    bool setState(State);
    State state() const;
    std::uint64_t stateGeneration() const noexcept;
    bool requiresExternalSidechain() const noexcept;
    bool destinationHasActiveRoutes(int destination) const noexcept;

    Runtime::ProcessStats process(
        const juce::AudioBuffer<float>& mainInput,
        const juce::AudioBuffer<float>* externalSidechain,
        const Runtime::TransportContext* transport,
        const Runtime::MidiEventBuffer* midiEvents,
        bool midiInputAvailable,
        const std::array<Runtime::CompiledAnalysisSource, analysisSourceCount>* analysisOverrides = nullptr,
        std::uint32_t overrideAnalysisMask = 0,
        std::uint32_t forcedAnalysisMask = 0,
        const MotionReferenceInput* motionReferences = nullptr) noexcept;

    Runtime::RuntimeStatusSnapshot runtimeStatus() const noexcept
    {
        return resolver.readRuntimeStatus();
    }

    float effectiveNative(int destination, float fallback) const noexcept;
    float effectiveNativeAtSample(int destination, int sample,
                                  float fallback) const noexcept;
    const float* destinationCoordinateSignal(int destination) const noexcept;
    float baseNative(int destination, float fallback) const noexcept;
    float previewBaseNativeFirstSample(int destination, float nativeTarget,
                                       float fallback) const noexcept;
    bool destinationValues(juce::StringRef id, float& base,
                           float& effective) const noexcept;
    Runtime::TelemetrySnapshot telemetry() const noexcept;
    Runtime::ControlSignalView analysisControlSignal(int sourceIndex) const noexcept
    {
        return resolver.analysisControlSignal(sourceIndex);
    }
    Runtime::ConditionedAudioView conditionedAudioView(int sourceIndex) const noexcept
    {
        return resolver.conditionedAudioView(sourceIndex);
    }
    Runtime::ControlSignalView analysisActivitySignal(int sourceIndex) const noexcept
    {
        return resolver.analysisActivitySignal(sourceIndex);
    }
    Runtime::RoutedAudioSignalView routedAudioSignalView(int destinationIndex) const noexcept
    {
        return resolver.routedAudioSignalView(destinationIndex);
    }
    float motionAdaptiveAmount(int motionIndex) const noexcept
    {
        return resolver.motionAdaptiveAmount(motionIndex);
    }
    std::array<float, 3> motionAdaptiveInitialState(int motionIndex, int lane) const noexcept
    {
        return resolver.motionAdaptiveInitialState(motionIndex, lane);
    }
    std::array<juce::int64, 2> motionAdaptiveRandomSeeds(int motionIndex,
                                                        int lane) const noexcept
    {
        return resolver.motionAdaptiveRandomSeeds(motionIndex, lane);
    }
    const std::vector<ParameterDestination>& destinations() const noexcept
    {
        return descriptors;
    }

private:
    static float toCoordinate(const ParameterDestination&, float) noexcept;
    static float fromCoordinate(const ParameterDestination&, float) noexcept;

    juce::AudioProcessorValueTreeState& apvts;
    std::vector<ParameterDestination> descriptors;
    Runtime::Resolver resolver;
    std::array<std::atomic<float>*, macroCount> macroParameters {};
    std::array<std::atomic<float>*, Runtime::maxDestinationCount> destinationParameters {};
    std::array<float, macroCount> macroValues {};
    std::array<float, Runtime::maxDestinationCount> baseCoordinates {};
    std::array<std::atomic<float>, Runtime::maxDestinationCount> baseNativeValues;
    std::array<std::atomic<float>, Runtime::maxDestinationCount> effectiveNativeValues;
    juce::AudioBuffer<float> destinationScratch;
    int preparedMaximumBlockSize = 0;
    std::atomic<bool> hasProcessed { false };
    mutable juce::CriticalSection stateLock;
    State musicalState;
    std::atomic<std::uint64_t> generation { 1 };
    std::atomic<bool> externalSidechainRequired { false };
    std::array<std::atomic<bool>, Runtime::maxDestinationCount> destinationHasRoutes {};
};
}
