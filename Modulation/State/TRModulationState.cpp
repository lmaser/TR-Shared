#include "TRModulationState.h"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <set>

namespace TR::Modulation
{
namespace
{
const juce::Identifier modulationType { "MODULATION" };
const juce::Identifier macrosType { "MACROS" };
const juce::Identifier macroType { "MACRO" };
const juce::Identifier detectorsType { "DETECTORS" };
const juce::Identifier detectorType { "DETECTOR" };
const juce::Identifier sourcesType { "SOURCES" };
const juce::Identifier analysisSourceType { "ANALYSIS_SOURCE" };
const juce::Identifier randomHoldType { "RANDOM_HOLD" };
const juce::Identifier motionSourceType { "MOTION_SOURCE" };
const juce::Identifier midiSourceType { "MIDI_SOURCE" };
const juce::Identifier routesType { "ROUTES" };
const juce::Identifier routeType { "ROUTE" };
const juce::Identifier curveType { "CURVE" };
const juce::Identifier auxCurveType { "AUX_CURVE" };
const juce::Identifier rateCurveType { "RATE_CURVE" };
const juce::Identifier amplitudeReferenceCurveType { "AMPLITUDE_REFERENCE_CURVE" };
const juce::Identifier rateControlCurveType { "RATE_CONTROL_CURVE" };
const juce::Identifier amplitudeControlCurveType { "AMPLITUDE_CONTROL_CURVE" };
const juce::Identifier pointType { "POINT" };

constexpr float minimumDetectorGainDb = -100.0f;
constexpr float maximumDetectorGainDb = 24.0f;
constexpr float minimumDetectorFrequency = 20.0f;
constexpr float maximumDetectorFrequency = 20000.0f;
constexpr float minimumAttackMs = 0.0f;
constexpr float maximumAttackMs = 2000.0f;
constexpr float minimumReleaseMs = 0.0f;
constexpr float maximumReleaseMs = 5000.0f;
constexpr float minimumGateThresholdDb = -144.0f;
constexpr float maximumGateThresholdDb = 0.0f;
constexpr float maximumGateHysteresisDb = 24.0f;
constexpr float maximumGateHoldMs = 2000.0f;
constexpr float maximumHybridWeight = 8.0f;
constexpr float minimumRandomRateHz = 0.01f;
constexpr float maximumRandomRateHz = 40.0f;
constexpr float maximumMotionRateHz = 12000.0f;
constexpr float maximumMidiSmoothingSeconds = 2.0f;
constexpr int maximumSyncDivision = syncDivisionCount - 1;
constexpr std::int64_t maximumExactInteger = 9007199254740991ll;

bool finiteInRange(float value, float minimum, float maximum) noexcept
{
    return std::isfinite(value) && value >= minimum && value <= maximum;
}

bool validSlope(int slope) noexcept
{
    return slope == 6 || slope == 12 || slope == 24;
}

juce::String polarityText(Polarity polarity)
{
    return polarity == Polarity::bipolar ? "bi" : "uni";
}

juce::String tapText(AudioTap tap)
{
    return tap == AudioTap::mainInput ? "main" : "sidechain";
}

std::optional<AudioTap> parseTap(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "main") return AudioTap::mainInput;
    if (text == "sidechain") return AudioTap::externalSidechain;
    return std::nullopt;
}

juce::String featureText(AnalysisFeature feature)
{
    switch (feature)
    {
        case AnalysisFeature::peakEnvelope: return "peak";
        case AnalysisFeature::rmsEnvelope: return "rms";
        case AnalysisFeature::hybridEnvelope: return "hybrid";
        case AnalysisFeature::spectralBandEnergy: return "spectral_energy";
        case AnalysisFeature::motionRmsEnvelope: return "motion_rms";
    }
    return "peak";
}

std::optional<AnalysisFeature> parseFeature(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "peak") return AnalysisFeature::peakEnvelope;
    if (text == "rms") return AnalysisFeature::rmsEnvelope;
    if (text == "hybrid") return AnalysisFeature::hybridEnvelope;
    if (text == "spectral_energy") return AnalysisFeature::spectralBandEnergy;
    if (text == "motion_rms") return AnalysisFeature::motionRmsEnvelope;
    return std::nullopt;
}

juce::String detectorResponseText(DetectorResponse response)
{
    return response == DetectorResponse::carrierTracking ? "carrier_tracking" : "control";
}

std::optional<DetectorResponse> parseDetectorResponse(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "control") return DetectorResponse::control;
    if (text == "carrier_tracking") return DetectorResponse::carrierTracking;
    return std::nullopt;
}

juce::String timingModeText(EnvelopeTimingMode mode)
{
    return mode == EnvelopeTimingMode::independent ? "independent" : "linked_smooth";
}

std::optional<EnvelopeTimingMode> parseTimingMode(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "linked_smooth") return EnvelopeTimingMode::linkedSmooth;
    if (text == "independent") return EnvelopeTimingMode::independent;
    return std::nullopt;
}

juce::String channelLinkText(ChannelLink link)
{
    switch (link)
    {
        case ChannelLink::featureDefault: return "feature_default";
        case ChannelLink::maximum: return "maximum";
        case ChannelLink::meanEnergy: return "mean_energy";
        case ChannelLink::mid: return "mid";
        case ChannelLink::side: return "side";
    }
    return "feature_default";
}

std::optional<ChannelLink> parseChannelLink(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "feature_default") return ChannelLink::featureDefault;
    if (text == "maximum") return ChannelLink::maximum;
    if (text == "mean_energy") return ChannelLink::meanEnergy;
    if (text == "mid") return ChannelLink::mid;
    if (text == "side") return ChannelLink::side;
    return std::nullopt;
}

juce::String rateModeText(RateMode mode)
{
    return mode == RateMode::tempoSync ? "sync" : "free";
}

std::optional<RateMode> parseRateMode(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "free") return RateMode::freeHz;
    if (text == "sync") return RateMode::tempoSync;
    return std::nullopt;
}

juce::String retriggerText(RetriggerMode mode)
{
    return mode == RetriggerMode::freeRun ? "free" : "transport";
}

std::optional<RetriggerMode> parseRetrigger(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "transport") return RetriggerMode::transport;
    if (text == "free") return RetriggerMode::freeRun;
    return std::nullopt;
}

juce::String motionAlgorithmText(MotionAlgorithm algorithm)
{
    switch (algorithm)
    {
        case MotionAlgorithm::smoothRandom: return "smooth_random";
        case MotionAlgorithm::drift: return "drift";
        case MotionAlgorithm::harmonic: return "harmonic";
        case MotionAlgorithm::staticRandom: return "static_random";
        case MotionAlgorithm::organicRandom: return "organic_random";
        case MotionAlgorithm::adaptiveChaos: return "adaptive_chaos";
        case MotionAlgorithm::adaptiveTonal: return "adaptive_tonal";
        case MotionAlgorithm::correlatedVariation: return "correlated_variation";
        case MotionAlgorithm::componentInstability: return "component_instability";
    }
    return "smooth_random";
}

std::optional<MotionAlgorithm> parseMotionAlgorithm(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "smooth_random") return MotionAlgorithm::smoothRandom;
    if (text == "drift") return MotionAlgorithm::drift;
    if (text == "harmonic") return MotionAlgorithm::harmonic;
    if (text == "static_random") return MotionAlgorithm::staticRandom;
    if (text == "organic_random") return MotionAlgorithm::organicRandom;
    if (text == "adaptive_chaos") return MotionAlgorithm::adaptiveChaos;
    if (text == "adaptive_tonal") return MotionAlgorithm::adaptiveTonal;
    if (text == "correlated_variation") return MotionAlgorithm::correlatedVariation;
    if (text == "component_instability") return MotionAlgorithm::componentInstability;
    return std::nullopt;
}

juce::String organicRateLawText(OrganicRateLaw law)
{
    switch (law)
    {
        case OrganicRateLaw::none: return "none";
        case OrganicRateLaw::quadraticControl: return "quadratic_control";
        case OrganicRateLaw::adaptivePeriod: return "adaptive_period";
    }
    return "none";
}

std::optional<OrganicRateLaw> parseOrganicRateLaw(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "none") return OrganicRateLaw::none;
    if (text == "quadratic_control") return OrganicRateLaw::quadraticControl;
    if (text == "adaptive_period") return OrganicRateLaw::adaptivePeriod;
    return std::nullopt;
}

juce::String organicBlendLawText(OrganicBlendLaw law)
{
    switch (law)
    {
        case OrganicBlendLaw::highControl: return "high_control";
        case OrganicBlendLaw::finalControl: return "final_control";
        case OrganicBlendLaw::layeredControl: return "layered_control";
    }
    return "high_control";
}

std::optional<OrganicBlendLaw> parseOrganicBlendLaw(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "high_control") return OrganicBlendLaw::highControl;
    if (text == "final_control") return OrganicBlendLaw::finalControl;
    if (text == "layered_control") return OrganicBlendLaw::layeredControl;
    return std::nullopt;
}

juce::String motionInitialisationText(MotionInitialisation mode)
{
    return mode == MotionInitialisation::randomised ? "randomised" : "zero_to_random";
}

std::optional<MotionInitialisation> parseMotionInitialisation(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "zero_to_random") return MotionInitialisation::zeroToRandom;
    if (text == "randomised") return MotionInitialisation::randomised;
    return std::nullopt;
}

juce::String motionAmplitudeCombineText(MotionAmplitudeCombine mode)
{
    return mode == MotionAmplitudeCombine::add ? "add" : "multiply";
}

std::optional<MotionAmplitudeCombine> parseMotionAmplitudeCombine(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "multiply") return MotionAmplitudeCombine::multiply;
    if (text == "add") return MotionAmplitudeCombine::add;
    return std::nullopt;
}

juce::String adaptiveProfileText(AdaptiveResponseProfile profile)
{
    switch (profile)
    {
        case AdaptiveResponseProfile::none: return "none";
        case AdaptiveResponseProfile::standard: return "standard";
        case AdaptiveResponseProfile::rhythmic: return "rhythmic";
    }
    return "none";
}

std::optional<AdaptiveResponseProfile> parseAdaptiveProfile(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "none") return AdaptiveResponseProfile::none;
    if (text == "standard") return AdaptiveResponseProfile::standard;
    if (text == "rhythmic") return AdaptiveResponseProfile::rhythmic;
    return std::nullopt;
}

juce::String adaptiveComponentText(AdaptiveResponseComponent component)
{
    switch (component)
    {
        case AdaptiveResponseComponent::none: return "none";
        case AdaptiveResponseComponent::drift: return "drift";
        case AdaptiveResponseComponent::flutter: return "flutter";
        case AdaptiveResponseComponent::tonal: return "tonal";
        case AdaptiveResponseComponent::composite: return "composite";
    }
    return "none";
}

std::optional<AdaptiveResponseComponent> parseAdaptiveComponent(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "none") return AdaptiveResponseComponent::none;
    if (text == "drift") return AdaptiveResponseComponent::drift;
    if (text == "flutter") return AdaptiveResponseComponent::flutter;
    if (text == "tonal") return AdaptiveResponseComponent::tonal;
    if (text == "composite") return AdaptiveResponseComponent::composite;
    return std::nullopt;
}

juce::String lanePolicyText(MotionLanePolicy policy)
{
    switch (policy)
    {
        case MotionLanePolicy::linked: return "linked";
        case MotionLanePolicy::stereo: return "stereo";
        case MotionLanePolicy::destination: return "destination";
    }
    return "linked";
}

std::optional<MotionLanePolicy> parseLanePolicy(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "linked") return MotionLanePolicy::linked;
    if (text == "stereo") return MotionLanePolicy::stereo;
    if (text == "destination") return MotionLanePolicy::destination;
    return std::nullopt;
}

juce::String rateReferenceText(MotionRateReference reference)
{
    switch (reference)
    {
        case MotionRateReference::none: return "none";
        case MotionRateReference::primaryPeriod: return "primary_period";
        case MotionRateReference::secondaryPeriod: return "secondary_period";
        case MotionRateReference::eventPeriod: return "event_period";
        case MotionRateReference::speed: return "speed";
    }
    return "none";
}

