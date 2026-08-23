#pragma once

#include "../State/TRModulationState.h"

namespace TR::Modulation::Recipes
{
struct OrganicRandomSourceConfig
{
    std::uint64_t seed = 1;
    float driftRateAHz = 0.1f;
    float driftRateBHz = 0.16f;
    OrganicRateLaw rateLaw = OrganicRateLaw::quadraticControl;
    OrganicBlendLaw blendLaw = OrganicBlendLaw::highControl;
    MotionRateReference reference = MotionRateReference::none;
    float slowRateMultiplier = 1.0f;
    float fastRateMultiplier = 1.0f;
    float fastRateBaseHz = 2.0f;
    float fastRateRangeHz = 16.0f;
    float fastRateExtraHz = 0.0f;
    float maximumFastRateHz = 220.0f;
    float maximumBlend = 0.35f;
};

inline void configureOrganicRandomSource(State& state, int motionOneBased,
                                         int macroOneBased,
                                         const OrganicRandomSourceConfig& config)
{
    jassert(motionOneBased >= 2 && motionOneBased <= motionSourceCount);
    macroOneBased = juce::jlimit(1, macroCount, macroOneBased);
    auto& source = state.motionSources[static_cast<std::size_t>(motionOneBased - 2)];
    source.algorithm = MotionAlgorithm::organicRandom;
    source.seed = config.seed;
    source.laneSeedStride = 1;
    source.laneSeedXor = 0;
    source.seedOffset = 0;
    source.retrigger = RetriggerMode::transport;
    source.lanePolicy = MotionLanePolicy::stereo;
    source.correlation = 0.0f;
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
    source.adaptiveProfile = AdaptiveResponseProfile::none;
    source.adaptiveComponent = AdaptiveResponseComponent::none;
    source.adaptiveControlSmoothingSeconds = 0.050f;
    source.organicRateLaw = config.rateLaw;
    source.organicBlendLaw = config.blendLaw;
    source.organicDriftRateAHz = config.driftRateAHz;
    source.organicDriftRateBHz = config.driftRateBHz;
    source.organicSlowRateMultiplier = config.slowRateMultiplier;
    source.organicFastRateMultiplier = config.fastRateMultiplier;
    source.organicFastRateBaseHz = config.fastRateBaseHz;
    source.organicFastRateRangeHz = config.fastRateRangeHz;
    source.organicFastRateExtraHz = config.fastRateExtraHz;
    source.organicMaximumFastRateHz = config.maximumFastRateHz;
    source.organicMaximumBlend = config.maximumBlend;
}

inline bool appendOrganicRoute(State& state, int motionOneBased,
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

inline bool appendMacroDepthRoute(State& state, int macroOneBased,
                                  juce::String destinationId)
{
    Route route;
    route.source = SourceId::macro(macroOneBased);
    route.polarity = Polarity::unipolar;
    route.amount = 1.0f;
    route.destinationId = std::move(destinationId);
    route.auxSource = SourceId::none();
    route.curve = makeLinearCurve();
    route.auxCurve = makeLinearCurve();
    return appendRoute(state, std::move(route));
}
}
