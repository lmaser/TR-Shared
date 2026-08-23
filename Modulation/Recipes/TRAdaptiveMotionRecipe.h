#pragma once

#include "../State/TRModulationState.h"

#include <cmath>

namespace TR::Modulation::Recipes
{
struct AdaptiveResponseSourceConfig
{
    MotionRateReference reference = MotionRateReference::primaryPeriod;
    AdaptiveResponseProfile profile = AdaptiveResponseProfile::standard;
    std::uint64_t seed = 1;
    std::uint64_t laneSeedStride = 1;
    std::uint64_t laneSeedXor = 0;
    MotionInitialisation initialisation = MotionInitialisation::zeroToRandom;
    MotionLanePolicy lanePolicy = MotionLanePolicy::destination;
    float correlation = 0.0f;
    float initialPhase = 0.0f;
    float lanePhaseOffset = 0.0f;
    float referenceMinimumMs = 0.05f;
    float referenceMaximumMs = 4000.0f;
    float rateMinimumMs = 0.05f;
    float rateMaximumMs = 4000.0f;
    float rateCompression = 1.0f;
    float outputScale = 1.0f;
    int laneOffset = 0;
    float amountSmoothingSeconds = 0.0325f;
    bool amountLinearSmoothing = false;
    float controlSmoothingSeconds = 0.020f;
    bool delayOffsetSlew = false;
    bool applyDelayDepth = true;
    float outputAmountPower = 0.0f;
};

inline void configureAdaptiveResponseSource(State& state, int motionOneBased,
                                            int macroOneBased,
                                            const AdaptiveResponseSourceConfig& config)
{
    jassert(motionOneBased >= 2 && motionOneBased <= motionSourceCount);
    auto& source = state.motionSources[static_cast<std::size_t>(motionOneBased - 2)];
    source.algorithm = MotionAlgorithm::adaptiveChaos;
    source.rateMode = RateMode::freeHz;
    source.rateHz = 1.0f;
    source.slew = 0.0f;
    source.seed = config.seed;
    source.laneSeedStride = config.laneSeedStride;
    source.laneSeedXor = config.laneSeedXor;
    source.seedOffset = 0;
    source.initialisation = config.initialisation;
    source.initialPhase = config.initialPhase;
    source.lanePhaseOffset = config.lanePhaseOffset;
    source.retrigger = RetriggerMode::transport;
    source.lanePolicy = config.lanePolicy;
    source.correlation = config.correlation;
    source.rateReference = config.reference;
    source.amplitudeReference = MotionRateReference::none;
    source.rateControl = SourceId::macro(macroOneBased);
    source.rateControlDepthOctaves = 0.0f;
    source.minimumRateHz = 0.01f;
    source.maximumRateHz = 12000.0f;
    source.rateCurve = makeLinearCurve();
    source.rateControlCurve = makeLinearCurve();
    source.amplitudeReferenceCurve = makeLinearCurve();
    source.amplitudeControlCurve = { { { 0.0f, 1.0f, 0.0f },
                                         { 1.0f, 1.0f, 0.0f } } };
    source.amplitudeCombine = MotionAmplitudeCombine::multiply;
    source.adaptiveProfile = config.profile;
    source.adaptiveComponent = AdaptiveResponseComponent::composite;
    source.adaptiveReferenceMinimumMs = config.referenceMinimumMs;
    source.adaptiveReferenceMaximumMs = config.referenceMaximumMs;
    source.adaptiveRateMinimumMs = config.rateMinimumMs;
    source.adaptiveRateMaximumMs = config.rateMaximumMs;
    source.adaptiveRateCompression = config.rateCompression;
    source.adaptiveOutputScale = config.outputScale;
    source.adaptiveLaneOffset = config.laneOffset;
    source.adaptiveAmountSmoothingSeconds = config.amountSmoothingSeconds;
    source.adaptiveAmountLinearSmoothing = config.amountLinearSmoothing;
    source.adaptiveControlSmoothingSeconds = config.controlSmoothingSeconds;
    source.adaptiveDelayOffsetSlew = config.delayOffsetSlew;
    source.adaptiveApplyDelayDepth = config.applyDelayDepth;
    source.adaptiveOutputAmountPower = config.outputAmountPower;
}

inline bool appendAdaptiveResponseRoute(State& state, int motionOneBased,
                                        juce::String destinationId)
{
    Route route;
    route.source = SourceId::motion(motionOneBased);
    route.polarity = Polarity::bipolar;
    route.amount = 1.0f;
    route.destinationId = std::move(destinationId);
    route.auxSource = SourceId::none();
    route.curve = makeLinearCurve();
    route.auxCurve = makeLinearCurve();
    return appendRoute(state, std::move(route));
}

inline Curve powerCurve(float exponent)
{
    Curve curve;
    constexpr int points = 9;
    curve.points.reserve(points);
    for (int index = 0; index < points; ++index)
    {
        const auto x = static_cast<float>(index) / static_cast<float>(points - 1);
        curve.points.push_back({ x, std::pow(x, exponent), 0.0f });
    }
    return curve;
}

inline void configureAdaptiveSources(State& state, int firstMotionOneBased,
                                     int macroOneBased,
                                     MotionRateReference reference,
                                     std::uint64_t seedBase)
{
    jassert(firstMotionOneBased >= 2 && firstMotionOneBased + 2 <= motionSourceCount);
    const auto rateControl = SourceId::macro(macroOneBased);
    const auto firstIndex = firstMotionOneBased - 2;
    auto configure = [&](int component, MotionAlgorithm algorithm, float minimumRate,
                         float maximumRate, float slew, float correlation,
                         float controlDepth)
    {
        const auto index = firstIndex + component;
        auto& source = state.motionSources[static_cast<std::size_t>(index)];
        source.algorithm = algorithm;
        source.rateMode = RateMode::freeHz;
        source.rateHz = std::sqrt(minimumRate * maximumRate);
        source.slew = slew;
        source.seed = seedBase + static_cast<std::uint64_t>(index) * 0x10001ull;
        source.retrigger = RetriggerMode::transport;
        source.lanePolicy = MotionLanePolicy::destination;
        source.correlation = correlation;
        source.rateReference = reference;
        source.amplitudeReference = reference;
        source.rateControl = rateControl;
        source.rateControlDepthOctaves = controlDepth;
        source.minimumRateHz = minimumRate;
        source.maximumRateHz = maximumRate;
        source.rateCurve = makeLinearCurve();
        source.rateControlCurve = makeLinearCurve();
        source.amplitudeReferenceCurve = { { { 0.0f, 1.0f, 0.0f },
                                              { 1.0f, 1.0f, 0.0f } } };
        source.amplitudeControlCurve = { { { 0.0f, 1.0f, 0.0f },
                                            { 1.0f, 1.0f, 0.0f } } };
    };
    configure(0, MotionAlgorithm::drift, 0.03f, 2.0f, 1.0f, 0.0f, 2.0f);
    configure(1, MotionAlgorithm::smoothRandom, 2.0f, 7000.0f, 1.0f, 0.0f, 3.0f);
    configure(2, MotionAlgorithm::harmonic, 0.01f, 12000.0f, 0.0f, 0.0f, 4.0f);
}

inline bool appendAdaptiveRoute(State& state, int motionOneBased, float amount,
                                juce::String destinationId, int macroOneBased,
                                float depthExponent = 2.0f)
{
    Route route;
    route.source = SourceId::motion(motionOneBased);
    route.polarity = Polarity::bipolar;
    route.amount = amount;
    route.destinationId = std::move(destinationId);
    route.auxSource = SourceId::macro(macroOneBased);
    route.auxPolarity = Polarity::unipolar;
    route.curve = makeLinearCurve();
    route.auxCurve = powerCurve(depthExponent);
    return appendRoute(state, std::move(route));
}
}
