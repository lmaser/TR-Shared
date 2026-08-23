#pragma once

#include "../State/TRModulationState.h"
#include "TRAdaptiveJitterKernel.h"
#include "TRDualSineSmoothRandom.h"

#include <juce_dsp/juce_dsp.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace TR::Modulation::Runtime
{
// EQ-TR schema 8 adds six endpoint-specific circular ARRAY offsets while
// retaining its legacy A+B aliases.  200 keeps a small explicit headroom over
// the resulting 194-entry registry without changing the 64-route budget.
inline constexpr int maxDestinationCount = 200;
inline constexpr int maxEvaluationCount = maxRouteCount * 2;
inline constexpr int maxDetectorChannels = 2;
inline constexpr int publicationSlotCount = 3;
inline constexpr int randomHoldSourceIndex = analysisSourceCount;
inline constexpr int additionalMotionSourceFirstIndex = randomHoldSourceIndex + 1;
inline constexpr int midiSourceFirstIndex = additionalMotionSourceFirstIndex
                                          + additionalMotionSourceCount;
inline constexpr int runtimeSourceCount = midiSourceFirstIndex + midiSourceCount;
inline constexpr std::uint32_t allAnalysisSourceBits =
    (1u << analysisSourceCount) - 1u;
inline constexpr std::uint32_t randomHoldSourceBit = 1u << randomHoldSourceIndex;
inline constexpr std::uint32_t allMotionSourceBits =
    ((1u << motionSourceCount) - 1u) << randomHoldSourceIndex;
inline constexpr std::uint32_t allMidiSourceBits =
    ((1u << midiSourceCount) - 1u) << midiSourceFirstIndex;
inline constexpr int maximumMidiEventCount = 512;
inline constexpr int maximumSpectralFftOrder = 13;
inline constexpr int maximumSpectralFftSize = 1 << maximumSpectralFftOrder;
inline constexpr int maximumMotionLaneCount = 16;
inline constexpr int motionReferenceCount = 4;

struct CurveLut
{
    std::array<float, curveLutSize> values {};
    bool identity = false;
    bool circular = false;

    float evaluate(float source01) const noexcept;
};

bool compileCurve(const Curve&, CurveLut&, ValidationReport* = nullptr,
                  bool circular = false);

struct DestinationDefinition
{
    enum class SignalRepresentation : std::uint8_t
    {
        control,
        conditionedAudio,
        analyticAudio,
        spectralFrame
    };

    juce::String id;
    float smoothingSeconds = 0.01f;
    enum class Domain : std::uint8_t
    {
        blockControl,
        sampleControl,
        eventControl,
        staticControl,
        audioSignal
    } domain = Domain::blockControl;

    enum class Topology : std::uint8_t
    {
        linear,
        circular
    } topology = Topology::linear;
    SignalRepresentation signalRepresentation = SignalRepresentation::control;
    int motionLane = 0;
    bool sparseWhenUnrouted = false;
};

using ModulationDomain = DestinationDefinition::Domain;
using DestinationTopology = DestinationDefinition::Topology;
using SignalRepresentation = DestinationDefinition::SignalRepresentation;

struct ConditionedAudioView
{
    std::array<const float*, maxDetectorChannels> channels {};
    int channelCount = 0;
    int sampleCount = 0;

    bool valid() const noexcept
    {
        return channelCount > 0 && channelCount <= maxDetectorChannels
            && sampleCount > 0 && channels[0] != nullptr;
    }
};

struct ControlSignalView
{
    const float* samples = nullptr;
    int sampleCount = 0;
    bool valid() const noexcept { return samples != nullptr && sampleCount > 0; }
};

struct RoutedAudioSignalView
{
    ConditionedAudioView audio;
    ControlSignalView control;
    ControlSignalView activity;
    float amount = 0.0f;
    Polarity polarity = Polarity::unipolar;
    int analysisDelaySamples = 0;
    float sourceSmooth = 0.0f;

    bool valid() const noexcept { return audio.valid(); }
};

enum class SourceKind : std::uint8_t
{
    none,
    macro,
    analysis,
    randomHold,
    motion,
    midi,
    unavailable
};

inline constexpr int sourceKindCount = 7;

struct CompiledSource
{
    SourceKind kind = SourceKind::unavailable;
    std::uint8_t index = 0;
};

struct CompiledDetector
{
    DetectorResponse response = DetectorResponse::control;
    float gainDb = 0.0f;
    float smooth = 0.25f;
    EnvelopeTimingMode timingMode = EnvelopeTimingMode::linkedSmooth;
    float attackMs = 3.59375f;
    float releaseMs = 81.25f;
    ChannelLink channelLink = ChannelLink::featureDefault;
    bool highPassEnabled = false;
    float highPassHz = 20.0f;
    int highPassSlope = 12;
    bool lowPassEnabled = false;
    float lowPassHz = 20000.0f;
    int lowPassSlope = 12;
    bool legacyBiquadConditioner = false;
    bool dcBlock20Hz = false;
    float conditionerGainDb = 0.0f;
    float postLowPassHz = 0.0f;
    bool motionRmsResponse = false;
    float bipolarCenter = 0.5f;
    ActivityGateState gate;
    float gateAttackMs = 0.0f;
    float gateReleaseMs = 0.0f;
    bool gateUsesPeakTrigger = false;
    HybridDetectorState hybrid;
};

struct CompiledAnalysisSource
{
    AudioTap tap = AudioTap::externalSidechain;
    AnalysisFeature feature = AnalysisFeature::peakEnvelope;
    CompiledDetector detector;
    bool runtimeAvailable = false;
};

struct CompiledRandomHold
{
    RateMode rateMode = RateMode::freeHz;
    float rateHz = 1.0f;
    int syncDivision = 4;
    float slew = 0.0f;
    std::uint64_t seed = 0;
    RetriggerMode retrigger = RetriggerMode::transport;
    bool runtimeAvailable = true;
};

struct CompiledMotionSource
{
    MotionAlgorithm algorithm = MotionAlgorithm::smoothRandom;
    RateMode rateMode = RateMode::freeHz;
    float rateHz = 1.0f;
    int syncDivision = 4;
    float slew = 0.0f;
    std::uint64_t seed = 0;
    std::uint64_t laneSeedStride = 1;
    std::uint64_t laneSeedXor = 0;
    std::uint64_t seedOffset = 0;
    MotionInitialisation initialisation = MotionInitialisation::zeroToRandom;
    float initialPhase = 0.0f;
    float lanePhaseOffset = 0.0f;
    RetriggerMode retrigger = RetriggerMode::transport;
    MotionLanePolicy lanePolicy = MotionLanePolicy::linked;
    float correlation = 1.0f;
    MotionRateReference rateReference = MotionRateReference::none;
    MotionRateReference amplitudeReference = MotionRateReference::none;
    CompiledSource rateControl;
    float rateControlDepthOctaves = 0.0f;
    float minimumRateHz = 0.01f;
    float maximumRateHz = 40.0f;
    CurveLut rateCurve;
    CurveLut rateControlCurve;
    CurveLut amplitudeReferenceCurve;
    CurveLut amplitudeControlCurve;
    MotionAmplitudeCombine amplitudeCombine = MotionAmplitudeCombine::multiply;
    AdaptiveResponseProfile adaptiveProfile = AdaptiveResponseProfile::none;
    AdaptiveResponseComponent adaptiveComponent = AdaptiveResponseComponent::none;
    float adaptiveReferenceMinimumMs = 0.05f;
    float adaptiveReferenceMaximumMs = 4000.0f;
    float adaptiveRateMinimumMs = 0.05f;
    float adaptiveRateMaximumMs = 4000.0f;
    float adaptiveRateCompression = 1.0f;
    float adaptiveOutputScale = 1.0f;
    int adaptiveLaneOffset = 0;
    float adaptiveAmountSmoothingSeconds = 0.0f;
    bool adaptiveAmountLinearSmoothing = false;
    float adaptiveControlSmoothingSeconds = 0.0f;
    bool adaptiveDelayOffsetSlew = false;
    bool adaptiveApplyDelayDepth = true;
    float adaptiveOutputAmountPower = 0.0f;
    OrganicRateLaw organicRateLaw = OrganicRateLaw::none;
    OrganicBlendLaw organicBlendLaw = OrganicBlendLaw::highControl;
    float organicDriftRateAHz = 0.1f;
    float organicDriftRateBHz = 0.16f;
    float organicSlowRateMultiplier = 1.0f;
    float organicFastRateMultiplier = 1.0f;
    float organicFastRateBaseHz = 2.0f;
    float organicFastRateRangeHz = 16.0f;
    float organicFastRateExtraHz = 0.0f;
    float organicMaximumFastRateHz = 220.0f;
    float organicMaximumBlend = 0.35f;
    std::uint16_t activeLaneMask = 0;
    bool runtimeAvailable = true;
};

struct CompiledMidiSource
{
    MidiSourceType type = MidiSourceType::note;
    int channel = 0;
    int controller = 1;
    float smoothingSeconds = 0.005f;
    bool runtimeAvailable = true;
};

struct CompiledEvaluation
{
    CompiledSource source;
    Polarity polarity = Polarity::unipolar;
    CurveLut curve;
    std::uint8_t motionLane = 0;
};

struct CompiledRoute
{
    std::uint32_t id = 0;
    bool enabled = false;
    bool available = false;
    float amount = 0.0f;
    std::uint8_t destinationIndex = 0;
    std::uint8_t primaryEvaluation = 0;
    std::uint8_t auxiliaryEvaluation = 0;
    bool hasAuxiliary = false;
    bool requiresSidechain = false;
    bool requiresMidi = false;
    bool destinationIsMacro = false;
    bool destinationIsAudioSignal = false;
    CompiledSource primarySource;
};

struct CompiledRouteOperation
{
    float amount = 0.0f;
    std::uint8_t primaryEvaluation = 0;
    std::uint8_t auxiliaryEvaluation = 0;
    bool hasAuxiliary = false;
};

inline constexpr int availabilityPlanCount = 4;

struct CompiledExecutionPlan
{
    std::array<CompiledRouteOperation, maxRouteCount> macroOperations {};
    std::array<std::uint8_t, macroCount + 1> macroOffsets {};
    int macroOperationCount = 0;

    std::array<CompiledRouteOperation, maxRouteCount> destinationOperations {};
    std::array<std::uint8_t, maxDestinationCount + 1> destinationOffsets {};
    int destinationOperationCount = 0;
    std::array<std::uint8_t, maxDestinationCount> audioSignalRouteIndices {};
    std::uint32_t audioSignalCaptureMask = 0;
    int audioSignalRouteCount = 0;
    int activeRouteCount = 0;
};

struct CompiledEvaluationSchedule
{
    std::array<std::uint8_t, maxEvaluationCount> indices {};
    std::array<std::uint8_t, sourceKindCount + 1> offsets {};
};

struct CompiledGraph
{
    std::array<CompiledRoute, maxRouteCount> routes {};
    std::array<CompiledEvaluation, maxEvaluationCount> evaluations {};
    std::array<float, maxDestinationCount> destinationSmoothingSeconds {};
    std::array<ModulationDomain, maxDestinationCount> destinationDomains {};
    std::array<DestinationTopology, maxDestinationCount> destinationTopologies {};
    std::array<SignalRepresentation, maxDestinationCount> destinationSignalRepresentations {};
    std::array<bool, maxDestinationCount> destinationSparseWhenUnrouted {};
    std::array<CompiledAnalysisSource, analysisSourceCount> analysisSources {};
    CompiledRandomHold randomHold;
    std::array<CompiledMotionSource, additionalMotionSourceCount> motionSources {};
    std::array<CompiledMidiSource, midiSourceCount> midiSources {};
    CompiledEvaluationSchedule evaluationSchedule;
    std::array<CompiledExecutionPlan, availabilityPlanCount> executionPlans {};
    std::uint32_t activeSourceMask = 0;
    int routeCount = 0;
    int configuredActiveRouteCount = 0;
    int evaluationCount = 0;
    int destinationCount = 0;
    bool hasMacroDestinations = false;
    std::uint64_t revision = 0;
};

struct CompileResult
{
    bool ok = false;
    int unavailableRouteCount = 0;
    CompiledGraph graph;
    ValidationReport report;
};

CompileResult compileGraph(const State&, const std::vector<DestinationDefinition>&);

class DetectorConditioner
{
public:
    void prepare(double sampleRate) noexcept;
    void configure(const CompiledDetector&) noexcept;
    void reset() noexcept;
    float processSample(float input, int channel) noexcept;
    float audioViewSample(int channel) const noexcept
    {
        return channel >= 0 && channel < maxDetectorChannels
            ? audioView[(size_t) channel] : 0.0f;
    }

private:
    void updateCoefficients() noexcept;
	struct Biquad { float b0 = 1.0f, b1 = 0.0f, b2 = 0.0f, a1 = 0.0f, a2 = 0.0f; };
	struct BiquadState { float z1 = 0.0f, z2 = 0.0f; };

    CompiledDetector config;
    double rate = 44100.0;
    float hpCoefficient = 0.0f;
    float lpCoefficient = 1.0f;
    int hpStages = 0;
    int lpStages = 0;
    std::array<std::array<float, 4>, maxDetectorChannels> hpLowState {};
    std::array<std::array<float, 4>, maxDetectorChannels> lpState {};
	std::array<std::array<BiquadState, 2>, maxDetectorChannels> legacyHpState {};
	std::array<std::array<BiquadState, 2>, maxDetectorChannels> legacyLpState {};
	std::array<float, maxDetectorChannels> dcInput {}, dcOutput {}, postLowState {};
	std::array<float, maxDetectorChannels> audioView {};
	std::array<Biquad, 2> legacyHp {}, legacyLp {};
	float dcMemory = 0.0f;
	float postLowStep = 1.0f;
	float conditionerGain = 1.0f;
};

class PeakEnvelopeExtractor
{
public:
    void reset() noexcept { peak = 0.0f; }
    void include(float sample) noexcept;
    float value() const noexcept { return peak; }

private:
    float peak = 0.0f;
};

class ControlSmoother
{
public:
    void prepare(double sampleRate) noexcept;
    void configure(const CompiledDetector&) noexcept;
    void reset() noexcept { current = 0.0f; lastClipped = false; }
    float process(float peak) noexcept;
    float value() const noexcept { return current; }
    bool clipped() const noexcept { return lastClipped; }

private:
    void updateCoefficients() noexcept;

    CompiledDetector config;
    double rate = 44100.0;
    float gain = 1.0f;
    float attackMemory = 0.0f;
    float releaseMemory = 0.0f;
    float current = 0.0f;
    bool lastClipped = false;
};

class ActivityGate
{
public:
    void prepare(double sampleRate) noexcept;
    void configure(const CompiledDetector&) noexcept;
    void reset() noexcept;
    float process(float level, float triggerLevel = -1.0f) noexcept;
    bool isOpen() const noexcept { return open; }
    float value() const noexcept { return config.gate.enabled ? gain : 1.0f; }

private:
    void updateConfiguration() noexcept;

    CompiledDetector config;
    double rate = 44100.0;
    float openThreshold = 0.001f;
    float closeThreshold = 0.000501187f;
    float attackMemory = 0.0f;
    float releaseMemory = 0.0f;
    float gain = 0.0f;
    int holdSamples = 0;
    int holdRemaining = 0;
    bool open = false;
};

class EnvelopeDetector
{
public:
    void prepare(double sampleRate) noexcept;
    void configure(const CompiledDetector&) noexcept;
    void reset() noexcept;

    float processSample(const float* const* channels, int channelCount,
                        int sampleIndex) noexcept;
    float value() const noexcept { return smoother.value(); }

private:
    DetectorConditioner conditioner;
    PeakEnvelopeExtractor extractor;
    ActivityGate gate;
    ControlSmoother smoother;
    CompiledDetector detectorConfig;
};

class RmsEnvelopeExtractor
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept { meanSquare = 0.0f; }
    float process(float instantaneousMeanSquare) noexcept;
    float value() const noexcept { return std::sqrt(meanSquare); }

private:
    float integrationStep = 1.0f;
    float meanSquare = 0.0f;
};

