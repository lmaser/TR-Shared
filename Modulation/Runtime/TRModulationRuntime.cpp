#include "TRModulationRuntime.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

namespace TR::Modulation::Runtime
{
bool compileCurve(const Curve&, CurveLut&, ValidationReport*, bool);

namespace
{
constexpr float pi = 3.14159265358979323846f;

struct LinkedDetectorFrame
{
    float maximum = 0.0f;
    float meanEnergy = 0.0f;
    float mid = 0.0f;
    float side = 0.0f;
};

float clamp01(float value) noexcept
{
    return std::max(0.0f, std::min(1.0f, value));
}

float boundedBezier(float t, float curvature) noexcept
{
    t = clamp01(t);
    curvature = std::max(-1.0f, std::min(1.0f, curvature));

    float control1 = 1.0f / 3.0f;
    float control2 = 2.0f / 3.0f;
    if (curvature >= 0.0f)
    {
        control1 += curvature * (2.0f / 3.0f);
        control2 += curvature * (1.0f / 3.0f);
    }
    else
    {
        const auto magnitude = -curvature;
        control1 *= 1.0f - magnitude;
        control2 *= 1.0f - magnitude;
    }

    const auto inverse = 1.0f - t;
    return 3.0f * inverse * inverse * t * control1
         + 3.0f * inverse * t * t * control2
         + t * t * t;
}

LinkedDetectorFrame makeLinkedFrame(const std::array<float, maxDetectorChannels>& samples,
                                    int channelCount,
                                    bool calculateMeanEnergy = true) noexcept
{
    LinkedDetectorFrame result;
    if (channelCount <= 0) return result;

    auto maximumMagnitude = 0.0f;
    auto sumSquares = 0.0f;
    for (int channel = 0; channel < channelCount; ++channel)
    {
        const auto sample = samples[static_cast<std::size_t>(channel)];
        const auto magnitude = std::abs(sample);
        if (magnitude > maximumMagnitude)
        {
            maximumMagnitude = magnitude;
            result.maximum = sample;
        }
        if (calculateMeanEnergy) sumSquares += sample * sample;
    }
    if (calculateMeanEnergy)
        result.meanEnergy = std::sqrt(sumSquares / static_cast<float>(channelCount));
    result.mid = channelCount > 1 ? 0.5f * (samples[0] + samples[1]) : samples[0];
    result.side = channelCount > 1 ? 0.5f * (samples[0] - samples[1]) : 0.0f;
    return result;
}

float linkedSampleFor(ChannelLink link, const LinkedDetectorFrame& frame) noexcept
{
    switch (link)
    {
        case ChannelLink::meanEnergy: return frame.meanEnergy;
        case ChannelLink::mid: return frame.mid;
        case ChannelLink::side: return frame.side;
        case ChannelLink::featureDefault:
        case ChannelLink::maximum: return frame.maximum;
    }
    return frame.maximum;
}

CompiledSource compileSource(const SourceId& source) noexcept
{
    if (source.isNone()) return { SourceKind::none, 0 };
    if (source.isMacro())
        return { SourceKind::macro,
                 static_cast<std::uint8_t>(std::max(0, source.macroIndex() - 1)) };
    const auto analysisIndex = source.analysisSourceIndex();
    if (analysisIndex >= 0)
        return { SourceKind::analysis, static_cast<std::uint8_t>(analysisIndex) };
    if (source == SourceId::randomHold())
        return { SourceKind::randomHold, 0 };
    const auto motionIndex = source.motionSourceIndex();
    if (motionIndex > 0)
        return { SourceKind::motion, static_cast<std::uint8_t>(motionIndex - 1) };
    const auto midiIndex = source.midiSourceIndex();
    if (midiIndex >= 0)
        return { SourceKind::midi, static_cast<std::uint8_t>(midiIndex) };
    return { SourceKind::unavailable, 0 };
}

void applyCarrierTrackingResponse(CompiledDetector&) noexcept;

CompiledDetector compileDetector(const DetectorState& source) noexcept
{
    CompiledDetector result;
    result.response = source.response;
    result.gainDb = source.gainDb;
    result.smooth = source.smooth;
    result.timingMode = source.timingMode;
    result.attackMs = source.attackMs;
    result.releaseMs = source.releaseMs;
    result.channelLink = source.channelLink;
    result.highPassEnabled = source.highPassEnabled;
    result.highPassHz = source.highPassHz;
    result.highPassSlope = source.highPassSlope;
    result.lowPassEnabled = source.lowPassEnabled;
    result.lowPassHz = source.lowPassHz;
    result.lowPassSlope = source.lowPassSlope;
    result.bipolarCenter = source.bipolarCenter;
    result.gate = source.gate;
    result.hybrid = source.hybrid;
    if (result.response == DetectorResponse::carrierTracking)
        applyCarrierTrackingResponse(result);
    return result;
}

CompiledAnalysisSource compileAnalysisSource(const AnalysisSourceState& source) noexcept
{
    CompiledAnalysisSource result;
    result.tap = source.tap;
    result.feature = source.feature == AnalysisFeature::motionRmsEnvelope
        ? AnalysisFeature::rmsEnvelope : source.feature;
    result.detector = compileDetector(source.detector);
    if (source.feature == AnalysisFeature::motionRmsEnvelope)
    {
        auto& detector = result.detector;
        auto smooth = clamp01(detector.smooth);
        if (smooth <= 0.25f)
        {
            const auto t = smooth / 0.25f;
            smooth = 0.25f * (2.0f * t * t - t * t * t);
        }
        const auto curve = std::min(1.0f, smooth * 2.0f);
        const auto extended = clamp01((smooth - 0.5f) * 2.0f);
        const auto shape = smooth <= 0.5f ? curve : 1.0f + 0.5f * extended;
        const auto seconds = smooth <= 1.0e-6f
            ? 0.0f : 0.0005f * shape + shape * shape * 0.040f;
        detector.gainDb += 6.0205999f;
        detector.timingMode = EnvelopeTimingMode::independent;
        detector.attackMs = seconds * 1000.0f;
        detector.releaseMs = seconds * 1000.0f;
        detector.channelLink = ChannelLink::meanEnergy;
        detector.gate.enabled = true;
        detector.gate.thresholdDb = -120.0f;
        detector.gate.hysteresisDb = 6.0f;
        detector.gate.holdMs = 1.0f;
        detector.gateAttackMs = seconds * 1000.0f;
        detector.gateReleaseMs = seconds * 1000.0f;
        detector.gateUsesPeakTrigger = true;
        detector.motionRmsResponse = true;
    }
    result.runtimeAvailable = source.feature == AnalysisFeature::peakEnvelope
                           || source.feature == AnalysisFeature::rmsEnvelope
                           || source.feature == AnalysisFeature::hybridEnvelope
                           || source.feature == AnalysisFeature::spectralBandEnergy
                           || source.feature == AnalysisFeature::motionRmsEnvelope;
    return result;
}

void applyCarrierTrackingResponse(CompiledDetector& result) noexcept
{
    const auto inputGainDb = result.gainDb;
    auto smooth = clamp01(result.smooth);
    auto effectiveSmooth = smooth;
    if (smooth <= 0.25f)
    {
        const auto t = smooth / 0.25f;
        effectiveSmooth = 0.25f * (2.0f * t * t - t * t * t);
    }
    const auto smoothCurve = std::min(1.0f, effectiveSmooth * 2.0f);
    const auto extendedBlend = clamp01((effectiveSmooth - 0.5f) * 2.0f);
    const auto gateShape = effectiveSmooth <= 0.5f
        ? smoothCurve : 1.0f + 0.5f * extendedBlend;
    const auto depthSeconds = effectiveSmooth <= 1.0e-6f
        ? 0.0f : 0.0005f * gateShape + gateShape * gateShape * 0.040f;

    result.response = DetectorResponse::carrierTracking;
    result.gainDb = 6.0205999f;
    result.conditionerGainDb = inputGainDb;
    result.legacyBiquadConditioner = true;
    result.dcBlock20Hz = true;
    result.timingMode = EnvelopeTimingMode::independent;
    result.attackMs = depthSeconds * 1000.0f;
    result.releaseMs = depthSeconds * 1000.0f;
    result.channelLink = ChannelLink::meanEnergy;
    result.gate.enabled = true;
    result.gate.thresholdDb = -120.0f;
    result.gate.hysteresisDb = 6.0f;
    result.gate.holdMs = 1.0f;
    result.gateAttackMs = depthSeconds * 1000.0f;
    result.gateReleaseMs = depthSeconds * 1000.0f;
    result.gateUsesPeakTrigger = true;
    // A positive marker tells AnalysisDetector to preserve the pre-follower audio view.
    // DetectorConditioner derives the sample-rate-correct cutoff during prepare/configure.
    result.postLowPassHz = effectiveSmooth <= 1.0e-6f ? 0.0f : 1.0f;
}

CompiledRandomHold compileRandomHold(const RandomHoldState& source) noexcept
{
    return { source.rateMode, source.rateHz, source.syncDivision, source.slew,
             source.seed, source.retrigger, true };
}

CompiledMotionSource compileMotionSource(const MotionSourceState& source,
                                         ValidationReport& report)
{
    CompiledMotionSource result;
    result.algorithm = source.algorithm;
    result.rateMode = source.rateMode;
    result.rateHz = source.rateHz;
    result.syncDivision = source.syncDivision;
    result.slew = source.slew;
    result.seed = source.seed;
    result.laneSeedStride = source.laneSeedStride;
    result.laneSeedXor = source.laneSeedXor;
    result.seedOffset = source.seedOffset;
    result.initialisation = source.initialisation;
    result.initialPhase = source.initialPhase;
    result.lanePhaseOffset = source.lanePhaseOffset;
    result.retrigger = source.retrigger;
    result.lanePolicy = source.lanePolicy;
    result.correlation = source.correlation;
    result.rateReference = source.rateReference;
    result.amplitudeReference = source.amplitudeReference;
    result.rateControl = compileSource(source.rateControl);
    result.rateControlDepthOctaves = source.rateControlDepthOctaves;
    result.minimumRateHz = source.minimumRateHz;
    result.maximumRateHz = source.maximumRateHz;
    result.amplitudeCombine = source.amplitudeCombine;
    result.adaptiveProfile = source.adaptiveProfile;
    result.adaptiveComponent = source.adaptiveComponent;
    result.adaptiveReferenceMinimumMs = source.adaptiveReferenceMinimumMs;
    result.adaptiveReferenceMaximumMs = source.adaptiveReferenceMaximumMs;
    result.adaptiveRateMinimumMs = source.adaptiveRateMinimumMs;
    result.adaptiveRateMaximumMs = source.adaptiveRateMaximumMs;
    result.adaptiveRateCompression = source.adaptiveRateCompression;
    result.adaptiveOutputScale = source.adaptiveOutputScale;
    result.adaptiveLaneOffset = source.adaptiveLaneOffset;
    result.adaptiveAmountSmoothingSeconds = source.adaptiveAmountSmoothingSeconds;
    result.adaptiveAmountLinearSmoothing = source.adaptiveAmountLinearSmoothing;
    result.adaptiveControlSmoothingSeconds = source.adaptiveControlSmoothingSeconds;
    result.adaptiveDelayOffsetSlew = source.adaptiveDelayOffsetSlew;
    result.adaptiveApplyDelayDepth = source.adaptiveApplyDelayDepth;
    result.adaptiveOutputAmountPower = source.adaptiveOutputAmountPower;
    result.organicRateLaw = source.organicRateLaw;
    result.organicBlendLaw = source.organicBlendLaw;
    result.organicDriftRateAHz = source.organicDriftRateAHz;
    result.organicDriftRateBHz = source.organicDriftRateBHz;
    result.organicSlowRateMultiplier = source.organicSlowRateMultiplier;
    result.organicFastRateMultiplier = source.organicFastRateMultiplier;
    result.organicFastRateBaseHz = source.organicFastRateBaseHz;
    result.organicFastRateRangeHz = source.organicFastRateRangeHz;
    result.organicFastRateExtraHz = source.organicFastRateExtraHz;
    result.organicMaximumFastRateHz = source.organicMaximumFastRateHz;
    result.organicMaximumBlend = source.organicMaximumBlend;
    result.runtimeAvailable = compileCurve(source.rateCurve, result.rateCurve, &report, false)
        && compileCurve(source.rateControlCurve, result.rateControlCurve, &report, false)
        && compileCurve(source.amplitudeReferenceCurve,
                        result.amplitudeReferenceCurve, &report, false)
        && compileCurve(source.amplitudeControlCurve,
                        result.amplitudeControlCurve, &report, false);
    return result;
}

CompiledMidiSource compileMidiSource(const MidiSourceState& source) noexcept
{
    return { source.type, source.channel, source.controller,
             source.smoothingSeconds, true };
}

bool sourceIsRuntimeAvailable(const CompiledSource& source,
                              const CompiledGraph& graph) noexcept
{
    if (source.kind == SourceKind::analysis)
        return source.index < analysisSourceCount
            && graph.analysisSources[source.index].runtimeAvailable;
    if (source.kind == SourceKind::randomHold) return graph.randomHold.runtimeAvailable;
    if (source.kind == SourceKind::motion)
        return source.index < additionalMotionSourceCount
            && graph.motionSources[source.index].runtimeAvailable;
    if (source.kind == SourceKind::midi)
        return source.index < midiSourceCount
            && graph.midiSources[source.index].runtimeAvailable;
    return source.kind != SourceKind::unavailable;
}

bool sourceRequiresSidechain(const CompiledSource& source,
                             const CompiledGraph& graph) noexcept
{
    return source.kind == SourceKind::analysis && source.index < analysisSourceCount
        && graph.analysisSources[source.index].tap == AudioTap::externalSidechain;
}

bool sourceRequiresMidi(const CompiledSource& source, const CompiledGraph& graph) noexcept
{
    if (source.kind == SourceKind::midi) return true;
    return source.kind == SourceKind::motion
        && source.index < additionalMotionSourceCount
        && graph.motionSources[source.index].rateControl.kind == SourceKind::midi;
}

void activateSource(const CompiledSource& source, CompiledGraph& graph) noexcept
{
    if (source.kind == SourceKind::analysis && source.index < analysisSourceCount)
        graph.activeSourceMask |= (1u << source.index);
    else if (source.kind == SourceKind::randomHold)
        graph.activeSourceMask |= randomHoldSourceBit;
    else if (source.kind == SourceKind::motion && source.index < additionalMotionSourceCount)
    {
        graph.activeSourceMask |= (1u << (additionalMotionSourceFirstIndex + source.index));
        const auto control = graph.motionSources[source.index].rateControl;
        if (control.kind == SourceKind::midi && control.index < midiSourceCount)
            graph.activeSourceMask |= (1u << (midiSourceFirstIndex + control.index));
    }
    else if (source.kind == SourceKind::midi && source.index < midiSourceCount)
        graph.activeSourceMask |= (1u << (midiSourceFirstIndex + source.index));
}

void buildExecutionPlans(CompiledGraph& graph) noexcept
{
    graph.configuredActiveRouteCount = 0;
    for (int routeIndex = 0; routeIndex < graph.routeCount; ++routeIndex)
    {
        const auto& route = graph.routes[static_cast<std::size_t>(routeIndex)];
        if (route.enabled && route.available)
            ++graph.configuredActiveRouteCount;
    }

    graph.evaluationSchedule = {};
    int scheduledEvaluationCount = 0;
    for (int kind = 0; kind < sourceKindCount; ++kind)
    {
        graph.evaluationSchedule.offsets[static_cast<std::size_t>(kind)] =
            static_cast<std::uint8_t>(scheduledEvaluationCount);
        for (int evaluationIndex = 0; evaluationIndex < graph.evaluationCount;
             ++evaluationIndex)
            if (static_cast<int>(graph.evaluations[
                    static_cast<std::size_t>(evaluationIndex)].source.kind) == kind)
                graph.evaluationSchedule.indices[static_cast<std::size_t>(
                    scheduledEvaluationCount++)] =
                    static_cast<std::uint8_t>(evaluationIndex);
    }
    graph.evaluationSchedule.offsets[sourceKindCount] =
        static_cast<std::uint8_t>(scheduledEvaluationCount);

    for (int planIndex = 0; planIndex < availabilityPlanCount; ++planIndex)
    {
        auto& plan = graph.executionPlans[static_cast<std::size_t>(planIndex)];
        plan = {};
        const auto sidechainAvailable = (planIndex & 1) != 0;
        const auto midiAvailable = (planIndex & 2) != 0;
        const auto routeIsActive = [&](const CompiledRoute& route) noexcept
        {
            return route.enabled && route.available
                && (!route.requiresSidechain || sidechainAvailable)
                && (!route.requiresMidi || midiAvailable);
        };
        const auto makeOperation = [](const CompiledRoute& route) noexcept
        {
            return CompiledRouteOperation { route.amount, route.primaryEvaluation,
                                            route.auxiliaryEvaluation,
                                            route.hasAuxiliary };
        };

        for (int macro = 0; macro < macroCount; ++macro)
        {
            plan.macroOffsets[static_cast<std::size_t>(macro)] =
                static_cast<std::uint8_t>(plan.macroOperationCount);
            for (int routeIndex = 0; routeIndex < graph.routeCount; ++routeIndex)
            {
                const auto& route = graph.routes[static_cast<std::size_t>(routeIndex)];
                if (!route.destinationIsMacro || route.destinationIndex != macro
                    || !routeIsActive(route))
                    continue;
                plan.macroOperations[static_cast<std::size_t>(
                    plan.macroOperationCount++)] = makeOperation(route);
            }
        }
        plan.macroOffsets[macroCount] =
            static_cast<std::uint8_t>(plan.macroOperationCount);

        for (int destination = 0; destination < graph.destinationCount; ++destination)
        {
            plan.destinationOffsets[static_cast<std::size_t>(destination)] =
                static_cast<std::uint8_t>(plan.destinationOperationCount);
            for (int routeIndex = 0; routeIndex < graph.routeCount; ++routeIndex)
            {
                const auto& route = graph.routes[static_cast<std::size_t>(routeIndex)];
                if (route.destinationIsMacro || route.destinationIndex != destination
                    || !routeIsActive(route))
                    continue;
                if (route.destinationIsAudioSignal)
                {
                    plan.audioSignalRouteIndices[static_cast<std::size_t>(destination)] =
                        static_cast<std::uint8_t>(routeIndex + 1);
                    if (route.primarySource.kind == SourceKind::analysis
                        && route.primarySource.index < analysisSourceCount)
                        plan.audioSignalCaptureMask |= (1u << route.primarySource.index);
                    ++plan.audioSignalRouteCount;
                    continue;
                }
                plan.destinationOperations[static_cast<std::size_t>(
                    plan.destinationOperationCount++)] = makeOperation(route);
            }
        }
        plan.destinationOffsets[static_cast<std::size_t>(graph.destinationCount)] =
            static_cast<std::uint8_t>(plan.destinationOperationCount);
        plan.activeRouteCount = plan.macroOperationCount
                              + plan.destinationOperationCount
                              + plan.audioSignalRouteCount;
    }
}

int slopeStages(int slope) noexcept
{
    if (slope == 24) return 4;
    if (slope == 12) return 2;
    return 1;
}

float memoryForSeconds(double sampleRate, float seconds) noexcept
{
    if (seconds <= 0.0f) return 0.0f;
    return std::exp(-1.0f / (seconds * static_cast<float>(sampleRate)));
}

float centreNormalise(float value, float centre) noexcept
{
    value = clamp01(value);
    centre = std::max(0.001f, std::min(0.999f, centre));
    if (value <= centre)
        return 0.5f * value / centre;
    return 0.5f + 0.5f * (value - centre) / (1.0f - centre);
}
}

float CurveLut::evaluate(float source01) const noexcept
{
    if (identity) return clamp01(source01);
    const auto position = clamp01(source01) * static_cast<float>(curveLutSize - 1);
    const auto lower = static_cast<int>(position);
    const auto upper = std::min(curveLutSize - 1, lower + 1);
    const auto fraction = position - static_cast<float>(lower);
    const auto lowerValue = values[static_cast<std::size_t>(lower)];
    auto delta = values[static_cast<std::size_t>(upper)] - lowerValue;
    if (circular) delta = std::remainder(delta, 1.0f);
    auto value = lowerValue + fraction * delta;
    if (circular) value -= std::floor(value);
    return clamp01(value);
}

bool compileCurve(const Curve& curve, CurveLut& output, ValidationReport* report,
                  bool circular)
{
    State validationState = makeDefaultState();
    Route route;
    route.id = 1;
    route.source = SourceId::macro(1);
    route.destinationId = "curve:test";
    route.curve = curve;
    route.auxCurve = makeLinearCurve();
    validationState.routes.push_back(route);
    auto validation = validateAndNormalise(validationState);
    if (!validation.ok())
    {
        if (report != nullptr) *report = validation;
        return false;
    }

    const auto& points = curve.points;
    output.circular = circular;
    output.identity = points.size() == 2
                   && std::abs(points[0].x) <= 1.0e-7f
                   && std::abs(points[0].y) <= 1.0e-7f
                   && std::abs(points[0].curvature) <= 1.0e-7f
                   && std::abs(points[1].x - 1.0f) <= 1.0e-7f
                   && std::abs(points[1].y - 1.0f) <= 1.0e-7f;
    std::size_t segment = 0;
    for (int index = 0; index < curveLutSize; ++index)
    {
        const auto x = static_cast<float>(index) / static_cast<float>(curveLutSize - 1);
        while (segment + 2 < points.size() && x > points[segment + 1].x)
            ++segment;

        const auto& left = points[segment];
        const auto& right = points[segment + 1];
        const auto span = right.x - left.x;
        const auto local = span > 0.0f ? (x - left.x) / span : 0.0f;
        const auto shaped = boundedBezier(local, left.curvature);
        auto delta = right.y - left.y;
        if (circular && std::abs(delta) < 1.0f - 1.0e-6f)
            delta = std::remainder(delta, 1.0f);
        auto value = left.y + delta * shaped;
        if (circular) value -= std::floor(value);
        output.values[static_cast<std::size_t>(index)] = clamp01(value);
    }
    return true;
}

CompileResult compileGraph(const State& sourceState,
                           const std::vector<DestinationDefinition>& destinations)
{
    CompileResult result;
    auto state = sourceState;
    result.report = validateAndNormalise(state);
    if (!result.report.ok()) return result;

    if (destinations.size() > static_cast<std::size_t>(maxDestinationCount))
    {
        result.report.add("destinations", "Destination registry exceeds shared capacity");
        return result;
    }

    std::set<juce::String> ids;
    for (std::size_t index = 0; index < destinations.size(); ++index)
    {
        const auto& definition = destinations[index];
        if (definition.id.trim().isEmpty())
            result.report.add("destinations/" + juce::String(static_cast<int>(index)),
                              "Destination ID is empty");
        if (!std::isfinite(definition.smoothingSeconds)
            || definition.smoothingSeconds < 0.0f
            || definition.smoothingSeconds > 10.0f)
            result.report.add("destinations/" + juce::String(static_cast<int>(index)),
                              "Destination smoothing is outside 0..10 seconds");
        if (definition.domain != ModulationDomain::blockControl
            && definition.domain != ModulationDomain::sampleControl
            && definition.domain != ModulationDomain::eventControl
            && definition.domain != ModulationDomain::staticControl
            && definition.domain != ModulationDomain::audioSignal)
            result.report.add("destinations/" + juce::String(static_cast<int>(index)),
                              "Destination modulation domain is invalid");
        if (definition.topology != DestinationTopology::linear
            && definition.topology != DestinationTopology::circular)
            result.report.add("destinations/" + juce::String(static_cast<int>(index)),
                              "Destination coordinate topology is invalid");
        if (!ids.insert(definition.id).second)
            result.report.add("destinations/" + juce::String(static_cast<int>(index)),
                              "Destination ID is duplicated");
        if (definition.motionLane < 0 || definition.motionLane >= maximumMotionLaneCount)
            result.report.add("destinations/" + juce::String(static_cast<int>(index)),
                              "Motion lane is outside the fixed lane bank");
    }
    if (!result.report.ok()) return result;

    result.graph.destinationCount = static_cast<int>(destinations.size());
    for (int index = 0; index < result.graph.destinationCount; ++index)
    {
        result.graph.destinationSmoothingSeconds[static_cast<std::size_t>(index)] =
            destinations[static_cast<std::size_t>(index)].smoothingSeconds;
        result.graph.destinationDomains[static_cast<std::size_t>(index)] =
            destinations[static_cast<std::size_t>(index)].domain;
        result.graph.destinationTopologies[static_cast<std::size_t>(index)] =
            destinations[static_cast<std::size_t>(index)].topology;
        result.graph.destinationSignalRepresentations[static_cast<std::size_t>(index)] =
            destinations[static_cast<std::size_t>(index)].signalRepresentation;
        result.graph.destinationSparseWhenUnrouted[static_cast<std::size_t>(index)] =
            destinations[static_cast<std::size_t>(index)].sparseWhenUnrouted;
    }
    for (int index = 0; index < analysisSourceCount; ++index)
        result.graph.analysisSources[static_cast<size_t>(index)] = compileAnalysisSource(
            state.analysisSources[static_cast<size_t>(index)]);
    result.graph.randomHold = compileRandomHold(state.randomHold);
    for (int index = 0; index < additionalMotionSourceCount; ++index)
        result.graph.motionSources[static_cast<std::size_t>(index)] = compileMotionSource(
            state.motionSources[static_cast<std::size_t>(index)], result.report);
    if (!result.report.ok()) return result;
    for (int index = 0; index < midiSourceCount; ++index)
        result.graph.midiSources[static_cast<std::size_t>(index)] = compileMidiSource(
            state.midiSources[static_cast<std::size_t>(index)]);
    result.graph.routeCount = static_cast<int>(state.routes.size());

    struct EvaluationKey
    {
        SourceId source;
        Polarity polarity = Polarity::unipolar;
        Curve curve;
        bool circular = false;
        int motionLane = 0;
    };
    std::vector<EvaluationKey> evaluationKeys;
    evaluationKeys.reserve(maxEvaluationCount);
    const auto addEvaluation = [&](const SourceId& source, Polarity polarity,
                                   const Curve& curve, bool circular, int motionLane) -> int
    {
        for (std::size_t index = 0; index < evaluationKeys.size(); ++index)
            if (evaluationKeys[index].source == source
                && evaluationKeys[index].polarity == polarity
                && evaluationKeys[index].curve == curve
                && evaluationKeys[index].circular == circular
                && evaluationKeys[index].motionLane == motionLane)
                return static_cast<int>(index);

        if (evaluationKeys.size() >= static_cast<std::size_t>(maxEvaluationCount))
            return -1;
        const auto index = static_cast<int>(evaluationKeys.size());
        evaluationKeys.push_back({ source, polarity, curve, circular, motionLane });
        auto& evaluation = result.graph.evaluations[static_cast<std::size_t>(index)];
        evaluation.source = compileSource(source);
        evaluation.polarity = polarity;
        evaluation.motionLane = static_cast<std::uint8_t>(motionLane);
        if (evaluation.source.kind == SourceKind::motion
            && evaluation.source.index < additionalMotionSourceCount)
            result.graph.motionSources[evaluation.source.index].activeLaneMask |=
                static_cast<std::uint16_t>(1u << motionLane);
        if (!compileCurve(curve, evaluation.curve, nullptr, circular)) return -1;
        result.graph.evaluationCount = index + 1;
        return index;
    };

    std::array<int, maxDestinationCount> enabledAudioRoutes {};
    for (int index = 0; index < result.graph.routeCount; ++index)
    {
        const auto& route = state.routes[static_cast<std::size_t>(index)];
        auto& compiled = result.graph.routes[static_cast<std::size_t>(index)];
        compiled.id = route.id;
        compiled.enabled = route.enabled;
        compiled.amount = route.amount;
        const auto mainSource = compileSource(route.source);
        const auto auxSource = compileSource(route.auxSource);
        compiled.primarySource = mainSource;
        compiled.hasAuxiliary = auxSource.kind != SourceKind::none;
        compiled.requiresSidechain = sourceRequiresSidechain(mainSource, result.graph)
                                  || sourceRequiresSidechain(auxSource, result.graph);
        compiled.requiresMidi = sourceRequiresMidi(mainSource, result.graph)
                             || sourceRequiresMidi(auxSource, result.graph);

        const SourceId destinationSource { route.destinationId };
        const auto macroDestination = destinationSource.macroIndex();
        compiled.destinationIsMacro = macroDestination > 0;
        result.graph.hasMacroDestinations = result.graph.hasMacroDestinations
            || compiled.destinationIsMacro;
        auto destinationKnown = compiled.destinationIsMacro;
        auto circularDestination = false;
        auto motionLane = 0;
        if (compiled.destinationIsMacro)
            compiled.destinationIndex = static_cast<std::uint8_t>(macroDestination - 1);
        else
        {
            const auto destination = std::find_if(destinations.begin(), destinations.end(),
                [&route](const DestinationDefinition& item)
                {
                    return item.id == route.destinationId;
                });
            destinationKnown = destination != destinations.end();
            if (destinationKnown)
            {
                compiled.destinationIndex = static_cast<std::uint8_t>(
                    std::distance(destinations.begin(), destination));
                compiled.destinationIsAudioSignal =
                    destination->domain == ModulationDomain::audioSignal;
                if (compiled.destinationIsAudioSignal)
                {
                    destinationKnown = mainSource.kind == SourceKind::analysis
                        && mainSource.index < analysisSourceCount
                        && result.graph.analysisSources[mainSource.index].detector.response
                            == DetectorResponse::carrierTracking
                        && destination->signalRepresentation
                            == SignalRepresentation::conditionedAudio
                        && !compiled.hasAuxiliary;
                }
                circularDestination = destination->topology
                    == DestinationTopology::circular;
                motionLane = destination->motionLane;
            }
        }

        const auto mainKnown = mainSource.kind != SourceKind::none
                            && sourceIsRuntimeAvailable(mainSource, result.graph);
        const auto auxKnown = sourceIsRuntimeAvailable(auxSource, result.graph);
        compiled.available = mainKnown && auxKnown && destinationKnown;
        if (!compiled.available)
        {
            ++result.unavailableRouteCount;
            continue;
        }
        if (compiled.enabled && compiled.destinationIsAudioSignal
            && ++enabledAudioRoutes[compiled.destinationIndex] > 1)
        {
            result.report.add("routes/" + juce::String(index),
                              "Audio-signal destination accepts one active carrier route");
            continue;
        }

        const auto primary = addEvaluation(
            route.source, route.polarity, route.curve, circularDestination, motionLane);
        const auto auxiliary = compiled.hasAuxiliary
            ? addEvaluation(route.auxSource, route.auxPolarity, route.auxCurve,
                            false, motionLane) : 0;
        if (primary < 0 || auxiliary < 0)
        {
            result.report.add("routes/" + juce::String(index),
                              "Runtime evaluation table exceeds its fixed capacity");
            return result;
        }
        compiled.primaryEvaluation = static_cast<std::uint8_t>(primary);
        compiled.auxiliaryEvaluation = static_cast<std::uint8_t>(auxiliary);
        if (compiled.enabled)
        {
            activateSource(mainSource, result.graph);
            if (compiled.hasAuxiliary) activateSource(auxSource, result.graph);
        }
    }

    if (!result.report.ok()) return result;

    buildExecutionPlans(result.graph);
    result.ok = true;
    return result;
}

void DetectorConditioner::prepare(double sampleRate) noexcept
{
    rate = sampleRate > 0.0 ? sampleRate : 44100.0;
    reset();
    updateCoefficients();
}

void DetectorConditioner::configure(const CompiledDetector& next) noexcept
{
    config = next;
    updateCoefficients();
}

void DetectorConditioner::reset() noexcept
{
    for (auto& channel : hpLowState) channel.fill(0.0f);
    for (auto& channel : lpState) channel.fill(0.0f);
	for (auto& channel : legacyHpState) channel = {};
	for (auto& channel : legacyLpState) channel = {};
	dcInput.fill(0.0f);
	dcOutput.fill(0.0f);
	postLowState.fill(0.0f);
	audioView.fill(0.0f);
}

void DetectorConditioner::updateCoefficients() noexcept
{
    hpStages = config.highPassEnabled ? slopeStages(config.highPassSlope) : 0;
    lpStages = config.lowPassEnabled ? slopeStages(config.lowPassSlope) : 0;
    auto effectiveLowPassHz = config.lowPassHz;
    if (config.motionRmsResponse)
    {
        auto smooth = clamp01(config.smooth);
        if (smooth <= 0.25f)
        {
            const auto t = smooth / 0.25f;
            smooth = 0.25f * (2.0f * t * t - t * t * t);
        }
        const auto curve = std::min(1.0f, smooth * 2.0f);
        const auto extended = clamp01((smooth - 0.5f) * 2.0f);
        const auto controlHz = config.lowPassEnabled ? config.lowPassHz : 20000.0f;
        const auto maximumHz = std::max(20.0f, static_cast<float>(rate) * 0.45f);
        const auto multiplier = smooth <= 0.5f
            ? maximumHz / std::max(20.0f, controlHz)
                + curve * curve * (0.25f - maximumHz / std::max(20.0f, controlHz))
            : 0.25f + (0.10f - 0.25f) * extended;
        const auto trackingHz = std::max(20.0f,
            std::min(maximumHz, controlHz * multiplier));
        effectiveLowPassHz = config.lowPassEnabled
            ? std::min(config.lowPassHz, trackingHz) : trackingHz;
        lpStages = slopeStages(config.lowPassSlope);
    }
    hpCoefficient = 1.0f - std::exp(-2.0f * pi * config.highPassHz
                                    / static_cast<float>(rate));
    lpCoefficient = 1.0f - std::exp(-2.0f * pi * effectiveLowPassHz
                                    / static_cast<float>(rate));
	dcMemory = std::exp(-2.0f * pi * 20.0f / static_cast<float>(rate));
	auto postLowPassHz = config.postLowPassHz;
	if (config.response == DetectorResponse::carrierTracking && postLowPassHz > 0.0f)
	{
		auto effectiveSmooth = clamp01(config.smooth);
		if (effectiveSmooth <= 0.25f)
		{
			const auto t = effectiveSmooth / 0.25f;
			effectiveSmooth = 0.25f * (2.0f * t * t - t * t * t);
		}
		const auto curve = std::min(1.0f, effectiveSmooth * 2.0f);
		const auto extended = clamp01((effectiveSmooth - 0.5f) * 2.0f);
		const auto controlHz = config.lowPassEnabled ? config.lowPassHz : 20000.0f;
		const auto maximumHz = std::max(20.0f, static_cast<float>(rate) * 0.45f);
		const auto multiplier = effectiveSmooth <= 0.5f
			? maximumHz / std::max(20.0f, controlHz)
				+ curve * curve * (0.25f - maximumHz / std::max(20.0f, controlHz))
			: 0.25f + (0.10f - 0.25f) * extended;
		postLowPassHz = std::max(20.0f, std::min(maximumHz, controlHz * multiplier));
	}
	postLowStep = postLowPassHz > 0.0f
		? 1.0f - std::exp(-2.0f * pi * postLowPassHz / static_cast<float>(rate))
		: 1.0f;
	conditionerGain = config.conditionerGainDb <= -99.9f ? 0.0f
		: std::pow(10.0f, config.conditionerGainDb / 20.0f);
	const auto makeOnePole = [this](float frequency, bool highPass) noexcept
	{
		const auto w = 2.0f * pi * frequency / static_cast<float>(rate);
		if (highPass)
		{
			const auto a = 1.0f / (1.0f + w);
			return Biquad { a, -a, 0.0f, -(1.0f - a), 0.0f };
		}
		const auto a = w / (1.0f + w);
		return Biquad { a, 0.0f, 0.0f, -(1.0f - a), 0.0f };
	};
	const auto makeBiquad = [this](float frequency, float q, bool highPass) noexcept
	{
		const auto w = 2.0f * pi * frequency / static_cast<float>(rate);
		const auto cs = std::cos(w), sn = std::sin(w), alpha = sn / (2.0f * q);
		const auto a0 = 1.0f + alpha;
		if (highPass)
			return Biquad { ((1.0f + cs) * 0.5f) / a0, -(1.0f + cs) / a0,
				((1.0f + cs) * 0.5f) / a0, (-2.0f * cs) / a0, (1.0f - alpha) / a0 };
		return Biquad { ((1.0f - cs) * 0.5f) / a0, (1.0f - cs) / a0,
			((1.0f - cs) * 0.5f) / a0, (-2.0f * cs) / a0, (1.0f - alpha) / a0 };
	};
	const auto configureLegacy = [&](std::array<Biquad, 2>& target, float frequency,
	                                 int slope, bool highPass) noexcept
	{
		if (slope <= 6) target[0] = makeOnePole(frequency, highPass);
		else if (slope <= 12) target[0] = makeBiquad(frequency, 0.70710678f, highPass);
		else
		{
			target[0] = makeBiquad(frequency, 0.54119610f, highPass);
			target[1] = makeBiquad(frequency, 1.30656296f, highPass);
		}
	};
	if (config.highPassEnabled) configureLegacy(legacyHp, config.highPassHz, config.highPassSlope, true);
	if (config.lowPassEnabled) configureLegacy(legacyLp, config.lowPassHz, config.lowPassSlope, false);
}

float DetectorConditioner::processSample(float value, int channel) noexcept
{
    if (channel < 0 || channel >= maxDetectorChannels) return 0.0f;
	if (config.legacyBiquadConditioner)
	{
		if (config.dcBlock20Hz)
		{
			const auto output = value - dcInput[(size_t) channel]
				+ dcMemory * dcOutput[(size_t) channel];
			dcInput[(size_t) channel] = value;
			dcOutput[(size_t) channel] = output;
			value = output;
		}
		value *= conditionerGain;
		const auto tick = [](float input, BiquadState& state, const Biquad& c) noexcept
		{
			const auto output = c.b0 * input + state.z1;
			state.z1 = c.b1 * input - c.a1 * output + state.z2;
			state.z2 = c.b2 * input - c.a2 * output;
			return output;
		};
		const auto hpCount = config.highPassEnabled ? (config.highPassSlope >= 24 ? 2 : 1) : 0;
		const auto lpCount = config.lowPassEnabled ? (config.lowPassSlope >= 24 ? 2 : 1) : 0;
		for (int stage = 0; stage < hpCount; ++stage)
			value = tick(value, legacyHpState[(size_t) channel][(size_t) stage], legacyHp[(size_t) stage]);
		for (int stage = 0; stage < lpCount; ++stage)
			value = tick(value, legacyLpState[(size_t) channel][(size_t) stage], legacyLp[(size_t) stage]);
		audioView[(size_t) channel] = value;
		if (config.postLowPassHz > 0.0f)
		{
			auto& low = postLowState[(size_t) channel];
			low += postLowStep * (value - low);
			value = low;
		}
		return value;
	}
    for (int stage = 0; stage < hpStages; ++stage)
    {
        auto& low = hpLowState[static_cast<std::size_t>(channel)]
                              [static_cast<std::size_t>(stage)];
        low += hpCoefficient * (value - low);
        value -= low;
    }
    for (int stage = 0; stage < lpStages; ++stage)
    {
        auto& low = lpState[static_cast<std::size_t>(channel)]
                           [static_cast<std::size_t>(stage)];
        low += lpCoefficient * (value - low);
        value = low;
    }
	audioView[(size_t) channel] = value;
    return value;
}

void PeakEnvelopeExtractor::include(float sample) noexcept
{
    peak = std::max(peak, std::abs(sample));
}

void ControlSmoother::prepare(double sampleRate) noexcept
{
    rate = sampleRate > 0.0 ? sampleRate : 44100.0;
    reset();
    updateCoefficients();
}

void ControlSmoother::configure(const CompiledDetector& next) noexcept
{
    config = next;
    updateCoefficients();
}

void ControlSmoother::updateCoefficients() noexcept
{
    gain = config.gainDb <= -99.9f ? 0.0f : std::pow(10.0f, config.gainDb / 20.0f);
    const auto shaped = config.smooth * config.smooth;
    const auto attackSeconds = config.timingMode == EnvelopeTimingMode::independent
        ? config.attackMs * 0.001f : 0.0005f + shaped * 0.0495f;
    const auto releaseSeconds = config.timingMode == EnvelopeTimingMode::independent
        ? config.releaseMs * 0.001f : 0.02f + shaped * 0.98f;
    attackMemory = memoryForSeconds(rate, attackSeconds);
    releaseMemory = memoryForSeconds(rate, releaseSeconds);
}

float ControlSmoother::process(float peak) noexcept
{
    const auto gained = peak * gain;
    lastClipped = gained > 1.0f;
    peak = clamp01(gained);
    const auto memory = peak > current ? attackMemory : releaseMemory;
    current = clamp01(memory * current + (1.0f - memory) * peak);
    return current;
}

void ActivityGate::prepare(double sampleRate) noexcept
{
    rate = sampleRate > 0.0 ? sampleRate : 44100.0;
    reset();
    updateConfiguration();
}

void ActivityGate::configure(const CompiledDetector& next) noexcept
{
    config = next;
    updateConfiguration();
}

void ActivityGate::reset() noexcept
{
    holdRemaining = 0;
    open = false;
    gain = 0.0f;
}

void ActivityGate::updateConfiguration() noexcept
{
    const auto sensitivityDb = config.gainDb <= -99.9f ? -200.0f : config.gainDb;
    openThreshold = std::pow(10.0f, (config.gate.thresholdDb - sensitivityDb) / 20.0f);
    closeThreshold = std::pow(10.0f,
        (config.gate.thresholdDb - config.gate.hysteresisDb - sensitivityDb) / 20.0f);
    holdSamples = std::max(0, static_cast<int>(std::llround(
        config.gate.holdMs * 0.001 * rate)));
    attackMemory = memoryForSeconds(rate, std::max(0.0f, config.gateAttackMs) * 0.001f);
    releaseMemory = memoryForSeconds(rate, std::max(0.0f, config.gateReleaseMs) * 0.001f);
    if (!config.gate.enabled) reset();
}

float ActivityGate::process(float level, float triggerLevel) noexcept
{
    if (!config.gate.enabled) return level;
    level = std::max(0.0f, std::isfinite(level) ? level : 0.0f);
    triggerLevel = triggerLevel < 0.0f ? level
        : std::max(0.0f, std::isfinite(triggerLevel) ? triggerLevel : 0.0f);

    if (!open)
    {
        if (triggerLevel >= openThreshold)
        {
            open = true;
            holdRemaining = holdSamples;
        }
    }
    else if (triggerLevel >= closeThreshold)
        holdRemaining = holdSamples;
    else if (holdRemaining > 0)
        --holdRemaining;
    else
        open = false;

    const auto target = open ? 1.0f : 0.0f;
    const auto memory = target > gain ? attackMemory : releaseMemory;
    gain = clamp01(memory * gain + (1.0f - memory) * target);
    return level * gain;
}

void RmsEnvelopeExtractor::prepare(double sampleRate) noexcept
{
    const auto validRate = sampleRate > 0.0 ? sampleRate : 44100.0;
    integrationStep = 1.0f - memoryForSeconds(validRate, 0.01f);
    reset();
}

float RmsEnvelopeExtractor::process(float instantaneousMeanSquare) noexcept
{
    instantaneousMeanSquare = std::max(0.0f, instantaneousMeanSquare);
    meanSquare += integrationStep * (instantaneousMeanSquare - meanSquare);
    meanSquare = std::max(0.0f, meanSquare);
    return value();
}

void SpectralBandEnergyExtractor::prepare(double sampleRate)
{
    rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 44100.0;
    const auto targetSamples = static_cast<int>(std::ceil(rate * 0.02));
    int order = 1;
    while ((1 << order) < targetSamples && order < maximumSpectralFftOrder)
        ++order;

    fftSize = 1 << order;
    hopSize = std::max(1, fftSize / 4);
    fft = std::make_unique<juce::dsp::FFT>(order);

    double power = 0.0;
    for (int sample = 0; sample < fftSize; ++sample)
    {
        const auto phase = 2.0 * static_cast<double>(pi) * sample
                         / static_cast<double>(fftSize - 1);
        const auto coefficient = static_cast<float>(0.5 - 0.5 * std::cos(phase));
        window[static_cast<std::size_t>(sample)] = coefficient;
        power += static_cast<double>(coefficient) * coefficient;
    }
    windowPowerMean = static_cast<float>(power / static_cast<double>(fftSize));
    configureBand(0.0f, static_cast<float>(rate * 0.5));
    reset();
}

void SpectralBandEnergyExtractor::configureBand(float lowHz, float highHz) noexcept
{
    if (fftSize <= 0) return;
    const auto nyquist = static_cast<float>(rate * 0.5);
    lowHz = std::max(0.0f, std::min(nyquist, lowHz));
    highHz = std::max(lowHz, std::min(nyquist, highHz));
    firstBin = std::max(0, std::min(fftSize / 2, static_cast<int>(
        std::ceil(static_cast<double>(lowHz) * fftSize / rate))));
    lastBin = std::max(firstBin, std::min(fftSize / 2, static_cast<int>(
        std::floor(static_cast<double>(highHz) * fftSize / rate))));
}

void SpectralBandEnergyExtractor::reset() noexcept
{
    ring.fill(0.0f);
    fftBuffer.fill(0.0f);
    writeIndex = 0;
    samplesUntilTransform = fftSize;
    current = 0.0f;
    transforms = 0;
}

float SpectralBandEnergyExtractor::process(float linkedSample) noexcept
{
    if (fft == nullptr || fftSize <= 0) return 0.0f;
    ring[static_cast<std::size_t>(writeIndex)] = std::isfinite(linkedSample)
        ? linkedSample : 0.0f;
    writeIndex = (writeIndex + 1) % fftSize;
    if (--samplesUntilTransform <= 0)
    {
        transform();
        samplesUntilTransform = hopSize;
    }
    return current;
}

void SpectralBandEnergyExtractor::transform() noexcept
{
    for (int sample = 0; sample < fftSize; ++sample)
    {
        const auto source = (writeIndex + sample) % fftSize;
        fftBuffer[static_cast<std::size_t>(sample)] =
            ring[static_cast<std::size_t>(source)]
            * window[static_cast<std::size_t>(sample)];
    }
    std::fill(fftBuffer.begin() + fftSize,
              fftBuffer.begin() + 2 * fftSize, 0.0f);
    fft->performFrequencyOnlyForwardTransform(fftBuffer.data(), true);

    double weightedEnergy = 0.0;
    for (int bin = firstBin; bin <= lastBin; ++bin)
    {
        const auto magnitude = static_cast<double>(
            fftBuffer[static_cast<std::size_t>(bin)]);
        const auto weight = bin == 0 || bin == fftSize / 2 ? 1.0 : 2.0;
        weightedEnergy += weight * magnitude * magnitude;
    }
    const auto normaliser = static_cast<double>(fftSize) * fftSize
                          * std::max(1.0e-12, static_cast<double>(windowPowerMean));
    current = clamp01(static_cast<float>(
        std::sqrt(std::max(0.0, weightedEnergy / normaliser))));
    ++transforms;
}

void AnalysisDetector::prepare(double sampleRate) noexcept
{
    conditioner.prepare(sampleRate);
    rms.prepare(sampleRate);
    spectral.prepare(sampleRate);
    gate.prepare(sampleRate);
    smoother.prepare(sampleRate);
    reset();
}

void AnalysisDetector::configure(const CompiledAnalysisSource& next) noexcept
{
    feature = next.feature;
    detectorConfig = next.detector;
    conditioner.configure(next.detector);
    spectral.configureBand(next.detector.highPassEnabled
                               ? next.detector.highPassHz : 0.0f,
                           next.detector.lowPassEnabled
                               ? next.detector.lowPassHz
                               : std::numeric_limits<float>::max());
    gate.configure(next.detector);
    smoother.configure(next.detector);
}

void AnalysisDetector::reset() noexcept
{
    conditioner.reset();
    peak.reset();
    rms.reset();
    spectral.reset();
    gate.reset();
    smoother.reset();
    lastConditioned.fill(0.0f);
    lastConditionedChannelCount = 0;
}

float AnalysisDetector::processSample(const float* const* channels, int channelCount,
                                      int sampleIndex) noexcept
{
    const auto count = std::max(0, std::min(maxDetectorChannels, channelCount));
    lastConditioned.fill(0.0f);
    const auto hasSeparateAudioView = detectorConfig.legacyBiquadConditioner
                                   && detectorConfig.postLowPassHz > 0.0f;
    std::array<float, maxDetectorChannels> analysisConditioned {};
    int validChannels = 0;
    for (int channel = 0; channel < count; ++channel)
    {
        if (channels == nullptr || channels[channel] == nullptr) continue;
        const auto input = channels[channel][sampleIndex];
        const auto conditioned = conditioner.processSample(
            std::isfinite(input) ? input : 0.0f, validChannels);
        if (hasSeparateAudioView)
        {
            analysisConditioned[static_cast<std::size_t>(validChannels)] = conditioned;
            lastConditioned[static_cast<std::size_t>(validChannels)] =
                conditioner.audioViewSample(validChannels);
        }
        else
        {
            lastConditioned[static_cast<std::size_t>(validChannels)] = conditioned;
        }
        ++validChannels;
    }
    lastConditionedChannelCount = validChannels;
    const auto explicitLink = detectorConfig.channelLink;
    const auto needsMeanEnergy = explicitLink == ChannelLink::meanEnergy
        || (explicitLink == ChannelLink::featureDefault
            && (feature == AnalysisFeature::rmsEnvelope
                || feature == AnalysisFeature::hybridEnvelope));
    const auto frame = makeLinkedFrame(
        hasSeparateAudioView ? analysisConditioned : lastConditioned,
        validChannels, needsMeanEnergy);

    float peakValue = 0.0f;
    float rmsInstantaneousSquare = 0.0f;
    if (explicitLink == ChannelLink::featureDefault)
    {
        peakValue = std::abs(frame.maximum);
        rmsInstantaneousSquare = frame.meanEnergy * frame.meanEnergy;
    }
    else
    {
        const auto linked = linkedSampleFor(explicitLink, frame);
        peakValue = std::abs(linked);
        rmsInstantaneousSquare = linked * linked;
    }
    const auto rmsValue = feature == AnalysisFeature::rmsEnvelope
                       || feature == AnalysisFeature::hybridEnvelope
        ? rms.process(rmsInstantaneousSquare) : 0.0f;
    float extracted = peakValue;
    if (feature == AnalysisFeature::rmsEnvelope)
        extracted = rmsValue;
    else if (feature == AnalysisFeature::hybridEnvelope)
        extracted = std::max(rmsValue * detectorConfig.hybrid.rmsWeight,
                             peakValue * detectorConfig.hybrid.peakWeight);
    else if (feature == AnalysisFeature::spectralBandEnergy)
        extracted = spectral.process(linkedSampleFor(explicitLink, frame));
    const auto gateTrigger = detectorConfig.gateUsesPeakTrigger ? peakValue : extracted;
    return smoother.process(gate.process(extracted, gateTrigger));
}

int AnalysisDetector::analysisDelaySamples() const noexcept
{
    return feature == AnalysisFeature::spectralBandEnergy
        ? spectral.analysisDelaySamples() : 0;
}

void EnvelopeDetector::prepare(double sampleRate) noexcept
{
    conditioner.prepare(sampleRate);
    gate.prepare(sampleRate);
    smoother.prepare(sampleRate);
    reset();
}

void EnvelopeDetector::configure(const CompiledDetector& next) noexcept
{
    detectorConfig = next;
    conditioner.configure(next);
    gate.configure(next);
    smoother.configure(next);
}

void EnvelopeDetector::reset() noexcept
{
    conditioner.reset();
    extractor.reset();
    gate.reset();
    smoother.reset();
}

float EnvelopeDetector::processSample(const float* const* channels, int channelCount,
                                      int sampleIndex) noexcept
{
    extractor.reset();
    const auto count = std::max(0, std::min(maxDetectorChannels, channelCount));
    std::array<float, maxDetectorChannels> conditioned {};
    int validChannels = 0;
    for (int channel = 0; channel < count; ++channel)
    {
        if (channels == nullptr || channels[channel] == nullptr) continue;
        const auto input = channels[channel][sampleIndex];
        conditioned[static_cast<std::size_t>(validChannels)] = conditioner.processSample(
            std::isfinite(input) ? input : 0.0f, validChannels);
        ++validChannels;
    }
    const auto frame = makeLinkedFrame(conditioned, validChannels);
    const auto linked = detectorConfig.channelLink == ChannelLink::featureDefault
        ? frame.maximum : linkedSampleFor(detectorConfig.channelLink, frame);
    extractor.include(linked);
    return smoother.process(gate.process(extractor.value()));
}

void AnalysisSourceBank::prepare(double sampleRate, int maximumBlockSize) noexcept
{
    maxBlockSize = std::max(0, maximumBlockSize);
    for (auto& buffer : conditionedBuffers)
        buffer.setSize(maxDetectorChannels, maxBlockSize, false, false, true);
    for (auto& buffer : controlBuffers)
        buffer.setSize(1, maxBlockSize, false, false, true);
    for (auto& buffer : activityBuffers)
        buffer.setSize(1, maxBlockSize, false, false, true);
    for (auto& detector : detectors) detector.prepare(sampleRate);
    reset();
}

void AnalysisSourceBank::beginBlock(int sampleCount,
                                    std::uint32_t nextCaptureMask) noexcept
{
    blockClipped.fill(false);
    conditionedChannelCounts.fill(0);
    blockSignalPresent.fill(false);
    conditionedSampleCount = std::max(0, std::min(sampleCount, maxBlockSize));
    captureMask = nextCaptureMask & allAnalysisSourceBits;
}

void AnalysisSourceBank::configure(
    const std::array<CompiledAnalysisSource, analysisSourceCount>& next,
    std::uint32_t activeMask) noexcept
{
    configurations = next;
    const auto newlyActive = activeMask & ~mask;
    mask = activeMask;
    for (int index = 0; index < analysisSourceCount; ++index)
    {
        detectors[static_cast<size_t>(index)].configure(
            configurations[static_cast<size_t>(index)]);
        if ((newlyActive & (1u << index)) != 0)
            detectors[static_cast<size_t>(index)].reset();
    }
}

void AnalysisSourceBank::reset() noexcept
{
    for (auto& detector : detectors) detector.reset();
    blockClipped.fill(false);
    conditionedChannelCounts.fill(0);
    blockSignalPresent.fill(false);
    conditionedSampleCount = 0;
}

void AnalysisSourceBank::processSample(
    const float* const* inputChannels, int inputChannelCount,
    const float* const* sidechainChannels, int sidechainChannelCount,
    int sampleIndex) noexcept
{
    if (mask == 0) return;
    for (int index = 0; index < analysisSourceCount; ++index)
    {
        if (!isActive(index)) continue;
        const auto& source = configurations[static_cast<size_t>(index)];
        if (!source.runtimeAvailable) continue;
        if (source.tap == AudioTap::mainInput)
            detectors[static_cast<size_t>(index)].processSample(
                inputChannels, inputChannelCount, sampleIndex);
        else
            detectors[static_cast<size_t>(index)].processSample(
                sidechainChannels, sidechainChannelCount, sampleIndex);
        auto& detector = detectors[static_cast<std::size_t>(index)];
        const auto capture = (captureMask & (1u << index)) != 0;
        const auto conditionedChannels = detector.conditionedChannelCount();
        conditionedChannelCounts[static_cast<std::size_t>(index)] = conditionedChannels;
        if (sampleIndex >= 0 && sampleIndex < conditionedSampleCount)
            for (int channel = 0; channel < conditionedChannels; ++channel)
            {
                const auto sample = detector.conditionedSample(channel);
                if (capture)
                    conditionedBuffers[static_cast<std::size_t>(index)].setSample(
                        channel, sampleIndex, sample);
                blockSignalPresent[static_cast<std::size_t>(index)] =
                    blockSignalPresent[static_cast<std::size_t>(index)]
                    || std::abs(sample) > 1.0e-6f;
            }
        blockClipped[static_cast<size_t>(index)] =
            blockClipped[static_cast<size_t>(index)]
            || detector.clipped();
        if (capture && sampleIndex >= 0 && sampleIndex < conditionedSampleCount)
        {
            controlBuffers[static_cast<std::size_t>(index)].setSample(
                0, sampleIndex, detector.value());
            if (source.detector.gate.enabled)
                activityBuffers[static_cast<std::size_t>(index)].setSample(
                    0, sampleIndex, detector.activityGain());
        }
    }
}

float AnalysisSourceBank::value(int index) const noexcept
{
    return isActive(index)
        ? detectors[static_cast<size_t>(index)].value() : 0.0f;
}

bool AnalysisSourceBank::isActive(int index) const noexcept
{
    return index >= 0 && index < analysisSourceCount && (mask & (1u << index)) != 0;
}

bool AnalysisSourceBank::clipped(int index) const noexcept
{
    return isActive(index) && blockClipped[static_cast<std::size_t>(index)];
}

int AnalysisSourceBank::analysisDelaySamples(int index) const noexcept
{
    return isActive(index)
        ? detectors[static_cast<std::size_t>(index)].analysisDelaySamples() : 0;
}

std::uint64_t AnalysisSourceBank::spectralTransformCount(int index) const noexcept
{
    return index >= 0 && index < analysisSourceCount
        ? detectors[static_cast<std::size_t>(index)].spectralTransformCount() : 0;
}

ConditionedAudioView AnalysisSourceBank::conditionedAudio(int index) const noexcept
{
    ConditionedAudioView result;
    if (!isActive(index) || index < 0 || index >= analysisSourceCount
        || (captureMask & (1u << index)) == 0
        || conditionedSampleCount <= 0)
        return result;
    const auto channels = conditionedChannelCounts[static_cast<std::size_t>(index)];
    if (channels <= 0) return result;
    const auto& buffer = conditionedBuffers[static_cast<std::size_t>(index)];
    result.channelCount = channels;
    result.sampleCount = conditionedSampleCount;
    for (int channel = 0; channel < channels; ++channel)
        result.channels[static_cast<std::size_t>(channel)] = buffer.getReadPointer(channel);
    return result;
}

ControlSignalView AnalysisSourceBank::controlSignal(int index) const noexcept
{
    if (!isActive(index) || index < 0 || index >= analysisSourceCount
        || (captureMask & (1u << index)) == 0
        || conditionedSampleCount <= 0)
        return {};
    return { controlBuffers[static_cast<std::size_t>(index)].getReadPointer(0),
             conditionedSampleCount };
}

ControlSignalView AnalysisSourceBank::activitySignal(int index) const noexcept
{
    if (!isActive(index) || index < 0 || index >= analysisSourceCount
        || (captureMask & (1u << index)) == 0
        || !configurations[static_cast<std::size_t>(index)].detector.gate.enabled
        || conditionedSampleCount <= 0)
        return {};
    return { activityBuffers[static_cast<std::size_t>(index)].getReadPointer(0),
             conditionedSampleCount };
}

bool AnalysisSourceBank::signalPresent(int index) const noexcept
{
    return isActive(index) && index >= 0 && index < analysisSourceCount
        && blockSignalPresent[static_cast<std::size_t>(index)];
}

void RandomHoldSource::prepare(double sampleRate) noexcept
{
    rate = sampleRate > 0.0 ? sampleRate : 44100.0;
    reset();
}

void RandomHoldSource::configure(const CompiledRandomHold& next, bool nextActive) noexcept
{
    const auto seedChanged = config.seed != next.seed;
    const auto retriggerChanged = config.retrigger != next.retrigger;
    const auto newlyActive = nextActive && !active;
    config = next;
    active = nextActive;
    // Rate, sync division and slew are continuous controls. Preserve the
    // random phase when they are automated so editing them cannot replay the
    // first seeded value or introduce an avoidable discontinuity.
    // Changing the seed/retrigger policy, or activating a source, deliberately
    // starts a new deterministic sequence.
    if (seedChanged || retriggerChanged || newlyActive) reset();
}

void RandomHoldSource::reset() noexcept
{
    internalPosition = 0.0;
    currentValue = valueForStep(config.seed, 0);
}

float RandomHoldSource::valueForStep(std::uint64_t seed, std::int64_t step) noexcept
{
    auto value = seed ^ (static_cast<std::uint64_t>(step) + 0x9e3779b97f4a7c15ull);
    value = (value ^ (value >> 30u)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27u)) * 0x94d049bb133111ebull;
    value ^= value >> 31u;
    return static_cast<float>((value >> 40u) * (1.0 / 16777215.0));
}

