#include "TRParameterModulationBridge.h"

#include <cmath>

namespace TR::Modulation::Integration
{
namespace
{
float finiteOr(float value, float fallback) noexcept
{
    return std::isfinite(value) ? value : fallback;
}
}

juce::String macroParameterId(int index)
{
    return "mod_macro_" + juce::String(juce::jlimit(0, macroCount - 1, index) + 1);
}

float normaliseMotionPeriodSeconds(float periodSeconds, float shortestSeconds,
                                   float longestSeconds) noexcept
{
    const auto shortest = juce::jmax(1.0e-7f, finiteOr(shortestSeconds, 1.0e-3f));
    const auto longest = juce::jmax(shortest, finiteOr(longestSeconds, shortest));
    const auto period = juce::jlimit(shortest, longest,
        finiteOr(periodSeconds, longest));
    if (longest <= shortest) return 0.0f;
    return juce::jlimit(0.0f, 1.0f,
        1.0f - std::log(period / shortest) / std::log(longest / shortest));
}

Runtime::TransportContext captureTransportContext(juce::AudioProcessor& processor) noexcept
{
    Runtime::TransportContext result;
    if (auto* playHead = processor.getPlayHead())
        if (const auto position = playHead->getPosition())
        {
            if (const auto samples = position->getTimeInSamples())
            {
                result.samplePositionValid = true;
                result.blockStartSample = *samples;
            }
            if (const auto ppq = position->getPpqPosition())
            {
                result.ppqPositionValid = true;
                result.blockStartPpq = *ppq;
            }
            if (const auto bpm = position->getBpm())
            {
                result.bpmValid = std::isfinite(*bpm) && *bpm > 0.0;
                result.bpm = result.bpmValid ? *bpm : 120.0;
            }
            result.playing = position->getIsPlaying();
        }
    return result;
}

void appendMacroParameters(
    std::vector<std::unique_ptr<juce::RangedAudioParameter>>& parameters)
{
    for (int macro = 0; macro < macroCount; ++macro)
        parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
            macroParameterId(macro), "Mod Macro " + juce::String(macro + 1),
            juce::NormalisableRange<float>(0.0f, 1.0f), 0.0f));
}

Runtime::CompiledAnalysisSource makeLegacyRmsSidechainProfile(
    float gainDb, float smooth, bool highPassEnabled, float highPassHz,
    int highPassSlope, bool lowPassEnabled, float lowPassHz, int lowPassSlope,
    double sampleRate, float calibrationGainDb) noexcept
{
    Runtime::CompiledAnalysisSource result;
    result.tap = AudioTap::externalSidechain;
    result.feature = AnalysisFeature::rmsEnvelope;
    result.runtimeAvailable = true;
    result.detector.gainDb = gainDb + calibrationGainDb;
    smooth = juce::jlimit(0.0f, 1.0f, smooth);
    result.detector.smooth = smooth;
    auto effectiveSmooth = smooth;
    if (smooth <= 0.25f)
    {
        const auto t = smooth / 0.25f;
        effectiveSmooth = 0.25f * (2.0f * t * t - t * t * t);
    }
    const auto smoothCurve = juce::jmin(1.0f, effectiveSmooth * 2.0f);
    const auto extendedBlend = juce::jlimit(0.0f, 1.0f, (effectiveSmooth - 0.5f) * 2.0f);
    const auto gateShape = effectiveSmooth <= 0.5f
        ? smoothCurve : 1.0f + 0.5f * extendedBlend;
    const auto depthSeconds = effectiveSmooth <= 1.0e-6f
        ? 0.0f : 0.0005f * gateShape + gateShape * gateShape * 0.040f;
    result.detector.timingMode = EnvelopeTimingMode::independent;
    result.detector.attackMs = depthSeconds * 1000.0f;
    // The legacy detector used matching depth and activity-envelope poles. The
    // optional gate fade below supplies the latter without changing saved state.
    result.detector.releaseMs = depthSeconds * 1000.0f;
    result.detector.channelLink = ChannelLink::meanEnergy;
    result.detector.highPassEnabled = highPassEnabled;
    result.detector.highPassHz = highPassHz;
    result.detector.highPassSlope = highPassSlope;
    const auto validRate = static_cast<float>(sampleRate > 0.0 ? sampleRate : 44100.0);
    const auto controlHz = lowPassEnabled ? lowPassHz : 20000.0f;
    const auto maximumSmoothHz = juce::jmax(20.0f, validRate * 0.45f);
    const auto carrierMultiplier = effectiveSmooth <= 0.5f
        ? maximumSmoothHz / juce::jmax(20.0f, controlHz)
            + smoothCurve * smoothCurve
                * (0.25f - maximumSmoothHz / juce::jmax(20.0f, controlHz))
        : juce::jmap(extendedBlend, 0.25f, 0.10f);
    const auto carrierHz = juce::jlimit(20.0f, validRate * 0.45f,
        controlHz * carrierMultiplier);
    result.detector.lowPassEnabled = true;
    result.detector.lowPassHz = juce::jmin(lowPassEnabled ? lowPassHz : carrierHz, carrierHz);
    result.detector.lowPassSlope = lowPassSlope;
    result.detector.gate.enabled = true;
    result.detector.gate.thresholdDb = -120.0f;
    result.detector.gate.hysteresisDb = 6.0f;
    // Prevent sample-level zero crossings from retriggering the causal gate. The
    // old block detector stayed active for the whole block once energy existed.
    result.detector.gate.holdMs = 1.0f;
    result.detector.gateAttackMs = depthSeconds * 1000.0f;
    result.detector.gateReleaseMs = depthSeconds * 1000.0f;
    result.detector.gateUsesPeakTrigger = true;
    return result;
}

