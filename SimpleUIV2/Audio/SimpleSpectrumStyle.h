#pragma once

#include <JuceHeader.h>

#include <array>
#include "../../AudioAnalysis/SpectrumState.h"

namespace TR::SimpleUIV2
{
using SpectrumViewMode = AudioAnalysis::SpectrumViewMode;
using SpectrumPalette = AudioAnalysis::SpectrumPalette;
using SpectrumDisplayState = AudioAnalysis::SpectrumDisplayState;
using AudioAnalysis::sanitiseSpectrumDisplayState;
using AudioAnalysis::readSpectrumDisplayState;
using AudioAnalysis::writeSpectrumDisplayState;
using AudioAnalysis::applySpectrumTilt;
using AudioAnalysis::spectrumLevelFromDecibels;
juce::Colour spectrumPaletteColour(SpectrumPalette, float normalisedLevel) noexcept;
juce::String spectrumPaletteName(SpectrumPalette);
juce::String spectrumViewModeName(SpectrumViewMode);

namespace SpectrumStateKeys = AudioAnalysis::SpectrumStateKeys;
}