double RandomHoldSource::positionForSample(const TransportContext* transport,
                                           int sampleOffset,
                                           double& increment) noexcept
{
    const auto validTempo = transport != nullptr && transport->bpmValid
                         && std::isfinite(transport->bpm) && transport->bpm > 0.0;
    if (config.rateMode == RateMode::freeHz)
        increment = static_cast<double>(config.rateHz) / rate;
    else
    {
        const auto bpm = validTempo ? transport->bpm : 120.0;
        increment = bpm / (60.0 * syncDivisionQuarterNotes(config.syncDivision) * rate);
    }

    if (config.retrigger == RetriggerMode::transport && transport != nullptr)
    {
        if (config.rateMode == RateMode::freeHz && transport->samplePositionValid)
        {
            const auto sample = static_cast<double>(transport->blockStartSample)
                              + static_cast<double>(sampleOffset);
            const auto position = sample * static_cast<double>(config.rateHz) / rate;
            internalPosition = position + increment;
            return position;
        }
        if (config.rateMode == RateMode::tempoSync && transport->ppqPositionValid
            && validTempo && std::isfinite(transport->blockStartPpq))
        {
            const auto ppq = transport->blockStartPpq
                           + static_cast<double>(sampleOffset) * transport->bpm
                               / (60.0 * rate);
            const auto position = ppq / syncDivisionQuarterNotes(config.syncDivision);
            internalPosition = position + increment;
            return position;
        }
    }

    const auto position = internalPosition;
    internalPosition += increment;
    return position;
}