Runtime::CompiledAnalysisSource makeLegacySatHybridSidechainProfile(
    float gainDb, float smooth, bool highPassEnabled, float highPassHz,
    int highPassSlope, bool lowPassEnabled, float lowPassHz,
    int lowPassSlope) noexcept
{
    Runtime::CompiledAnalysisSource result;
    result.tap = AudioTap::externalSidechain;
    result.feature = AnalysisFeature::hybridEnvelope;
    result.runtimeAvailable = true;
    result.detector.gainDb = gainDb;
    smooth = juce::jlimit(0.0f, 1.0f, smooth);
    result.detector.smooth = smooth;
    auto effectiveSmooth = smooth;
    if (smooth <= 0.25f)
    {
        const auto t = smooth / 0.25f;
        effectiveSmooth = 0.25f * (2.0f * t * t - t * t * t);
    }
    const auto legacySmooth = juce::jmin(1.0f, effectiveSmooth * 2.0f);
    const auto extendedBlend = juce::jlimit(0.0f, 1.0f,
        (effectiveSmooth - 0.5f) * 2.0f);
    const auto shape = effectiveSmooth <= 0.5f
        ? legacySmooth : 1.0f + 0.5f * extendedBlend;
    const auto tauSeconds = effectiveSmooth <= 1.0e-6f
        ? 0.0f : 0.001f * shape + shape * shape * 0.040f;
    result.detector.timingMode = EnvelopeTimingMode::independent;
    result.detector.attackMs = tauSeconds * 1000.0f;
    result.detector.releaseMs = tauSeconds * 1000.0f;
    result.detector.channelLink = ChannelLink::featureDefault;
    result.detector.highPassEnabled = highPassEnabled;
    result.detector.highPassHz = highPassHz;
    result.detector.highPassSlope = highPassSlope;
    result.detector.lowPassEnabled = lowPassEnabled;
    result.detector.lowPassHz = lowPassHz;
    result.detector.lowPassSlope = lowPassSlope;
    result.detector.hybrid.rmsWeight = 4.0f;
    result.detector.hybrid.peakWeight = 0.75f;
    return result;
}