std::optional<MotionRateReference> parseRateReference(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "none") return MotionRateReference::none;
    if (text == "primary_period") return MotionRateReference::primaryPeriod;
    if (text == "secondary_period") return MotionRateReference::secondaryPeriod;
    if (text == "event_period") return MotionRateReference::eventPeriod;
    if (text == "speed") return MotionRateReference::speed;
    return std::nullopt;
}

juce::String midiTypeText(MidiSourceType type)
{
    switch (type)
    {
        case MidiSourceType::note: return "note";
        case MidiSourceType::velocity: return "velocity";
        case MidiSourceType::gate: return "gate";
        case MidiSourceType::modWheel: return "mod_wheel";
        case MidiSourceType::pitchBend: return "pitch_bend";
        case MidiSourceType::channelPressure: return "channel_pressure";
        case MidiSourceType::controllerA: return "controller_a";
        case MidiSourceType::controllerB: return "controller_b";
    }
    return "note";
}

std::optional<MidiSourceType> parseMidiType(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "note") return MidiSourceType::note;
    if (text == "velocity") return MidiSourceType::velocity;
    if (text == "gate") return MidiSourceType::gate;
    if (text == "mod_wheel") return MidiSourceType::modWheel;
    if (text == "pitch_bend") return MidiSourceType::pitchBend;
    if (text == "channel_pressure") return MidiSourceType::channelPressure;
    if (text == "controller_a") return MidiSourceType::controllerA;
    if (text == "controller_b") return MidiSourceType::controllerB;
    return std::nullopt;
}

std::optional<double> parseFiniteNumber(const juce::var& value)
{
    if (value.isInt() || value.isInt64() || value.isDouble())
    {
        const auto number = static_cast<double>(value);
        return std::isfinite(number) ? std::optional<double> { number } : std::nullopt;
    }

    // ValueTree::createXml()/fromXml() represents numeric attributes as strings.
    // Accept that lossless JUCE persistence form, but require the complete trimmed
    // token to be numeric so malformed values never degrade to a partial parse.
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim();
    if (text.isEmpty()) return std::nullopt;
    const auto utf8 = text.toRawUTF8();
    char* end = nullptr;
    errno = 0;
    const auto number = std::strtod(utf8, &end);
    if (end == utf8 || end == nullptr || *end != '\0' || errno == ERANGE
        || !std::isfinite(number))
        return std::nullopt;
    return number;
}

std::optional<Polarity> parsePolarity(const juce::var& value)
{
    if (!value.isString()) return std::nullopt;
    const auto text = value.toString().trim().toLowerCase();
    if (text == "uni") return Polarity::unipolar;
    if (text == "bi") return Polarity::bipolar;
    return std::nullopt;
}

bool readInteger(const juce::ValueTree& tree, const juce::Identifier& property,
                 std::int64_t minimum, std::int64_t maximum, std::int64_t& result)
{
    if (!tree.hasProperty(property)) return false;
    const auto value = tree.getProperty(property);
    const auto parsed = parseFiniteNumber(value);
    if (!parsed.has_value()) return false;
    const auto number = *parsed;
    if (std::floor(number) != number
        || number < static_cast<double>(minimum) || number > static_cast<double>(maximum))
        return false;
    result = static_cast<std::int64_t>(number);
    return true;
}

bool readUnsigned64Parts(const juce::ValueTree& tree, const char* highProperty,
                         const char* lowProperty, std::uint64_t& result)
{
    std::int64_t high = 0;
    std::int64_t low = 0;
    constexpr auto maximumWord = static_cast<std::int64_t>(0xffffffffull);
    if (!readInteger(tree, highProperty, 0, maximumWord, high)
        || !readInteger(tree, lowProperty, 0, maximumWord, low))
        return false;
    result = (static_cast<std::uint64_t>(high) << 32u)
           | static_cast<std::uint64_t>(low);
    return true;
}

bool readFloat(const juce::ValueTree& tree, const juce::Identifier& property,
               float minimum, float maximum, float& result)
{
    if (!tree.hasProperty(property)) return false;
    const auto value = tree.getProperty(property);
    const auto parsed = parseFiniteNumber(value);
    if (!parsed.has_value()) return false;
    const auto number = *parsed;
    if (number < static_cast<double>(minimum)
        || number > static_cast<double>(maximum))
        return false;
    result = static_cast<float>(number);
    return std::isfinite(result);
}

bool readBool(const juce::ValueTree& tree, const juce::Identifier& property, bool& result)
{
    if (!tree.hasProperty(property)) return false;
    const auto value = tree.getProperty(property);
    if (value.isBool())
    {
        result = static_cast<bool>(value);
        return true;
    }
    std::int64_t integer = 0;
    if (!readInteger(tree, property, 0, 1, integer)) return false;
    result = integer != 0;
    return true;
}

bool validIdentifierText(const juce::String& value) noexcept
{
    if (value.isEmpty() || value.length() > 128) return false;
    for (const auto character : value)
        if (character < 0x20 || character == 0x7f) return false;
    return true;
}

bool validMacroName(const juce::String& value) noexcept
{
    if (value.isEmpty() || value.length() > maxMacroNameLength) return false;
    for (const auto character : value)
        if (character < 0x20 || character == 0x7f) return false;
    return true;
}

void validateCurve(const Curve& curve, const juce::String& path, ValidationReport& report)
{
    if (curve.points.size() < 2 || curve.points.size() > maxCurvePointCount)
    {
        report.add(path, "Curve must contain 2..16 points");
        return;
    }

    float previousX = -1.0f;
    for (size_t index = 0; index < curve.points.size(); ++index)
    {
        const auto& point = curve.points[index];
        const auto pointPath = path + "/point[" + juce::String(static_cast<int>(index)) + "]";
        if (!finiteInRange(point.x, 0.0f, 1.0f)
            || !finiteInRange(point.y, 0.0f, 1.0f)
            || !finiteInRange(point.curvature, -1.0f, 1.0f))
            report.add(pointPath, "Point values must be finite and inside the contract range");
        if (index > 0 && !(point.x > previousX))
            report.add(pointPath + "/x", "Point X values must be strictly increasing");
        previousX = point.x;
    }

    if (std::abs(curve.points.front().x) > 1.0e-6f)
        report.add(path + "/point[0]/x", "First endpoint X must be 0");
    if (std::abs(curve.points.back().x - 1.0f) > 1.0e-6f)
        report.add(path + "/point[last]/x", "Last endpoint X must be 1");
}

void validateDetector(const DetectorState& detector, const juce::String& path,
                       ValidationReport& report)
{
    if (detector.response != DetectorResponse::control
        && detector.response != DetectorResponse::carrierTracking)
        report.add(path + "/response", "Detector response is invalid");
    if (!finiteInRange(detector.gainDb, minimumDetectorGainDb, maximumDetectorGainDb))
        report.add(path + "/gain_db", "Detector gain is outside -100..+24 dB");
    if (!finiteInRange(detector.smooth, 0.0f, 1.0f))
        report.add(path + "/smooth", "Detector smooth is outside 0..1");
    if (detector.timingMode != EnvelopeTimingMode::linkedSmooth
        && detector.timingMode != EnvelopeTimingMode::independent)
        report.add(path + "/timing_mode", "Detector timing mode is invalid");
    if (!finiteInRange(detector.attackMs, minimumAttackMs, maximumAttackMs))
        report.add(path + "/attack_ms", "Detector attack is outside 0..2000 ms");
    if (!finiteInRange(detector.releaseMs, minimumReleaseMs, maximumReleaseMs))
        report.add(path + "/release_ms", "Detector release is outside 0..5000 ms");
    if (detector.channelLink != ChannelLink::featureDefault
        && detector.channelLink != ChannelLink::maximum
        && detector.channelLink != ChannelLink::meanEnergy
        && detector.channelLink != ChannelLink::mid
        && detector.channelLink != ChannelLink::side)
        report.add(path + "/channel_link", "Detector channel link is invalid");
    if (!finiteInRange(detector.highPassHz, minimumDetectorFrequency,
                       maximumDetectorFrequency))
        report.add(path + "/hp_hz", "Detector HP is outside 20..20000 Hz");
    if (!finiteInRange(detector.lowPassHz, minimumDetectorFrequency,
                       maximumDetectorFrequency))
        report.add(path + "/lp_hz", "Detector LP is outside 20..20000 Hz");
    if (!validSlope(detector.highPassSlope) || !validSlope(detector.lowPassSlope))
        report.add(path + "/slope", "Detector slopes must be 6, 12 or 24 dB/oct");
    if (!finiteInRange(detector.bipolarCenter, 0.0f, 1.0f))
        report.add(path + "/center", "Detector bipolar center is outside 0..1");
    if (detector.highPassEnabled && detector.lowPassEnabled
        && detector.highPassHz >= detector.lowPassHz)
        report.add(path + "/filter", "Enabled HP must be lower than enabled LP");
    if (!finiteInRange(detector.gate.thresholdDb, minimumGateThresholdDb,
                       maximumGateThresholdDb))
        report.add(path + "/gate_threshold_db", "Gate threshold is outside -144..0 dB");
    if (!finiteInRange(detector.gate.hysteresisDb, 0.0f, maximumGateHysteresisDb))
        report.add(path + "/gate_hysteresis_db", "Gate hysteresis is outside 0..24 dB");
    if (!finiteInRange(detector.gate.holdMs, 0.0f, maximumGateHoldMs))
        report.add(path + "/gate_hold_ms", "Gate hold is outside 0..2000 ms");
    if (!finiteInRange(detector.hybrid.rmsWeight, 0.0f, maximumHybridWeight)
        || !finiteInRange(detector.hybrid.peakWeight, 0.0f, maximumHybridWeight))
        report.add(path + "/hybrid", "Hybrid weights are outside 0..8");
    if (detector.hybrid.rmsWeight == 0.0f && detector.hybrid.peakWeight == 0.0f)
        report.add(path + "/hybrid", "At least one Hybrid weight must be non-zero");
}

void normaliseDetectorTiming(DetectorState& detector) noexcept
{
    if (detector.timingMode == EnvelopeTimingMode::linkedSmooth
        && finiteInRange(detector.smooth, 0.0f, 1.0f))
    {
        detector.attackMs = linkedAttackMsForSmooth(detector.smooth);
        detector.releaseMs = linkedReleaseMsForSmooth(detector.smooth);
    }
}

void normaliseOrder(State& state)
{
    std::stable_sort(state.routes.begin(), state.routes.end(), [](const Route& left, const Route& right)
    {
        if (left.order != right.order) return left.order < right.order;
        return left.id < right.id;
    });
    for (size_t index = 0; index < state.routes.size(); ++index)
        state.routes[index].order = static_cast<int>(index);
}

void normaliseNextRouteId(State& state, ValidationReport& report)
{
    std::uint32_t maximumId = 0;
    for (const auto& route : state.routes) maximumId = juce::jmax(maximumId, route.id);
    if (maximumId == std::numeric_limits<std::uint32_t>::max())
    {
        report.add("MODULATION/next_route_id", "Route id space is exhausted");
        return;
    }
    state.nextRouteId = juce::jmax(state.nextRouteId, maximumId + 1u);
    if (state.nextRouteId == 0
        || state.nextRouteId == std::numeric_limits<std::uint32_t>::max())
        report.add("MODULATION/next_route_id", "Route id space is exhausted");
}

juce::ValueTree encodeCurve(const Curve& source, const juce::Identifier& type)
{
    juce::ValueTree tree(type);
    for (const auto& point : source.points)
    {
        juce::ValueTree child(pointType);
        child.setProperty("x", point.x, nullptr);
        child.setProperty("y", point.y, nullptr);
        child.setProperty("curvature", point.curvature, nullptr);
        tree.addChild(child, -1, nullptr);
    }
    return tree;
}