float RandomHoldSource::processSample(const TransportContext* transport,
                                      int sampleOffset) noexcept
{
    if (!active || !config.runtimeAvailable) return 0.0f;
    double increment = 0.0;
    const auto position = positionForSample(transport, sampleOffset, increment);
    const auto floored = std::floor(position);
    std::int64_t step = 0;
    if (floored <= static_cast<double>(std::numeric_limits<std::int64_t>::min()))
        step = std::numeric_limits<std::int64_t>::min();
    else if (floored >= static_cast<double>(std::numeric_limits<std::int64_t>::max()))
        step = std::numeric_limits<std::int64_t>::max();
    else
        step = static_cast<std::int64_t>(floored);
    const auto phase = static_cast<float>(position - floored);
    const auto current = valueForStep(config.seed, step);
    // SLEW is a fraction of the current hold period spent transitioning from
    // the current random value to the next one, not an absolute time in ms.
    if (config.slew <= 0.0f)
        currentValue = current;
    else
    {
        const auto transition = clamp01((phase - (1.0f - config.slew)) / config.slew);
        const auto smooth = transition * transition * (3.0f - 2.0f * transition);
        const auto nextStep = step == std::numeric_limits<std::int64_t>::max()
            ? std::numeric_limits<std::int64_t>::min() : step + 1;
        currentValue = current + smooth * (valueForStep(config.seed, nextStep) - current);
    }
    return currentValue;
}

