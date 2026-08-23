#pragma once

#include "../Style/SimpleTokens.h"
#include "../Style/SimpleV2LookAndFeel.h"
#include "../Interaction/SimpleFocusVisibility.h"
#include "SimpleCompactSelectorGeometry.h"

#include <JuceHeader.h>
#include <functional>
#include <algorithm>
#include <utility>
#include <vector>

namespace TR::SimpleUIV2
{
// Product-neutral compact selector used when a specialist workbench needs a
// discrete choice without inheriting the geometry of a parameter row.  Label,
// value and caret share one shell; consumers own only binding and placement.
class SimpleChoiceSelector final : public juce::Button
{
public:
    static constexpr int canonicalHeight = 34;

    explicit SimpleChoiceSelector(juce::String stableLabel = {})
        : juce::Button(stableLabel), label(std::move(stableLabel))
    {
        setClickingTogglesState(false);
        setWantsKeyboardFocus(true);
        setTitle("Choose " + label.toLowerCase());
        onClick = [this] { showChoiceMenu(); };
        updateAccessibility();
    }

    void setContent(juce::String newLabel, std::vector<juce::String> newChoices,
                    int newSelectedIndex, juce::String newTooltip = {})
    {
        label = std::move(newLabel);
        choices = std::move(newChoices);
        ids.clear();
        for (int index = 0; index < static_cast<int>(choices.size()); ++index)
            ids.push_back(index + 1);
        tooltip = std::move(newTooltip);
        selected = choices.empty() ? -1
                                   : juce::jlimit(0, static_cast<int>(choices.size()) - 1,
                                                  newSelectedIndex);
        setTitle("Choose " + label.toLowerCase());
        setTooltip(tooltip);
        updateAccessibility();
        repaint();
    }

    void addItem(const juce::String& itemText, int itemId)
    {
        if (itemId <= 0) return;
        choices.push_back(itemText);
        ids.push_back(itemId);
        if (selected < 0) selected = 0;
        updateAccessibility();
        repaint();
    }

    void changeItemText(int itemId, const juce::String& itemText)
    {
        const auto found = std::find(ids.begin(), ids.end(), itemId);
        if (found == ids.end()) return;
        choices[static_cast<std::size_t>(std::distance(ids.begin(), found))] = itemText;
        updateAccessibility();
        repaint();
    }

    void setSelectedId(int itemId, juce::NotificationType notification)
    {
        const auto found = std::find(ids.begin(), ids.end(), itemId);
        if (found == ids.end()) return;
        const auto next = static_cast<int>(std::distance(ids.begin(), found));
        if (selected == next) return;
        selected = next;
        updateAccessibility();
        repaint();
        if (notification != juce::dontSendNotification && onChange) onChange();
    }

    int getSelectedId() const noexcept
    {
        return selected >= 0 && selected < static_cast<int>(ids.size())
            ? ids[static_cast<std::size_t>(selected)] : 0;
    }

    void setSelectedIndex(int newSelectedIndex)
    {
        const auto next = choices.empty() ? -1
                                          : juce::jlimit(0, static_cast<int>(choices.size()) - 1,
                                                         newSelectedIndex);
        if (selected == next) return;
        selected = next;
        updateAccessibility();
        repaint();
    }

    void setSemanticAvailable(bool available, juce::String unavailableReason = {})
    {
        semanticAvailable = available;
        reason = std::move(unavailableReason);
        setEnabled(available);
        updateAccessibility();
        repaint();
    }

    int selectedIndex() const noexcept { return selected; }
    juce::String selectedText() const
    {
        return selected >= 0 && selected < static_cast<int>(choices.size())
                   ? choices[static_cast<std::size_t>(selected)] : juce::String("-");
    }

    bool visibleTextFits() const
    {
        const auto fits = [](const juce::Font& font, const juce::String& displayText,
                             int availableWidth, float minimumScale)
        {
            juce::GlyphArrangement glyphs;
            glyphs.addLineOfText(font, displayText, 0.0f, 0.0f);
            return glyphs.getBoundingBox(0, -1, true).getWidth() * minimumScale
                   <= static_cast<float>(juce::jmax(0, availableWidth)) + 0.5f;
        };
        const auto compact = getWidth() < 116;
        if (compact)
        {
            auto textArea = getLocalBounds().reduced(7, 2);
            auto labelArea = textArea.removeFromTop(textArea.getHeight() / 2);
            textArea.removeFromRight(12);
            return fits(simpleTechnicalFont(defaultTokens().type.selectorMetadata, true),
                        label, labelArea.getWidth(), 0.9f)
                && fits(simpleTechnicalFont(defaultTokens().type.functional, true),
                        selectedText(), textArea.getWidth(), 0.9f);
        }
        const auto geometry = calculateCompactSelectorGeometry(getLocalBounds(), true);
        return fits(simpleTechnicalFont(defaultTokens().type.selectorMetadata, true),
                    label, geometry.label.getWidth(), 1.0f)
            && fits(simpleTechnicalFont(defaultTokens().type.functional, true),
                    selectedText(), geometry.value.getWidth(), 1.0f);
    }

    std::function<void(int)> onChoiceSelected;
    std::function<void()> onChange;