bool decodeCurve(const juce::ValueTree& tree, Curve& destination,
                 const juce::String& path, ValidationReport& report)
{
    if (!tree.isValid())
    {
        report.add(path, "Curve tree is missing");
        return false;
    }
    Curve result;
    for (int index = 0; index < tree.getNumChildren(); ++index)
    {
        const auto child = tree.getChild(index);
        if (!child.hasType(pointType))
        {
            report.add(path, "Curve contains an unexpected child");
            continue;
        }
        CurvePoint point;
        if (!readFloat(child, "x", 0.0f, 1.0f, point.x)
            || !readFloat(child, "y", 0.0f, 1.0f, point.y)
            || !readFloat(child, "curvature", -1.0f, 1.0f, point.curvature))
            report.add(path + "/point[" + juce::String(index) + "]",
                       "Point properties are missing or malformed");
        result.points.push_back(point);
    }
    validateCurve(result, path, report);
    if (!report.ok()) return false;
    destination = std::move(result);
    return true;
}

juce::ValueTree encodeDetector(const DetectorState& detector, juce::StringRef id)
{
    juce::ValueTree tree(detectorType);
    tree.setProperty("id", juce::String(id), nullptr);
    tree.setProperty("response", detectorResponseText(detector.response), nullptr);
    tree.setProperty("gain_db", detector.gainDb, nullptr);
    tree.setProperty("smooth", detector.smooth, nullptr);
    tree.setProperty("timing_mode", timingModeText(detector.timingMode), nullptr);
    tree.setProperty("attack_ms", detector.attackMs, nullptr);
    tree.setProperty("release_ms", detector.releaseMs, nullptr);
    tree.setProperty("channel_link", channelLinkText(detector.channelLink), nullptr);
    tree.setProperty("hp_enabled", detector.highPassEnabled, nullptr);
    tree.setProperty("hp_hz", detector.highPassHz, nullptr);
    tree.setProperty("hp_slope", detector.highPassSlope, nullptr);
    tree.setProperty("lp_enabled", detector.lowPassEnabled, nullptr);
    tree.setProperty("lp_hz", detector.lowPassHz, nullptr);
    tree.setProperty("lp_slope", detector.lowPassSlope, nullptr);
    tree.setProperty("center", detector.bipolarCenter, nullptr);
    tree.setProperty("gate_enabled", detector.gate.enabled, nullptr);
    tree.setProperty("gate_threshold_db", detector.gate.thresholdDb, nullptr);
    tree.setProperty("gate_hysteresis_db", detector.gate.hysteresisDb, nullptr);
    tree.setProperty("gate_hold_ms", detector.gate.holdMs, nullptr);
    tree.setProperty("hybrid_rms_weight", detector.hybrid.rmsWeight, nullptr);
    tree.setProperty("hybrid_peak_weight", detector.hybrid.peakWeight, nullptr);
    return tree;
}

juce::ValueTree encodeAnalysisSource(const AnalysisSourceState& source)
{
    juce::ValueTree tree(analysisSourceType);
    tree.setProperty("id", source.id.value, nullptr);
    tree.setProperty("tap", tapText(source.tap), nullptr);
    tree.setProperty("feature", featureText(source.feature), nullptr);
    tree.setProperty("response", detectorResponseText(source.detector.response), nullptr);
    tree.setProperty("gain_db", source.detector.gainDb, nullptr);
    tree.setProperty("smooth", source.detector.smooth, nullptr);
    tree.setProperty("timing_mode", timingModeText(source.detector.timingMode), nullptr);
    tree.setProperty("attack_ms", source.detector.attackMs, nullptr);
    tree.setProperty("release_ms", source.detector.releaseMs, nullptr);
    tree.setProperty("channel_link", channelLinkText(source.detector.channelLink), nullptr);
    tree.setProperty("hp_enabled", source.detector.highPassEnabled, nullptr);
    tree.setProperty("hp_hz", source.detector.highPassHz, nullptr);
    tree.setProperty("hp_slope", source.detector.highPassSlope, nullptr);
    tree.setProperty("lp_enabled", source.detector.lowPassEnabled, nullptr);
    tree.setProperty("lp_hz", source.detector.lowPassHz, nullptr);
    tree.setProperty("lp_slope", source.detector.lowPassSlope, nullptr);
    tree.setProperty("center", source.detector.bipolarCenter, nullptr);
    tree.setProperty("gate_enabled", source.detector.gate.enabled, nullptr);
    tree.setProperty("gate_threshold_db", source.detector.gate.thresholdDb, nullptr);
    tree.setProperty("gate_hysteresis_db", source.detector.gate.hysteresisDb, nullptr);
    tree.setProperty("gate_hold_ms", source.detector.gate.holdMs, nullptr);
    tree.setProperty("hybrid_rms_weight", source.detector.hybrid.rmsWeight, nullptr);
    tree.setProperty("hybrid_peak_weight", source.detector.hybrid.peakWeight, nullptr);
    return tree;
}

juce::ValueTree encodeRandomHold(const RandomHoldState& source)
{
    juce::ValueTree tree(randomHoldType);
    tree.setProperty("id", source.id.value, nullptr);
    tree.setProperty("rate_mode", rateModeText(source.rateMode), nullptr);
    tree.setProperty("rate_hz", source.rateHz, nullptr);
    tree.setProperty("sync_division", source.syncDivision, nullptr);
    tree.setProperty("slew", source.slew, nullptr);
    tree.setProperty("seed", static_cast<juce::int64>(source.seed), nullptr);
    tree.setProperty("retrigger", retriggerText(source.retrigger), nullptr);
    return tree;
}

juce::ValueTree encodeMotionSource(const MotionSourceState& source)
{
    juce::ValueTree tree(motionSourceType);
    tree.setProperty("id", source.id.value, nullptr);
    tree.setProperty("algorithm", motionAlgorithmText(source.algorithm), nullptr);
    tree.setProperty("rate_mode", rateModeText(source.rateMode), nullptr);
    tree.setProperty("rate_hz", source.rateHz, nullptr);
    tree.setProperty("sync_division", source.syncDivision, nullptr);
    tree.setProperty("slew", source.slew, nullptr);
    tree.setProperty("seed", static_cast<juce::int64>(source.seed), nullptr);
    tree.setProperty("seed_high", static_cast<juce::int64>(source.seed >> 32u), nullptr);
    tree.setProperty("seed_low", static_cast<juce::int64>(source.seed & 0xffffffffull), nullptr);
    tree.setProperty("lane_seed_stride", static_cast<juce::int64>(source.laneSeedStride), nullptr);
    tree.setProperty("lane_seed_xor", static_cast<juce::int64>(source.laneSeedXor), nullptr);
    tree.setProperty("seed_offset", static_cast<juce::int64>(source.seedOffset), nullptr);
    tree.setProperty("seed_offset_high", static_cast<juce::int64>(source.seedOffset >> 32u), nullptr);
    tree.setProperty("seed_offset_low", static_cast<juce::int64>(source.seedOffset & 0xffffffffull), nullptr);
    tree.setProperty("initialisation", motionInitialisationText(source.initialisation), nullptr);
    tree.setProperty("initial_phase", source.initialPhase, nullptr);
    tree.setProperty("lane_phase_offset", source.lanePhaseOffset, nullptr);
    tree.setProperty("retrigger", retriggerText(source.retrigger), nullptr);
    tree.setProperty("lane_policy", lanePolicyText(source.lanePolicy), nullptr);
    tree.setProperty("correlation", source.correlation, nullptr);
    tree.setProperty("rate_reference", rateReferenceText(source.rateReference), nullptr);
    tree.setProperty("amplitude_reference", rateReferenceText(source.amplitudeReference), nullptr);
    tree.setProperty("rate_control", source.rateControl.value, nullptr);
    tree.setProperty("rate_control_octaves", source.rateControlDepthOctaves, nullptr);
    tree.setProperty("minimum_rate_hz", source.minimumRateHz, nullptr);
    tree.setProperty("maximum_rate_hz", source.maximumRateHz, nullptr);
    tree.addChild(encodeCurve(source.rateCurve, rateCurveType), -1, nullptr);
    tree.addChild(encodeCurve(source.rateControlCurve, rateControlCurveType), -1, nullptr);
    tree.addChild(encodeCurve(source.amplitudeReferenceCurve,
                              amplitudeReferenceCurveType), -1, nullptr);
    tree.addChild(encodeCurve(source.amplitudeControlCurve,
                              amplitudeControlCurveType), -1, nullptr);
    tree.setProperty("amplitude_combine",
                     motionAmplitudeCombineText(source.amplitudeCombine), nullptr);
    tree.setProperty("adaptive_profile", adaptiveProfileText(source.adaptiveProfile), nullptr);
    tree.setProperty("adaptive_component", adaptiveComponentText(source.adaptiveComponent), nullptr);
    tree.setProperty("adaptive_reference_min_ms", source.adaptiveReferenceMinimumMs, nullptr);
    tree.setProperty("adaptive_reference_max_ms", source.adaptiveReferenceMaximumMs, nullptr);
    tree.setProperty("adaptive_rate_min_ms", source.adaptiveRateMinimumMs, nullptr);
    tree.setProperty("adaptive_rate_max_ms", source.adaptiveRateMaximumMs, nullptr);
    tree.setProperty("adaptive_rate_compression", source.adaptiveRateCompression, nullptr);
    tree.setProperty("adaptive_output_scale", source.adaptiveOutputScale, nullptr);
    tree.setProperty("adaptive_lane_offset", source.adaptiveLaneOffset, nullptr);
    tree.setProperty("adaptive_amount_smoothing_seconds",
                     source.adaptiveAmountSmoothingSeconds, nullptr);
    tree.setProperty("adaptive_amount_linear_smoothing",
                     source.adaptiveAmountLinearSmoothing, nullptr);
    tree.setProperty("adaptive_control_smoothing_seconds",
                     source.adaptiveControlSmoothingSeconds, nullptr);
    tree.setProperty("adaptive_delay_offset_slew", source.adaptiveDelayOffsetSlew, nullptr);
    tree.setProperty("adaptive_apply_delay_depth", source.adaptiveApplyDelayDepth, nullptr);
    tree.setProperty("adaptive_output_amount_power", source.adaptiveOutputAmountPower, nullptr);
    tree.setProperty("organic_rate_law", organicRateLawText(source.organicRateLaw), nullptr);
    tree.setProperty("organic_blend_law", organicBlendLawText(source.organicBlendLaw), nullptr);
    tree.setProperty("organic_drift_rate_a_hz", source.organicDriftRateAHz, nullptr);
    tree.setProperty("organic_drift_rate_b_hz", source.organicDriftRateBHz, nullptr);
    tree.setProperty("organic_slow_rate_multiplier", source.organicSlowRateMultiplier, nullptr);
    tree.setProperty("organic_fast_rate_multiplier", source.organicFastRateMultiplier, nullptr);
    tree.setProperty("organic_fast_rate_base_hz", source.organicFastRateBaseHz, nullptr);
    tree.setProperty("organic_fast_rate_range_hz", source.organicFastRateRangeHz, nullptr);
    tree.setProperty("organic_fast_rate_extra_hz", source.organicFastRateExtraHz, nullptr);
    tree.setProperty("organic_maximum_fast_rate_hz", source.organicMaximumFastRateHz, nullptr);
    tree.setProperty("organic_maximum_blend", source.organicMaximumBlend, nullptr);
    return tree;
}

juce::ValueTree encodeMidiSource(const MidiSourceState& source)
{
    juce::ValueTree tree(midiSourceType);
    tree.setProperty("id", source.id.value, nullptr);
    tree.setProperty("type", midiTypeText(source.type), nullptr);
    tree.setProperty("channel", source.channel, nullptr);
    tree.setProperty("controller", source.controller, nullptr);
    tree.setProperty("smoothing_seconds", source.smoothingSeconds, nullptr);
    return tree;
}

