#pragma once

#include "TRParameterModulationBridge.h"

namespace TR::Modulation::Integration
{
template <typename MusicalState>
bool readPresetState(const MusicalState& source, State& destination) noexcept
{
    if (const auto text = source.textValues.find(presetStateId);
        text != source.textValues.end())
    {
        const auto xml = juce::XmlDocument::parse(juce::String(text->second));
        if (xml == nullptr) return false;
        const auto decoded = decodeState(juce::ValueTree::fromXml(*xml));
        if (!decoded.ok) return false;
        destination = decoded.state;
        return true;
    }

    const auto marker = source.values.find(presetStateId);
    if (marker == source.values.end() || marker->second != 0.0) return false;
    destination = makeDefaultState();
    return true;
}

template <typename MusicalState>
bool writePresetState(MusicalState& destination, const State& modulation)
{
    ValidationReport report;
    const auto tree = encodeState(modulation, &report);
    if (!tree.has_value()) return false;
    const auto xml = tree->createXml();
    if (xml == nullptr) return false;

    destination.textValues[presetStateId] =
        xml->toString(juce::XmlElement::TextFormat().singleLine()).toStdString();
    return true;
}
}
