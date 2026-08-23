#pragma once

#include "../Runtime/TRModulationRuntime.h"

#include <cmath>
#include <stdexcept>

namespace TR::Modulation::Tests
{
inline void verifyRandomHoldStateContinuity()
{
    using namespace Runtime;
    CompiledRandomHold config;
    config.rateMode = RateMode::freeHz;
    config.rateHz = 2.0f;
    config.slew = 0.0f;
    config.seed = 0x123456789ull;
    config.retrigger = RetriggerMode::freeRun;

    RandomHoldSource source;
    source.prepare(100.0);
    source.configure(config, true);
    for (int sample = 0; sample < 60; ++sample)
        source.processSample(nullptr, sample);

    auto rateChanged = config;
    rateChanged.rateHz = 5.0f;
    source.configure(rateChanged, true);
    const auto preservedRateValue = source.processSample(nullptr, 0);
    RandomHoldSource freshRate;
    freshRate.prepare(100.0);
    freshRate.configure(rateChanged, true);
    const auto resetRateValue = freshRate.processSample(nullptr, 0);
    if (std::abs(preservedRateValue - resetRateValue) <= 1.0e-6f)
        throw std::runtime_error("Random Hold rate automation reset its seeded phase");

    auto slewChanged = rateChanged;
    slewChanged.slew = 1.0f;
    source.configure(slewChanged, true);
    const auto preservedSlewValue = source.processSample(nullptr, 0);
    RandomHoldSource freshSlew;
    freshSlew.prepare(100.0);
    freshSlew.configure(slewChanged, true);
    const auto resetSlewValue = freshSlew.processSample(nullptr, 0);
    if (std::abs(preservedSlewValue - resetSlewValue) <= 1.0e-6f)
        throw std::runtime_error("Random Hold slew automation reset its seeded phase");

    auto seedChanged = slewChanged;
    seedChanged.seed += 1;
    source.configure(seedChanged, true);
    RandomHoldSource freshSeed;
    freshSeed.prepare(100.0);
    freshSeed.configure(seedChanged, true);
    if (source.processSample(nullptr, 0) != freshSeed.processSample(nullptr, 0))
        throw std::runtime_error("Random Hold seed change was not deterministic");

    auto retriggerChanged = seedChanged;
    retriggerChanged.retrigger = RetriggerMode::transport;
    source.configure(retriggerChanged, true);
    RandomHoldSource freshRetrigger;
    freshRetrigger.prepare(100.0);
    freshRetrigger.configure(retriggerChanged, true);
    if (source.processSample(nullptr, 0) != freshRetrigger.processSample(nullptr, 0))
        throw std::runtime_error("Random Hold retrigger change was not deterministic");

    auto transportConfig = config;
    transportConfig.rateMode = RateMode::freeHz;
    transportConfig.rateHz = 2.0f;
    transportConfig.slew = 0.0f;
    transportConfig.retrigger = RetriggerMode::transport;
    TransportContext firstBlock;
    firstBlock.samplePositionValid = true;
    firstBlock.blockStartSample = 37;
    RandomHoldSource transportA;
    transportA.prepare(100.0);
    transportA.configure(transportConfig, true);
    const auto firstValue = transportA.processSample(&firstBlock, 0);

    TransportContext samePosition = firstBlock;
    RandomHoldSource transportB;
    transportB.prepare(100.0);
    transportB.configure(transportConfig, true);
    const auto sameValue = transportB.processSample(&samePosition, 0);
    if (firstValue != sameValue)
        throw std::runtime_error("Random Hold transport position was not deterministic");

    TransportContext nextBlock = firstBlock;
    nextBlock.blockStartSample += 50;
    const auto nextValue = transportA.processSample(&nextBlock, 0);
    if (nextValue == firstValue)
        throw std::runtime_error("Random Hold transport position did not advance");
}
}