bool decodeDetector(const juce::ValueTree& tree, DetectorState& destination,
                    const juce::String& path, ValidationReport& report,
                    int sourceSchema)
{
    if (!tree.isValid())
    {
        report.add(path, "Detector tree is missing");
        return false;
    }
    DetectorState result;
    std::int64_t hpSlope = 0, lpSlope = 0;
    if (!readFloat(tree, "gain_db", minimumDetectorGainDb, maximumDetectorGainDb, result.gainDb)
        || !readFloat(tree, "smooth", 0.0f, 1.0f, result.smooth)
        || !readBool(tree, "hp_enabled", result.highPassEnabled)
        || !readFloat(tree, "hp_hz", minimumDetectorFrequency, maximumDetectorFrequency,
                      result.highPassHz)
        || !readInteger(tree, "hp_slope", 6, 24, hpSlope)
        || !readBool(tree, "lp_enabled", result.lowPassEnabled)
        || !readFloat(tree, "lp_hz", minimumDetectorFrequency, maximumDetectorFrequency,
                      result.lowPassHz)
        || !readInteger(tree, "lp_slope", 6, 24, lpSlope)
        || !readFloat(tree, "center", 0.0f, 1.0f, result.bipolarCenter))
    {
        report.add(path, "Detector properties are missing or malformed");
        return false;
    }
    result.highPassSlope = static_cast<int>(hpSlope);
    result.lowPassSlope = static_cast<int>(lpSlope);
    if (sourceSchema >= 4)
    {
        const auto timingMode = parseTimingMode(tree.getProperty("timing_mode"));
        const auto channelLink = parseChannelLink(tree.getProperty("channel_link"));
        if (!timingMode.has_value() || !channelLink.has_value()
            || !readFloat(tree, "attack_ms", minimumAttackMs, maximumAttackMs,
                          result.attackMs)
            || !readFloat(tree, "release_ms", minimumReleaseMs, maximumReleaseMs,
                          result.releaseMs)
            || !readBool(tree, "gate_enabled", result.gate.enabled)
            || !readFloat(tree, "gate_threshold_db", minimumGateThresholdDb,
                          maximumGateThresholdDb, result.gate.thresholdDb)
            || !readFloat(tree, "gate_hysteresis_db", 0.0f,
                          maximumGateHysteresisDb, result.gate.hysteresisDb)
            || !readFloat(tree, "gate_hold_ms", 0.0f, maximumGateHoldMs,
                          result.gate.holdMs)
            || !readFloat(tree, "hybrid_rms_weight", 0.0f, maximumHybridWeight,
                          result.hybrid.rmsWeight)
            || !readFloat(tree, "hybrid_peak_weight", 0.0f, maximumHybridWeight,
                          result.hybrid.peakWeight))
        {
            report.add(path, "Schema-4 detector properties are missing or malformed");
            return false;
        }
        result.timingMode = *timingMode;
        result.channelLink = *channelLink;
        normaliseDetectorTiming(result);
    }
    else
        setLinkedSmooth(result, result.smooth);
    if (sourceSchema >= 5)
    {
        const auto response = parseDetectorResponse(tree.getProperty("response"));
        if (!response.has_value())
        {
            report.add(path + "/response", "Schema-5 detector response is missing or malformed");
            return false;
        }
        result.response = *response;
    }
    validateDetector(result, path, report);
    if (!report.ok()) return false;
    destination = result;
    return true;
}

const juce::ValueTree findDetector(const juce::ValueTree& parent, juce::StringRef id)
{
    for (int index = 0; index < parent.getNumChildren(); ++index)
    {
        const auto child = parent.getChild(index);
        if (child.hasType(detectorType) && child.getProperty("id").toString() == id)
            return child;
    }
    return {};
}

const juce::ValueTree findAnalysisSource(const juce::ValueTree& parent, juce::StringRef id)
{
    for (int index = 0; index < parent.getNumChildren(); ++index)
    {
        const auto child = parent.getChild(index);
        if (child.hasType(analysisSourceType) && child.getProperty("id").toString() == id)
            return child;
    }
    return {};
}

const juce::ValueTree findMidiSource(const juce::ValueTree& parent, juce::StringRef id)
{
    for (int index = 0; index < parent.getNumChildren(); ++index)
    {
        const auto child = parent.getChild(index);
        if (child.hasType(midiSourceType) && child.getProperty("id").toString() == id)
            return child;
    }
    return {};
}

const juce::ValueTree findMotionSource(const juce::ValueTree& parent, juce::StringRef id)
{
    for (int index = 0; index < parent.getNumChildren(); ++index)
    {
        const auto child = parent.getChild(index);
        if (child.hasType(motionSourceType) && child.getProperty("id").toString() == id)
            return child;
    }
    return {};
}

bool decodeAnalysisSource(const juce::ValueTree& tree, AnalysisSourceState& destination,
                          const juce::String& path, ValidationReport& report,
                          int sourceSchema)
{
    if (!tree.isValid() || !tree.hasType(analysisSourceType))
    {
        report.add(path, "Analysis source is missing or has the wrong type");
        return false;
    }
    if (!tree.hasProperty("id") || !tree.getProperty("id").isString())
    {
        report.add(path + "/id", "Analysis source id is missing or malformed");
        return false;
    }
    const auto tap = parseTap(tree.getProperty("tap"));
    const auto feature = parseFeature(tree.getProperty("feature"));
    if (!tap.has_value() || !feature.has_value())
    {
        report.add(path, "Analysis source tap or feature is missing or malformed");
        return false;
    }
    if (sourceSchema < 4 && *feature == AnalysisFeature::hybridEnvelope)
    {
        report.add(path + "/feature", "Hybrid is not valid before schema 4");
        return false;
    }

    AnalysisSourceState result;
    result.id.value = tree.getProperty("id").toString();
    result.tap = *tap;
    result.feature = *feature;
    if (!decodeDetector(tree, result.detector, path, report, sourceSchema)) return false;
    destination = std::move(result);
    return true;
}


bool decodeRandomHold(const juce::ValueTree& tree, RandomHoldState& destination,
                      const juce::String& path, ValidationReport& report)
{
    if (!tree.isValid() || !tree.hasType(randomHoldType))
    {
        report.add(path, "Random Hold source is missing or has the wrong type");
        return false;
    }
    if (!tree.hasProperty("id") || !tree.getProperty("id").isString())
    {
        report.add(path + "/id", "Random Hold source id is missing or malformed");
        return false;
    }

    const auto rateMode = parseRateMode(tree.getProperty("rate_mode"));
    const auto retrigger = parseRetrigger(tree.getProperty("retrigger"));
    RandomHoldState result;
    std::int64_t syncDivision = 0, seed = 0;
    if (!rateMode.has_value() || !retrigger.has_value()
        || !readFloat(tree, "rate_hz", minimumRandomRateHz, maximumRandomRateHz,
                      result.rateHz)
        || !readInteger(tree, "sync_division", 0, maximumSyncDivision, syncDivision)
        || !readFloat(tree, "slew", 0.0f, 1.0f, result.slew)
        || !readInteger(tree, "seed", 1, maximumExactInteger, seed))
    {
        report.add(path, "Random Hold properties are missing or malformed");
        return false;
    }

    result.id.value = tree.getProperty("id").toString();
    result.rateMode = *rateMode;
    result.syncDivision = static_cast<int>(syncDivision);
    result.seed = static_cast<std::uint64_t>(seed);
    result.retrigger = *retrigger;
    destination = std::move(result);
    return true;
}