Runtime::CompiledAnalysisSource makeLegacyFreqSidechainProfile(
    float gainDb, float smooth, bool highPassEnabled, float highPassHz,
    int highPassSlope, bool lowPassEnabled, float lowPassHz, int lowPassSlope,
    double sampleRate) noexcept
{
    auto result = makeLegacyRmsSidechainProfile(
        gainDb, smooth, highPassEnabled, highPassHz, highPassSlope,
        lowPassEnabled, lowPassHz, lowPassSlope, sampleRate);
    result.detector.gainDb = 6.0205999f;
    result.detector.conditionerGainDb = gainDb;
    result.detector.legacyBiquadConditioner = true;
    result.detector.dcBlock20Hz = true;
    result.detector.lowPassEnabled = lowPassEnabled;
    result.detector.lowPassHz = lowPassHz;

    smooth = juce::jlimit(0.0f, 1.0f, smooth);
    auto effectiveSmooth = smooth;
    if (smooth <= 0.25f)
    {
        const auto t = smooth / 0.25f;
        effectiveSmooth = 0.25f * (2.0f * t * t - t * t * t);
    }
    const auto curve = juce::jmin(1.0f, effectiveSmooth * 2.0f);
    const auto extended = juce::jlimit(0.0f, 1.0f, (effectiveSmooth - 0.5f) * 2.0f);
    const auto validRate = static_cast<float>(sampleRate > 0.0 ? sampleRate : 44100.0);
    const auto controlHz = lowPassEnabled ? lowPassHz : 20000.0f;
    const auto maximumHz = juce::jmax(20.0f, validRate * 0.45f);
    const auto multiplier = effectiveSmooth <= 0.5f
        ? maximumHz / juce::jmax(20.0f, controlHz)
            + curve * curve * (0.25f - maximumHz / juce::jmax(20.0f, controlHz))
        : juce::jmap(extended, 0.25f, 0.10f);
    result.detector.postLowPassHz = effectiveSmooth <= 1.0e-6f ? 0.0f
        : juce::jlimit(20.0f, validRate * 0.45f, controlHz * multiplier);
    return result;
}

ParameterModulationBridge::ParameterModulationBridge(
    juce::AudioProcessorValueTreeState& state,
    std::vector<ParameterDestination> destinationDefinitions)
    : apvts(state), descriptors(std::move(destinationDefinitions)),
      musicalState(makeDefaultState())
{
    jassert(static_cast<int>(descriptors.size()) <= Runtime::maxDestinationCount);
    if (static_cast<int>(descriptors.size()) > Runtime::maxDestinationCount)
        descriptors.resize(Runtime::maxDestinationCount);
    for (int macro = 0; macro < macroCount; ++macro)
        macroParameters[static_cast<std::size_t>(macro)] =
            apvts.getRawParameterValue(macroParameterId(macro));
    for (std::size_t index = 0; index < descriptors.size(); ++index)
        destinationParameters[index] = descriptors[index].parameterId.isNotEmpty()
            ? apvts.getRawParameterValue(descriptors[index].parameterId) : nullptr;
    for (auto& value : baseNativeValues) value.store(0.0f, std::memory_order_relaxed);
    for (auto& value : effectiveNativeValues) value.store(0.0f, std::memory_order_relaxed);
    setState(musicalState);
}

void ParameterModulationBridge::prepare(double sampleRate, int maximumBlockSize)
{
    preparedMaximumBlockSize = juce::jmax(1, maximumBlockSize);
    destinationScratch.setSize(static_cast<int>(descriptors.size()),
                               preparedMaximumBlockSize, false, true, false);
    resolver.prepare(sampleRate, preparedMaximumBlockSize);
    hasProcessed.store(false, std::memory_order_release);
}

void ParameterModulationBridge::reset() noexcept
{
    resolver.reset();
    hasProcessed.store(false, std::memory_order_release);
}

