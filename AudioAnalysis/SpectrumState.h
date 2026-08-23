#pragma once

#include <JuceHeader.h>

#include <cmath>

namespace TR::AudioAnalysis
{
enum class SpectrumViewMode { line = 0, heat, both };
enum class SpectrumPalette { trWarm = 0, aurora, ice, mono, count };

struct SpectrumDisplayState
{
    bool showInput = true;
    bool showOutput = true;
    SpectrumViewMode viewMode = SpectrumViewMode::both;
    SpectrumPalette palette = SpectrumPalette::trWarm;
    float tiltDbPerOctave = 0.0f;
};

inline bool operator==(const SpectrumDisplayState& a,
                       const SpectrumDisplayState& b) noexcept
{
    return a.showInput == b.showInput && a.showOutput == b.showOutput
        && a.viewMode == b.viewMode && a.palette == b.palette
        && std::abs(a.tiltDbPerOctave - b.tiltDbPerOctave) < 0.0001f;
}

inline bool operator!=(const SpectrumDisplayState& a,
                       const SpectrumDisplayState& b) noexcept
{
    return !(a == b);
}

inline SpectrumDisplayState sanitiseSpectrumDisplayState(
    SpectrumDisplayState state) noexcept
{
    if (state.viewMode < SpectrumViewMode::line || state.viewMode > SpectrumViewMode::both)
        state.viewMode = SpectrumViewMode::both;
    if (state.palette < SpectrumPalette::trWarm || state.palette >= SpectrumPalette::count)
        state.palette = SpectrumPalette::trWarm;
    if (!std::isfinite(state.tiltDbPerOctave)) state.tiltDbPerOctave = 0.0f;
    state.tiltDbPerOctave = juce::jlimit(-12.0f, 12.0f, state.tiltDbPerOctave);
    state.tiltDbPerOctave = std::round(state.tiltDbPerOctave * 2.0f) * 0.5f;
    return state;
}

namespace SpectrumStateKeys
{
inline constexpr const char* input = "uiSpectrumInput";
inline constexpr const char* output = "uiSpectrumOutput";
inline constexpr const char* view = "uiSpectrumView";
inline constexpr const char* palette = "uiSpectrumPalette";
inline constexpr const char* tilt = "uiSpectrumTiltDbPerOctave";
}

inline SpectrumDisplayState readSpectrumDisplayState(const juce::ValueTree& tree) noexcept
{
    SpectrumDisplayState state;
    state.showInput = static_cast<bool>(tree.getProperty(SpectrumStateKeys::input, state.showInput));
    state.showOutput = static_cast<bool>(tree.getProperty(SpectrumStateKeys::output, state.showOutput));
    state.viewMode = static_cast<SpectrumViewMode>(static_cast<int>(
        tree.getProperty(SpectrumStateKeys::view, static_cast<int>(state.viewMode))));
    state.palette = static_cast<SpectrumPalette>(static_cast<int>(
        tree.getProperty(SpectrumStateKeys::palette, static_cast<int>(state.palette))));
    state.tiltDbPerOctave = static_cast<float>(static_cast<double>(
        tree.getProperty(SpectrumStateKeys::tilt, state.tiltDbPerOctave)));
    return sanitiseSpectrumDisplayState(state);
}

inline void writeSpectrumDisplayState(juce::ValueTree& tree,
                                      const SpectrumDisplayState& source)
{
    const auto state = sanitiseSpectrumDisplayState(source);
    tree.setProperty(SpectrumStateKeys::input, state.showInput, nullptr);
    tree.setProperty(SpectrumStateKeys::output, state.showOutput, nullptr);
    tree.setProperty(SpectrumStateKeys::view, static_cast<int>(state.viewMode), nullptr);
    tree.setProperty(SpectrumStateKeys::palette, static_cast<int>(state.palette), nullptr);
    tree.setProperty(SpectrumStateKeys::tilt, state.tiltDbPerOctave, nullptr);
}

inline float applySpectrumTilt(float measuredDb, float frequencyHz,
                               float tiltDbPerOctave) noexcept
{
    if (tiltDbPerOctave == 0.0f || !std::isfinite(frequencyHz) || frequencyHz <= 0.0f)
        return measuredDb;
    return measuredDb + juce::jlimit(-12.0f, 12.0f, tiltDbPerOctave)
                            * std::log2(frequencyHz / 1000.0f);
}

inline float spectrumLevelFromDecibels(float decibels, float floorDb = -96.0f,
                                       float ceilingDb = -12.0f) noexcept
{
    if (!std::isfinite(decibels) || !std::isfinite(floorDb)
        || !std::isfinite(ceilingDb) || ceilingDb <= floorDb)
        return 0.0f;
    return juce::jlimit(0.0f, 1.0f, (decibels - floorDb) / (ceilingDb - floorDb));
}
}