class SpectralBandEnergyExtractor
{
public:
    void prepare(double sampleRate);
    void configureBand(float lowHz, float highHz) noexcept;
    void reset() noexcept;
    float process(float linkedSample) noexcept;
    float value() const noexcept { return current; }
    int analysisDelaySamples() const noexcept { return fftSize > 0 ? fftSize - 1 : 0; }
    int size() const noexcept { return fftSize; }
    int hop() const noexcept { return hopSize; }
    std::uint64_t transformCount() const noexcept { return transforms; }

private:
    void transform() noexcept;

    std::unique_ptr<juce::dsp::FFT> fft;
    std::array<float, maximumSpectralFftSize> ring {};
    std::array<float, maximumSpectralFftSize> window {};
    std::array<float, maximumSpectralFftSize * 2> fftBuffer {};
    int fftSize = 0;
    int hopSize = 0;
    int writeIndex = 0;
    int samplesUntilTransform = 0;
    int firstBin = 0;
    int lastBin = 0;
    double rate = 44100.0;
    float windowPowerMean = 1.0f;
    float current = 0.0f;
    std::uint64_t transforms = 0;
};

class AnalysisDetector
{
public:
    void prepare(double sampleRate) noexcept;
    void configure(const CompiledAnalysisSource&) noexcept;
    void reset() noexcept;
    float processSample(const float* const* channels, int channelCount,
                        int sampleIndex) noexcept;
    float value() const noexcept { return smoother.value(); }
    bool clipped() const noexcept { return smoother.clipped(); }
    float activityGain() const noexcept { return gate.value(); }
    int conditionedChannelCount() const noexcept { return lastConditionedChannelCount; }
    float conditionedSample(int channel) const noexcept
    {
        return channel >= 0 && channel < lastConditionedChannelCount
            ? lastConditioned[static_cast<std::size_t>(channel)] : 0.0f;
    }
    int analysisDelaySamples() const noexcept;
    std::uint64_t spectralTransformCount() const noexcept
    {
        return spectral.transformCount();
    }

private:
    DetectorConditioner conditioner;
    PeakEnvelopeExtractor peak;
    RmsEnvelopeExtractor rms;
    SpectralBandEnergyExtractor spectral;
    ActivityGate gate;
    ControlSmoother smoother;
    CompiledDetector detectorConfig;
    AnalysisFeature feature = AnalysisFeature::peakEnvelope;
    std::array<float, maxDetectorChannels> lastConditioned {};
    int lastConditionedChannelCount = 0;
};