bool ParameterModulationBridge::setState(State next)
{
    // Schema-5 workspaces could route a control-profile slot directly into an
    // audio-rate destination. Move that configuration into the dedicated audio
    // source before validation so visible source controls and consumed signal agree.
    for (auto& route : next.routes)
    {
        const auto destination = std::find_if(descriptors.begin(), descriptors.end(),
            [&route](const ParameterDestination& item) { return item.id == route.destinationId; });
        if (destination == descriptors.end()
            || destination->domain != Runtime::ModulationDomain::audioSignal
            || destination->signalRepresentation
                != Runtime::SignalRepresentation::conditionedAudio)
            continue;

        const auto sourceIndex = route.source.analysisSourceIndex();
        if (sourceIndex >= 1 && sourceIndex < 4)
        {
            auto& audioSource = next.analysisSources[4];
            audioSource.detector = next.analysisSources[static_cast<std::size_t>(sourceIndex)].detector;
            audioSource.feature = AnalysisFeature::rmsEnvelope;
            audioSource.detector.response = DetectorResponse::carrierTracking;
            route.source = SourceId::sidechainAnalysis(4);
        }
    }
    if (!validateAndNormalise(next).ok()) return false;
    std::vector<Runtime::DestinationDefinition> runtimeDefinitions;
    runtimeDefinitions.reserve(descriptors.size());
    for (const auto& descriptor : descriptors)
        runtimeDefinitions.push_back({ descriptor.id, descriptor.smoothingSeconds,
                                       descriptor.domain,
                                       Runtime::DestinationTopology::linear,
                                       descriptor.signalRepresentation,
                                       descriptor.motionLane,
                                       descriptor.hasFixedBase });
    const std::unique_ptr<Runtime::CompileResult> compiled {
        new Runtime::CompileResult(Runtime::compileGraph(next, runtimeDefinitions))
    };
    if (!compiled->ok || !resolver.publishGraph(compiled->graph)) return false;
    bool needsExternalSidechain = false;
    for (auto& active : destinationHasRoutes)
        active.store(false, std::memory_order_relaxed);
    for (int route = 0; route < compiled->graph.routeCount; ++route)
    {
        const auto& compiledRoute = compiled->graph.routes[static_cast<std::size_t>(route)];
        if (compiledRoute.enabled && compiledRoute.available)
            destinationHasRoutes[compiledRoute.destinationIndex].store(true, std::memory_order_relaxed);
    }
    for (int index = 1; index < analysisSourceCount; ++index)
    {
        const auto active = (compiled->graph.activeSourceMask & (1u << index)) != 0;
        const auto external = compiled->graph.analysisSources[static_cast<std::size_t>(index)].tap
            == AudioTap::externalSidechain;
        needsExternalSidechain = needsExternalSidechain || (active && external);
    }
    externalSidechainRequired.store(needsExternalSidechain, std::memory_order_release);
    {
        const juce::ScopedLock lock(stateLock);
        musicalState = std::move(next);
    }
    generation.fetch_add(1, std::memory_order_release);
    return true;
}

State ParameterModulationBridge::state() const
{
    const juce::ScopedLock lock(stateLock);
    return musicalState;
}

std::uint64_t ParameterModulationBridge::stateGeneration() const noexcept
{
    return generation.load(std::memory_order_acquire);
}

bool ParameterModulationBridge::requiresExternalSidechain() const noexcept
{
    return externalSidechainRequired.load(std::memory_order_acquire);
}

bool ParameterModulationBridge::destinationHasActiveRoutes(int destination) const noexcept
{
    if (!juce::isPositiveAndBelow(destination, Runtime::maxDestinationCount))
        return false;
    return destinationHasRoutes[static_cast<std::size_t>(destination)].load(std::memory_order_relaxed);
}

float ParameterModulationBridge::toCoordinate(const ParameterDestination& descriptor,
                                               float native) noexcept
{
    native = juce::jlimit(descriptor.minimum, descriptor.maximum,
                          finiteOr(native, descriptor.minimum));
    if (descriptor.logarithmic)
    {
        const auto low = std::log(juce::jmax(1.0e-6f, descriptor.minimum));
        const auto high = std::log(juce::jmax(1.0e-6f, descriptor.maximum));
        return juce::jlimit(0.0f, 1.0f, (std::log(native) - low) / (high - low));
    }
    return juce::jlimit(0.0f, 1.0f,
        (native - descriptor.minimum) / (descriptor.maximum - descriptor.minimum));
}

