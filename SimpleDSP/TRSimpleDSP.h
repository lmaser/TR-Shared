#pragma once
//======================================================================
//  TRSimpleDSP.h - shared DSP primitives for TR simple plugins
//
//  Scope: FREQ-TR, DISP-TR, ECHO-TR, GRA-TR, STRE-TR.
//  This file intentionally contains small primitives, not a global
//  processBlock shell. Each plugin keeps its own creative DSP core.
//======================================================================

#include <JuceHeader.h>
#include <atomic>
#include <cmath>

namespace TR::DSP
{

//======================================================================
//  Gain
//======================================================================
inline float decibelsToGain (float dB, float floorDb = -144.0f) noexcept
{
    return (dB <= floorDb) ? 0.0f : std::exp2 (dB * 0.16609640474f);
}

inline float smoothTowards (float current, float target, float coeff) noexcept
{
    return current * coeff + target * (1.0f - coeff);
}

struct SmoothedGain
{
    float current = 1.0f;
    float target = 1.0f;

    void reset (float value = 1.0f) noexcept
    {
        current = value;
        target = value;
    }

    void setTargetDb (float dB, float floorDb = -144.0f) noexcept
    {
        target = decibelsToGain (dB, floorDb);
    }

    float next (float coeff) noexcept
    {
        current = smoothTowards (current, target, coeff);
        return current;
    }

    void snapIfClose (float epsilon = 1.0e-6f) noexcept
    {
        if (std::abs (current - target) < epsilon)
            current = target;
    }
};

//======================================================================
//  Stereo routing
//======================================================================
struct StereoSample
{
    float l = 0.0f;
    float r = 0.0f;
};

enum class ChannelMode : int
{
    LR = 0,
    MS = 1,
    Mid = 2,
    Side = 3
};

enum class SumBus : int
{
    Stereo = 0,
    ToMid = 1,
    ToSide = 2
};

enum class MixMode : int
{
    Insert = 0,
    Send = 1
};

inline ChannelMode channelModeFromInt (int value) noexcept
{
    if (value == 1) return ChannelMode::MS;
    if (value == 2) return ChannelMode::Mid;
    if (value == 3) return ChannelMode::Side;
    return ChannelMode::LR;
}

inline SumBus sumBusFromInt (int value) noexcept
{
    if (value == 1) return SumBus::ToMid;
    if (value == 2) return SumBus::ToSide;
    return SumBus::Stereo;
}

inline MixMode mixModeFromInt (int value) noexcept
{
    return value == 1 ? MixMode::Send : MixMode::Insert;
}

inline StereoSample applyModeIn (StereoSample s, ChannelMode mode) noexcept
{
    switch (mode)
    {
        case ChannelMode::MS:
        {
            const float mid = (s.l + s.r) * 0.5f;
            const float side = (s.l - s.r) * 0.5f;
            return { mid, side };
        }
        case ChannelMode::Mid:
        {
            const float mid = (s.l + s.r) * 0.5f;
            return { mid, mid };
        }
        case ChannelMode::Side:
        {
            const float side = (s.l - s.r) * 0.5f;
            return { side, side };
        }
        case ChannelMode::LR:
        default:
            return s;
    }
}

inline StereoSample applyModeOut (StereoSample s, ChannelMode mode) noexcept
{
    switch (mode)
    {
        case ChannelMode::MS:
            return { s.l + s.r, s.l - s.r };
        case ChannelMode::Mid:
        {
            const float mono = (s.l + s.r) * 0.5f;
            return { mono, mono };
        }
        case ChannelMode::Side:
        {
            const float mono = (s.l + s.r) * 0.5f;
            return { mono, -mono };
        }
        case ChannelMode::LR:
        default:
            return s;
    }
}

struct MixSettings
{
    MixMode mode = MixMode::Insert;
    SumBus sumBus = SumBus::Stereo;
    float mix = 1.0f;
    float dryLevel = 0.0f;
    float wetLevel = 1.0f;
};

inline StereoSample mixDryWet (StereoSample dry, StereoSample wet, MixSettings settings) noexcept
{
    if (settings.mode == MixMode::Send)
    {
        dry.l *= settings.dryLevel;
        dry.r *= settings.dryLevel;
        wet.l *= settings.wetLevel;
        wet.r *= settings.wetLevel;
    }
    else
    {
        wet.l *= settings.mix;
        wet.r *= settings.mix;
        dry.l *= 1.0f - settings.mix;
        dry.r *= 1.0f - settings.mix;
    }

    switch (settings.sumBus)
    {
        case SumBus::ToMid:
        {
            const float midBus = (wet.l + wet.r) * 0.5f;
            return { dry.l + midBus, dry.r + midBus };
        }
        case SumBus::ToSide:
        {
            const float sideBus = (wet.l - wet.r) * 0.5f;
            return { dry.l + sideBus, dry.r - sideBus };
        }
        case SumBus::Stereo:
        default:
            return { dry.l + wet.l, dry.r + wet.r };
    }
}

//======================================================================
//  Meters
//======================================================================
inline float stereoPeak (StereoSample s) noexcept
{
    return juce::jmax (std::abs (s.l), std::abs (s.r));
}

inline void observePeak (float& peak, float sample) noexcept
{
    peak = juce::jmax (peak, std::abs (sample));
}

inline void observePeak (float& peak, StereoSample s, float gain = 1.0f) noexcept
{
    peak = juce::jmax (peak, stereoPeak ({ s.l * gain, s.r * gain }));
}

inline float bufferPeak (const juce::AudioBuffer<float>& buffer, int numChannels, int numSamples, float gain = 1.0f) noexcept
{
    float peak = 0.0f;
    const int channelsToMeasure = juce::jmin (buffer.getNumChannels(), numChannels);
    for (int ch = 0; ch < channelsToMeasure; ++ch)
        peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, numSamples) * gain);
    return juce::jmax (0.0f, peak);
}

inline void publishPeak (std::atomic<float>& destination, float peak) noexcept
{
    destination.store (juce::jmax (0.0f, peak), std::memory_order_relaxed);
}

struct BlockPeak
{
    float peak = 0.0f;

    void reset() noexcept { peak = 0.0f; }

    void observe (StereoSample s, float gain = 1.0f) noexcept
    {
        observePeak (peak, s, gain);
    }

    void observe (float sample) noexcept
    {
        observePeak (peak, sample);
    }

    void publishTo (std::atomic<float>& destination) const noexcept
    {
        publishPeak (destination, peak);
    }
};

} // namespace TR::DSP
