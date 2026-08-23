#pragma once

#include "../Runtime/SimpleJuceBackend.h"

#include <JuceHeader.h>

namespace TR::SimpleUIV2
{
struct TRPresetEntry
{
    juce::String name;
    bool factory = false;
    juce::File file;
};

class TRPresetManager
{
public:
    TRPresetManager(const SimplePluginDefinition& definition, SimpleJuceBackend& backend,
                    juce::File testRoot = {});
    TRPresetManager(ProductSpec product, PresetSpec preset, SimpleJuceBackend& backend,
                    juce::File testRoot = {});

    const std::vector<TRPresetEntry>& presets() const noexcept;
    juce::String currentName() const;
    bool isModified() const;
    bool isModified(const ParameterSnapshot& parameters,
                    const MusicalState& musicalState) const;
    bool canNavigate(int direction) const;
    bool currentIsUserPreset() const;
    juce::File libraryFolder() const;

    void refresh();
    juce::Result load(const juce::String& name);
    juce::Result navigate(int direction);
    juce::Result saveAs(const juce::String& name, bool replaceExisting = false);
    juce::Result renameCurrent(const juce::String& name);
    juce::Result deleteCurrent();
    juce::Result importPreset(const juce::File& source, bool replaceExisting = false);
    juce::Result exportCurrent(const juce::File& target) const;

private:
    PresetPayload currentPayload() const;
    PresetPayload defaultPayload() const;
    juce::Result apply(const PresetPayload& payload);
    juce::Result read(const juce::File& file, PresetPayload& payload, juce::String& name) const;
    juce::Result write(const juce::File& target, const juce::String& name,
                       const PresetPayload& payload) const;
    juce::File fileForName(const juce::String& name) const;
    static juce::String legalName(const juce::String& name);
    static bool equal(const PresetPayload& left, const PresetPayload& right);

    ProductSpec product;
    PresetSpec preset;
    SimpleJuceBackend& backend;
    juce::File folder;
    std::vector<TRPresetEntry> entries;
    juce::String selectedName { "Default" };
    PresetPayload selectedPayload;
};
}