float ParameterModulationBridge::fromCoordinate(const ParameterDestination& descriptor,
                                                 float coordinate) noexcept
{
    coordinate = juce::jlimit(0.0f, 1.0f, finiteOr(coordinate, 0.0f));
    if (descriptor.logarithmic)
    {
        const auto low = std::log(juce::jmax(1.0e-6f, descriptor.minimum));
        const auto high = std::log(juce::jmax(1.0e-6f, descriptor.maximum));
        return std::exp(low + coordinate * (high - low));
    }
    return descriptor.minimum + coordinate * (descriptor.maximum - descriptor.minimum);
}

Runtime::ProcessStats ParameterModulationBridge::process(
    const juce::AudioBuffer<float>& mainInput,
    const juce::AudioBuffer<float>* externalSidechain,
    const Runtime::TransportContext* transport,
    const Runtime::MidiEventBuffer* midiEvents,
    bool midiInputAvailable,
    const std::array<Runtime::CompiledAnalysisSource, analysisSourceCount>* analysisOverrides,
    std::uint32_t overrideAnalysisMask,
    std::uint32_t forcedAnalysisMask,
    const MotionReferenceInput* motionReferences) noexcept
{
    Runtime::ProcessStats empty;
    const auto samples = mainInput.getNumSamples();
    if (samples <= 0 || samples > preparedMaximumBlockSize) return empty;

    for (int macro = 0; macro < macroCount; ++macro)
    {
        const auto* value = macroParameters[static_cast<std::size_t>(macro)];
        macroValues[static_cast<std::size_t>(macro)] = value != nullptr
            ? juce::jlimit(0.0f, 1.0f,
                           finiteOr(value->load(std::memory_order_relaxed), 0.0f))
            : 0.0f;
    }

    std::array<float*, Runtime::maxDestinationCount> outputs {};
    for (std::size_t index = 0; index < descriptors.size(); ++index)
    {
        const auto* value = destinationParameters[index];
        const auto native = value != nullptr
            ? value->load(std::memory_order_relaxed)
            : descriptors[index].hasFixedBase
                ? descriptors[index].fixedBase : descriptors[index].minimum;
        baseCoordinates[index] = toCoordinate(descriptors[index], native);
        baseNativeValues[index].store(native, std::memory_order_relaxed);
        outputs[index] = destinationScratch.getWritePointer(static_cast<int>(index));
    }

    Runtime::ProcessBlock block;
    block.inputChannels = mainInput.getArrayOfReadPointers();
    block.inputChannelCount = juce::jmin(mainInput.getNumChannels(), 2);
    if (externalSidechain != nullptr && externalSidechain->getNumChannels() > 0)
    {
        block.sidechainChannels = externalSidechain->getArrayOfReadPointers();
        block.sidechainChannelCount = juce::jmin(externalSidechain->getNumChannels(), 2);
    }
    block.numSamples = samples;
    block.macroValues = macroValues.data();
    block.baseCoordinates = baseCoordinates.data();
    block.destinationOutputs = outputs.data();
    block.transport = transport;
    if (midiEvents != nullptr)
    {
        block.midiEvents = midiEvents->data();
        block.midiEventCount = midiEvents->size();
        block.droppedMidiEventCount = midiEvents->droppedEventCount();
    }
    block.midiInputAvailable = midiInputAvailable;
    if (motionReferences != nullptr)
    {
        block.motionReferences = motionReferences->values;
        block.motionReferenceSignals = motionReferences->signals;
        block.motionReferenceLaneValues = motionReferences->laneValues;
        block.motionReferenceLaneSignals = motionReferences->laneSignals;
        block.motionReferenceLaneAvailableMasks = motionReferences->laneAvailableMasks;
        block.motionReferencePeriodMilliseconds = motionReferences->periodMilliseconds;
        block.motionReferencePeriodSignals = motionReferences->periodSignals;
        block.motionReferenceLanePeriodMilliseconds
            = motionReferences->lanePeriodMilliseconds;
        block.motionReferenceLanePeriodSignals = motionReferences->lanePeriodSignals;
        block.motionReferencePeriodAvailableMask = motionReferences->periodAvailableMask;
        block.motionReferenceLanePeriodAvailableMasks
            = motionReferences->lanePeriodAvailableMasks;
        block.motionReferenceAvailableMask = motionReferences->availableMask;
    }
    block.analysisSourceOverrides = analysisOverrides;
    block.overrideAnalysisSourceMask = overrideAnalysisMask;
    block.forcedAnalysisSourceMask = forcedAnalysisMask;
    const auto stats = resolver.processBlock(block);
    if (stats.executionMode != Runtime::ExecutionMode::idleStable)
    {
        for (std::size_t index = 0; index < descriptors.size(); ++index)
        {
            const auto coordinate = destinationScratch.getSample(
                static_cast<int>(index), samples - 1);
            effectiveNativeValues[index].store(
                fromCoordinate(descriptors[index], coordinate), std::memory_order_relaxed);
        }
    }
    else
    {
        const auto telemetry = resolver.readTelemetry();
        for (std::size_t index = 0; index < descriptors.size(); ++index)
            juce::FloatVectorOperations::fill(
                destinationScratch.getWritePointer(static_cast<int>(index)),
                telemetry.destinations[index].effective, samples);
    }
    hasProcessed.store(true, std::memory_order_release);
    return stats;
}

