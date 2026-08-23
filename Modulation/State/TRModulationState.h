#pragma once

#include "../../Curves/State/TRCurveState.h"

#include <juce_data_structures/juce_data_structures.h>

#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace TR::Modulation
{
inline constexpr int schemaVersion = 12;
inline constexpr int previousSchemaVersion = 3;
inline constexpr int midiSchemaVersion = 3;
inline constexpr int sourceBankSchemaVersion = 2;
inline constexpr int legacySchemaVersion = 1;
inline constexpr int macroCount = 8;
inline constexpr int analysisSourceCount = 5;
inline constexpr int motionSourceCount = 8;
inline constexpr int additionalMotionSourceCount = motionSourceCount - 1;
inline constexpr int legacyMotionSourceCount = 3;
inline constexpr int midiSourceCount = 8;
inline constexpr int syncDivisionCount = 9;
inline constexpr int maxRouteCount = 64;
inline constexpr int maxCurvePointCount = 16;
inline constexpr int curveLutSize = 1024;
inline constexpr int maxMacroNameLength = 32;

enum class Polarity
{
    unipolar,
    bipolar
};

enum class MidiSourceType
{
    note,
    velocity,
    gate,
    modWheel,
    pitchBend,
    channelPressure,
    controllerA,
    controllerB
};

struct SourceId
{
    juce::String value { "none" };

    static SourceId none();
    static SourceId macro(int oneBasedIndex);
    static SourceId inputEnvelope();
    static SourceId sidechainEnvelope();
    static SourceId sidechainAnalysis(int oneBasedIndex);
    static SourceId randomHold();
    static SourceId motion(int oneBasedIndex);
    static SourceId midi(MidiSourceType);

    bool isNone() const noexcept;
    bool isKnown() const noexcept;
    bool isMacro() const noexcept;
    int macroIndex() const noexcept;
    int analysisSourceIndex() const noexcept;
    int motionSourceIndex() const noexcept;
    int midiSourceIndex() const noexcept;

    bool operator==(const SourceId&) const noexcept;
    bool operator!=(const SourceId& other) const noexcept { return !(*this == other); }
};

using CurvePoint = TR::Curves::Point;
using Curve = TR::Curves::Curve;

struct MacroState
{
    juce::String name;

    bool operator==(const MacroState&) const noexcept;
};

enum class EnvelopeTimingMode
{
    linkedSmooth,
    independent
};

enum class ChannelLink
{
    featureDefault,
    maximum,
    meanEnergy,
    mid,
    side
};

struct ActivityGateState
{
    bool enabled = false;
    float thresholdDb = -60.0f;
    float hysteresisDb = 6.0f;
    float holdMs = 0.0f;

    bool operator==(const ActivityGateState&) const noexcept;
};

struct HybridDetectorState
{
    float rmsWeight = 4.0f;
    float peakWeight = 0.75f;

    bool operator==(const HybridDetectorState&) const noexcept;
};

enum class DetectorResponse
{
    control,
    carrierTracking
};

struct DetectorState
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
    float bipolarCenter = 0.5f;
    ActivityGateState gate;
    HybridDetectorState hybrid;

    bool operator==(const DetectorState&) const noexcept;
};

float linkedAttackMsForSmooth(float smooth) noexcept;
float linkedReleaseMsForSmooth(float smooth) noexcept;
void setLinkedSmooth(DetectorState&, float smooth) noexcept;

enum class AudioTap
{
    mainInput,
    externalSidechain
};

enum class AnalysisFeature
{
    peakEnvelope,
    rmsEnvelope,
    hybridEnvelope,
    spectralBandEnergy,
    motionRmsEnvelope
};

struct AnalysisSourceState
{
    SourceId id;
    AudioTap tap = AudioTap::externalSidechain;
    AnalysisFeature feature = AnalysisFeature::peakEnvelope;
    DetectorState detector;

    bool operator==(const AnalysisSourceState&) const noexcept;
};

enum class RateMode
{
    freeHz,
    tempoSync
};

enum class RetriggerMode
{
    transport,
    freeRun
};

enum class MotionAlgorithm
{
    smoothRandom,
    drift,
    harmonic,
    staticRandom,
    organicRandom,
    adaptiveChaos,
    adaptiveTonal,
    correlatedVariation,
    componentInstability
};

enum class OrganicRateLaw
{
    none,
    quadraticControl,
    adaptivePeriod
};

enum class OrganicBlendLaw
{
    highControl,
    finalControl,
    layeredControl
};

enum class MotionInitialisation
{
    zeroToRandom,
    randomised
};

enum class MotionAmplitudeCombine
{
    multiply,
    add
};

enum class AdaptiveResponseProfile
{
    none,
    standard,
    rhythmic
};