void MotionSource::prepare(double nextSampleRate) noexcept
{
    sampleRate = nextSampleRate > 0.0 ? nextSampleRate : 44100.0;
    reset();
}

void MotionSource::configure(const CompiledMotionSource& next, bool nextActive) noexcept
{
    const auto sequenceChanged = config.seed != next.seed
                              || config.laneSeedStride != next.laneSeedStride
                              || config.laneSeedXor != next.laneSeedXor
                              || config.seedOffset != next.seedOffset
                              || config.initialisation != next.initialisation
                              || config.initialPhase != next.initialPhase
                               || config.lanePhaseOffset != next.lanePhaseOffset
                               || config.retrigger != next.retrigger
                               || config.algorithm != next.algorithm
                               || config.adaptiveProfile != next.adaptiveProfile
                               || config.adaptiveComponent != next.adaptiveComponent
                               || config.adaptiveAmountLinearSmoothing
                                   != next.adaptiveAmountLinearSmoothing
                               || config.organicRateLaw != next.organicRateLaw
                               || config.organicBlendLaw != next.organicBlendLaw
                               || config.organicDriftRateAHz != next.organicDriftRateAHz
                               || config.organicDriftRateBHz != next.organicDriftRateBHz;
    const auto newlyActive = nextActive && !active;
    config = next;
    active = nextActive;
    if (sequenceChanged || newlyActive) reset();
}

void MotionSource::reset() noexcept
{
    internalPosition = 0.0;
    effectiveRate = 0.0f;
    effectiveReference = 0.0f;
    adaptiveAmountCurrent = 0.0f;
    adaptiveAmountTarget = 0.0f;
    adaptiveAmountLinearStep = 0.0f;
    adaptiveAmountLinearSamplesRemaining = 0;
    adaptiveControlCurrent = 0.0f;
    adaptiveControlHeld = 0.0f;
    referenceWasAvailable = false;
    adaptiveAmountReady = false;
    adaptiveControlReady = false;
    correlatedSlowOutputs.fill(0.0f);
    correlatedFastOutputs.fill(0.0f);
    for (auto& phases : componentInstabilityPhases) phases.fill(0.0f);
    for (int lane = 0; lane < 3; ++lane)
    {
        auto hash = static_cast<std::uint32_t>(config.seed)
                  ^ (static_cast<std::uint32_t>(lane) * 2654435761u);
        hash = ((hash >> 16u) ^ hash) * 0x45d9f3bu;
        hash = ((hash >> 16u) ^ hash) * 0x45d9f3bu;
        hash = (hash >> 16u) ^ hash;
        componentInstabilityTolerances[static_cast<std::size_t>(lane)] =
            static_cast<float>(hash & 0xffffu) / 32768.0f - 1.0f;
    }
    for (int stateIndex = 0; stateIndex <= maximumMotionLaneCount; ++stateIndex)
    {
        const auto lane = std::max(0, stateIndex - 1);
        auto& chaos = adaptiveChaosStates[static_cast<std::size_t>(stateIndex)];
        auto& fastChaos = adaptiveFastChaosStates[static_cast<std::size_t>(stateIndex)];
        const auto seedBase = adaptiveSeedForLane(lane);
        organicStates[static_cast<std::size_t>(stateIndex)].reset(
            static_cast<juce::int64>(seedBase), config.organicDriftRateAHz,
            config.organicDriftRateBHz);
        const auto composite = config.adaptiveComponent
                            == AdaptiveResponseComponent::composite;
        const auto slowSeed = composite
            ? (config.adaptiveProfile == AdaptiveResponseProfile::rhythmic
                ? seedBase + 0x11ull : seedBase ^ 0x5a17d15cull)
            : seedBase;
        const auto fastSeed = config.adaptiveProfile == AdaptiveResponseProfile::rhythmic
            ? seedBase + 0x2full : seedBase ^ 0x02f05a11ull;
        if (config.initialisation == MotionInitialisation::randomised)
        {
            chaos.resetRandomised(static_cast<juce::int64>(slowSeed));
            fastChaos.resetRandomised(static_cast<juce::int64>(fastSeed));
        }
        else
        {
            chaos.resetZeroToRandom(static_cast<juce::int64>(slowSeed));
            fastChaos.resetZeroToRandom(static_cast<juce::int64>(fastSeed));
        }
        auto phase = config.initialPhase + static_cast<float>(lane) * config.lanePhaseOffset;
        phase -= std::floor(phase);
        adaptiveTonePhases[static_cast<std::size_t>(stateIndex)] = phase;
        adaptiveToneRates[static_cast<std::size_t>(stateIndex)] = 0.0f;
        adaptiveDelayOffsets[static_cast<std::size_t>(stateIndex)] = 0.0f;
        adaptiveDelayOffsetReady[static_cast<std::size_t>(stateIndex)] = false;
    }
    if (config.algorithm == MotionAlgorithm::correlatedVariation)
    {
        constexpr std::array<std::uint64_t, 4> slowOffsets { 5, 11, 23, 37 };
        constexpr std::array<std::uint64_t, 4> fastOffsets { 41, 53, 67, 79 };
        for (int lane = 0; lane < 4; ++lane)
        {
            adaptiveChaosStates[static_cast<std::size_t>(lane + 1)].resetRandomised(
                static_cast<juce::int64>(config.seed + slowOffsets[static_cast<std::size_t>(lane)]));
            adaptiveFastChaosStates[static_cast<std::size_t>(lane + 1)].resetRandomised(
                static_cast<juce::int64>(config.seedOffset + fastOffsets[static_cast<std::size_t>(lane)]));
        }
    }
    for (int lane = 0; lane < maximumMotionLaneCount; ++lane)
        values[static_cast<std::size_t>(lane)] =
            config.algorithm == MotionAlgorithm::adaptiveChaos
                || config.algorithm == MotionAlgorithm::adaptiveTonal
                || config.algorithm == MotionAlgorithm::organicRandom
                || config.algorithm == MotionAlgorithm::correlatedVariation
                || config.algorithm == MotionAlgorithm::componentInstability
            ? 0.5f : kernelValue(lane, 0.0);
}

std::uint64_t MotionSource::adaptiveSeedForLane(int lane) const noexcept
{
    return ((config.seed + static_cast<std::uint64_t>(std::max(0, lane))
                         * config.laneSeedStride) ^ config.laneSeedXor)
         + config.seedOffset;
}

float MotionSource::advanceAdaptiveChaos(AdaptiveJitter::ChaosState& state,
                                         float rateHz, float amount) noexcept
{
    constexpr float maximumAbsoluteOutput = 1.3f;
    const auto output = advanceAdaptiveChaosRaw(state, rateHz, amount);
    return clamp01(0.5f + output / (2.0f * maximumAbsoluteOutput));
}

float MotionSource::advanceAdaptiveChaosRaw(AdaptiveJitter::ChaosState& state,
                                            float rateHz, float amount) noexcept
{
    constexpr float driftAmplitude = 0.3f;
    constexpr float twoPi = 6.283185307f;
    const auto period = static_cast<float>(sampleRate) / std::max(0.01f, rateHz);
    return AdaptiveJitter::advanceChaosEngine(state, period, clamp01(amount),
        static_cast<float>(sampleRate), driftAmplitude, twoPi);
}

float MotionSource::advanceAdaptiveTonal(int stateIndex, int harmonicLaneIndex,
                                         float rateHz) noexcept
{
    return clamp01(0.5f + 0.5f * advanceAdaptiveTonalRaw(
        stateIndex, harmonicLaneIndex, rateHz));
}

float MotionSource::advanceAdaptiveTonalRaw(int stateIndex, int harmonicLaneIndex,
                                            float rateHz) noexcept
{
    constexpr float twoPi = 6.283185307f;
    constexpr float smoothingTauSeconds = 0.006f;
    return AdaptiveJitter::advanceTonal(
        adaptiveTonePhases[static_cast<std::size_t>(stateIndex)],
        adaptiveToneRates[static_cast<std::size_t>(stateIndex)], rateHz,
        static_cast<float>(sampleRate), smoothingTauSeconds,
        (harmonicLaneIndex & 1) != 0,
        0.72f, 0.20f, 0.08f, 0.73f, 1.37f, 1.91f, 2.47f, twoPi);
}

float MotionSource::hashValue(std::uint64_t seed, std::int64_t step) noexcept
{
    auto value = seed ^ (static_cast<std::uint64_t>(step) + 0x9e3779b97f4a7c15ull);
    value = (value ^ (value >> 30u)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27u)) * 0x94d049bb133111ebull;
    value ^= value >> 31u;
    return static_cast<float>((value >> 40u) * (1.0 / 16777215.0));
}

float MotionSource::kernelValue(int lane, double position) const noexcept
{
    const auto laneSeed = config.seed
        ^ (0x9e3779b97f4a7c15ull * static_cast<std::uint64_t>(lane + 1));
    if (config.algorithm == MotionAlgorithm::staticRandom)
        return hashValue(laneSeed, 0);

    if (config.algorithm == MotionAlgorithm::adaptiveChaos
        || config.algorithm == MotionAlgorithm::adaptiveTonal
        || config.algorithm == MotionAlgorithm::organicRandom
        || config.algorithm == MotionAlgorithm::correlatedVariation
        || config.algorithm == MotionAlgorithm::componentInstability)
        return 0.5f;

    if (config.algorithm == MotionAlgorithm::smoothRandom)
    {
        const auto floored = std::floor(position);
        const auto step = static_cast<std::int64_t>(std::max(
            static_cast<double>(std::numeric_limits<std::int64_t>::min()),
            std::min(static_cast<double>(std::numeric_limits<std::int64_t>::max()), floored)));
        const auto current = hashValue(laneSeed, step);
        if (config.slew <= 0.0f) return current;
        const auto phase = static_cast<float>(position - floored);
        const auto transition = clamp01((phase - (1.0f - config.slew)) / config.slew);
        const auto smooth = transition * transition * (3.0f - 2.0f * transition);
        const auto nextStep = step == std::numeric_limits<std::int64_t>::max()
            ? std::numeric_limits<std::int64_t>::min() : step + 1;
        return current + smooth * (hashValue(laneSeed, nextStep) - current);
    }

    const auto phase = 2.0 * static_cast<double>(pi) * position
                     + 2.0 * static_cast<double>(pi) * hashValue(laneSeed, 17);
    if (config.algorithm == MotionAlgorithm::harmonic)
    {
        double value = 0.0;
        double weight = 0.0;
        for (int harmonic = 1; harmonic <= 5; ++harmonic)
        {
            const auto amplitude = 1.0 / static_cast<double>(harmonic);
            value += amplitude * std::sin(phase * harmonic
                + 2.0 * static_cast<double>(pi) * hashValue(laneSeed, harmonic + 31));
            weight += amplitude;
        }
        return clamp01(static_cast<float>(0.5 + 0.5 * value / weight));
    }

    constexpr std::array<double, 4> ratios { 1.0, 1.61803398875, 2.41421356237,
                                             3.14159265359 };
    constexpr std::array<double, 4> weights { 1.0, 0.55, 0.3, 0.15 };
    double value = 0.0;
    double weight = 0.0;
    for (int component = 0; component < 4; ++component)
    {
        value += weights[static_cast<std::size_t>(component)]
               * std::sin(phase * ratios[static_cast<std::size_t>(component)]
                   + 2.0 * static_cast<double>(pi) * hashValue(laneSeed, component + 71));
        weight += weights[static_cast<std::size_t>(component)];
    }
    return clamp01(static_cast<float>(0.5 + 0.5 * value / weight));
}

double MotionSource::positionForSample(const TransportContext* transport, int sampleOffset,
                                       double rateHz) noexcept
{
    const auto increment = rateHz / sampleRate;
    if (config.retrigger == RetriggerMode::transport && transport != nullptr
        && config.rateReference == MotionRateReference::none)
    {
        if (config.rateMode == RateMode::freeHz && transport->samplePositionValid)
        {
            const auto position = (static_cast<double>(transport->blockStartSample) + sampleOffset)
                                * rateHz / sampleRate;
            internalPosition = position + increment;
            return position;
        }
        if (config.rateMode == RateMode::tempoSync && transport->ppqPositionValid)
        {
            const auto bpm = transport->bpmValid && transport->bpm > 0.0
                ? transport->bpm : 120.0;
            const auto ppq = transport->blockStartPpq
                + static_cast<double>(sampleOffset) * bpm / (60.0 * sampleRate);
            const auto position = ppq / syncDivisionQuarterNotes(config.syncDivision);
            internalPosition = position + bpm
                / (60.0 * syncDivisionQuarterNotes(config.syncDivision) * sampleRate);
            return position;
        }
    }
    const auto position = internalPosition;
    internalPosition += increment;
    return position;
}