class AnalysisSourceBank
{
public:
    void prepare(double sampleRate, int maximumBlockSize = 0) noexcept;
    void configure(const std::array<CompiledAnalysisSource, analysisSourceCount>&,
                   std::uint32_t activeMask) noexcept;
    void reset() noexcept;
    void beginBlock(int sampleCount,
                    std::uint32_t nextCaptureMask = allAnalysisSourceBits) noexcept;
    void processSample(const float* const* inputChannels, int inputChannelCount,
                       const float* const* sidechainChannels, int sidechainChannelCount,
                       int sampleIndex) noexcept;
    float value(int index) const noexcept;
    bool isActive(int index) const noexcept;
    bool clipped(int index) const noexcept;
    int analysisDelaySamples(int index) const noexcept;
    std::uint64_t spectralTransformCount(int index) const noexcept;
    ConditionedAudioView conditionedAudio(int index) const noexcept;
    ControlSignalView controlSignal(int index) const noexcept;
    ControlSignalView activitySignal(int index) const noexcept;
    bool signalPresent(int index) const noexcept;

private:
    std::array<AnalysisDetector, analysisSourceCount> detectors;
    std::array<CompiledAnalysisSource, analysisSourceCount> configurations {};
    std::array<bool, analysisSourceCount> blockClipped {};
    std::array<juce::AudioBuffer<float>, analysisSourceCount> conditionedBuffers;
    std::array<juce::AudioBuffer<float>, analysisSourceCount> controlBuffers;
    std::array<juce::AudioBuffer<float>, analysisSourceCount> activityBuffers;
    std::array<int, analysisSourceCount> conditionedChannelCounts {};
    std::array<bool, analysisSourceCount> blockSignalPresent {};
    int conditionedSampleCount = 0;
    int maxBlockSize = 0;
    std::uint32_t mask = 0;
    std::uint32_t captureMask = allAnalysisSourceBits;
};

