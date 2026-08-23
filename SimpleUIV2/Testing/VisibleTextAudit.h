#pragma once

#include "../Components/SimpleChoiceSelector.h"

#include <JuceHeader.h>

#include <vector>

namespace TR::SimpleUIV2::Tests
{
inline float measuredTextWidth(const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText(font, text, 0.0f, 0.0f);
    return glyphs.getBoundingBox(0, -1, true).getWidth();
}

inline bool containsEllipsis(const juce::String& text)
{
    return text.contains("...") || text.contains(juce::String::fromUTF8("\xe2\x80\xa6"));
}

inline void collectVisibleTextFailures(juce::Component& component,
                                       std::vector<juce::String>& failures)
{
    if (component.isShowing())
    {
        const auto identity = component.getComponentID().isNotEmpty()
                                  ? component.getComponentID() : component.getTitle();
        if (auto* label = dynamic_cast<juce::Label*>(&component); label != nullptr)
        {
            const auto text = label->getText();
            const auto available = label->getBorderSize()
                                       .subtractedFrom(label->getLocalBounds()).getWidth();
            if (containsEllipsis(text))
                failures.push_back(identity + ": explicit ellipsis in Label text");
            if (!text.containsChar('\n') && text.isNotEmpty()
                && measuredTextWidth(label->getFont(), text)
                       * label->getMinimumHorizontalScale()
                       > static_cast<float>(available) + 0.5f)
                failures.push_back(identity + ": Label text cannot fit its declared bounds");
        }
        else if (auto* button = dynamic_cast<juce::TextButton*>(&component); button != nullptr)
        {
            const auto text = button->getButtonText();
            if (containsEllipsis(text))
                failures.push_back(identity + ": explicit ellipsis in button text");
            const auto font = button->getLookAndFeel().getTextButtonFont(*button,
                                                                         button->getHeight());
            if (text.isNotEmpty() && measuredTextWidth(font, text) * 0.7f
                                          > static_cast<float>(button->getWidth() - 8) + 0.5f)
                failures.push_back(identity + ": button text cannot fit at minimum scale");
        }
        else if (auto* choice = dynamic_cast<SimpleChoiceSelector*>(&component); choice != nullptr)
        {
            if (containsEllipsis(choice->selectedText()))
                failures.push_back(identity + ": explicit ellipsis in selected choice");
            if (!choice->visibleTextFits())
                failures.push_back(identity + ": selector label/value does not fit");
        }
    }
    for (auto* child : component.getChildren())
        collectVisibleTextFailures(*child, failures);
}

inline std::vector<juce::String> auditVisibleText(juce::Component& root)
{
    std::vector<juce::String> failures;
    collectVisibleTextFailures(root, failures);
    return failures;
}
}