bool decodeMotionSource(const juce::ValueTree& tree, MotionSourceState& destination,
                        const juce::String& path, ValidationReport& report)
{
    if (!tree.isValid() || !tree.hasType(motionSourceType)
        || !tree.hasProperty("id") || !tree.getProperty("id").isString()
        || !tree.hasProperty("rate_control") || !tree.getProperty("rate_control").isString())
    {
        report.add(path, "Motion source is missing or malformed");
        return false;
    }

    const auto algorithm = parseMotionAlgorithm(tree.getProperty("algorithm"));
    const auto rateMode = parseRateMode(tree.getProperty("rate_mode"));
    const auto retrigger = parseRetrigger(tree.getProperty("retrigger"));
    const auto lanePolicy = parseLanePolicy(tree.getProperty("lane_policy"));
    const auto rateReference = parseRateReference(tree.getProperty("rate_reference"));
    const auto amplitudeReference = tree.hasProperty("amplitude_reference")
        ? parseRateReference(tree.getProperty("amplitude_reference"))
        : std::optional<MotionRateReference> { MotionRateReference::none };
    const auto initialisation = tree.hasProperty("initialisation")
        ? parseMotionInitialisation(tree.getProperty("initialisation"))
        : std::optional<MotionInitialisation> { MotionInitialisation::zeroToRandom };
    const auto amplitudeCombine = tree.hasProperty("amplitude_combine")
        ? parseMotionAmplitudeCombine(tree.getProperty("amplitude_combine"))
        : std::optional<MotionAmplitudeCombine> { MotionAmplitudeCombine::multiply };
    const auto adaptiveProfile = tree.hasProperty("adaptive_profile")
        ? parseAdaptiveProfile(tree.getProperty("adaptive_profile"))
        : std::optional<AdaptiveResponseProfile> { AdaptiveResponseProfile::none };
    const auto adaptiveComponent = tree.hasProperty("adaptive_component")
        ? parseAdaptiveComponent(tree.getProperty("adaptive_component"))
        : std::optional<AdaptiveResponseComponent> { AdaptiveResponseComponent::none };
    const auto organicRateLaw = tree.hasProperty("organic_rate_law")
        ? parseOrganicRateLaw(tree.getProperty("organic_rate_law"))
        : std::optional<OrganicRateLaw> { OrganicRateLaw::none };
    const auto organicBlendLaw = tree.hasProperty("organic_blend_law")
        ? parseOrganicBlendLaw(tree.getProperty("organic_blend_law"))
        : std::optional<OrganicBlendLaw> { OrganicBlendLaw::highControl };
    MotionSourceState result;
    result.rateControlCurve = makeLinearCurve();
    std::int64_t syncDivision = 0, legacySeed = 0;
    std::int64_t laneSeedStride = 1, laneSeedXor = 0, legacySeedOffset = 0;
    std::int64_t adaptiveLaneOffset = 0;
    std::uint64_t decodedSeed = 0;
    std::uint64_t decodedSeedOffset = 0;
    const auto splitSeedAvailable = tree.hasProperty("seed_high")
                                 && tree.hasProperty("seed_low");
    const auto seedOk = splitSeedAvailable
        ? readUnsigned64Parts(tree, "seed_high", "seed_low", decodedSeed)
        : readInteger(tree, "seed", 1, maximumExactInteger, legacySeed);
    if (!splitSeedAvailable && seedOk)
        decodedSeed = static_cast<std::uint64_t>(legacySeed);
    const auto splitSeedOffsetAvailable = tree.hasProperty("seed_offset_high")
                                       && tree.hasProperty("seed_offset_low");
    const auto seedOffsetOk = splitSeedOffsetAvailable
        ? readUnsigned64Parts(tree, "seed_offset_high", "seed_offset_low", decodedSeedOffset)
        : !tree.hasProperty("seed_offset")
            || readInteger(tree, "seed_offset", 0, maximumExactInteger, legacySeedOffset);
    if (!splitSeedOffsetAvailable && seedOffsetOk)
        decodedSeedOffset = static_cast<std::uint64_t>(legacySeedOffset);
    if (!algorithm.has_value() || !rateMode.has_value() || !retrigger.has_value()
        || !lanePolicy.has_value() || !rateReference.has_value()
        || !amplitudeReference.has_value() || !initialisation.has_value()
        || !amplitudeCombine.has_value() || !adaptiveProfile.has_value()
        || !adaptiveComponent.has_value() || !organicRateLaw.has_value()
        || !organicBlendLaw.has_value() || !seedOk || !seedOffsetOk || decodedSeed == 0
        || !readFloat(tree, "rate_hz", minimumRandomRateHz, maximumMotionRateHz, result.rateHz)
        || !readInteger(tree, "sync_division", 0, maximumSyncDivision, syncDivision)
        || !readFloat(tree, "slew", 0.0f, 1.0f, result.slew)
        || !readFloat(tree, "correlation", 0.0f, 1.0f, result.correlation)
        || !readFloat(tree, "rate_control_octaves", 0.0f, 8.0f,
                      result.rateControlDepthOctaves)
        || !readFloat(tree, "minimum_rate_hz", minimumRandomRateHz,
                      maximumMotionRateHz, result.minimumRateHz)
        || !readFloat(tree, "maximum_rate_hz", minimumRandomRateHz,
                      maximumMotionRateHz, result.maximumRateHz)
        || !decodeCurve(tree.getChildWithName(rateCurveType), result.rateCurve,
                        path + "/RATE_CURVE", report))
    {
        report.add(path, "Motion source properties are missing or malformed");
        return false;
    }
    if ((tree.hasProperty("lane_seed_stride")
            && !readInteger(tree, "lane_seed_stride", 0, maximumExactInteger,
                            laneSeedStride))
        || (tree.hasProperty("lane_seed_xor")
            && !readInteger(tree, "lane_seed_xor", 0, maximumExactInteger,
                            laneSeedXor))
        || (!splitSeedOffsetAvailable && tree.hasProperty("seed_offset")
            && !readInteger(tree, "seed_offset", 0, maximumExactInteger,
                            legacySeedOffset))
        || (tree.hasProperty("initial_phase")
            && !readFloat(tree, "initial_phase", -16.0f, 16.0f,
                          result.initialPhase))
        || (tree.hasProperty("lane_phase_offset")
            && !readFloat(tree, "lane_phase_offset", -16.0f, 16.0f,
                          result.lanePhaseOffset)))
    {
        report.add(path, "Adaptive Motion seed/phase properties are malformed");
        return false;
    }
    if ((tree.hasProperty("adaptive_reference_min_ms")
            && !readFloat(tree, "adaptive_reference_min_ms", 0.001f, 120000.0f,
                          result.adaptiveReferenceMinimumMs))
        || (tree.hasProperty("adaptive_reference_max_ms")
            && !readFloat(tree, "adaptive_reference_max_ms", 0.001f, 120000.0f,
                          result.adaptiveReferenceMaximumMs))
        || (tree.hasProperty("adaptive_rate_min_ms")
            && !readFloat(tree, "adaptive_rate_min_ms", 0.001f, 120000.0f,
                          result.adaptiveRateMinimumMs))
        || (tree.hasProperty("adaptive_rate_max_ms")
            && !readFloat(tree, "adaptive_rate_max_ms", 0.001f, 120000.0f,
                          result.adaptiveRateMaximumMs))
        || (tree.hasProperty("adaptive_rate_compression")
            && !readFloat(tree, "adaptive_rate_compression", 0.01f, 4.0f,
                          result.adaptiveRateCompression))
        || (tree.hasProperty("adaptive_output_scale")
            && !readFloat(tree, "adaptive_output_scale", -8.0f, 8.0f,
                           result.adaptiveOutputScale))
        || (tree.hasProperty("adaptive_lane_offset")
            && !readInteger(tree, "adaptive_lane_offset", -8, 8,
                            adaptiveLaneOffset))
        || (tree.hasProperty("adaptive_amount_smoothing_seconds")
            && !readFloat(tree, "adaptive_amount_smoothing_seconds", 0.0f, 10.0f,
                          result.adaptiveAmountSmoothingSeconds))
        || (tree.hasProperty("adaptive_amount_linear_smoothing")
            && !readBool(tree, "adaptive_amount_linear_smoothing",
                         result.adaptiveAmountLinearSmoothing))
        || (tree.hasProperty("adaptive_control_smoothing_seconds")
            && !readFloat(tree, "adaptive_control_smoothing_seconds", 0.0f, 10.0f,
                          result.adaptiveControlSmoothingSeconds))
        || (tree.hasProperty("adaptive_delay_offset_slew")
            && !readBool(tree, "adaptive_delay_offset_slew",
                         result.adaptiveDelayOffsetSlew))
        || (tree.hasProperty("adaptive_apply_delay_depth")
            && !readBool(tree, "adaptive_apply_delay_depth",
                         result.adaptiveApplyDelayDepth))
        || (tree.hasProperty("adaptive_output_amount_power")
            && !readFloat(tree, "adaptive_output_amount_power", 0.0f, 4.0f,
                          result.adaptiveOutputAmountPower))
        || (tree.hasProperty("organic_drift_rate_a_hz")
            && !readFloat(tree, "organic_drift_rate_a_hz", 0.001f, 20.0f,
                          result.organicDriftRateAHz))
        || (tree.hasProperty("organic_drift_rate_b_hz")
            && !readFloat(tree, "organic_drift_rate_b_hz", 0.001f, 20.0f,
                          result.organicDriftRateBHz))
        || (tree.hasProperty("organic_slow_rate_multiplier")
            && !readFloat(tree, "organic_slow_rate_multiplier", 0.01f, 32.0f,
                          result.organicSlowRateMultiplier))
        || (tree.hasProperty("organic_fast_rate_multiplier")
            && !readFloat(tree, "organic_fast_rate_multiplier", 0.01f, 64.0f,
                          result.organicFastRateMultiplier))
        || (tree.hasProperty("organic_fast_rate_base_hz")
            && !readFloat(tree, "organic_fast_rate_base_hz", 0.0f, 12000.0f,
                          result.organicFastRateBaseHz))
        || (tree.hasProperty("organic_fast_rate_range_hz")
            && !readFloat(tree, "organic_fast_rate_range_hz", 0.0f, 12000.0f,
                          result.organicFastRateRangeHz))
        || (tree.hasProperty("organic_fast_rate_extra_hz")
            && !readFloat(tree, "organic_fast_rate_extra_hz", 0.0f, 12000.0f,
                          result.organicFastRateExtraHz))
        || (tree.hasProperty("organic_maximum_fast_rate_hz")
            && !readFloat(tree, "organic_maximum_fast_rate_hz", 0.1f, 12000.0f,
                          result.organicMaximumFastRateHz))
        || (tree.hasProperty("organic_maximum_blend")
            && !readFloat(tree, "organic_maximum_blend", 0.0f, 1.0f,
                          result.organicMaximumBlend)))
    {
        report.add(path, "Adaptive Motion response properties are malformed");
        return false;
    }
    result.id.value = tree.getProperty("id").toString();
    result.algorithm = *algorithm;
    result.rateMode = *rateMode;
    result.syncDivision = static_cast<int>(syncDivision);
    result.seed = decodedSeed;
    result.laneSeedStride = static_cast<std::uint64_t>(laneSeedStride);
    result.laneSeedXor = static_cast<std::uint64_t>(laneSeedXor);
    result.seedOffset = decodedSeedOffset;
    result.initialisation = *initialisation;
    result.amplitudeCombine = *amplitudeCombine;
    result.adaptiveProfile = *adaptiveProfile;
    result.adaptiveComponent = *adaptiveComponent;
    result.organicRateLaw = *organicRateLaw;
    result.organicBlendLaw = *organicBlendLaw;
    result.adaptiveLaneOffset = static_cast<int>(adaptiveLaneOffset);
    result.retrigger = *retrigger;
    result.lanePolicy = *lanePolicy;
    result.rateReference = *rateReference;
    result.amplitudeReference = *amplitudeReference;
    result.rateControl.value = tree.getProperty("rate_control").toString();
    const auto amplitudeCurve = tree.getChildWithName(amplitudeReferenceCurveType);
    if (amplitudeCurve.isValid()
        && !decodeCurve(amplitudeCurve, result.amplitudeReferenceCurve,
                        path + "/AMPLITUDE_REFERENCE_CURVE", report))
        return false;
    const auto rateControlCurve = tree.getChildWithName(rateControlCurveType);
    if (rateControlCurve.isValid()
        && !decodeCurve(rateControlCurve, result.rateControlCurve,
                        path + "/RATE_CONTROL_CURVE", report))
        return false;
    const auto amplitudeControlCurve = tree.getChildWithName(amplitudeControlCurveType);
    if (amplitudeControlCurve.isValid()
        && !decodeCurve(amplitudeControlCurve, result.amplitudeControlCurve,
                        path + "/AMPLITUDE_CONTROL_CURVE", report))
        return false;
    destination = std::move(result);
    return true;
}

bool decodeMidiSource(const juce::ValueTree& tree, MidiSourceState& destination,
                      const juce::String& path, ValidationReport& report)
{
    if (!tree.isValid() || !tree.hasType(midiSourceType)
        || !tree.hasProperty("id") || !tree.getProperty("id").isString())
    {
        report.add(path, "MIDI source is missing or malformed");
        return false;
    }

    const auto type = parseMidiType(tree.getProperty("type"));
    std::int64_t channel = 0, controller = 0;
    MidiSourceState result;
    if (!type.has_value()
        || !readInteger(tree, "channel", 0, 16, channel)
        || !readInteger(tree, "controller", 0, 127, controller)
        || !readFloat(tree, "smoothing_seconds", 0.0f,
                      maximumMidiSmoothingSeconds, result.smoothingSeconds))
    {
        report.add(path, "MIDI source properties are missing or malformed");
        return false;
    }

    result.id.value = tree.getProperty("id").toString();
    result.type = *type;
    result.channel = static_cast<int>(channel);
    result.controller = static_cast<int>(controller);
    destination = std::move(result);
    return true;
}
}

SourceId SourceId::none() { return { "none" }; }
SourceId SourceId::macro(int oneBasedIndex)
{
    return { "macro:" + juce::String(juce::jlimit(1, macroCount, oneBasedIndex)) };
}
SourceId SourceId::inputEnvelope() { return { "input:env" }; }
SourceId SourceId::sidechainEnvelope() { return { "sidechain:env" }; }
SourceId SourceId::sidechainAnalysis(int oneBasedIndex)
{
    if (oneBasedIndex <= 1) return sidechainEnvelope();
    return { "sidechain:" + juce::String(juce::jlimit(2, 4, oneBasedIndex)) };
}
SourceId SourceId::randomHold() { return { "random:hold:1" }; }
SourceId SourceId::motion(int oneBasedIndex)
{
    if (oneBasedIndex <= 1) return randomHold();
    return { "motion:" + juce::String(juce::jlimit(2, motionSourceCount, oneBasedIndex)) };
}
SourceId SourceId::midi(MidiSourceType type)
{
    switch (type)
    {
        case MidiSourceType::note: return { "midi:note" };
        case MidiSourceType::velocity: return { "midi:velocity" };
        case MidiSourceType::gate: return { "midi:gate" };
        case MidiSourceType::modWheel: return { "midi:mod-wheel" };
        case MidiSourceType::pitchBend: return { "midi:pitch-bend" };
        case MidiSourceType::channelPressure: return { "midi:pressure" };
        case MidiSourceType::controllerA: return { "midi:cc:a" };
        case MidiSourceType::controllerB: return { "midi:cc:b" };
    }
    return { "midi:note" };
}

bool SourceId::isNone() const noexcept { return value == "none"; }
bool SourceId::isMacro() const noexcept { return macroIndex() > 0; }
int SourceId::macroIndex() const noexcept
{
    if (!value.startsWith("macro:")) return 0;
    const auto parsed = value.fromFirstOccurrenceOf(":", false, false).getIntValue();
    return parsed >= 1 && parsed <= macroCount ? parsed : 0;
}
int SourceId::analysisSourceIndex() const noexcept
{
    if (value == "input:env") return 0;
    if (value == "sidechain:env") return 1;
    if (value == "sidechain:2") return 2;
    if (value == "sidechain:3") return 3;
    if (value == "sidechain:4") return 4;
    return -1;
}
int SourceId::motionSourceIndex() const noexcept
{
    if (*this == randomHold()) return 0;
    for (int index = 1; index < motionSourceCount; ++index)
        if (*this == motion(index + 1)) return index;
    return -1;
}
int SourceId::midiSourceIndex() const noexcept
{
    for (int index = 0; index < midiSourceCount; ++index)
        if (*this == midi(static_cast<MidiSourceType>(index))) return index;
    return -1;
}
bool SourceId::isKnown() const noexcept
{
    return isNone() || isMacro() || analysisSourceIndex() >= 0
        || motionSourceIndex() >= 0 || midiSourceIndex() >= 0;
}
bool SourceId::operator==(const SourceId& other) const noexcept { return value == other.value; }