void MotionSource::processSample(const TransportContext* transport, int sampleOffset,
                                 float referenceValue, bool referenceAvailable,
                                 float rateControlValue,
                                 float amplitudeReferenceValue,
                                 bool amplitudeReferenceAvailable,
                                 const float* laneReferenceValues,
                                 std::uint16_t laneReferenceAvailableMask,
                                 float referencePeriodMilliseconds,
                                 bool referencePeriodAvailable,
                                 const float* lanePeriodMilliseconds,
                                 std::uint16_t lanePeriodAvailableMask) noexcept
{
    if (!active || !config.runtimeAvailable)
    {
        values.fill(0.0f);
        effectiveRate = 0.0f;
        effectiveReference = 0.0f;
        referenceWasAvailable = false;
        return;
    }

    effectiveReference = clamp01(referenceValue);
    referenceWasAvailable = referenceAvailable
                         && config.rateReference != MotionRateReference::none;

    double baseRate = config.rateHz;
    if (config.rateReference != MotionRateReference::none && referenceAvailable)
    {
        const auto curved = config.rateCurve.evaluate(effectiveReference);
        const auto minimum = std::max(0.01, static_cast<double>(config.minimumRateHz));
        const auto maximum = std::max(minimum, static_cast<double>(config.maximumRateHz));
        baseRate = std::exp(std::log(minimum) + curved * std::log(maximum / minimum));
    }
    else if (config.rateMode == RateMode::tempoSync)
    {
        const auto bpm = transport != nullptr && transport->bpmValid && transport->bpm > 0.0
            ? transport->bpm : 120.0;
        baseRate = bpm / (60.0 * syncDivisionQuarterNotes(config.syncDivision));
    }
    if (config.rateControl.kind == SourceKind::macro
        || config.rateControl.kind == SourceKind::midi)
        baseRate *= std::exp2((2.0 * config.rateControlCurve.evaluate(
                                  clamp01(rateControlValue)) - 1.0)
                             * config.rateControlDepthOctaves);
    effectiveRate = static_cast<float>(std::max(
        static_cast<double>(config.minimumRateHz),
        std::min(static_cast<double>(config.maximumRateHz), baseRate)));
    const auto referenceAmplitude = config.amplitudeReference != MotionRateReference::none
        && amplitudeReferenceAvailable
        ? clamp01(config.amplitudeReferenceCurve.evaluate(
            clamp01(amplitudeReferenceValue))) : 1.0f;
    const auto controlAmplitude = config.rateControl.kind == SourceKind::macro
        || config.rateControl.kind == SourceKind::midi
        ? clamp01(config.amplitudeControlCurve.evaluate(clamp01(rateControlValue))) : 1.0f;
    const auto amplitude = config.amplitudeCombine == MotionAmplitudeCombine::add
        ? clamp01(referenceAmplitude + controlAmplitude)
        : referenceAmplitude * controlAmplitude;

    if (config.algorithm == MotionAlgorithm::organicRandom)
    {
        values.fill(0.5f);
        const auto target = clamp01(rateControlValue);
        if (!adaptiveControlReady)
        {
            adaptiveControlCurrent = 0.0f;
            adaptiveControlReady = true;
        }
        if (config.adaptiveControlSmoothingSeconds <= 0.0f)
            adaptiveControlCurrent = target;
        else
        {
            const auto coefficient = std::exp(-1.0f / (static_cast<float>(sampleRate)
                * config.adaptiveControlSmoothingSeconds));
            adaptiveControlCurrent += (target - adaptiveControlCurrent) * (1.0f - coefficient);
        }
        const auto amount = clamp01(adaptiveControlCurrent);
        adaptiveAmountCurrent = amount;
        if (amount <= 1.0e-6f)
        {
            effectiveRate = 0.0f;
            return;
        }

        const auto smoothStep = [](float value) noexcept
        {
            const auto t = clamp01(value);
            return t * t * (3.0f - 2.0f * t);
        };
        const auto high = smoothStep((amount - 0.55f) / 0.45f);
        const auto finalShape = smoothStep((amount - 0.80f) / 0.20f);
        const auto rapidShape = smoothStep((amount - 0.25f) / 0.75f);
        auto laneMask = config.activeLaneMask;
        if (laneMask == 0) laneMask = 1;
        effectiveRate = 0.0f;
        for (int lane = 0; lane < maximumMotionLaneCount; ++lane)
        {
            if ((laneMask & (1u << lane)) == 0) continue;
            const auto laneIndex = config.lanePolicy == MotionLanePolicy::linked ? 0
                : config.lanePolicy == MotionLanePolicy::stereo ? lane % 2 : lane;
            const auto stateIndex = laneIndex + 1;
            auto& state = organicStates[static_cast<std::size_t>(stateIndex)];
            float slowA = state.driftRateHzA * config.organicSlowRateMultiplier;
            float slowB = state.driftRateHzB * config.organicSlowRateMultiplier;
            float fastRate = (config.organicFastRateBaseHz
                + config.organicFastRateRangeHz * amount * amount)
                * config.organicFastRateMultiplier
                + config.organicFastRateExtraHz * rapidShape;

            if (config.organicRateLaw == OrganicRateLaw::adaptivePeriod)
            {
                const auto rawPeriodMs = lanePeriodMilliseconds != nullptr
                    && (lanePeriodAvailableMask & (1u << laneIndex)) != 0
                    ? lanePeriodMilliseconds[laneIndex]
                    : referencePeriodAvailable ? referencePeriodMilliseconds : 1.0f;
                const auto delayMs = std::max(0.05f, rawPeriodMs);
                const auto shortness = clamp01(std::log2(500.0f / delayMs)
                    / std::log2(500.0f / 8.0f));
                const auto longness = clamp01(std::log2(delayMs / 250.0f)
                    / std::log2(4000.0f / 250.0f));
                const auto driftRate = juce::jlimit(0.03f, 2.0f,
                    (0.08f + (1.20f - 0.08f) * amount)
                    * (1.0f - 0.65f * longness)
                    * (1.0f + 0.10f * shortness));
                slowA = driftRate * config.organicSlowRateMultiplier
                    * juce::jmax(0.1f, state.driftRateHzA / 0.10f);
                slowB = driftRate * config.organicSlowRateMultiplier
                    * juce::jmax(0.1f, state.driftRateHzB / 0.10f);
                fastRate = juce::jlimit(2.0f, 7000.0f,
                    (4.0f + (130.0f - 4.0f) * amount)
                    * std::pow(250.0f / delayMs, 0.90f)
                    * (1.0f + 0.08f * high))
                    * config.organicFastRateMultiplier;
            }

            float blend = high * config.organicMaximumBlend;
            if (config.organicBlendLaw == OrganicBlendLaw::finalControl)
                blend = finalShape * config.organicMaximumBlend;
            else if (config.organicBlendLaw == OrganicBlendLaw::layeredControl)
                blend = juce::jmin(config.organicMaximumBlend,
                    juce::jmax(finalShape * 0.80f, rapidShape * 0.70f));
            const auto output = state.advance(static_cast<float>(sampleRate),
                slowA, slowB, fastRate, blend, config.organicMaximumFastRateHz,
                config.organicMaximumBlend);
            values[static_cast<std::size_t>(lane)] = clamp01(0.5f + 0.5f * output * amplitude);
            if (lane == 0) effectiveRate = fastRate;
        }
        return;
    }

    if (config.algorithm == MotionAlgorithm::correlatedVariation)
    {
        const auto target = clamp01(rateControlValue);
        const auto coefficient = config.adaptiveControlSmoothingSeconds <= 0.0f
            ? 0.0f : std::exp(-1.0f / (static_cast<float>(sampleRate)
                * config.adaptiveControlSmoothingSeconds));
        adaptiveControlCurrent += (target - adaptiveControlCurrent) * (1.0f - coefficient);
        adaptiveControlReady = true;
        const auto amount = clamp01(adaptiveControlCurrent);
        adaptiveAmountCurrent = amount;
        if (target <= 0.0001f && amount <= 0.0001f)
        {
            values.fill(0.5f);
            adaptiveControlCurrent = 0.0f;
            adaptiveControlReady = false;
            effectiveRate = 0.0f;
            return;
        }

        const auto smoothStep = [](float value) noexcept
        {
            const auto t = clamp01(value);
            return t * t * (3.0f - 2.0f * t);
        };
        const auto depth = amount * std::sqrt(amount);
        const auto highRate = smoothStep((amount - 0.55f) / 0.45f);
        const auto rateScale = 0.70f + depth * 1.15f + highRate * 4.0f;
        const auto fastNorm = smoothStep((amount - 0.65f) / 0.35f);
        constexpr std::array<float, 4> slowBaseRates { 0.31f, 0.19f, 0.37f, 0.29f };
        constexpr std::array<float, 4> fastBaseRates { 2.1f, 2.0f, 2.4f, 2.2f };
        constexpr std::array<float, 4> fastRanges { 7.9f, 8.0f, 7.6f, 7.8f };
        for (int lane = 0; lane < 4; ++lane)
        {
            correlatedSlowOutputs[static_cast<std::size_t>(lane)] = advanceAdaptiveChaosRaw(
                adaptiveChaosStates[static_cast<std::size_t>(lane + 1)],
                slowBaseRates[static_cast<std::size_t>(lane)] * rateScale, depth);
            if (fastNorm > 0.0f)
                correlatedFastOutputs[static_cast<std::size_t>(lane)] = advanceAdaptiveChaosRaw(
                    adaptiveFastChaosStates[static_cast<std::size_t>(lane + 1)],
                    fastBaseRates[static_cast<std::size_t>(lane)]
                        + fastRanges[static_cast<std::size_t>(lane)] * fastNorm, depth);
        }
        const auto lane = [](float value) noexcept { return juce::jlimit(-1.0f, 1.0f, value); };
        const auto fastMix = 0.40f * fastNorm;
        const auto correlated = [&](int local) noexcept
        {
            const auto slow = lane(lane(correlatedSlowOutputs[0]) * 0.70f
                                 + lane(correlatedSlowOutputs[static_cast<std::size_t>(local)]) * 0.30f);
            const auto fast = lane(lane(correlatedFastOutputs[0]) * 0.70f
                                 + lane(correlatedFastOutputs[static_cast<std::size_t>(local)]) * 0.30f);
            return lane(slow * (1.0f - fastMix) + fast * fastMix) * depth;
        };
        values.fill(0.5f);
        values[0] = clamp01(0.5f + 0.5f * correlated(1));
        values[1] = clamp01(0.5f + 0.5f * correlated(2));
        values[2] = clamp01(0.5f + 0.5f * correlated(3));
        effectiveRate = slowBaseRates[0] * rateScale;
        return;
    }

    if (config.algorithm == MotionAlgorithm::componentInstability)
    {
        const auto target = clamp01(rateControlValue);
        const auto exponent = -2.0f * juce::MathConstants<float>::pi * 11.0f
                            / static_cast<float>(sampleRate);
        const auto padeNumerator = 1680.0f + exponent
            * (840.0f + exponent * (180.0f + exponent * 20.0f));
        const auto padeDenominator = 1680.0f + exponent
            * (-840.0f + exponent * (180.0f - exponent * 20.0f));
        const auto coefficient = padeNumerator / padeDenominator;
        adaptiveControlCurrent += (target - adaptiveControlCurrent) * (1.0f - coefficient);
        adaptiveControlReady = true;
        const auto amount = clamp01(adaptiveControlCurrent);
        adaptiveAmountCurrent = amount;
        values.fill(0.5f);
        values[3] = target;
        const auto componentMask = static_cast<std::uint16_t>(config.activeLaneMask & 0x7u);
        if (componentMask == 0)
        {
            effectiveRate = amount > 0.001f ? 0.03f + amount * 0.12f : 0.0f;
            return;
        }
        if (amount <= 0.001f)
        {
            effectiveRate = 0.0f;
            return;
        }

        const auto smoothStep = [](float value) noexcept
        {
            const auto t = clamp01(value);
            return t * t * (3.0f - 2.0f * t);
        };
        const auto instabilityRate = 0.03f + amount * 0.12f;
        constexpr std::array<float, 3> laneRates { 1.0f, 0.57f, 1.43f };
        constexpr std::array<float, 3> phaseRates { 1.0f, 0.7937f, 0.6180f };
        const auto dynamicWeight = 0.30f + 0.12f
            * smoothStep((amount - 0.15f) / 0.85f);
        const auto staticWeight = 1.0f - dynamicWeight;
        const auto ceilingScale = 1.0f + amount;

        for (int lane = 0; lane < 3; ++lane)
        {
            if ((componentMask & (1u << lane)) == 0) continue;
            auto& phases = componentInstabilityPhases[static_cast<std::size_t>(lane)];
            for (int phase = 0; phase < 3; ++phase)
            {
                phases[static_cast<std::size_t>(phase)] += instabilityRate
                    * laneRates[static_cast<std::size_t>(lane)]
                    * phaseRates[static_cast<std::size_t>(phase)]
                    / static_cast<float>(sampleRate);
                if (phases[static_cast<std::size_t>(phase)] >= 1.0f)
                    phases[static_cast<std::size_t>(phase)] -= 1.0f;
            }
            const auto drift = std::sin(phases[0] * 2.0f * juce::MathConstants<float>::pi) * 0.5f
                             + std::sin(phases[1] * 2.0f * juce::MathConstants<float>::pi) * 0.3f
                             + std::sin(phases[2] * 2.0f * juce::MathConstants<float>::pi) * 0.2f;
            const auto combined = (componentInstabilityTolerances[static_cast<std::size_t>(lane)]
                                  * staticWeight + drift * dynamicWeight) * amount;
            float normalised = combined;
            if (lane == 0 || lane == 2)
                normalised *= 0.5f * ceilingScale;
            values[static_cast<std::size_t>(lane)] = clamp01(0.5f + 0.5f * normalised);
        }
        effectiveRate = instabilityRate;
        return;
    }

    if (config.adaptiveProfile != AdaptiveResponseProfile::none)
    {
        values.fill(0.5f);
        const auto controlTarget = clamp01(rateControlValue);
        if (!adaptiveControlReady)
        {
            adaptiveControlCurrent = controlTarget;
            adaptiveControlReady = true;
        }
        else if (config.adaptiveControlSmoothingSeconds <= 0.0f)
            adaptiveControlCurrent = controlTarget;
        else
        {
            const auto coefficient = std::exp(-1.0f / (static_cast<float>(sampleRate)
                * config.adaptiveControlSmoothingSeconds));
            adaptiveControlCurrent += (controlTarget - adaptiveControlCurrent)
                * (1.0f - coefficient);
        }
        if (sampleOffset == 0 || !adaptiveControlReady)
            adaptiveControlHeld = adaptiveControlCurrent;
        const auto amountTarget = config.adaptiveControlSmoothingSeconds > 0.0f
            ? adaptiveControlHeld : adaptiveControlCurrent;
        if (config.adaptiveAmountLinearSmoothing)
        {
            if (!adaptiveAmountReady || amountTarget != adaptiveAmountTarget)
            {
                adaptiveAmountTarget = amountTarget;
                adaptiveAmountLinearSamplesRemaining = std::max(1, static_cast<int>(
                    std::round(sampleRate * config.adaptiveAmountSmoothingSeconds)));
                adaptiveAmountLinearStep = (adaptiveAmountTarget - adaptiveAmountCurrent)
                    / static_cast<float>(adaptiveAmountLinearSamplesRemaining);
                adaptiveAmountReady = true;
            }
            if (adaptiveAmountLinearSamplesRemaining > 0)
            {
                adaptiveAmountCurrent += adaptiveAmountLinearStep;
                if (--adaptiveAmountLinearSamplesRemaining == 0)
                    adaptiveAmountCurrent = adaptiveAmountTarget;
            }
        }
        else if (!adaptiveAmountReady)
            adaptiveAmountReady = true;
        else if (config.adaptiveAmountSmoothingSeconds <= 0.0f)
            adaptiveAmountCurrent = amountTarget;
        else
        {
            const auto coefficient = std::exp(-1.0f / (static_cast<float>(sampleRate)
                * config.adaptiveAmountSmoothingSeconds));
            adaptiveAmountCurrent += (amountTarget - adaptiveAmountCurrent)
                * (1.0f - coefficient);
        }
        if (controlTarget <= 1.0e-6f && amountTarget <= 1.0e-6f
            && adaptiveAmountCurrent <= 1.0e-6f)
        {
            adaptiveAmountCurrent = 0.0f;
            adaptiveAmountReady = false;
            adaptiveDelayOffsets.fill(0.0f);
            adaptiveDelayOffsetReady.fill(false);
            effectiveRate = 0.0f;
            return;
        }
        const auto referenceMinimumMs = std::max(0.001f,
            config.adaptiveReferenceMinimumMs);
        const auto referenceMaximumMs = std::max(referenceMinimumMs,
            config.adaptiveReferenceMaximumMs);
        const auto rateMinimumMs = std::max(0.001f, config.adaptiveRateMinimumMs);
        const auto rateMaximumMs = std::max(rateMinimumMs,
            config.adaptiveRateMaximumMs);
        const AdaptiveJitter::ResponseConfig responseConfig {
            config.adaptiveProfile == AdaptiveResponseProfile::rhythmic
                ? AdaptiveJitter::ResponseProfile::rhythmic
                : AdaptiveJitter::ResponseProfile::standard,
            config.adaptiveProfile == AdaptiveResponseProfile::rhythmic ? 0.16f : 0.22f,
            config.adaptiveProfile == AdaptiveResponseProfile::rhythmic ? 0.64f : 0.78f,
            config.adaptiveProfile == AdaptiveResponseProfile::rhythmic
        };
        auto laneMask = config.activeLaneMask;
        if (laneMask == 0) laneMask = 1;
        effectiveRate = 0.0f;
        for (int lane = 0; lane < maximumMotionLaneCount; ++lane)
        {
            if ((laneMask & (1u << lane)) == 0) continue;
            const auto laneIndex = config.lanePolicy == MotionLanePolicy::linked ? 0
                : config.lanePolicy == MotionLanePolicy::stereo ? lane % 2 : lane;
            const auto laneReference = laneReferenceValues != nullptr
                && (laneReferenceAvailableMask & (1u << laneIndex)) != 0
                ? clamp01(laneReferenceValues[laneIndex]) : effectiveReference;
            const auto rawLaneReferencePeriodMs = lanePeriodMilliseconds != nullptr
                && (lanePeriodAvailableMask & (1u << laneIndex)) != 0
                ? std::max(0.001f, lanePeriodMilliseconds[laneIndex])
                : referencePeriodAvailable
                    ? std::max(0.001f, referencePeriodMilliseconds)
                    : referenceMinimumMs * std::pow(
                        referenceMaximumMs / referenceMinimumMs, 1.0f - laneReference);
            const auto laneReferencePeriodMs = juce::jlimit(referenceMinimumMs,
                referenceMaximumMs, rawLaneReferencePeriodMs);
            const auto laneLimitedRatePeriodMs = juce::jlimit(rateMinimumMs,
                rateMaximumMs, laneReferencePeriodMs);
            const auto laneRatePeriodMs = std::abs(config.adaptiveRateCompression - 1.0f)
                    <= std::numeric_limits<float>::epsilon()
                ? laneLimitedRatePeriodMs
                : rateMinimumMs * std::pow(laneLimitedRatePeriodMs / rateMinimumMs,
                    config.adaptiveRateCompression);
            const auto responseLaneIndex = laneIndex + config.adaptiveLaneOffset;
            const auto response = AdaptiveJitter::evaluateResponse(laneRatePeriodMs,
                laneReferencePeriodMs * 0.001f, adaptiveAmountCurrent,
                static_cast<float>(sampleRate), responseLaneIndex, responseConfig);
            float componentRate = response.driftRateHz;
            float componentWeight = response.driftWeight;
            if (config.adaptiveComponent == AdaptiveResponseComponent::flutter)
            {
                componentRate = response.flutterRateHz;
                componentWeight = response.flutterWeight;
            }
            else if (config.adaptiveComponent == AdaptiveResponseComponent::tonal)
            {
                componentRate = response.toneRateHz;
                componentWeight = response.toneWeight;
            }
            if (lane == 0) effectiveRate = componentRate;
            const auto stateIndex = laneIndex + 1;
            float raw = 0.0f;
            if (config.adaptiveComponent == AdaptiveResponseComponent::composite)
            {
                const auto slow = advanceAdaptiveChaos(
                    adaptiveChaosStates[static_cast<std::size_t>(stateIndex)],
                    response.driftRateHz, response.amountMapped);
                const auto fast = advanceAdaptiveChaos(
                    adaptiveFastChaosStates[static_cast<std::size_t>(stateIndex)],
                    response.flutterRateHz, response.amountMapped);
                const auto tonal = response.toneWeight > 1.0e-6f
                        && response.toneRateHz > 0.0f
                    ? advanceAdaptiveTonal(stateIndex,
                        responseLaneIndex, response.toneRateHz)
                    : (adaptiveToneRates[static_cast<std::size_t>(stateIndex)] = 0.0f,
                       0.5f);
                raw = (slow - 0.5f) * 2.6f * response.driftWeight
                    + (fast - 0.5f) * 2.6f * response.flutterWeight
                    + (tonal - 0.5f) * 2.0f * response.toneWeight;
                raw = juce::jlimit(-1.0f * (config.adaptiveProfile
                        == AdaptiveResponseProfile::rhythmic ? 1.25f : 1.3f),
                    config.adaptiveProfile == AdaptiveResponseProfile::rhythmic
                        ? 1.25f : 1.3f, raw);
                componentWeight = 1.0f;
            }
            else if (config.adaptiveComponent == AdaptiveResponseComponent::tonal)
            {
                const auto normalized = advanceAdaptiveTonal(stateIndex,
                    responseLaneIndex, componentRate);
                raw = (normalized - 0.5f) * 2.0f;
            }
            else
            {
                const auto normalized = advanceAdaptiveChaos(
                    adaptiveChaosStates[static_cast<std::size_t>(stateIndex)],
                    componentRate, response.amountMapped);
                raw = (normalized - 0.5f) * 2.6f;
            }
            const auto depth = config.adaptiveApplyDelayDepth
                ? response.delayDepthOct : 1.0f;
            const auto amountScale = config.adaptiveOutputAmountPower > 0.0f
                ? std::pow(adaptiveAmountCurrent, config.adaptiveOutputAmountPower) : 1.0f;
            auto output = raw * componentWeight * depth * config.adaptiveOutputScale
                        * amountScale * amplitude;
            if (config.adaptiveDelayOffsetSlew)
            {
                const auto baseDelaySamples = std::max(2.0f,
                    laneReferencePeriodMs * 0.001f * static_cast<float>(sampleRate));
                const auto targetOffset = baseDelaySamples * (std::exp2(output) - 1.0f);
                auto& offset = adaptiveDelayOffsets[static_cast<std::size_t>(stateIndex)];
                auto& ready = adaptiveDelayOffsetReady[static_cast<std::size_t>(stateIndex)];
                if (!ready)
                {
                    offset = targetOffset;
                    ready = true;
                }
                else
                {
                    const auto maximumStep = 0.12f + 0.78f * adaptiveAmountCurrent;
                    const auto delta = targetOffset - offset;
                    offset += maximumStep * std::tanh(delta / maximumStep);
                }
                output = std::log2(std::max(2.0f, baseDelaySamples + offset)
                    / baseDelaySamples);
            }
            values[static_cast<std::size_t>(lane)] = clamp01(0.5f + 0.5f * output);
        }
        return;
    }

    const auto position = positionForSample(transport, sampleOffset, effectiveRate);

    if (config.algorithm == MotionAlgorithm::adaptiveChaos
        || config.algorithm == MotionAlgorithm::adaptiveTonal
        || config.algorithm == MotionAlgorithm::correlatedVariation
        || config.algorithm == MotionAlgorithm::componentInstability)
    {
        values.fill(0.5f);
        const auto advance = [&](int stateIndex) noexcept
        {
            return config.algorithm == MotionAlgorithm::adaptiveChaos
                ? advanceAdaptiveChaos(
                    adaptiveChaosStates[static_cast<std::size_t>(stateIndex)],
                    effectiveRate, rateControlValue)
                : advanceAdaptiveTonal(stateIndex, stateIndex - 1, effectiveRate);
        };
        const auto commonNeeded = config.correlation > 0.0f
                               || config.lanePolicy == MotionLanePolicy::linked;
        const auto common = commonNeeded ? advance(0) : 0.5f;
        auto laneMask = config.activeLaneMask;
        if (laneMask == 0) laneMask = 1;
        for (int lane = 0; lane < maximumMotionLaneCount; ++lane)
        {
            if ((laneMask & (1u << lane)) == 0) continue;
            const auto laneIndex = config.lanePolicy == MotionLanePolicy::linked ? 0
                : config.lanePolicy == MotionLanePolicy::stereo ? lane % 2 : lane;
            const auto local = config.lanePolicy == MotionLanePolicy::linked
                ? common : advance(laneIndex + 1);
            const auto mixed = config.correlation * common
                             + (1.0f - config.correlation) * local;
            values[static_cast<std::size_t>(lane)] = clamp01(
                0.5f + (mixed - 0.5f) * amplitude);
        }
        return;
    }

    const auto common = kernelValue(0, position);
    for (int lane = 0; lane < maximumMotionLaneCount; ++lane)
    {
        const auto laneIndex = config.lanePolicy == MotionLanePolicy::linked ? 0
            : config.lanePolicy == MotionLanePolicy::stereo ? lane % 2 : lane;
        const auto local = kernelValue(laneIndex + 1, position);
        const auto mixed = config.correlation * common
                         + (1.0f - config.correlation) * local;
        values[static_cast<std::size_t>(lane)] = clamp01(
            0.5f + (mixed - 0.5f) * amplitude);
    }
}