enum class AdaptiveResponseComponent
{
    none,
    drift,
    flutter,
    tonal,
    composite
};

enum class MotionLanePolicy
{
    linked,
    stereo,
    destination
};

enum class MotionRateReference
{
    none,
    primaryPeriod,
    secondaryPeriod,
    eventPeriod,
    speed
};

struct RandomHoldState
{
    SourceId id = SourceId::randomHold();
    RateMode rateMode = RateMode::freeHz;
    float rateHz = 1.0f;
    int syncDivision = 4;
    float slew = 0.0f;
    std::uint64_t seed = 0x545253483031ull;
    RetriggerMode retrigger = RetriggerMode::transport;

    bool operator==(const RandomHoldState&) const noexcept;
};

struct MotionSourceState
{
    SourceId id = SourceId::motion(2);
    MotionAlgorithm algorithm = MotionAlgorithm::smoothRandom;
    RateMode rateMode = RateMode::freeHz;
    float rateHz = 1.0f;
    int syncDivision = 4;
    float slew = 0.0f;
    std::uint64_t seed = 0x54524d4f5432ull;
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
    SourceId rateControl = SourceId::none();
    float rateControlDepthOctaves = 0.0f;
    float minimumRateHz = 0.01f;
    float maximumRateHz = 40.0f;
    Curve rateCurve;
    Curve rateControlCurve;
    Curve amplitudeReferenceCurve { { { 0.0f, 1.0f, 0.0f },
                                       { 1.0f, 1.0f, 0.0f } } };
    Curve amplitudeControlCurve { { { 0.0f, 1.0f, 0.0f },
                                      { 1.0f, 1.0f, 0.0f } } };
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

    bool operator==(const MotionSourceState&) const noexcept;
};

struct MidiSourceState
{
    SourceId id;
    MidiSourceType type = MidiSourceType::note;
    int channel = 0; // 0 = omni, 1..16 = fixed channel
    int controller = 1;
    float smoothingSeconds = 0.005f;

    bool operator==(const MidiSourceState&) const noexcept;
};

double syncDivisionQuarterNotes(int division) noexcept;
juce::String syncDivisionLabel(int division);

struct Route
{
    std::uint32_t id = 0;
    int order = 0;
    bool enabled = true;
    SourceId source;
    Polarity polarity = Polarity::unipolar;
    float amount = 0.0f;
    juce::String destinationId;
    SourceId auxSource = SourceId::none();
    Polarity auxPolarity = Polarity::unipolar;
    Curve curve;
    Curve auxCurve;

    bool operator==(const Route&) const noexcept;
};

struct State
{
    std::array<MacroState, macroCount> macros;
    std::array<AnalysisSourceState, analysisSourceCount> analysisSources;
    RandomHoldState randomHold;
    std::array<MotionSourceState, additionalMotionSourceCount> motionSources;
    std::array<MidiSourceState, midiSourceCount> midiSources;
    std::vector<Route> routes;
    std::uint32_t nextRouteId = 1;

    DetectorState& inputDetector() noexcept { return analysisSources[0].detector; }
    const DetectorState& inputDetector() const noexcept { return analysisSources[0].detector; }
    DetectorState& sidechainDetector() noexcept { return analysisSources[1].detector; }
    const DetectorState& sidechainDetector() const noexcept { return analysisSources[1].detector; }

    bool operator==(const State&) const noexcept;
};

struct ValidationIssue
{
    juce::String path;
    juce::String message;
};

struct ValidationReport
{
    std::vector<ValidationIssue> issues;

    bool ok() const noexcept { return issues.empty(); }
    explicit operator bool() const noexcept { return ok(); }
    void add(juce::String path, juce::String message);
};

struct DecodeResult
{
    bool ok = false;
    bool migratedFromMissingState = false;
    bool migratedFromPreviousSchema = false;
    State state;
    ValidationReport report;
};

State makeDefaultState();
Curve makeLinearCurve();

ValidationReport validateAndNormalise(State&);
std::optional<juce::ValueTree> encodeState(const State&, ValidationReport* = nullptr);
DecodeResult decodeState(const juce::ValueTree& modulationTree);
DecodeResult readStateFromParent(const juce::ValueTree& parent);

bool replaceStateInParent(juce::ValueTree& parent, const State&,
                          ValidationReport* = nullptr);

std::uint32_t allocateRouteId(State&) noexcept;
bool appendRoute(State&, Route, ValidationReport* = nullptr);
bool removeRoute(State&, std::uint32_t routeId) noexcept;
bool moveRoute(State&, std::uint32_t routeId, int newOrder) noexcept;

const juce::Identifier& modulationTreeType();
}