bool MacroState::operator==(const MacroState& other) const noexcept { return name == other.name; }
bool ActivityGateState::operator==(const ActivityGateState& other) const noexcept
{
    return enabled == other.enabled && thresholdDb == other.thresholdDb
        && hysteresisDb == other.hysteresisDb && holdMs == other.holdMs;
}
bool HybridDetectorState::operator==(const HybridDetectorState& other) const noexcept
{
    return rmsWeight == other.rmsWeight && peakWeight == other.peakWeight;
}
bool DetectorState::operator==(const DetectorState& other) const noexcept
{
    return response == other.response && gainDb == other.gainDb && smooth == other.smooth
        && timingMode == other.timingMode && attackMs == other.attackMs
        && releaseMs == other.releaseMs && channelLink == other.channelLink
        && highPassEnabled == other.highPassEnabled && highPassHz == other.highPassHz
        && highPassSlope == other.highPassSlope && lowPassEnabled == other.lowPassEnabled
        && lowPassHz == other.lowPassHz && lowPassSlope == other.lowPassSlope
        && bipolarCenter == other.bipolarCenter && gate == other.gate
        && hybrid == other.hybrid;
}
bool AnalysisSourceState::operator==(const AnalysisSourceState& other) const noexcept
{
    return id == other.id && tap == other.tap && feature == other.feature
        && detector == other.detector;
}
bool RandomHoldState::operator==(const RandomHoldState& other) const noexcept
{
    return id == other.id && rateMode == other.rateMode && rateHz == other.rateHz
        && syncDivision == other.syncDivision && slew == other.slew && seed == other.seed
        && retrigger == other.retrigger;
}
bool MotionSourceState::operator==(const MotionSourceState& other) const noexcept
{
    return id == other.id && algorithm == other.algorithm && rateMode == other.rateMode
        && rateHz == other.rateHz && syncDivision == other.syncDivision
        && slew == other.slew && seed == other.seed && retrigger == other.retrigger
        && laneSeedStride == other.laneSeedStride
        && laneSeedXor == other.laneSeedXor && seedOffset == other.seedOffset
        && initialisation == other.initialisation
        && initialPhase == other.initialPhase
        && lanePhaseOffset == other.lanePhaseOffset
        && lanePolicy == other.lanePolicy && correlation == other.correlation
        && rateReference == other.rateReference
        && amplitudeReference == other.amplitudeReference
        && rateControl == other.rateControl
        && rateControlDepthOctaves == other.rateControlDepthOctaves
        && minimumRateHz == other.minimumRateHz && maximumRateHz == other.maximumRateHz
        && rateCurve == other.rateCurve
        && rateControlCurve == other.rateControlCurve
        && amplitudeReferenceCurve == other.amplitudeReferenceCurve
        && amplitudeControlCurve == other.amplitudeControlCurve
        && amplitudeCombine == other.amplitudeCombine
        && adaptiveProfile == other.adaptiveProfile
        && adaptiveComponent == other.adaptiveComponent
        && adaptiveReferenceMinimumMs == other.adaptiveReferenceMinimumMs
        && adaptiveReferenceMaximumMs == other.adaptiveReferenceMaximumMs
        && adaptiveRateMinimumMs == other.adaptiveRateMinimumMs
        && adaptiveRateMaximumMs == other.adaptiveRateMaximumMs
        && adaptiveRateCompression == other.adaptiveRateCompression
        && adaptiveOutputScale == other.adaptiveOutputScale
        && adaptiveLaneOffset == other.adaptiveLaneOffset
        && adaptiveAmountSmoothingSeconds == other.adaptiveAmountSmoothingSeconds
        && adaptiveAmountLinearSmoothing == other.adaptiveAmountLinearSmoothing
        && adaptiveControlSmoothingSeconds == other.adaptiveControlSmoothingSeconds
        && adaptiveDelayOffsetSlew == other.adaptiveDelayOffsetSlew
        && adaptiveApplyDelayDepth == other.adaptiveApplyDelayDepth
        && adaptiveOutputAmountPower == other.adaptiveOutputAmountPower
        && organicRateLaw == other.organicRateLaw
        && organicBlendLaw == other.organicBlendLaw
        && organicDriftRateAHz == other.organicDriftRateAHz
        && organicDriftRateBHz == other.organicDriftRateBHz
        && organicSlowRateMultiplier == other.organicSlowRateMultiplier
        && organicFastRateMultiplier == other.organicFastRateMultiplier
        && organicFastRateBaseHz == other.organicFastRateBaseHz
        && organicFastRateRangeHz == other.organicFastRateRangeHz
        && organicFastRateExtraHz == other.organicFastRateExtraHz
        && organicMaximumFastRateHz == other.organicMaximumFastRateHz
        && organicMaximumBlend == other.organicMaximumBlend;
}
bool MidiSourceState::operator==(const MidiSourceState& other) const noexcept
{
    return id == other.id && type == other.type && channel == other.channel
        && controller == other.controller
        && smoothingSeconds == other.smoothingSeconds;
}

double syncDivisionQuarterNotes(int division) noexcept
{
    constexpr std::array<double, syncDivisionCount> quarterNotes {
        0.0625, 0.125, 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0
    };
    return quarterNotes[static_cast<std::size_t>(
        juce::jlimit(0, syncDivisionCount - 1, division))];
}

juce::String syncDivisionLabel(int division)
{
    constexpr std::array<const char*, syncDivisionCount> labels {
        "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "1 BAR", "2 BARS", "4 BARS"
    };
    return labels[static_cast<std::size_t>(
        juce::jlimit(0, syncDivisionCount - 1, division))];
}
bool Route::operator==(const Route& other) const noexcept
{
    return id == other.id && order == other.order && enabled == other.enabled
        && source == other.source && polarity == other.polarity && amount == other.amount
        && destinationId == other.destinationId && auxSource == other.auxSource
        && auxPolarity == other.auxPolarity && curve == other.curve
        && auxCurve == other.auxCurve;
}
bool State::operator==(const State& other) const noexcept
{
    return macros == other.macros && analysisSources == other.analysisSources
        && randomHold == other.randomHold && motionSources == other.motionSources
        && midiSources == other.midiSources
        && routes == other.routes
        && nextRouteId == other.nextRouteId;
}

float linkedAttackMsForSmooth(float smooth) noexcept
{
    const auto shaped = smooth * smooth;
    return 0.5f + shaped * 49.5f;
}

float linkedReleaseMsForSmooth(float smooth) noexcept
{
    const auto shaped = smooth * smooth;
    return 20.0f + shaped * 980.0f;
}

void setLinkedSmooth(DetectorState& detector, float smooth) noexcept
{
    detector.smooth = smooth;
    detector.timingMode = EnvelopeTimingMode::linkedSmooth;
    detector.attackMs = linkedAttackMsForSmooth(smooth);
    detector.releaseMs = linkedReleaseMsForSmooth(smooth);
}

void ValidationReport::add(juce::String path, juce::String message)
{
    issues.push_back({ std::move(path), std::move(message) });
}

Curve makeLinearCurve()
{
    return { { { 0.0f, 0.0f, 0.0f }, { 1.0f, 1.0f, 0.0f } } };
}

State makeDefaultState()
{
    State state;
    for (int index = 0; index < macroCount; ++index)
        state.macros[static_cast<size_t>(index)].name = "MACRO " + juce::String(index + 1);
    state.analysisSources[0] = { SourceId::inputEnvelope(), AudioTap::mainInput,
                                 AnalysisFeature::peakEnvelope, {} };
    state.analysisSources[1] = { SourceId::sidechainEnvelope(), AudioTap::externalSidechain,
                                 AnalysisFeature::peakEnvelope, {} };
    state.analysisSources[2] = { SourceId::sidechainAnalysis(2), AudioTap::externalSidechain,
                                 AnalysisFeature::rmsEnvelope, {} };
    state.analysisSources[3] = { SourceId::sidechainAnalysis(3), AudioTap::externalSidechain,
                                  AnalysisFeature::spectralBandEnergy, {} };
    state.analysisSources[4] = { SourceId::sidechainAnalysis(4), AudioTap::externalSidechain,
                                  AnalysisFeature::rmsEnvelope, {} };
    state.analysisSources[4].detector.response = DetectorResponse::carrierTracking;
    for (int index = 0; index < additionalMotionSourceCount; ++index)
    {
        auto& source = state.motionSources[static_cast<std::size_t>(index)];
        source.id = SourceId::motion(index + 2);
        source.seed += static_cast<std::uint64_t>(index) * 0x10001ull;
        source.rateCurve = makeLinearCurve();
        source.rateControlCurve = makeLinearCurve();
    }
    constexpr std::array<int, midiSourceCount> controllers { 0, 0, 0, 1, 0, 0, 11, 74 };
    constexpr std::array<float, midiSourceCount> smoothing {
        0.0f, 0.005f, 0.0f, 0.01f, 0.005f, 0.01f, 0.01f, 0.01f
    };
    for (int index = 0; index < midiSourceCount; ++index)
    {
        const auto type = static_cast<MidiSourceType>(index);
        state.midiSources[static_cast<std::size_t>(index)] = {
            SourceId::midi(type), type, 0,
            controllers[static_cast<std::size_t>(index)],
            smoothing[static_cast<std::size_t>(index)]
        };
    }
    return state;
}