float ParameterModulationBridge::effectiveNative(int destination,
                                                  float fallback) const noexcept
{
    if (!hasProcessed.load(std::memory_order_acquire)
        || !juce::isPositiveAndBelow(destination, static_cast<int>(descriptors.size())))
        return fallback;
    return finiteOr(effectiveNativeValues[static_cast<std::size_t>(destination)].load(
                        std::memory_order_relaxed), fallback);
}

float ParameterModulationBridge::effectiveNativeAtSample(
    int destination, int sample, float fallback) const noexcept
{
    if (!hasProcessed.load(std::memory_order_acquire)
        || !juce::isPositiveAndBelow(destination, static_cast<int>(descriptors.size()))
        || !juce::isPositiveAndBelow(sample, destinationScratch.getNumSamples()))
        return fallback;
    return fromCoordinate(descriptors[static_cast<std::size_t>(destination)],
                          destinationScratch.getSample(destination, sample));
}

const float* ParameterModulationBridge::destinationCoordinateSignal(int destination) const noexcept
{
    if (!hasProcessed.load(std::memory_order_acquire)
        || !juce::isPositiveAndBelow(destination, static_cast<int>(descriptors.size())))
        return nullptr;
    return destinationScratch.getReadPointer(destination);
}

float ParameterModulationBridge::baseNative(int destination, float fallback) const noexcept
{
    if (!hasProcessed.load(std::memory_order_acquire)
        || !juce::isPositiveAndBelow(destination, static_cast<int>(descriptors.size())))
        return fallback;
    return finiteOr(baseNativeValues[static_cast<std::size_t>(destination)].load(
                        std::memory_order_relaxed), fallback);
}

float ParameterModulationBridge::previewBaseNativeFirstSample(
    int destination, float nativeTarget, float fallback) const noexcept
{
    if (!juce::isPositiveAndBelow(destination, static_cast<int>(descriptors.size())))
        return fallback;
    const auto& descriptor = descriptors[static_cast<std::size_t>(destination)];
    const auto coordinate = resolver.previewBaseDestinationFirstSample(
        destination, toCoordinate(descriptor, nativeTarget),
        Runtime::DestinationTopology::linear);
    return finiteOr(fromCoordinate(descriptor, coordinate), fallback);
}

bool ParameterModulationBridge::destinationValues(juce::StringRef id, float& base,
                                                   float& effective) const noexcept
{
    for (int index = 0; index < static_cast<int>(descriptors.size()); ++index)
        if (descriptors[static_cast<std::size_t>(index)].id == id)
        {
            base = baseNative(index, 0.0f);
            effective = effectiveNative(index, base);
            return hasProcessed.load(std::memory_order_acquire);
        }
    return false;
}

Runtime::TelemetrySnapshot ParameterModulationBridge::telemetry() const noexcept
{
    return resolver.readTelemetry();
}
}