struct TransportContext
{
    bool samplePositionValid = false;
    std::int64_t blockStartSample = 0;
    bool ppqPositionValid = false;
    double blockStartPpq = 0.0;
    bool bpmValid = false;
    double bpm = 120.0;
    bool playing = false;
};

class RandomHoldSource
{
public:
    void prepare(double sampleRate) noexcept;
    void configure(const CompiledRandomHold&, bool active) noexcept;
    void reset() noexcept;
    float processSample(const TransportContext*, int sampleOffset) noexcept;
    float value() const noexcept { return currentValue; }
    bool isActive() const noexcept { return active; }

private:
    static float valueForStep(std::uint64_t seed, std::int64_t step) noexcept;
    double positionForSample(const TransportContext*, int sampleOffset,
                             double& increment) noexcept;

    CompiledRandomHold config;
    double rate = 44100.0;
    double internalPosition = 0.0;
    float currentValue = 0.0f;
    bool active = false;
};

class MotionSource
{
public:
    void prepare(double sampleRate) noexcept;
    void configure(const CompiledMotionSource&, bool active) noexcept;
    void reset() noexcept;
    void processSample(const TransportContext*, int sampleOffset,
                       float referenceValue, bool referenceAvailable,
                       float rateControlValue,
                       float amplitudeReferenceValue = 0.0f,
                       bool amplitudeReferenceAvailable = false,
                       const float* laneReferenceValues = nullptr,
                       std::uint16_t laneReferenceAvailableMask = 0,
                       float referencePeriodMilliseconds = 0.0f,
                       bool referencePeriodAvailable = false,
                       const float* lanePeriodMilliseconds = nullptr,
                       std::uint16_t lanePeriodAvailableMask = 0) noexcept;
    float adaptiveAmountValue() const noexcept { return adaptiveAmountCurrent; }
    float adaptiveSlowNextValue(int lane) const noexcept
    {
        const auto state = static_cast<std::size_t>(std::clamp(lane + 1, 0,
            maximumMotionLaneCount));
        return adaptiveChaosStates[state].next;
    }
    float adaptiveFastNextValue(int lane) const noexcept
    {
        const auto state = static_cast<std::size_t>(std::clamp(lane + 1, 0,
            maximumMotionLaneCount));
        return adaptiveFastChaosStates[state].next;
    }
    float adaptiveTonePhaseValue(int lane) const noexcept
    {
        const auto state = static_cast<std::size_t>(std::clamp(lane + 1, 0,
            maximumMotionLaneCount));
        return adaptiveTonePhases[state];
    }
    std::array<juce::int64, 2> adaptiveRandomSeeds(int lane) const noexcept
    {
        const auto state = static_cast<std::size_t>(std::clamp(lane + 1, 0,
            maximumMotionLaneCount));
        return { adaptiveChaosStates[state].random.getSeed(),
                 adaptiveFastChaosStates[state].random.getSeed() };
    }
    float value(int lane = 0) const noexcept;
    float effectiveRateHz() const noexcept { return effectiveRate; }
    float effectiveReferenceValue() const noexcept { return effectiveReference; }
    bool hasEffectiveReference() const noexcept { return referenceWasAvailable; }
    bool isActive() const noexcept { return active; }

private:
    static float hashValue(std::uint64_t seed, std::int64_t step) noexcept;
    float kernelValue(int lane, double position) const noexcept;
    std::uint64_t adaptiveSeedForLane(int lane) const noexcept;
    float advanceAdaptiveChaos(AdaptiveJitter::ChaosState&, float rateHz,
                               float amount) noexcept;
    float advanceAdaptiveChaosRaw(AdaptiveJitter::ChaosState&, float rateHz,
                                  float amount) noexcept;
    float advanceAdaptiveTonal(int stateIndex, int harmonicLaneIndex,
                               float rateHz) noexcept;
    float advanceAdaptiveTonalRaw(int stateIndex, int harmonicLaneIndex,
                                  float rateHz) noexcept;
    double positionForSample(const TransportContext*, int sampleOffset,
                             double rateHz) noexcept;