ValidationReport validateAndNormalise(State& state)
{
    ValidationReport report;
    for (int index = 0; index < macroCount; ++index)
        if (!validMacroName(state.macros[static_cast<size_t>(index)].name))
            report.add("MODULATION/MACROS/MACRO[" + juce::String(index) + "]/name",
                       "Macro name must contain 1..32 printable characters");

    const std::array<SourceId, analysisSourceCount> expectedIds {
        SourceId::inputEnvelope(), SourceId::sidechainEnvelope(),
        SourceId::sidechainAnalysis(2), SourceId::sidechainAnalysis(3),
        SourceId::sidechainAnalysis(4)
    };
    for (int index = 0; index < analysisSourceCount; ++index)
    {
        auto& source = state.analysisSources[static_cast<size_t>(index)];
        const auto path = "MODULATION/SOURCES/ANALYSIS_SOURCE[" + juce::String(index) + "]";
        normaliseDetectorTiming(source.detector);
        if (index == 4)
        {
            source.feature = AnalysisFeature::rmsEnvelope;
            source.detector.response = DetectorResponse::carrierTracking;
        }
        else
            source.detector.response = DetectorResponse::control;
        if (source.id != expectedIds[static_cast<size_t>(index)])
            report.add(path + "/id", "Analysis source id does not match its fixed slot");
        if ((index == 0 && source.tap != AudioTap::mainInput)
            || (index > 0 && source.tap != AudioTap::externalSidechain))
            report.add(path + "/tap", "Analysis source tap does not match its fixed slot");
        if (source.feature != AnalysisFeature::peakEnvelope
            && source.feature != AnalysisFeature::rmsEnvelope
            && source.feature != AnalysisFeature::hybridEnvelope
            && source.feature != AnalysisFeature::spectralBandEnergy
            && source.feature != AnalysisFeature::motionRmsEnvelope)
            report.add(path + "/feature", "Analysis source feature is invalid");
        validateDetector(source.detector, path, report);
    }

    const auto randomPath = juce::String("MODULATION/SOURCES/RANDOM_HOLD");
    if (state.randomHold.id != SourceId::randomHold())
        report.add(randomPath + "/id", "Random Hold id does not match its fixed identity");
    if (state.randomHold.rateMode != RateMode::freeHz
        && state.randomHold.rateMode != RateMode::tempoSync)
        report.add(randomPath + "/rate_mode", "Random Hold rate mode is invalid");
    if (!finiteInRange(state.randomHold.rateHz, minimumRandomRateHz, maximumRandomRateHz))
        report.add(randomPath + "/rate_hz", "Random Hold rate is outside 0.01..40 Hz");
    if (state.randomHold.syncDivision < 0
        || state.randomHold.syncDivision > maximumSyncDivision)
        report.add(randomPath + "/sync_division", "Random Hold sync division is outside 0..8");
    if (!finiteInRange(state.randomHold.slew, 0.0f, 1.0f))
        report.add(randomPath + "/slew", "Random Hold slew is outside 0..1");
    if (state.randomHold.seed == 0
        || state.randomHold.seed > static_cast<std::uint64_t>(maximumExactInteger))
        report.add(randomPath + "/seed", "Random Hold seed is outside the exact persistence range");
    if (state.randomHold.retrigger != RetriggerMode::transport
        && state.randomHold.retrigger != RetriggerMode::freeRun)
        report.add(randomPath + "/retrigger", "Random Hold retrigger mode is invalid");

    for (int index = 0; index < additionalMotionSourceCount; ++index)
    {
        const auto& source = state.motionSources[static_cast<std::size_t>(index)];
        const auto path = "MODULATION/SOURCES/MOTION_SOURCE[" + juce::String(index + 2) + "]";
        if (source.id != SourceId::motion(index + 2))
            report.add(path + "/id", "Motion source identity does not match its fixed slot");
        if (source.algorithm != MotionAlgorithm::smoothRandom
            && source.algorithm != MotionAlgorithm::drift
            && source.algorithm != MotionAlgorithm::harmonic
            && source.algorithm != MotionAlgorithm::staticRandom
            && source.algorithm != MotionAlgorithm::organicRandom
            && source.algorithm != MotionAlgorithm::adaptiveChaos
            && source.algorithm != MotionAlgorithm::adaptiveTonal
            && source.algorithm != MotionAlgorithm::correlatedVariation
            && source.algorithm != MotionAlgorithm::componentInstability)
            report.add(path + "/algorithm", "Motion algorithm is invalid");
        if (source.rateMode != RateMode::freeHz && source.rateMode != RateMode::tempoSync)
            report.add(path + "/rate_mode", "Motion rate mode is invalid");
        if (!finiteInRange(source.rateHz, minimumRandomRateHz, maximumMotionRateHz)
            || !finiteInRange(source.minimumRateHz, minimumRandomRateHz, maximumMotionRateHz)
            || !finiteInRange(source.maximumRateHz, minimumRandomRateHz, maximumMotionRateHz)
            || source.minimumRateHz > source.maximumRateHz)
            report.add(path + "/rate", "Motion rates must be ordered inside 0.01..12000 Hz");
        if (source.syncDivision < 0 || source.syncDivision > maximumSyncDivision)
            report.add(path + "/sync_division", "Motion sync division is outside 0..8");
        if (!finiteInRange(source.slew, 0.0f, 1.0f)
            || !finiteInRange(source.correlation, 0.0f, 1.0f)
            || !finiteInRange(source.rateControlDepthOctaves, 0.0f, 8.0f))
            report.add(path, "Motion slew/correlation/rate-control depth is out of range");
        if (source.seed == 0)
            report.add(path + "/seed", "Motion seed must be non-zero");
        if (source.laneSeedStride > static_cast<std::uint64_t>(maximumExactInteger)
            || source.laneSeedXor > static_cast<std::uint64_t>(maximumExactInteger)
            || (source.algorithm != MotionAlgorithm::correlatedVariation
                && source.seedOffset > static_cast<std::uint64_t>(maximumExactInteger)))
            report.add(path + "/seed_transform",
                       "Motion lane seed transform exceeds the persistence range");
        if (!finiteInRange(source.initialPhase, -16.0f, 16.0f)
            || !finiteInRange(source.lanePhaseOffset, -16.0f, 16.0f))
            report.add(path + "/phase", "Motion initial phases are outside -16..16 cycles");
        if (!finiteInRange(source.adaptiveReferenceMinimumMs, 0.001f, 120000.0f)
            || !finiteInRange(source.adaptiveReferenceMaximumMs, 0.001f, 120000.0f)
            || source.adaptiveReferenceMinimumMs > source.adaptiveReferenceMaximumMs
            || !finiteInRange(source.adaptiveRateMinimumMs, 0.001f, 120000.0f)
            || !finiteInRange(source.adaptiveRateMaximumMs, 0.001f, 120000.0f)
            || source.adaptiveRateMinimumMs > source.adaptiveRateMaximumMs
            || !finiteInRange(source.adaptiveRateCompression, 0.01f, 4.0f)
            || !finiteInRange(source.adaptiveOutputScale, -8.0f, 8.0f)
            || !finiteInRange(source.adaptiveAmountSmoothingSeconds, 0.0f, 10.0f)
            || !finiteInRange(source.adaptiveControlSmoothingSeconds, 0.0f, 10.0f)
            || !finiteInRange(source.adaptiveOutputAmountPower, 0.0f, 4.0f)
            || source.adaptiveLaneOffset < -8 || source.adaptiveLaneOffset > 8)
            report.add(path + "/adaptive_response",
                       "Adaptive Motion response bounds are invalid");
        if ((source.adaptiveProfile == AdaptiveResponseProfile::none)
            != (source.adaptiveComponent == AdaptiveResponseComponent::none))
            report.add(path + "/adaptive_response",
                       "Adaptive profile and component must both be NONE or both active");
        if (!finiteInRange(source.organicDriftRateAHz, 0.001f, 20.0f)
            || !finiteInRange(source.organicDriftRateBHz, 0.001f, 20.0f)
            || !finiteInRange(source.organicSlowRateMultiplier, 0.01f, 32.0f)
            || !finiteInRange(source.organicFastRateMultiplier, 0.01f, 64.0f)
            || !finiteInRange(source.organicFastRateBaseHz, 0.0f, 12000.0f)
            || !finiteInRange(source.organicFastRateRangeHz, 0.0f, 12000.0f)
            || !finiteInRange(source.organicFastRateExtraHz, 0.0f, 12000.0f)
            || !finiteInRange(source.organicMaximumFastRateHz, 0.1f, 12000.0f)
            || !finiteInRange(source.organicMaximumBlend, 0.0f, 1.0f))
            report.add(path + "/organic_random", "Organic Random bounds are invalid");
        if ((source.algorithm == MotionAlgorithm::organicRandom)
            != (source.organicRateLaw != OrganicRateLaw::none))
            report.add(path + "/organic_random",
                       "Organic Random algorithm and rate law must be enabled together");
        if (source.rateControl != SourceId::none()
            && !source.rateControl.isMacro() && source.rateControl.midiSourceIndex() < 0)
            report.add(path + "/rate_control", "Rate control must be NONE, Macro or MIDI");
        validateCurve(source.rateCurve, path + "/RATE_CURVE", report);
        validateCurve(source.rateControlCurve, path + "/RATE_CONTROL_CURVE", report);
        validateCurve(source.amplitudeReferenceCurve,
                      path + "/AMPLITUDE_REFERENCE_CURVE", report);
        validateCurve(source.amplitudeControlCurve,
                      path + "/AMPLITUDE_CONTROL_CURVE", report);
    }

    for (int index = 0; index < midiSourceCount; ++index)
    {
        const auto expectedType = static_cast<MidiSourceType>(index);
        const auto& source = state.midiSources[static_cast<std::size_t>(index)];
        const auto path = "MODULATION/SOURCES/MIDI_SOURCE[" + juce::String(index) + "]";
        if (source.id != SourceId::midi(expectedType) || source.type != expectedType)
            report.add(path + "/id", "MIDI source identity does not match its fixed slot");
        if (source.channel < 0 || source.channel > 16)
            report.add(path + "/channel", "MIDI channel must be Omni or 1..16");
        if (source.controller < 0 || source.controller > 127)
            report.add(path + "/controller", "MIDI controller must be 0..127");
        if (!finiteInRange(source.smoothingSeconds, 0.0f,
                           maximumMidiSmoothingSeconds))
            report.add(path + "/smoothing_seconds", "MIDI smoothing is outside 0..2 seconds");
    }

    if (state.routes.size() > maxRouteCount)
        report.add("MODULATION/ROUTES", "Route count exceeds "
                   + juce::String(maxRouteCount));

    std::set<std::uint32_t> routeIds;
    for (size_t index = 0; index < state.routes.size(); ++index)
    {
        const auto& route = state.routes[index];
        const auto path = "MODULATION/ROUTES/ROUTE[" + juce::String(static_cast<int>(index)) + "]";
        if (route.id == 0 || !routeIds.insert(route.id).second)
            report.add(path + "/id", "Route id must be non-zero and unique");
        if (route.source.isNone() || !validIdentifierText(route.source.value))
            report.add(path + "/source_id", "Main source id is missing or malformed");
        if (!validIdentifierText(route.destinationId))
            report.add(path + "/destination_id", "Destination id is missing or malformed");
        const SourceId destinationAsSource { route.destinationId };
        const auto macroDestination = destinationAsSource.macroIndex();
        if (route.destinationId.startsWith("macro:") && macroDestination == 0)
            report.add(path + "/destination_id", "Macro destination id is malformed");
        if (macroDestination > 0
            && (route.source.isMacro() || route.auxSource.isMacro()))
            report.add(path + "/destination_id",
                       "Macro destinations cannot depend on Macro sources");
        if (macroDestination > 0)
            for (int motion = 0; motion < additionalMotionSourceCount; ++motion)
            {
                const auto motionId = SourceId::motion(motion + 2);
                const auto& motionState = state.motionSources[static_cast<std::size_t>(motion)];
                if (motionState.rateControl == destinationAsSource
                    && (route.source == motionId || route.auxSource == motionId))
                    report.add(path + "/destination_id",
                               "Motion source cannot feed the Macro controlling its own rate");
            }
        if (route.destinationId == route.source.value
            || (!route.auxSource.isNone() && route.destinationId == route.auxSource.value))
            report.add(path + "/destination_id", "Route would create a modulation cycle");
        if (!route.auxSource.isNone() && !validIdentifierText(route.auxSource.value))
            report.add(path + "/aux_source_id", "Aux source id is malformed");
        if (!finiteInRange(route.amount, -1.0f, 1.0f))
            report.add(path + "/amount", "Amount must be finite and inside -1..1");
        validateCurve(route.curve, path + "/CURVE", report);
        validateCurve(route.auxCurve, path + "/AUX_CURVE", report);
    }

    normaliseOrder(state);
    normaliseNextRouteId(state, report);
    return report;
}

std::optional<juce::ValueTree> encodeState(const State& source, ValidationReport* outputReport)
{
    auto state = source;
    auto report = validateAndNormalise(state);
    if (outputReport != nullptr) *outputReport = report;
    if (!report.ok()) return std::nullopt;

    juce::ValueTree root(modulationType);
    root.setProperty("schema", schemaVersion, nullptr);
    root.setProperty("next_route_id", static_cast<juce::int64>(state.nextRouteId), nullptr);

    juce::ValueTree macros(macrosType);
    for (int index = 0; index < macroCount; ++index)
    {
        juce::ValueTree child(macroType);
        child.setProperty("index", index + 1, nullptr);
        child.setProperty("name", state.macros[static_cast<size_t>(index)].name, nullptr);
        macros.addChild(child, -1, nullptr);
    }
    root.addChild(macros, -1, nullptr);

    juce::ValueTree sources(sourcesType);
    for (const auto& analysisSource : state.analysisSources)
        sources.addChild(encodeAnalysisSource(analysisSource), -1, nullptr);
    sources.addChild(encodeRandomHold(state.randomHold), -1, nullptr);
    for (const auto& motionSource : state.motionSources)
        sources.addChild(encodeMotionSource(motionSource), -1, nullptr);
    for (const auto& midiSource : state.midiSources)
        sources.addChild(encodeMidiSource(midiSource), -1, nullptr);
    root.addChild(sources, -1, nullptr);

    juce::ValueTree routes(routesType);
    for (const auto& route : state.routes)
    {
        juce::ValueTree child(routeType);
        child.setProperty("id", static_cast<juce::int64>(route.id), nullptr);
        child.setProperty("order", route.order, nullptr);
        child.setProperty("enabled", route.enabled, nullptr);
        child.setProperty("source_id", route.source.value, nullptr);
        child.setProperty("polarity", polarityText(route.polarity), nullptr);
        child.setProperty("amount", route.amount, nullptr);
        child.setProperty("destination_id", route.destinationId, nullptr);
        child.setProperty("aux_source_id", route.auxSource.value, nullptr);
        child.setProperty("aux_polarity", polarityText(route.auxPolarity), nullptr);
        child.addChild(encodeCurve(route.curve, curveType), -1, nullptr);
        child.addChild(encodeCurve(route.auxCurve, auxCurveType), -1, nullptr);
        routes.addChild(child, -1, nullptr);
    }
    root.addChild(routes, -1, nullptr);
    return root;
}

