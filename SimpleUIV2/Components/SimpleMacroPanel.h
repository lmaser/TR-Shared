#pragma once

#include "SimpleDescriptorControl.h"
#include "../Style/SimpleV2LookAndFeel.h"

#include <array>
#include <functional>
#include <memory>

namespace TR::SimpleUIV2
{
class SimpleMacroPanel final : public juce::Component
{
public:
    static constexpr int canonicalWidth = 200;
    static constexpr int headerHeight = SharedSurfaceLayout::headerHeight;

    explicit SimpleMacroPanel(SimpleJuceBackend& backendToUse)
        : backend(backendToUse)
    {
        setComponentID("macro-panel");
        for (int index = 0; index < static_cast<int>(macroKnobs.size()); ++index)
        {
            SimpleControlSpec spec;
            spec.controlId = "panel-macro-" + std::to_string(index);
            spec.parameterId = "mod_macro_" + std::to_string(index + 1);
            spec.label = "MACRO " + std::to_string(index + 1);
            spec.role = ControlRole::macro;
            spec.valueFormat.enabled = true;
            spec.valueFormat.decimalPlaces = 1;
            spec.valueFormat.scale = 100.0;
            spec.valueFormat.suffix = " %";

            SimpleControlCallbacks callbacks;
            callbacks.setMacroName = [this, index](const juce::String& name)
            {
                backend.setMacroName(index, name);
            };
            auto knob = std::make_unique<SimpleDescriptorControl>(
                spec, backend, ControlPresentation::macro, callbacks);
            knob->setRotaryDiameter(36);
            addAndMakeVisible(*knob);
            macroKnobs[static_cast<std::size_t>(index)] = std::move(knob);
        }
    }

    std::function<void()> onOpenMatrix;
    std::function<void(int)> onOpenMacroMatrix;

    void setMacroNames(const std::array<juce::String, 8>& names)
    {
        for (int index = 0; index < static_cast<int>(macroKnobs.size()); ++index)
        {
            auto label = names[static_cast<std::size_t>(index)].trim();
            if (label.isEmpty()) label = "MACRO " + juce::String(index + 1);
            macroKnobs[static_cast<std::size_t>(index)]->setDisplayLabelOverride(label);
        }
    }

    void resized() override
    {
        auto area = getLocalBounds();
        area.removeFromTop(headerHeight);
        area = area.reduced(8);
        const int columnWidth = area.getWidth() / 2;
        const int cellHeight = area.getHeight() / 4;
        for (int index = 0; index < static_cast<int>(macroKnobs.size()); ++index)
        {
            const int column = index / 4;
            const int row = index % 4;
            macroKnobs[static_cast<std::size_t>(index)]->setBounds(
                area.getX() + column * columnWidth + 2,
                area.getY() + row * cellHeight + 4,
                columnWidth - 4, cellHeight - 8);
        }
    }

    void paint(juce::Graphics& graphics) override
    {
        graphics.fillAll(simpleColour(SimpleColourRole::surface, this));
        graphics.setColour(simpleColour(SimpleColourRole::divider, this));
        graphics.drawLine(0.0f, 0.0f, 0.0f, static_cast<float>(getHeight()), 1.0f);
        graphics.drawHorizontalLine(headerHeight - 1, 12.0f,
                                    static_cast<float>(getWidth() - 12));
        graphics.setColour(simpleColour(SimpleColourRole::text, this));
        graphics.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
        graphics.drawText("MACROS", 12, 0, getWidth() - 48, headerHeight,
                          juce::Justification::centredLeft, false);
        graphics.setColour(simpleColour(SimpleColourRole::secondaryText, this));
        graphics.setFont(simpleTechnicalFont(defaultTokens().type.contextualChip));
        graphics.drawText("8", getWidth() - 32, 0, 20, headerHeight,
                          juce::Justification::centredRight, false);
    }

private:
    SimpleJuceBackend& backend;
    std::array<std::unique_ptr<SimpleDescriptorControl>, 8> macroKnobs;
};
}