float MotionSource::value(int lane) const noexcept
{
    return active ? values[static_cast<std::size_t>(
        juce::jlimit(0, maximumMotionLaneCount - 1, lane))] : 0.0f;
}

void MidiEventBuffer::capture(const juce::MidiBuffer& midi, int numSamples) noexcept
{
    count = 0;
    dropped = 0;
    const auto maximumOffset = std::max(0, numSamples - 1);
    for (const auto metadata : midi)
    {
        const auto& message = metadata.getMessage();
        MidiEvent event;
        event.sampleOffset = std::max(0, std::min(maximumOffset, metadata.samplePosition));
        event.channel = static_cast<std::uint8_t>(std::max(1, message.getChannel()));
        bool supported = true;

        if (message.isAllNotesOff() || message.isAllSoundOff())
            event.type = MidiEventType::allNotesOff;
        else if (message.isNoteOn())
        {
            event.type = MidiEventType::noteOn;
            event.number = static_cast<std::uint8_t>(message.getNoteNumber());
            event.value = static_cast<std::uint16_t>(message.getVelocity());
        }
        else if (message.isNoteOff())
        {
            event.type = MidiEventType::noteOff;
            event.number = static_cast<std::uint8_t>(message.getNoteNumber());
            event.value = static_cast<std::uint16_t>(message.getVelocity());
        }
        else if (message.isController())
        {
            event.type = MidiEventType::controller;
            event.number = static_cast<std::uint8_t>(message.getControllerNumber());
            event.value = static_cast<std::uint16_t>(message.getControllerValue());
        }
        else if (message.isPitchWheel())
        {
            event.type = MidiEventType::pitchWheel;
            event.value = static_cast<std::uint16_t>(message.getPitchWheelValue());
        }
        else if (message.isChannelPressure())
        {
            event.type = MidiEventType::channelPressure;
            event.value = static_cast<std::uint16_t>(message.getChannelPressureValue());
        }
        else
            supported = false;

        if (!supported) continue;
        if (count >= maximumMidiEventCount)
        {
            ++dropped;
            continue;
        }
        events[static_cast<std::size_t>(count++)] = event;
    }
}

bool MidiSourceBank::acceptsChannel(const Slot& slot, int channel) noexcept
{
    return slot.config.channel == 0 || slot.config.channel == channel;
}

float MidiSourceBank::defaultValue(MidiSourceType type) noexcept
{
    return type == MidiSourceType::pitchBend ? 0.5f : 0.0f;
}

void MidiSourceBank::refreshHeldNote(Slot& slot) noexcept
{
    int selected = -1;
    std::uint64_t newest = 0;
    for (int note = 0; note < 128; ++note)
        if (slot.heldCounts[static_cast<std::size_t>(note)] > 0
            && (selected < 0 || slot.noteOrder[static_cast<std::size_t>(note)] > newest))
        {
            selected = note;
            newest = slot.noteOrder[static_cast<std::size_t>(note)];
        }
    slot.activeNote = selected;
    switch (slot.config.type)
    {
        case MidiSourceType::note:
            slot.target = selected >= 0 ? static_cast<float>(selected) / 127.0f : 0.0f;
            break;
        case MidiSourceType::velocity:
            slot.target = selected >= 0
                ? static_cast<float>(slot.velocities[static_cast<std::size_t>(selected)]) / 127.0f
                : 0.0f;
            break;
        case MidiSourceType::gate:
            slot.target = selected >= 0 ? 1.0f : 0.0f;
            break;
        default: break;
    }
}

void MidiSourceBank::prepare(double sampleRate) noexcept
{
    rate = sampleRate > 0.0 && std::isfinite(sampleRate) ? sampleRate : 44100.0;
    reset();
}

void MidiSourceBank::configure(
    const std::array<CompiledMidiSource, midiSourceCount>& configurations,
    std::uint32_t activeMask) noexcept
{
    for (int index = 0; index < midiSourceCount; ++index)
    {
        auto& slot = slots[static_cast<std::size_t>(index)];
        const auto& next = configurations[static_cast<std::size_t>(index)];
        const auto nextActive = (activeMask & (1u << (midiSourceFirstIndex + index))) != 0;
        const auto changed = slot.config.type != next.type
            || slot.config.channel != next.channel
            || slot.config.controller != next.controller
            || slot.config.smoothingSeconds != next.smoothingSeconds;
        const auto newlyActive = nextActive && !slot.active;
        slot.config = next;
        slot.active = nextActive;
        slot.step = next.smoothingSeconds <= 0.0f ? 1.0f
            : 1.0f - memoryForSeconds(rate, next.smoothingSeconds);
        if (changed || newlyActive)
        {
            slot.heldCounts.fill(0);
            slot.velocities.fill(0);
            slot.noteOrder.fill(0);
            slot.orderCounter = 0;
            slot.activeNote = -1;
            slot.current = slot.target = defaultValue(next.type);
            slot.initialised = true;
        }
    }
}

void MidiSourceBank::reset() noexcept
{
    for (auto& slot : slots)
    {
        slot.heldCounts.fill(0);
        slot.velocities.fill(0);
        slot.noteOrder.fill(0);
        slot.orderCounter = 0;
        slot.activeNote = -1;
        slot.current = slot.target = defaultValue(slot.config.type);
        slot.initialised = true;
    }
}

void MidiSourceBank::handleEvent(const MidiEvent& event) noexcept
{
    for (auto& slot : slots)
    {
        if (!slot.active || !slot.config.runtimeAvailable
            || !acceptsChannel(slot, event.channel))
            continue;

        const auto noteSource = slot.config.type == MidiSourceType::note
            || slot.config.type == MidiSourceType::velocity
            || slot.config.type == MidiSourceType::gate;
        if (noteSource)
        {
            if (event.type == MidiEventType::allNotesOff)
            {
                slot.heldCounts.fill(0);
                refreshHeldNote(slot);
            }
            else if (event.type == MidiEventType::noteOn && event.number < 128)
            {
                const auto note = static_cast<std::size_t>(event.number);
                if (slot.heldCounts[note] < 255) ++slot.heldCounts[note];
                slot.velocities[note] = static_cast<std::uint8_t>(
                    std::min<std::uint16_t>(127, event.value));
                slot.noteOrder[note] = ++slot.orderCounter;
                refreshHeldNote(slot);
            }
            else if (event.type == MidiEventType::noteOff && event.number < 128)
            {
                const auto note = static_cast<std::size_t>(event.number);
                if (slot.heldCounts[note] > 0) --slot.heldCounts[note];
                refreshHeldNote(slot);
            }
            continue;
        }

        if (slot.config.type == MidiSourceType::pitchBend
            && event.type == MidiEventType::pitchWheel)
            slot.target = clamp01(static_cast<float>(event.value) / 16383.0f);
        else if (slot.config.type == MidiSourceType::channelPressure
                 && event.type == MidiEventType::channelPressure)
            slot.target = clamp01(static_cast<float>(event.value) / 127.0f);
        else if ((slot.config.type == MidiSourceType::modWheel
                  || slot.config.type == MidiSourceType::controllerA
                  || slot.config.type == MidiSourceType::controllerB)
                 && event.type == MidiEventType::controller)
        {
            const auto controller = slot.config.type == MidiSourceType::modWheel
                ? 1 : slot.config.controller;
            if (event.number == controller)
                slot.target = clamp01(static_cast<float>(event.value) / 127.0f);
        }
    }
}

void MidiSourceBank::processSample() noexcept
{
    for (auto& slot : slots)
        if (slot.active && slot.config.runtimeAvailable)
            slot.current += slot.step * (slot.target - slot.current);
}

float MidiSourceBank::value(int index) const noexcept
{
    return index >= 0 && index < midiSourceCount
        ? clamp01(slots[static_cast<std::size_t>(index)].current) : 0.0f;
}

bool MidiSourceBank::isActive(int index) const noexcept
{
    return index >= 0 && index < midiSourceCount
        && slots[static_cast<std::size_t>(index)].active;
}

Resolver::Resolver() noexcept
{
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free,
                  "The modulation publication reader counter must be lock-free");
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free,
                  "The modulation runtime counters must be lock-free");
    for (auto& value : telemetryMacros) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetryBaseMacros) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetrySourceValues) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetrySourceAvailable) value.store(false, std::memory_order_relaxed);
    for (auto& value : telemetrySourceClipped) value.store(false, std::memory_order_relaxed);
    for (auto& value : telemetrySourceDelay) value.store(0, std::memory_order_relaxed);
    for (auto& value : telemetrySourceSignalState)
        value.store(static_cast<std::uint8_t>(SourceSignalState::inactive),
                    std::memory_order_relaxed);
    for (auto& source : telemetryMotionLanes)
        for (auto& value : source) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetryMotionRates) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetryMotionReferences) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetryMotionReferenceAvailable)
        value.store(false, std::memory_order_relaxed);
    for (auto& value : telemetryBase) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetryRaw) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetryTarget) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetryEffective) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : telemetryClamped) value.store(false, std::memory_order_relaxed);
    for (auto& value : runtimeStatusBlockCounts)
        value.store(0, std::memory_order_relaxed);
    for (auto& value : runtimeStatusSampleCounts)
        value.store(0, std::memory_order_relaxed);
}

void Resolver::prepare(double sampleRate, int maximumBlockSize,
                       float macroSmoothingSeconds) noexcept
{
    rate = sampleRate > 0.0 ? sampleRate : 44100.0;
    maxBlock = std::max(0, maximumBlockSize);
    macroStep = macroSmoothingSeconds <= 0.0f
              ? 1.0f
              : 1.0f - memoryForSeconds(rate, macroSmoothingSeconds);
    analysisSources.prepare(rate, maxBlock);
    randomHold.prepare(rate);
    for (auto& source : motionSources) source.prepare(rate);
    midiSources.prepare(rate);
    reset();
}

void Resolver::reset() noexcept
{
    analysisSources.reset();
    randomHold.reset();
    for (auto& source : motionSources) source.reset();
    midiSources.reset();
    macroBaseCurrent.fill(0.0f);
    macroCurrent.fill(0.0f);
    destinationCurrent.fill(0.0f);
    destinationInitialised.fill(false);
    activeAudioSignalRoutes.fill({});
    macroInitialised = false;
    configuredRevision = 0;
    appliedRealtimeAnalysisMask = 0;
    runtimeStatusSequence.store(0, std::memory_order_relaxed);
    runtimeStatusRevision.store(0, std::memory_order_relaxed);
    runtimeStatusConfiguredRoutes.store(0, std::memory_order_relaxed);
    runtimeStatusConfiguredSourceMask.store(0, std::memory_order_relaxed);
    runtimeStatusEffectiveAnalysisMask.store(0, std::memory_order_relaxed);
    runtimeStatusForcedAnalysisMask.store(0, std::memory_order_relaxed);
    runtimeStatusExecutionMode.store(
        static_cast<std::uint8_t>(ExecutionMode::unclassified),
        std::memory_order_relaxed);
    for (auto& value : runtimeStatusBlockCounts)
        value.store(0, std::memory_order_relaxed);
    for (auto& value : runtimeStatusSampleCounts)
        value.store(0, std::memory_order_relaxed);
}

bool Resolver::publishGraph(const CompiledGraph& source) noexcept
{
    const auto current = activeSlot.load(std::memory_order_acquire);
    for (int offset = 1; offset < publicationSlotCount; ++offset)
    {
        const auto candidate = (current + offset) % publicationSlotCount;
        if (slots[static_cast<std::size_t>(candidate)].readers.load(
                std::memory_order_acquire) != 0)
            continue;

        auto& graph = slots[static_cast<std::size_t>(candidate)].graph;
        graph = source;
        buildExecutionPlans(graph);
        graph.revision = nextRevision.fetch_add(1, std::memory_order_relaxed);
        activeSlot.store(candidate, std::memory_order_release);
        return true;
    }
    return false;
}

int Resolver::acquireActiveSlot() noexcept
{
    for (;;)
    {
        const auto index = activeSlot.load(std::memory_order_acquire);
        slots[static_cast<std::size_t>(index)].readers.fetch_add(1,
                                                                 std::memory_order_acquire);
        if (index == activeSlot.load(std::memory_order_acquire)) return index;
        slots[static_cast<std::size_t>(index)].readers.fetch_sub(1,
                                                                 std::memory_order_release);
    }
}

void Resolver::releaseSlot(int index) noexcept
{
    slots[static_cast<std::size_t>(index)].readers.fetch_sub(1,
                                                             std::memory_order_release);
}

void Resolver::applyGraphConfiguration(const CompiledGraph& graph) noexcept
{
    if (configuredRevision == graph.revision) return;
    analysisSources.configure(graph.analysisSources, graph.activeSourceMask);
    appliedRealtimeAnalysisMask = 0;
    randomHold.configure(graph.randomHold,
                         (graph.activeSourceMask & randomHoldSourceBit) != 0);
    for (int index = 0; index < additionalMotionSourceCount; ++index)
        motionSources[static_cast<std::size_t>(index)].configure(
            graph.motionSources[static_cast<std::size_t>(index)],
            (graph.activeSourceMask
                & (1u << (additionalMotionSourceFirstIndex + index))) != 0);
    midiSources.configure(graph.midiSources, graph.activeSourceMask);
    for (int index = 0; index < graph.destinationCount; ++index)
    {
        const auto seconds = graph.destinationSmoothingSeconds[static_cast<std::size_t>(index)];
        destinationStep[static_cast<std::size_t>(index)] = seconds <= 0.0f
            ? 1.0f : 1.0f - memoryForSeconds(rate, seconds);
    }
    configuredRevision = graph.revision;
}