DecodeResult decodeState(const juce::ValueTree& root)
{
    DecodeResult result;
    if (!root.isValid() || !root.hasType(modulationType))
    {
        result.report.add("MODULATION", "Modulation tree is missing or has the wrong type");
        return result;
    }

    std::int64_t schema = 0, nextId = 0;
    const auto schemaOk = readInteger(root, "schema", legacySchemaVersion,
                                      schemaVersion, schema);
    if (!schemaOk)
        result.report.add("MODULATION/schema", "Unsupported or malformed schema");
    if (!readInteger(root, "next_route_id", 1,
                     std::numeric_limits<std::uint32_t>::max(), nextId))
        result.report.add("MODULATION/next_route_id", "Next route id is missing or malformed");

    State candidate = makeDefaultState();
    candidate.nextRouteId = nextId > 0 ? static_cast<std::uint32_t>(nextId) : 1u;

    const auto macros = root.getChildWithName(macrosType);
    if (!macros.isValid() || macros.getNumChildren() != macroCount)
        result.report.add("MODULATION/MACROS", "Exactly eight Macro entries are required");
    else
    {
        std::array<bool, macroCount> seen {};
        for (int childIndex = 0; childIndex < macros.getNumChildren(); ++childIndex)
        {
            const auto child = macros.getChild(childIndex);
            std::int64_t index = 0;
            if (!child.hasType(macroType) || !readInteger(child, "index", 1, macroCount, index)
                || !child.hasProperty("name") || !child.getProperty("name").isString())
            {
                result.report.add("MODULATION/MACROS", "Macro entry is malformed");
                continue;
            }
            const auto arrayIndex = static_cast<size_t>(index - 1);
            if (seen[arrayIndex])
            {
                result.report.add("MODULATION/MACROS", "Macro index is duplicated");
                continue;
            }
            seen[arrayIndex] = true;
            candidate.macros[arrayIndex].name = child.getProperty("name").toString();
        }
    }

    if (schemaOk && schema == legacySchemaVersion)
    {
        result.migratedFromPreviousSchema = true;
        const auto detectors = root.getChildWithName(detectorsType);
        if (!detectors.isValid() || detectors.getNumChildren() != 2)
            result.report.add("MODULATION/DETECTORS",
                              "Schema 1 requires exactly INPUT and SIDECHAIN detectors");
        else
        {
            decodeDetector(findDetector(detectors, "input:env"), candidate.inputDetector(),
                           "MODULATION/DETECTORS/input:env", result.report,
                           legacySchemaVersion);
            decodeDetector(findDetector(detectors, "sidechain:env"), candidate.sidechainDetector(),
                           "MODULATION/DETECTORS/sidechain:env", result.report,
                           legacySchemaVersion);
        }
    }
    else if (schemaOk && schema >= sourceBankSchemaVersion && schema <= schemaVersion)
    {
        if (schema < schemaVersion) result.migratedFromPreviousSchema = true;
        const auto sources = root.getChildWithName(sourcesType);
        const auto hasMidiSources = schema >= midiSchemaVersion;
        const auto storedAnalysisSourceCount = schema >= 6 ? analysisSourceCount : 4;
        const auto storedMotionSourceCount = schema >= 8 ? additionalMotionSourceCount
            : schema >= 7 ? legacyMotionSourceCount : 0;
        const auto expectedChildren = storedAnalysisSourceCount + 1 + storedMotionSourceCount
            + (hasMidiSources ? midiSourceCount : 0);
        if (!sources.isValid() || sources.getNumChildren() != expectedChildren)
            result.report.add("MODULATION/SOURCES", hasMidiSources
                ? "Source bank has an invalid analysis/Random Hold/MIDI source count"
                : "Source bank has an invalid analysis/Random Hold source count");
        else
        {
            const std::array<SourceId, analysisSourceCount> ids {
                SourceId::inputEnvelope(), SourceId::sidechainEnvelope(),
                SourceId::sidechainAnalysis(2), SourceId::sidechainAnalysis(3),
                SourceId::sidechainAnalysis(4)
            };
            for (int index = 0; index < storedAnalysisSourceCount; ++index)
            {
                const auto& id = ids[static_cast<size_t>(index)];
                decodeAnalysisSource(findAnalysisSource(sources, id.value),
                                     candidate.analysisSources[static_cast<size_t>(index)],
                                     "MODULATION/SOURCES/" + id.value, result.report,
                                     static_cast<int>(schema));
            }
            decodeRandomHold(sources.getChildWithName(randomHoldType), candidate.randomHold,
                             "MODULATION/SOURCES/random:hold:1", result.report);
            if (schema >= 7)
                for (int index = 0; index < storedMotionSourceCount; ++index)
                {
                    const auto id = SourceId::motion(index + 2);
                    decodeMotionSource(findMotionSource(sources, id.value),
                                       candidate.motionSources[static_cast<std::size_t>(index)],
                                       "MODULATION/SOURCES/" + id.value, result.report);
                }
            if (hasMidiSources)
                for (int index = 0; index < midiSourceCount; ++index)
                {
                    const auto type = static_cast<MidiSourceType>(index);
                    const auto id = SourceId::midi(type);
                    decodeMidiSource(findMidiSource(sources, id.value),
                                     candidate.midiSources[static_cast<std::size_t>(index)],
                                     "MODULATION/SOURCES/" + id.value, result.report);
                }
        }
    }

    const auto routes = root.getChildWithName(routesType);
    if (!routes.isValid() || routes.getNumChildren() > maxRouteCount)
        result.report.add("MODULATION/ROUTES", "Routes tree is missing or exceeds 64 entries");
    else
    {
        for (int childIndex = 0; childIndex < routes.getNumChildren(); ++childIndex)
        {
            const auto child = routes.getChild(childIndex);
            const auto path = "MODULATION/ROUTES/ROUTE[" + juce::String(childIndex) + "]";
            if (!child.hasType(routeType))
            {
                result.report.add(path, "Unexpected route child type");
                continue;
            }

            Route route;
            std::int64_t id = 0, order = 0;
            bool enabled = false;
            float amount = 0.0f;
            const auto polarity = parsePolarity(child.getProperty("polarity"));
            const auto auxPolarity = parsePolarity(child.getProperty("aux_polarity"));
            if (!readInteger(child, "id", 1, std::numeric_limits<std::uint32_t>::max(), id)
                || !readInteger(child, "order", 0, maxRouteCount - 1, order)
                || !readBool(child, "enabled", enabled)
                || !readFloat(child, "amount", -1.0f, 1.0f, amount)
                || !child.hasProperty("source_id") || !child.getProperty("source_id").isString()
                || !child.hasProperty("destination_id")
                || !child.getProperty("destination_id").isString()
                || !child.hasProperty("aux_source_id")
                || !child.getProperty("aux_source_id").isString()
                || !polarity.has_value() || !auxPolarity.has_value())
            {
                result.report.add(path, "Route properties are missing or malformed");
                continue;
            }
            route.id = static_cast<std::uint32_t>(id);
            route.order = static_cast<int>(order);
            route.enabled = enabled;
            route.source.value = child.getProperty("source_id").toString();
            route.polarity = *polarity;
            route.amount = amount;
            route.destinationId = child.getProperty("destination_id").toString();
            route.auxSource.value = child.getProperty("aux_source_id").toString();
            route.auxPolarity = *auxPolarity;

            const auto issueCount = result.report.issues.size();
            decodeCurve(child.getChildWithName(curveType), route.curve,
                        path + "/CURVE", result.report);
            decodeCurve(child.getChildWithName(auxCurveType), route.auxCurve,
                        path + "/AUX_CURVE", result.report);
            if (result.report.issues.size() == issueCount)
                candidate.routes.push_back(std::move(route));
        }
    }

    auto validation = validateAndNormalise(candidate);
    result.report.issues.insert(result.report.issues.end(), validation.issues.begin(),
                                validation.issues.end());
    if (!result.report.ok()) return result;
    result.ok = true;
    result.state = std::move(candidate);
    return result;
}

DecodeResult readStateFromParent(const juce::ValueTree& parent)
{
    if (!parent.isValid())
    {
        DecodeResult result;
        result.report.add("PARENT", "Parent state is invalid");
        return result;
    }
    const auto child = parent.getChildWithName(modulationType);
    if (child.isValid()) return decodeState(child);
    DecodeResult result;
    result.ok = true;
    result.migratedFromMissingState = true;
    result.state = makeDefaultState();
    return result;
}

bool replaceStateInParent(juce::ValueTree& parent, const State& state,
                          ValidationReport* report)
{
    if (!parent.isValid())
    {
        if (report != nullptr) report->add("PARENT", "Parent state is invalid");
        return false;
    }
    auto encoded = encodeState(state, report);
    if (!encoded.has_value()) return false;
    const auto old = parent.getChildWithName(modulationType);
    const auto index = old.isValid() ? parent.indexOf(old) : parent.getNumChildren();
    if (old.isValid()) parent.removeChild(old, nullptr);
    parent.addChild(*encoded, index, nullptr);
    return true;
}

std::uint32_t allocateRouteId(State& state) noexcept
{
    if (state.routes.size() >= maxRouteCount || state.nextRouteId == 0) return 0;
    const auto candidate = state.nextRouteId;
    if (candidate == std::numeric_limits<std::uint32_t>::max()) return 0;
    for (const auto& route : state.routes)
        if (route.id == candidate) return 0;
    state.nextRouteId = candidate + 1u;
    return candidate;
}

bool appendRoute(State& state, Route route, ValidationReport* outputReport)
{
    if (state.routes.size() >= maxRouteCount)
    {
        if (outputReport != nullptr) outputReport->add("MODULATION/ROUTES", "Route count exceeds 64");
        return false;
    }
    auto candidate = state;
    if (route.id == 0) route.id = allocateRouteId(candidate);
    route.order = static_cast<int>(candidate.routes.size());
    if (route.curve.points.empty()) route.curve = makeLinearCurve();
    if (route.auxCurve.points.empty()) route.auxCurve = makeLinearCurve();
    candidate.routes.push_back(std::move(route));
    auto report = validateAndNormalise(candidate);
    if (outputReport != nullptr) *outputReport = report;
    if (!report.ok()) return false;
    state = std::move(candidate);
    return true;
}

bool removeRoute(State& state, std::uint32_t routeId) noexcept
{
    const auto found = std::find_if(state.routes.begin(), state.routes.end(),
                                    [routeId](const Route& route) { return route.id == routeId; });
    if (found == state.routes.end()) return false;
    state.routes.erase(found);
    normaliseOrder(state);
    return true;
}

bool moveRoute(State& state, std::uint32_t routeId, int newOrder) noexcept
{
    if (state.routes.empty()) return false;
    const auto found = std::find_if(state.routes.begin(), state.routes.end(),
                                    [routeId](const Route& route) { return route.id == routeId; });
    if (found == state.routes.end()) return false;
    const auto route = *found;
    state.routes.erase(found);
    const auto destination = juce::jlimit(0, static_cast<int>(state.routes.size()), newOrder);
    state.routes.insert(state.routes.begin() + destination, route);
    for (size_t index = 0; index < state.routes.size(); ++index)
        state.routes[index].order = static_cast<int>(index);
    return true;
}

const juce::Identifier& modulationTreeType() { return modulationType; }
}