    void paintButton(juce::Graphics& g, bool highlighted, bool down) override
    {
        auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        const auto divider = simpleColour(SimpleColourRole::divider, this);
        const auto background = simpleColour(SimpleColourRole::background, this);
        const auto surface = simpleColour(SimpleColourRole::surface, this);
        const auto textColour = simpleColour(isEnabled() ? SimpleColourRole::text
                                                          : SimpleColourRole::secondaryText, this);

        g.setColour((highlighted || down) ? surface.withAlpha(down ? 0.9f : 0.65f)
                                          : background.withAlpha(0.18f));
        g.fillRect(bounds);
        g.setColour(divider);
        g.drawRect(bounds, 1.0f);

        const auto compact = getWidth() < 116;
        if (compact)
        {
            auto textArea = getLocalBounds().reduced(7, 2);
            auto labelArea = textArea.removeFromTop(textArea.getHeight() / 2);
            auto caretArea = textArea.removeFromRight(12);
            g.setColour(textColour);
            g.setFont(simpleTechnicalFont(defaultTokens().type.selectorMetadata, true));
            g.drawFittedText(label, labelArea, juce::Justification::centredLeft, 1, 0.9f);
            g.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
            g.drawFittedText(selectedText(), textArea, juce::Justification::centredLeft, 1, 0.9f);
            g.setFont(simpleTechnicalFont(defaultTokens().type.auxiliary, true));
            g.setColour(textColour.withAlpha(isEnabled() ? 0.82f : 0.52f));
            g.drawText(juce::String::fromUTF8("\xe2\x96\xbe"), caretArea,
                       juce::Justification::centred);
        }
        else
        {
            const auto geometry = calculateCompactSelectorGeometry(getLocalBounds(), true);
            g.setColour(textColour);
            g.setFont(simpleTechnicalFont(defaultTokens().type.selectorMetadata, true));
            g.drawText(label, geometry.label, juce::Justification::centredLeft, false);
            g.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
            g.drawText(selectedText(), geometry.value, juce::Justification::centred, false);
            g.setFont(simpleTechnicalFont(defaultTokens().type.auxiliary, true));
            g.setColour(textColour.withAlpha(isEnabled() ? 0.82f : 0.52f));
            g.drawText(juce::String::fromUTF8("\xe2\x96\xbe"), geometry.action,
                       juce::Justification::centred);
        }

        if (shouldPaintKeyboardFocus(*this))
        {
            g.setColour(simpleColour(SimpleColourRole::focus, this));
            const auto thickness = static_cast<float>(defaultTokens().interaction.focusRingWidth);
            const auto focus = getLocalBounds().reduced(2, 2).toFloat();
            g.drawLine(focus.getX(), focus.getY(), focus.getRight(), focus.getY(), thickness);
            g.drawLine(focus.getX(), focus.getBottom() - 1.0f,
                       focus.getRight(), focus.getBottom() - 1.0f, thickness);
        }
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        noteKeyboardInteraction(*this);
        if (!isEnabled() || !semanticAvailable || choices.empty()) return false;
        if (key == juce::KeyPress::leftKey || key == juce::KeyPress::upKey)
        {
            choose(juce::jmax(0, selected - 1));
            return true;
        }
        if (key == juce::KeyPress::rightKey || key == juce::KeyPress::downKey)
        {
            choose(juce::jmin(static_cast<int>(choices.size()) - 1, selected + 1));
            return true;
        }
        return juce::Button::keyPressed(key);
    }

    void focusGained(FocusChangeType cause) override { noteFocusCause(*this, cause); }
    void focusLost(FocusChangeType) override { clearKeyboardFocusVisible(*this); }
    void mouseDown(const juce::MouseEvent& event) override
    {
        clearKeyboardFocusVisible(*this);
        juce::Button::mouseDown(event);
    }

private:
    void choose(int index)
    {
        if (index < 0 || index >= static_cast<int>(choices.size()) || index == selected) return;
        selected = index;
        updateAccessibility();
        repaint();
        if (onChoiceSelected) onChoiceSelected(index);
        if (onChange) onChange();
    }

    void showChoiceMenu()
    {
        if (!isEnabled() || !semanticAvailable || choices.empty()) return;
        juce::PopupMenu menu;
        for (std::size_t index = 0; index < choices.size(); ++index)
            menu.addItem(static_cast<int>(index) + 1, choices[index], true,
                         static_cast<int>(index) == selected);

        juce::Component::SafePointer<SimpleChoiceSelector> safe(this);
        const auto target = getScreenBounds();
        showSimplePopupMenuAsync(menu, *this,
                                 juce::PopupMenu::Options()
                                     .withTargetScreenArea(target)
                                     .withMinimumWidth(juce::jmax(120, target.getWidth())),
                                 [safe](int result)
                                 {
                                     if (safe != nullptr && result > 0) safe->choose(result - 1);
                                 });
    }

    void updateAccessibility()
    {
        const auto state = semanticAvailable ? selectedText()
                                             : (reason.isNotEmpty() ? reason : juce::String("unavailable"));
        setDescription(label + ", current value " + state);
        setTooltip(tooltip.isNotEmpty() ? tooltip : getDescription());
    }

    juce::String label;
    juce::String tooltip;
    juce::String reason;
    std::vector<juce::String> choices;
    std::vector<int> ids;
    int selected = -1;
    bool semanticAvailable = true;
};
}