float Resolver::sourceValue(const CompiledSource& source, Polarity polarity,
                            const CompiledGraph& graph,
                            bool sidechainAvailable, bool midiAvailable) const noexcept
{
    float value = 0.0f;
    float centre = 0.5f;
    switch (source.kind)
    {
        case SourceKind::macro:
            if (source.index < macroCount)
                value = macroCurrent[source.index];
            break;
        case SourceKind::analysis:
            if (source.index >= analysisSourceCount) return 0.0f;
            if (graph.analysisSources[source.index].tap == AudioTap::externalSidechain
                && !sidechainAvailable)
                return 0.0f;
            value = analysisSources.value(source.index);
            centre = graph.analysisSources[source.index].detector.bipolarCenter;
            break;
        case SourceKind::randomHold:
            value = randomHold.value();
            break;
        case SourceKind::motion:
            if (source.index >= additionalMotionSourceCount) return 0.0f;
            value = motionSources[source.index].value();
            break;
        case SourceKind::midi:
            if (!midiAvailable || source.index >= midiSourceCount) return 0.0f;
            value = midiSources.value(source.index);
            break;
        case SourceKind::none: return 1.0f;
        case SourceKind::unavailable: return 0.0f;
    }
    if (polarity == Polarity::bipolar && source.kind == SourceKind::analysis)
        value = centreNormalise(value, centre);
    return clamp01(value);
}

float Resolver::stepDestination(int index, float target,
                                DestinationTopology topology) noexcept
{
    auto& current = destinationCurrent[static_cast<std::size_t>(index)];
    auto& initialised = destinationInitialised[static_cast<std::size_t>(index)];
    if (!initialised)
    {
        current = target;
        initialised = true;
        return current;
    }
    auto delta = target - current;
    if (topology == DestinationTopology::circular)
        delta = std::remainder(delta, 1.0f);
    current += destinationStep[static_cast<std::size_t>(index)] * delta;
    if (topology == DestinationTopology::circular)
    {
        current -= std::floor(current);
        if (current >= 1.0f) current = 0.0f;
    }
    return current;
}

float Resolver::previewBaseDestinationFirstSample(int destination, float target,
                                                  DestinationTopology topology) const noexcept
{
    if (!juce::isPositiveAndBelow(destination, maxDestinationCount))
        return clamp01(target);
    const auto offset = static_cast<std::size_t>(destination);
    target = clamp01(target);
    if (!destinationInitialised[offset]) return target;
    auto delta = target - destinationCurrent[offset];
    if (topology == DestinationTopology::circular)
        delta = std::remainder(delta, 1.0f);
    auto result = destinationCurrent[offset] + destinationStep[offset] * delta;
    if (topology == DestinationTopology::circular)
    {
        result -= std::floor(result);
        if (result >= 1.0f) result = 0.0f;
    }
    return clamp01(result);
}

bool Resolver::routeFreeStateWouldAdvance(const CompiledGraph& graph,
                                          const ProcessBlock& block) const noexcept
{
    if (!macroInitialised) return true;
    for (int macro = 0; macro < macroCount; ++macro)
    {
        const auto target = clamp01(block.macroValues != nullptr
                                  ? block.macroValues[macro] : 0.0f);
        const auto current = macroBaseCurrent[static_cast<std::size_t>(macro)];
        if (current + macroStep * (target - current) != current) return true;
    }

    for (int destination = 0; destination < graph.destinationCount; ++destination)
    {
        const auto offset = static_cast<std::size_t>(destination);
        if (!destinationInitialised[offset]) return true;
        const auto target = clamp01(block.baseCoordinates != nullptr
                                  ? block.baseCoordinates[destination] : 0.0f);
        const auto current = destinationCurrent[offset];
        auto delta = target - current;
        if (graph.destinationTopologies[offset] == DestinationTopology::circular)
            delta = std::remainder(delta, 1.0f);
        auto next = current + destinationStep[offset] * delta;
        if (graph.destinationTopologies[offset] == DestinationTopology::circular)
        {
            next -= std::floor(next);
            if (next >= 1.0f) next = 0.0f;
        }
        if (next != current) return true;
    }
    return false;
}

void Resolver::publishRuntimeStatus(const ProcessStats& stats, int numSamples) noexcept
{
    const auto modeValue = static_cast<std::uint8_t>(stats.executionMode);
    if (modeValue > static_cast<std::uint8_t>(ExecutionMode::unclassified)
        && modeValue <= static_cast<std::uint8_t>(ExecutionMode::idleStable))
    {
        const auto index = static_cast<std::size_t>(modeValue - 1);
        runtimeStatusBlockCounts[index].fetch_add(1, std::memory_order_relaxed);
        runtimeStatusSampleCounts[index].fetch_add(
            static_cast<std::uint64_t>(juce::jmax(0, numSamples)),
            std::memory_order_relaxed);
    }

    runtimeStatusSequence.fetch_add(1, std::memory_order_acq_rel);
    runtimeStatusRevision.store(stats.graphRevision, std::memory_order_relaxed);
    runtimeStatusConfiguredRoutes.store(stats.configuredActiveRouteCount,
                                        std::memory_order_relaxed);
    runtimeStatusConfiguredSourceMask.store(stats.configuredSourceMask,
                                            std::memory_order_relaxed);
    runtimeStatusEffectiveAnalysisMask.store(stats.effectiveAnalysisMask,
                                             std::memory_order_relaxed);
    runtimeStatusForcedAnalysisMask.store(stats.forcedAnalysisMask,
                                          std::memory_order_relaxed);
    runtimeStatusExecutionMode.store(modeValue, std::memory_order_relaxed);
    runtimeStatusSequence.fetch_add(1, std::memory_order_release);
}

ProcessStats Resolver::processBlock(const ProcessBlock& block) noexcept
{
    ProcessStats stats;
    if (block.numSamples <= 0 || (maxBlock > 0 && block.numSamples > maxBlock))
        return stats;

    const auto slotIndex = acquireActiveSlot();
    const auto& graph = slots[static_cast<std::size_t>(slotIndex)].graph;
    applyGraphConfiguration(graph);
    const auto effectiveAnalysisMask = graph.activeSourceMask
                                     | block.forcedAnalysisSourceMask;
    const auto requestedRealtimeMask = block.overrideAnalysisSourceMask
                                     | block.forcedAnalysisSourceMask;
    if (requestedRealtimeMask != 0 || appliedRealtimeAnalysisMask != 0)
    {
        auto effectiveAnalysisSources = graph.analysisSources;
        if (block.analysisSourceOverrides != nullptr)
            for (int index = 0; index < analysisSourceCount; ++index)
                if ((block.overrideAnalysisSourceMask & (1u << index)) != 0)
                    effectiveAnalysisSources[static_cast<std::size_t>(index)] =
                        (*block.analysisSourceOverrides)[static_cast<std::size_t>(index)];
        analysisSources.configure(effectiveAnalysisSources, effectiveAnalysisMask);
        appliedRealtimeAnalysisMask = requestedRealtimeMask;
    }

    stats.graphRevision = graph.revision;
    stats.compiledRouteCount = graph.routeCount;
    stats.configuredActiveRouteCount = graph.configuredActiveRouteCount;
    stats.configuredSourceMask = graph.activeSourceMask;
    stats.effectiveAnalysisMask = effectiveAnalysisMask;
    stats.forcedAnalysisMask = block.forcedAnalysisSourceMask;
    stats.droppedMidiEventCount = block.droppedMidiEventCount;
    stats.sidechainAvailable = block.sidechainChannels != nullptr
                            && block.sidechainChannelCount > 0;
    const auto midiAvailable = block.midiInputAvailable;
    for (int index = 0; index < analysisSourceCount; ++index)
        if ((effectiveAnalysisMask & (1u << index)) != 0)
            ++stats.activeAnalysisSourceCount;
    for (int index = 0; index < motionSourceCount; ++index)
        if ((graph.activeSourceMask & (1u << (randomHoldSourceIndex + index))) != 0)
            ++stats.activeRandomSourceCount;
    for (int index = 0; index < midiSourceCount; ++index)
        if ((graph.activeSourceMask & (1u << (midiSourceFirstIndex + index))) != 0)
            ++stats.activeMidiSourceCount;
    const auto executionPlanIndex = (stats.sidechainAvailable ? 1 : 0)
                                  | (midiAvailable ? 2 : 0);
    const auto& executionPlan = graph.executionPlans[
        static_cast<std::size_t>(executionPlanIndex)];
    stats.activeRouteCount = executionPlan.activeRouteCount;
    stats.executionMode = (graph.configuredActiveRouteCount > 0
                           || graph.activeSourceMask != 0)
        ? ExecutionMode::full
        : block.forcedAnalysisSourceMask != 0
            ? ExecutionMode::analysisOnly
            : routeFreeStateWouldAdvance(graph, block)
                ? ExecutionMode::draining : ExecutionMode::idleStable;

    std::array<float, maxEvaluationCount> evaluations {};
    std::array<float, maxDestinationCount> lastBase {};
    std::array<float, maxDestinationCount> lastRaw {};
    std::array<float, maxDestinationCount> lastTarget {};
    std::array<float, maxDestinationCount> lastEffective {};
    std::array<bool, maxDestinationCount> lastClamped {};
    std::array<bool, maxDestinationCount> sparseUnroutedDestinations {};
    for (int destination = 0; destination < graph.destinationCount; ++destination)
    {
        const auto offset = static_cast<std::size_t>(destination);
        const auto begin = executionPlan.destinationOffsets[offset];
        const auto end = executionPlan.destinationOffsets[offset + 1];
        if (!graph.destinationSparseWhenUnrouted[offset] || begin != end)
            continue;
        sparseUnroutedDestinations[offset] = true;
        const auto base = clamp01(block.baseCoordinates != nullptr
                                ? block.baseCoordinates[destination] : 0.0f);
        destinationCurrent[offset] = base;
        destinationInitialised[offset] = true;
        lastBase[offset] = base;
        lastTarget[offset] = base;
        lastEffective[offset] = base;
        if (block.destinationOutputs != nullptr
            && block.destinationOutputs[destination] != nullptr)
            juce::FloatVectorOperations::fill(
                block.destinationOutputs[destination], base, block.numSamples);
    }
    analysisSources.beginBlock(block.numSamples,
        block.forcedAnalysisSourceMask | executionPlan.audioSignalCaptureMask);
    const auto analysisProcessingActive =
        (effectiveAnalysisMask & allAnalysisSourceBits) != 0;
    const auto randomProcessingActive =
        (graph.activeSourceMask & randomHoldSourceBit) != 0;
    const auto motionProcessingActive =
        (graph.activeSourceMask & (allMotionSourceBits & ~randomHoldSourceBit)) != 0;
    const auto midiProcessingActive = midiAvailable
        && (graph.activeSourceMask & allMidiSourceBits) != 0;
    int midiEventIndex = 0;
    while (midiEventIndex < block.midiEventCount
           && block.midiEvents != nullptr
           && block.midiEvents[midiEventIndex].sampleOffset < block.midiStartSample)
        ++midiEventIndex;

    const auto useLegacyFullLoop = stats.executionMode == ExecutionMode::full
                                || block.forceLegacyRouteFreePath;
    if (stats.executionMode == ExecutionMode::idleStable
        && !block.forceLegacyRouteFreePath)
    {
        macroCurrent = macroBaseCurrent;
        for (int destination = 0; destination < graph.destinationCount; ++destination)
        {
            const auto offset = static_cast<std::size_t>(destination);
            const auto base = clamp01(block.baseCoordinates != nullptr
                                    ? block.baseCoordinates[destination] : 0.0f);
            lastBase[offset] = base;
            lastRaw[offset] = 0.0f;
            lastTarget[offset] = base;
            lastEffective[offset] = destinationCurrent[offset];
            lastClamped[offset] = false;
        }
    }
    else if (!useLegacyFullLoop)
    {
        for (int sample = 0; sample < block.numSamples; ++sample)
        {
            if (analysisProcessingActive)
                analysisSources.processSample(
                    block.inputChannels, block.inputChannelCount,
                    stats.sidechainAvailable ? block.sidechainChannels : nullptr,
                    stats.sidechainAvailable ? block.sidechainChannelCount : 0,
                    sample);

            for (int macro = 0; macro < macroCount; ++macro)
            {
                const auto target = clamp01(block.macroValues != nullptr
                                          ? block.macroValues[macro] : 0.0f);
                auto& base = macroBaseCurrent[static_cast<std::size_t>(macro)];
                if (!macroInitialised) base = target;
                else base += macroStep * (target - base);
            }
            macroInitialised = true;
            macroCurrent = macroBaseCurrent;
            for (int destination = 0; destination < graph.destinationCount; ++destination)
            {
                const auto offset = static_cast<std::size_t>(destination);
                if (sparseUnroutedDestinations[offset]) continue;
                const auto base = clamp01(block.baseCoordinates != nullptr
                                        ? block.baseCoordinates[destination] : 0.0f);
                const auto effective = stepDestination(
                    destination, base, graph.destinationTopologies[offset]);
                if (block.destinationOutputs != nullptr
                    && block.destinationOutputs[destination] != nullptr)
                    block.destinationOutputs[destination][sample] = effective;
                if (sample == block.numSamples - 1)
                {
                    lastBase[offset] = base;
                    lastRaw[offset] = 0.0f;
                    lastTarget[offset] = base;
                    lastEffective[offset] = effective;
                    lastClamped[offset] = false;
                }
            }
        }
    }
    else for (int sample = 0; sample < block.numSamples; ++sample)
    {
        const auto absoluteSample = block.midiStartSample + sample;
        while (midiProcessingActive && block.midiEvents != nullptr
               && midiEventIndex < block.midiEventCount
               && block.midiEvents[midiEventIndex].sampleOffset == absoluteSample)
            midiSources.handleEvent(block.midiEvents[midiEventIndex++]);
        if (midiProcessingActive) midiSources.processSample();
        if (analysisProcessingActive)
            analysisSources.processSample(
                block.inputChannels, block.inputChannelCount,
                stats.sidechainAvailable ? block.sidechainChannels : nullptr,
                stats.sidechainAvailable ? block.sidechainChannelCount : 0,
                sample);
        if (randomProcessingActive) randomHold.processSample(block.transport, sample);

        for (int macro = 0; macro < macroCount; ++macro)
        {
            const auto target = clamp01(block.macroValues != nullptr
                                      ? block.macroValues[macro] : 0.0f);
            auto& base = macroBaseCurrent[static_cast<std::size_t>(macro)];
            if (!macroInitialised) base = target;
            else base += macroStep * (target - base);
        }
        macroInitialised = true;
        if (motionProcessingActive)
            for (int motion = 0; motion < additionalMotionSourceCount; ++motion)
            {
                const auto& compiled = graph.motionSources[static_cast<std::size_t>(motion)];
                const auto referenceOrdinal = static_cast<int>(compiled.rateReference) - 1;
                const auto referenceAvailable = referenceOrdinal >= 0
                    && (block.motionReferenceAvailableMask & (1u << referenceOrdinal)) != 0;
                const auto reference = referenceAvailable
                    ? (block.motionReferenceSignals[static_cast<std::size_t>(referenceOrdinal)] != nullptr
                        ? block.motionReferenceSignals[static_cast<std::size_t>(referenceOrdinal)][sample]
                        : block.motionReferences[static_cast<std::size_t>(referenceOrdinal)])
                    : 0.0f;
                const auto amplitudeReferenceOrdinal =
                    static_cast<int>(compiled.amplitudeReference) - 1;
                const auto amplitudeReferenceAvailable = amplitudeReferenceOrdinal >= 0
                    && (block.motionReferenceAvailableMask
                        & (1u << amplitudeReferenceOrdinal)) != 0;
                const auto amplitudeReference = amplitudeReferenceAvailable
                    ? (block.motionReferenceSignals[static_cast<std::size_t>(
                            amplitudeReferenceOrdinal)] != nullptr
                        ? block.motionReferenceSignals[static_cast<std::size_t>(
                            amplitudeReferenceOrdinal)][sample]
                        : block.motionReferences[static_cast<std::size_t>(
                            amplitudeReferenceOrdinal)])
                    : 0.0f;
                auto rateControl = 0.5f;
                // General RATE control uses the smoothed Macro before routes target it.
                // Adaptive response profiles own their documented amount smoother and
                // therefore consume the raw host target to avoid a second time constant.
                if (compiled.rateControl.kind == SourceKind::macro
                    && compiled.rateControl.index < macroCount)
                    rateControl = compiled.adaptiveProfile != AdaptiveResponseProfile::none
                        && block.macroValues != nullptr
                        ? clamp01(block.macroValues[compiled.rateControl.index])
                        : macroBaseCurrent[compiled.rateControl.index];
                else if (compiled.rateControl.kind == SourceKind::midi
                         && compiled.rateControl.index < midiSourceCount && midiAvailable)
                    rateControl = midiSources.value(compiled.rateControl.index);
                std::array<float, maximumMotionLaneCount> laneReferences {};
                std::array<float, maximumMotionLaneCount> lanePeriodsMs {};
                auto laneReferenceMask = std::uint16_t { 0 };
                auto lanePeriodMask = std::uint16_t { 0 };
                auto referencePeriodMs = 0.0f;
                auto referencePeriodAvailable = false;
                if (referenceOrdinal >= 0)
                {
                    laneReferenceMask = block.motionReferenceLaneAvailableMasks[
                        static_cast<std::size_t>(referenceOrdinal)];
                    lanePeriodMask = block.motionReferenceLanePeriodAvailableMasks[
                        static_cast<std::size_t>(referenceOrdinal)];
                    referencePeriodAvailable = (block.motionReferencePeriodAvailableMask
                        & (1u << referenceOrdinal)) != 0;
                    const auto periodSignal = block.motionReferencePeriodSignals[
                        static_cast<std::size_t>(referenceOrdinal)];
                    referencePeriodMs = periodSignal != nullptr
                        ? periodSignal[sample]
                        : block.motionReferencePeriodMilliseconds[
                            static_cast<std::size_t>(referenceOrdinal)];
                    for (int lane = 0; lane < maximumMotionLaneCount; ++lane)
                    {
                        const auto signal = block.motionReferenceLaneSignals[
                            static_cast<std::size_t>(referenceOrdinal)][static_cast<std::size_t>(lane)];
                        laneReferences[static_cast<std::size_t>(lane)] = signal != nullptr
                            ? signal[sample]
                            : block.motionReferenceLaneValues[
                                static_cast<std::size_t>(referenceOrdinal)][static_cast<std::size_t>(lane)];
                        const auto lanePeriodSignal = block.motionReferenceLanePeriodSignals[
                            static_cast<std::size_t>(referenceOrdinal)][static_cast<std::size_t>(lane)];
                        lanePeriodsMs[static_cast<std::size_t>(lane)] = lanePeriodSignal != nullptr
                            ? lanePeriodSignal[sample]
                            : block.motionReferenceLanePeriodMilliseconds[
                                static_cast<std::size_t>(referenceOrdinal)][static_cast<std::size_t>(lane)];
                    }
                }
                motionSources[static_cast<std::size_t>(motion)].processSample(
                    block.transport, sample, reference, referenceAvailable,
                    rateControl, amplitudeReference, amplitudeReferenceAvailable,
                    laneReferences.data(), laneReferenceMask,
                    referencePeriodMs, referencePeriodAvailable,
                    lanePeriodsMs.data(), lanePeriodMask);
            }
        const auto evaluate = [&](int evaluationIndex) noexcept
        {
            const auto& evaluation = graph.evaluations[static_cast<std::size_t>(evaluationIndex)];
            auto value = evaluation.curve.evaluate(sourceValue(
                evaluation.source, evaluation.polarity, graph,
                stats.sidechainAvailable, midiAvailable));
            if (evaluation.polarity == Polarity::bipolar) value = 2.0f * value - 1.0f;
            return value;
        };

        if (executionPlan.macroOperationCount > 0)
        {
            for (int macro = 0; macro < macroCount; ++macro)
            {
                const auto offset = static_cast<std::size_t>(macro);
                auto sum = 0.0f;
                const auto begin = executionPlan.macroOffsets[offset];
                const auto end = executionPlan.macroOffsets[offset + 1];
                for (int operationIndex = begin; operationIndex < end;
                     ++operationIndex)
                {
                    const auto& operation = executionPlan.macroOperations[
                        static_cast<std::size_t>(operationIndex)];
                    const auto primary = evaluate(operation.primaryEvaluation);
                    const auto auxiliary = operation.hasAuxiliary
                        ? evaluate(operation.auxiliaryEvaluation) : 1.0f;
                    sum += operation.amount * primary * auxiliary;
                }
                const auto limited = std::max(-1.0f, std::min(1.0f, sum));
                const auto base = macroBaseCurrent[offset];
                macroCurrent[offset] = clamp01(limited >= 0.0f
                    ? base + limited * (1.0f - base)
                    : base + limited * base);
            }
        }
        else
            macroCurrent = macroBaseCurrent;

        const auto processScheduled = [&](SourceKind kind,
                                          const auto& sourceFor) noexcept
        {
            const auto kindIndex = static_cast<std::size_t>(kind);
            const auto begin = graph.evaluationSchedule.offsets[kindIndex];
            const auto end = graph.evaluationSchedule.offsets[kindIndex + 1];
            for (int scheduleIndex = begin; scheduleIndex < end; ++scheduleIndex)
            {
                const auto evaluationIndex = graph.evaluationSchedule.indices[
                    static_cast<std::size_t>(scheduleIndex)];
                const auto& evaluation = graph.evaluations[
                    static_cast<std::size_t>(evaluationIndex)];
                auto value = clamp01(sourceFor(evaluation));
                if (!evaluation.curve.identity)
                    value = evaluation.curve.evaluate(value);
                if (evaluation.polarity == Polarity::bipolar)
                    value = 2.0f * value - 1.0f;
                evaluations[static_cast<std::size_t>(evaluationIndex)] = value;
            }
        };
        processScheduled(SourceKind::none,
            [](const CompiledEvaluation&) noexcept { return 1.0f; });
        processScheduled(SourceKind::macro,
            [&](const CompiledEvaluation& evaluation) noexcept
            {
                return evaluation.source.index < macroCount
                    ? macroCurrent[evaluation.source.index] : 0.0f;
            });
        processScheduled(SourceKind::analysis,
            [&](const CompiledEvaluation& evaluation) noexcept
            {
                const auto sourceIndex = evaluation.source.index;
                if (sourceIndex >= analysisSourceCount) return 0.0f;
                const auto& source = graph.analysisSources[sourceIndex];
                if (source.tap == AudioTap::externalSidechain
                    && !stats.sidechainAvailable)
                    return 0.0f;
                const auto value = analysisSources.value(sourceIndex);
                return evaluation.polarity == Polarity::bipolar
                    ? centreNormalise(value, source.detector.bipolarCenter) : value;
            });
        processScheduled(SourceKind::randomHold,
            [&](const CompiledEvaluation&) noexcept { return randomHold.value(); });
        processScheduled(SourceKind::motion,
            [&](const CompiledEvaluation& evaluation) noexcept
            {
                return evaluation.source.index < additionalMotionSourceCount
                    ? motionSources[evaluation.source.index].value(evaluation.motionLane) : 0.0f;
            });
        processScheduled(SourceKind::midi,
            [&](const CompiledEvaluation& evaluation) noexcept
            {
                return midiAvailable && evaluation.source.index < midiSourceCount
                    ? midiSources.value(evaluation.source.index) : 0.0f;
            });
        processScheduled(SourceKind::unavailable,
            [](const CompiledEvaluation&) noexcept { return 0.0f; });

        for (int destination = 0; destination < graph.destinationCount; ++destination)
        {
            if (sparseUnroutedDestinations[static_cast<std::size_t>(destination)])
                continue;
            auto raw = 0.0f;
            const auto begin = executionPlan.destinationOffsets[
                static_cast<std::size_t>(destination)];
            const auto end = executionPlan.destinationOffsets[
                static_cast<std::size_t>(destination + 1)];
            for (int operationIndex = begin; operationIndex < end; ++operationIndex)
            {
                const auto& operation = executionPlan.destinationOperations[
                    static_cast<std::size_t>(operationIndex)];
                const auto primary = evaluations[operation.primaryEvaluation];
                const auto auxiliary = operation.hasAuxiliary
                    ? evaluations[operation.auxiliaryEvaluation] : 1.0f;
                raw += operation.amount * primary * auxiliary;
            }
            const auto base = clamp01(block.baseCoordinates != nullptr
                                    ? block.baseCoordinates[destination] : 0.0f);
            const auto limited = std::max(-1.0f, std::min(1.0f, raw));
            const auto target = limited >= 0.0f
                              ? base + limited * (1.0f - base)
                              : base + limited * base;
            const auto effective = stepDestination(
                destination, clamp01(target),
                graph.destinationTopologies[static_cast<std::size_t>(destination)]);

            if (block.destinationOutputs != nullptr
                && block.destinationOutputs[destination] != nullptr)
                block.destinationOutputs[destination][sample] = effective;

            if (sample == block.numSamples - 1)
            {
                lastBase[static_cast<std::size_t>(destination)] = base;
                lastRaw[static_cast<std::size_t>(destination)] = raw;
                lastTarget[static_cast<std::size_t>(destination)] = target;
                lastEffective[static_cast<std::size_t>(destination)] = effective;
                lastClamped[static_cast<std::size_t>(destination)] = raw != limited;
            }
        }
    }

    telemetrySequence.fetch_add(1, std::memory_order_acq_rel);
    telemetryRevision.store(graph.revision, std::memory_order_relaxed);
    telemetryDestinationCount.store(graph.destinationCount, std::memory_order_release);
    for (int macro = 0; macro < macroCount; ++macro)
    {
        telemetryMacros[static_cast<std::size_t>(macro)].store(
            macroCurrent[static_cast<std::size_t>(macro)], std::memory_order_relaxed);
        telemetryBaseMacros[static_cast<std::size_t>(macro)].store(
            macroBaseCurrent[static_cast<std::size_t>(macro)], std::memory_order_relaxed);
    }
    telemetryInput.store(analysisSources.value(0), std::memory_order_relaxed);
    telemetrySidechain.store(analysisSources.value(1), std::memory_order_relaxed);
    for (int source = 0; source < analysisSourceCount; ++source)
    {
        const auto offset = static_cast<std::size_t>(source);
        const auto active = analysisSources.isActive(source);
        const auto& config = graph.analysisSources[offset];
        const auto available = active && config.runtimeAvailable
            && (config.tap == AudioTap::mainInput || stats.sidechainAvailable);
        telemetrySourceValues[offset].store(
            available ? analysisSources.value(source) : 0.0f,
            std::memory_order_relaxed);
        telemetrySourceAvailable[offset].store(available, std::memory_order_relaxed);
        telemetrySourceClipped[offset].store(
            available && analysisSources.clipped(source), std::memory_order_relaxed);
        telemetrySourceDelay[offset].store(
            available ? analysisSources.analysisDelaySamples(source) : 0,
            std::memory_order_relaxed);
        auto signalState = SourceSignalState::inactive;
        if (active && !config.runtimeAvailable)
            signalState = SourceSignalState::unsupported;
        else if (active && config.tap == AudioTap::externalSidechain
                 && !stats.sidechainAvailable)
            signalState = SourceSignalState::disconnected;
        else if (available)
            signalState = analysisSources.signalPresent(source)
                ? SourceSignalState::active : SourceSignalState::silent;
        telemetrySourceSignalState[offset].store(
            static_cast<std::uint8_t>(signalState), std::memory_order_relaxed);
    }
    telemetrySourceValues[static_cast<std::size_t>(randomHoldSourceIndex)].store(
        randomHold.value(), std::memory_order_relaxed);
    telemetrySourceAvailable[static_cast<std::size_t>(randomHoldSourceIndex)].store(
        randomHold.isActive(), std::memory_order_relaxed);
    telemetrySourceClipped[static_cast<std::size_t>(randomHoldSourceIndex)].store(
        false, std::memory_order_relaxed);
    telemetrySourceDelay[static_cast<std::size_t>(randomHoldSourceIndex)].store(
        0, std::memory_order_relaxed);
    telemetrySourceSignalState[static_cast<std::size_t>(randomHoldSourceIndex)].store(
        static_cast<std::uint8_t>(randomHold.isActive()
            ? SourceSignalState::active : SourceSignalState::inactive),
        std::memory_order_relaxed);
    for (int source = 0; source < additionalMotionSourceCount; ++source)
    {
        const auto offset = static_cast<std::size_t>(additionalMotionSourceFirstIndex + source);
        const auto available = motionSources[static_cast<std::size_t>(source)].isActive();
        telemetrySourceValues[offset].store(
            motionSources[static_cast<std::size_t>(source)].value(), std::memory_order_relaxed);
        telemetrySourceAvailable[offset].store(available, std::memory_order_relaxed);
        telemetrySourceClipped[offset].store(false, std::memory_order_relaxed);
        telemetrySourceDelay[offset].store(0, std::memory_order_relaxed);
        telemetrySourceSignalState[offset].store(
            static_cast<std::uint8_t>(available ? SourceSignalState::active
                                                : SourceSignalState::inactive),
            std::memory_order_relaxed);
        for (int lane = 0; lane < maximumMotionLaneCount; ++lane)
            telemetryMotionLanes[static_cast<std::size_t>(source)]
                                [static_cast<std::size_t>(lane)].store(
                motionSources[static_cast<std::size_t>(source)].value(lane),
                std::memory_order_relaxed);
        telemetryMotionRates[static_cast<std::size_t>(source)].store(
            motionSources[static_cast<std::size_t>(source)].effectiveRateHz(),
            std::memory_order_relaxed);
        telemetryMotionReferences[static_cast<std::size_t>(source)].store(
            motionSources[static_cast<std::size_t>(source)].effectiveReferenceValue(),
            std::memory_order_relaxed);
        telemetryMotionReferenceAvailable[static_cast<std::size_t>(source)].store(
            motionSources[static_cast<std::size_t>(source)].hasEffectiveReference(),
            std::memory_order_relaxed);
    }
    for (int source = 0; source < midiSourceCount; ++source)
    {
        const auto offset = static_cast<std::size_t>(midiSourceFirstIndex + source);
        const auto available = midiAvailable && midiSources.isActive(source);
        telemetrySourceValues[offset].store(
            available ? midiSources.value(source) : 0.0f, std::memory_order_relaxed);
        telemetrySourceAvailable[offset].store(available, std::memory_order_relaxed);
        telemetrySourceClipped[offset].store(false, std::memory_order_relaxed);
        telemetrySourceDelay[offset].store(0, std::memory_order_relaxed);
        telemetrySourceSignalState[offset].store(
            static_cast<std::uint8_t>(available
                ? SourceSignalState::active : SourceSignalState::inactive),
            std::memory_order_relaxed);
    }
    for (int destination = 0; destination < graph.destinationCount; ++destination)
    {
        const auto offset = static_cast<std::size_t>(destination);
        telemetryBase[offset].store(lastBase[offset], std::memory_order_relaxed);
        telemetryRaw[offset].store(lastRaw[offset], std::memory_order_relaxed);
        telemetryTarget[offset].store(lastTarget[offset], std::memory_order_relaxed);
        telemetryEffective[offset].store(lastEffective[offset], std::memory_order_relaxed);
        telemetryClamped[offset].store(lastClamped[offset], std::memory_order_relaxed);
    }
    telemetrySequence.fetch_add(1, std::memory_order_release);

    publishRuntimeStatus(stats, block.numSamples);

    activeAudioSignalRoutes.fill({});
    for (int destination = 0; destination < graph.destinationCount; ++destination)
    {
        const auto encodedRoute = executionPlan.audioSignalRouteIndices[
            static_cast<std::size_t>(destination)];
        if (encodedRoute == 0) continue;
        const auto& route = graph.routes[static_cast<std::size_t>(encodedRoute - 1)];
        if (route.primarySource.kind != SourceKind::analysis
            || route.primarySource.index >= analysisSourceCount)
            continue;
        auto& active = activeAudioSignalRoutes[static_cast<std::size_t>(destination)];
        active.sourceIndex = route.primarySource.index;
        active.amount = route.amount;
        active.polarity = graph.evaluations[route.primaryEvaluation].polarity;
        active.sourceConfiguration = graph.analysisSources[route.primarySource.index].detector;
        active.active = true;
    }

    releaseSlot(slotIndex);
    return stats;
}