    CompiledMotionSource config;
    std::array<float, maximumMotionLaneCount> values {};
    double sampleRate = 44100.0;
    double internalPosition = 0.0;
    float effectiveRate = 0.0f;
    float effectiveReference = 0.0f;
    float adaptiveAmountCurrent = 0.0f;
    float adaptiveAmountTarget = 0.0f;
    float adaptiveAmountLinearStep = 0.0f;
    int adaptiveAmountLinearSamplesRemaining = 0;
    float adaptiveControlCurrent = 0.0f;
    float adaptiveControlHeld = 0.0f;
    bool active = false;
    bool referenceWasAvailable = false;
    bool adaptiveAmountReady = false;
    bool adaptiveControlReady = false;
    std::array<AdaptiveJitter::ChaosState, maximumMotionLaneCount + 1> adaptiveChaosStates;
    std::array<AdaptiveJitter::ChaosState, maximumMotionLaneCount + 1> adaptiveFastChaosStates;
    std::array<float, maximumMotionLaneCount + 1> adaptiveTonePhases {};
    std::array<float, maximumMotionLaneCount + 1> adaptiveToneRates {};
    std::array<float, maximumMotionLaneCount + 1> adaptiveDelayOffsets {};
    std::array<bool, maximumMotionLaneCount + 1> adaptiveDelayOffsetReady {};
    std::array<DualSineSmoothRandomState, maximumMotionLaneCount + 1> organicStates;
    std::array<float, 4> correlatedSlowOutputs {};
    std::array<float, 4> correlatedFastOutputs {};
    std::array<std::array<float, 3>, 3> componentInstabilityPhases {};
    std::array<float, 3> componentInstabilityTolerances {};
};

enum class MidiEventType : std::uint8_t
{
    noteOn,
    noteOff,
    allNotesOff,
    controller,
    pitchWheel,
    channelPressure
};

struct MidiEvent
{
    int sampleOffset = 0;
    MidiEventType type = MidiEventType::allNotesOff;
    std::uint8_t channel = 1;
    std::uint8_t number = 0;
    std::uint16_t value = 0;
};

class MidiEventBuffer
{
public:
    void capture(const juce::MidiBuffer&, int numSamples) noexcept;
    const MidiEvent* data() const noexcept { return events.data(); }
    int size() const noexcept { return count; }
    int droppedEventCount() const noexcept { return dropped; }

private:
    std::array<MidiEvent, maximumMidiEventCount> events {};
    int count = 0;
    int dropped = 0;
};

class MidiSourceBank
{
public:
    void prepare(double sampleRate) noexcept;
    void configure(const std::array<CompiledMidiSource, midiSourceCount>&,
                   std::uint32_t activeMask) noexcept;
    void reset() noexcept;
    void handleEvent(const MidiEvent&) noexcept;
    void processSample() noexcept;
    float value(int index) const noexcept;
    bool isActive(int index) const noexcept;

private:
    struct Slot
    {
        CompiledMidiSource config;
        std::array<std::uint8_t, 128> heldCounts {};
        std::array<std::uint8_t, 128> velocities {};
        std::array<std::uint64_t, 128> noteOrder {};
        std::uint64_t orderCounter = 0;
        float current = 0.0f;
        float target = 0.0f;
        float step = 1.0f;
        int activeNote = -1;
        bool active = false;
        bool initialised = false;
    };

    static bool acceptsChannel(const Slot&, int channel) noexcept;
    static void refreshHeldNote(Slot&) noexcept;
    static float defaultValue(MidiSourceType) noexcept;

    std::array<Slot, midiSourceCount> slots;
    double rate = 44100.0;
};

struct ProcessBlock
{
    const float* const* inputChannels = nullptr;
    int inputChannelCount = 0;
    const float* const* sidechainChannels = nullptr;
    int sidechainChannelCount = 0;
    int numSamples = 0;

    // Eight block targets. The resolver smooths them at audio rate.
    const float* macroValues = nullptr;

    // One base coordinate per compiled destination, in 0..1.
    const float* baseCoordinates = nullptr;

    // Optional planar output [destination][sample]. Null destinations are skipped.
    float* const* destinationOutputs = nullptr;

    // Optional host timeline at the beginning of this block/slice.
    const TransportContext* transport = nullptr;

    // Fixed-capacity MIDI event view. Offsets are relative to the host block;
    // midiStartSample identifies the first sample represented by this slice.
    const MidiEvent* midiEvents = nullptr;
    int midiEventCount = 0;
    int midiStartSample = 0;
    int droppedMidiEventCount = 0;
    bool midiInputAvailable = false;

    // Normalized 0..1 product references in this order: primary period,
    // secondary period, event period and speed. Product adapters publish them;
    // the shared runtime never infers them from audio or parameter names.
    std::array<float, motionReferenceCount> motionReferences {};
    std::array<const float*, motionReferenceCount> motionReferenceSignals {};
    std::array<std::array<float, maximumMotionLaneCount>, motionReferenceCount>
        motionReferenceLaneValues {};
    std::array<std::array<const float*, maximumMotionLaneCount>, motionReferenceCount>
        motionReferenceLaneSignals {};
    std::array<std::uint16_t, motionReferenceCount> motionReferenceLaneAvailableMasks {};
    std::array<float, motionReferenceCount> motionReferencePeriodMilliseconds {};
    std::array<const float*, motionReferenceCount> motionReferencePeriodSignals {};
    std::array<std::array<float, maximumMotionLaneCount>, motionReferenceCount>
        motionReferenceLanePeriodMilliseconds {};
    std::array<std::array<const float*, maximumMotionLaneCount>, motionReferenceCount>
        motionReferenceLanePeriodSignals {};
    std::uint8_t motionReferencePeriodAvailableMask = 0;
    std::array<std::uint16_t, motionReferenceCount>
        motionReferenceLanePeriodAvailableMasks {};
    std::uint8_t motionReferenceAvailableMask = 0;