RuntimeStatusSnapshot Resolver::readRuntimeStatus() const noexcept
{
    RuntimeStatusSnapshot result;
    for (;;)
    {
        const auto before = runtimeStatusSequence.load(std::memory_order_acquire);
        if ((before & 1u) != 0) continue;
        result.graphRevision = runtimeStatusRevision.load(std::memory_order_relaxed);
        result.configuredActiveRouteCount =
            runtimeStatusConfiguredRoutes.load(std::memory_order_relaxed);
        result.configuredSourceMask =
            runtimeStatusConfiguredSourceMask.load(std::memory_order_relaxed);
        result.effectiveAnalysisMask =
            runtimeStatusEffectiveAnalysisMask.load(std::memory_order_relaxed);
        result.forcedAnalysisMask =
            runtimeStatusForcedAnalysisMask.load(std::memory_order_relaxed);
        result.executionMode = static_cast<ExecutionMode>(
            runtimeStatusExecutionMode.load(std::memory_order_relaxed));
        for (int index = 0; index < executionModeCount; ++index)
        {
            result.blockCountByMode[static_cast<std::size_t>(index)] =
                runtimeStatusBlockCounts[static_cast<std::size_t>(index)].load(
                    std::memory_order_relaxed);
            result.sampleCountByMode[static_cast<std::size_t>(index)] =
                runtimeStatusSampleCounts[static_cast<std::size_t>(index)].load(
                    std::memory_order_relaxed);
        }
        if (before == runtimeStatusSequence.load(std::memory_order_acquire)) break;
    }
    return result;
}

ConditionedAudioView Resolver::conditionedAudioView(int analysisSourceIndex) const noexcept
{
    return analysisSources.conditionedAudio(analysisSourceIndex);
}

ControlSignalView Resolver::analysisControlSignal(int analysisSourceIndex) const noexcept
{
    return analysisSources.controlSignal(analysisSourceIndex);
}

ControlSignalView Resolver::analysisActivitySignal(int analysisSourceIndex) const noexcept
{
    return analysisSources.activitySignal(analysisSourceIndex);
}

RoutedAudioSignalView Resolver::routedAudioSignalView(int destinationIndex) const noexcept
{
    RoutedAudioSignalView result;
    if (destinationIndex < 0 || destinationIndex >= maxDestinationCount) return result;
    const auto& route = activeAudioSignalRoutes[static_cast<std::size_t>(destinationIndex)];
    if (!route.active) return result;
    result.audio = analysisSources.conditionedAudio(route.sourceIndex);
    result.control = analysisSources.controlSignal(route.sourceIndex);
    result.activity = analysisSources.activitySignal(route.sourceIndex);
    result.amount = route.amount;
    result.polarity = route.polarity;
    result.analysisDelaySamples = analysisSources.analysisDelaySamples(route.sourceIndex);
    result.sourceSmooth = route.sourceConfiguration.smooth;
    return result;
}

TelemetrySnapshot Resolver::readTelemetry() const noexcept
{
    TelemetrySnapshot result;
    for (;;)
    {
        const auto before = telemetrySequence.load(std::memory_order_acquire);
        if ((before & 1u) != 0) continue;
        result.graphRevision = telemetryRevision.load(std::memory_order_relaxed);
        result.destinationCount = telemetryDestinationCount.load(std::memory_order_relaxed);
        result.destinationCount = std::max(0, std::min(maxDestinationCount,
                                                       result.destinationCount));
        for (int macro = 0; macro < macroCount; ++macro)
        {
            result.sourceMacros[static_cast<std::size_t>(macro)] =
                telemetryMacros[static_cast<std::size_t>(macro)].load(std::memory_order_relaxed);
            result.baseMacros[static_cast<std::size_t>(macro)] =
                telemetryBaseMacros[static_cast<std::size_t>(macro)].load(
                    std::memory_order_relaxed);
        }
        result.inputEnvelope = telemetryInput.load(std::memory_order_relaxed);
        result.sidechainEnvelope = telemetrySidechain.load(std::memory_order_relaxed);
        for (int source = 0; source < runtimeSourceCount; ++source)
        {
            const auto offset = static_cast<std::size_t>(source);
            auto& item = result.sources[offset];
            item.value = telemetrySourceValues[offset].load(std::memory_order_relaxed);
            item.available = telemetrySourceAvailable[offset].load(std::memory_order_relaxed);
            item.clipped = telemetrySourceClipped[offset].load(std::memory_order_relaxed);
            item.analysisDelaySamples = telemetrySourceDelay[offset].load(
                std::memory_order_relaxed);
            item.signalState = static_cast<SourceSignalState>(
                telemetrySourceSignalState[offset].load(std::memory_order_relaxed));
        }
        for (int source = 0; source < additionalMotionSourceCount; ++source)
        {
            auto& item = result.sources[static_cast<std::size_t>(
                additionalMotionSourceFirstIndex + source)];
            item.motionLaneCount = maximumMotionLaneCount;
            for (int lane = 0; lane < maximumMotionLaneCount; ++lane)
                item.motionLanes[static_cast<std::size_t>(lane)] =
                    telemetryMotionLanes[static_cast<std::size_t>(source)]
                                        [static_cast<std::size_t>(lane)].load(
                        std::memory_order_relaxed);
            item.effectiveMotionRateHz = telemetryMotionRates[
                static_cast<std::size_t>(source)].load(std::memory_order_relaxed);
            item.effectiveMotionReference = telemetryMotionReferences[
                static_cast<std::size_t>(source)].load(std::memory_order_relaxed);
            item.motionReferenceAvailable = telemetryMotionReferenceAvailable[
                static_cast<std::size_t>(source)].load(std::memory_order_relaxed);
        }
        for (int destination = 0; destination < result.destinationCount; ++destination)
        {
            const auto offset = static_cast<std::size_t>(destination);
            auto& item = result.destinations[offset];
            item.base = telemetryBase[offset].load(std::memory_order_relaxed);
            item.rawRouteSum = telemetryRaw[offset].load(std::memory_order_relaxed);
            item.target = telemetryTarget[offset].load(std::memory_order_relaxed);
            item.effective = telemetryEffective[offset].load(std::memory_order_relaxed);
            item.clamped = telemetryClamped[offset].load(std::memory_order_relaxed);
        }
        if (before == telemetrySequence.load(std::memory_order_acquire)) break;
    }
    return result;
}
}