    // Optional realtime-safe compatibility override. The pointed array must
    // remain valid for this call; only bits in overrideAnalysisSourceMask apply.
    // Forced sources also materialise conditioned/control/activity views for
    // product consumers. Route-only sources keep their scalar detector value
    // without writing unused per-sample view buffers.
    const std::array<CompiledAnalysisSource, analysisSourceCount>* analysisSourceOverrides = nullptr;
    std::uint32_t overrideAnalysisSourceMask = 0;
    std::uint32_t forcedAnalysisSourceMask = 0;

    // Test/reference hook. Production callers leave this false.
    bool forceLegacyRouteFreePath = false;
};

struct ProcessStats
{
    enum class ExecutionMode : std::uint8_t
    {
        unclassified,
        full,
        draining,
        analysisOnly,
        idleStable
    };

    std::uint64_t graphRevision = 0;
    int compiledRouteCount = 0;
    int configuredActiveRouteCount = 0;
    int activeRouteCount = 0;
    int activeAnalysisSourceCount = 0;
    int activeRandomSourceCount = 0;
    int activeMidiSourceCount = 0;
    int droppedMidiEventCount = 0;
    std::uint32_t configuredSourceMask = 0;
    std::uint32_t effectiveAnalysisMask = 0;
    std::uint32_t forcedAnalysisMask = 0;
    bool sidechainAvailable = false;
    ExecutionMode executionMode = ExecutionMode::unclassified;
};

using ExecutionMode = ProcessStats::ExecutionMode;
inline constexpr int executionModeCount = 4;

struct RuntimeStatusSnapshot
{
    std::uint64_t graphRevision = 0;
    int configuredActiveRouteCount = 0;
    std::uint32_t configuredSourceMask = 0;
    std::uint32_t effectiveAnalysisMask = 0;
    std::uint32_t forcedAnalysisMask = 0;
    ExecutionMode executionMode = ExecutionMode::unclassified;
    std::array<std::uint64_t, executionModeCount> blockCountByMode {};
    std::array<std::uint64_t, executionModeCount> sampleCountByMode {};
};

struct DestinationTelemetry
{
    float base = 0.0f;
    float rawRouteSum = 0.0f;
    float target = 0.0f;
    float effective = 0.0f;
    bool clamped = false;
};

enum class SourceSignalState : std::uint8_t
{
    inactive,
    unsupported,
    disconnected,
    silent,
    active
};

struct SourceTelemetry
{
    float value = 0.0f;
    bool available = false;
    bool clipped = false;
    int analysisDelaySamples = 0;
    SourceSignalState signalState = SourceSignalState::inactive;
    std::array<float, maximumMotionLaneCount> motionLanes {};
    int motionLaneCount = 0;
    float effectiveMotionRateHz = 0.0f;
    float effectiveMotionReference = 0.0f;
    bool motionReferenceAvailable = false;
};

struct TelemetrySnapshot
{
    std::uint64_t graphRevision = 0;
    int destinationCount = 0;
    std::array<float, macroCount> sourceMacros {};
    std::array<float, macroCount> baseMacros {};
    float inputEnvelope = 0.0f;
    float sidechainEnvelope = 0.0f;
    std::array<SourceTelemetry, runtimeSourceCount> sources {};
    std::array<DestinationTelemetry, maxDestinationCount> destinations {};
};

class Resolver
{
public:
    Resolver() noexcept;

    void prepare(double sampleRate, int maximumBlockSize,
                 float macroSmoothingSeconds = 0.005f) noexcept;
    void reset() noexcept;

    // Single-writer, non-audio-thread publication. Returns false only when all
    // inactive slots are still held by concurrent audio readers.
    bool publishGraph(const CompiledGraph&) noexcept;

    ProcessStats processBlock(const ProcessBlock&) noexcept;
    TelemetrySnapshot readTelemetry() const noexcept;
    RuntimeStatusSnapshot readRuntimeStatus() const noexcept;
    float previewBaseDestinationFirstSample(int destination, float target,
                                            DestinationTopology topology) const noexcept;
    // Valid on the audio thread until the next processBlock call.
    ConditionedAudioView conditionedAudioView(int analysisSourceIndex) const noexcept;
    ControlSignalView analysisControlSignal(int analysisSourceIndex) const noexcept;
    ControlSignalView analysisActivitySignal(int analysisSourceIndex) const noexcept;
    // Valid on the audio thread until the next processBlock call.
    RoutedAudioSignalView routedAudioSignalView(int destinationIndex) const noexcept;
    float motionAdaptiveAmount(int motionIndex) const noexcept
    {
        return motionIndex >= 0 && motionIndex < additionalMotionSourceCount
            ? motionSources[static_cast<std::size_t>(motionIndex)].adaptiveAmountValue()
            : 0.0f;
    }
    std::array<float, 3> motionAdaptiveInitialState(int motionIndex, int lane) const noexcept
    {
        if (motionIndex < 0 || motionIndex >= additionalMotionSourceCount)
            return {};
        const auto& source = motionSources[static_cast<std::size_t>(motionIndex)];
        return { source.adaptiveSlowNextValue(lane), source.adaptiveFastNextValue(lane),
                 source.adaptiveTonePhaseValue(lane) };
    }
    std::array<juce::int64, 2> motionAdaptiveRandomSeeds(int motionIndex,
                                                        int lane) const noexcept
    {
        if (motionIndex < 0 || motionIndex >= additionalMotionSourceCount)
            return {};
        return motionSources[static_cast<std::size_t>(motionIndex)]
            .adaptiveRandomSeeds(lane);
    }
private:
    struct ActiveAudioSignalRoute
    {
        std::uint8_t sourceIndex = 0;
        float amount = 0.0f;
        Polarity polarity = Polarity::unipolar;
        CompiledDetector sourceConfiguration;
        bool active = false;
    };

    struct PublicationSlot
    {
        CompiledGraph graph;
        std::atomic<std::uint32_t> readers { 0 };
    };

    int acquireActiveSlot() noexcept;
    void releaseSlot(int index) noexcept;
    void applyGraphConfiguration(const CompiledGraph&) noexcept;
    float sourceValue(const CompiledSource&, Polarity, const CompiledGraph&,
                       bool sidechainAvailable, bool midiAvailable) const noexcept;
    float stepDestination(int index, float target, DestinationTopology) noexcept;
    bool routeFreeStateWouldAdvance(const CompiledGraph&,
                                    const ProcessBlock&) const noexcept;
    void publishRuntimeStatus(const ProcessStats&, int numSamples) noexcept;

    std::array<PublicationSlot, publicationSlotCount> slots;
    std::atomic<int> activeSlot { 0 };
    std::atomic<std::uint64_t> nextRevision { 1 };

    AnalysisSourceBank analysisSources;
    RandomHoldSource randomHold;
    std::array<MotionSource, additionalMotionSourceCount> motionSources;
    MidiSourceBank midiSources;
    double rate = 44100.0;
    int maxBlock = 0;
    float macroStep = 1.0f;
    std::uint64_t configuredRevision = 0;
    std::uint32_t appliedRealtimeAnalysisMask = 0;
    bool macroInitialised = false;
    std::array<float, macroCount> macroBaseCurrent {};
    std::array<float, macroCount> macroCurrent {};
    std::array<float, maxDestinationCount> destinationCurrent {};
    std::array<float, maxDestinationCount> destinationStep {};
    std::array<bool, maxDestinationCount> destinationInitialised {};
    std::array<ActiveAudioSignalRoute, maxDestinationCount> activeAudioSignalRoutes {};

    std::atomic<std::uint64_t> runtimeStatusSequence { 0 };
    std::atomic<std::uint64_t> runtimeStatusRevision { 0 };
    std::atomic<int> runtimeStatusConfiguredRoutes { 0 };
    std::atomic<std::uint32_t> runtimeStatusConfiguredSourceMask { 0 };
    std::atomic<std::uint32_t> runtimeStatusEffectiveAnalysisMask { 0 };
    std::atomic<std::uint32_t> runtimeStatusForcedAnalysisMask { 0 };
    std::atomic<std::uint8_t> runtimeStatusExecutionMode {
        static_cast<std::uint8_t>(ExecutionMode::unclassified) };
    std::array<std::atomic<std::uint64_t>, executionModeCount> runtimeStatusBlockCounts;
    std::array<std::atomic<std::uint64_t>, executionModeCount> runtimeStatusSampleCounts;

    std::atomic<std::uint64_t> telemetrySequence { 0 };
    std::atomic<std::uint64_t> telemetryRevision { 0 };
    std::atomic<int> telemetryDestinationCount { 0 };
    std::array<std::atomic<float>, macroCount> telemetryMacros;
    std::array<std::atomic<float>, macroCount> telemetryBaseMacros;
    std::atomic<float> telemetryInput { 0.0f };
    std::atomic<float> telemetrySidechain { 0.0f };
    std::array<std::atomic<float>, runtimeSourceCount> telemetrySourceValues;
    std::array<std::atomic<bool>, runtimeSourceCount> telemetrySourceAvailable;
    std::array<std::atomic<bool>, runtimeSourceCount> telemetrySourceClipped;
    std::array<std::atomic<int>, runtimeSourceCount> telemetrySourceDelay;
    std::array<std::atomic<std::uint8_t>, runtimeSourceCount> telemetrySourceSignalState;
    std::array<std::array<std::atomic<float>, maximumMotionLaneCount>,
               additionalMotionSourceCount> telemetryMotionLanes;
    std::array<std::atomic<float>, additionalMotionSourceCount> telemetryMotionRates;
    std::array<std::atomic<float>, additionalMotionSourceCount> telemetryMotionReferences;
    std::array<std::atomic<bool>, additionalMotionSourceCount> telemetryMotionReferenceAvailable;
    std::array<std::atomic<float>, maxDestinationCount> telemetryBase;
    std::array<std::atomic<float>, maxDestinationCount> telemetryRaw;
    std::array<std::atomic<float>, maxDestinationCount> telemetryTarget;
    std::array<std::atomic<float>, maxDestinationCount> telemetryEffective;
    std::array<std::atomic<bool>, maxDestinationCount> telemetryClamped;
};
}
