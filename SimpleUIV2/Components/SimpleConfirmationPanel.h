#pragma once

#include "../Style/SimpleV2LookAndFeel.h"

#include <JuceHeader.h>
#include <functional>

namespace TR::SimpleUIV2
{
class SimpleConfirmationPanel final : public juce::Component
{
public:
    using Completion = std::function<void(bool)>;

    SimpleConfirmationPanel(juce::String heading,
                            juce::String message,
                            juce::String confirmText,
                            Completion completionToUse)
        : completion(std::move(completionToUse))
    {
        setComponentID("confirmation-overlay");
        setTitle(std::move(heading));
        setDescription(std::move(message));
        setWantsKeyboardFocus(true);

        title.setText(getTitle(), juce::dontSendNotification);
        title.setComponentID("confirmation-title");
        title.setFont(simpleFont(20.0f, true));
        title.setInterceptsMouseClicks(false, false);

        body.setText(getDescription(), juce::dontSendNotification);
        body.setComponentID("confirmation-message");
        body.setFont(simpleFont(13.0f));
        body.setJustificationType(juce::Justification::topLeft);
        body.setMinimumHorizontalScale(1.0f);
        body.setInterceptsMouseClicks(false, false);

        confirm.setButtonText(std::move(confirmText));
        confirm.setComponentID("confirmation-confirm");
        confirm.setTitle("Confirm action");
        cancel.setComponentID("confirmation-cancel");
        cancel.setTitle("Cancel action");
        confirm.onClick = [this] { dismiss(true); };
        cancel.onClick = [this] { dismiss(false); };

        addAndMakeVisible(title);
        addAndMakeVisible(body);
        addAndMakeVisible(confirm);
        addAndMakeVisible(cancel);
    }

    void parentHierarchyChanged() override
    {
        if (isShowing()) cancel.grabKeyboardFocus();
    }

    void paint(juce::Graphics& graphics) override
    {
        graphics.fillAll(juce::Colours::black.withAlpha(0.78f));
        graphics.setColour(simpleColour(SimpleColourRole::background, this));
        graphics.fillRect(panelBounds);
        graphics.setColour(simpleColour(SimpleColourRole::text, this));
        graphics.drawRect(panelBounds, 1);
        graphics.setColour(simpleColour(SimpleColourRole::divider, this));
        graphics.drawHorizontalLine(panelBounds.getY() + 60,
                                    static_cast<float>(panelBounds.getX() + 20),
                                    static_cast<float>(panelBounds.getRight() - 20));
    }

    void resized() override
    {
        constexpr int panelWidth = 430;
        constexpr int panelHeight = 220;
        panelBounds = juce::Rectangle<int>(
                          juce::jmin(panelWidth, juce::jmax(1, getWidth() - 18)),
                          juce::jmin(panelHeight, juce::jmax(1, getHeight() - 40)))
                          .withCentre(getLocalBounds().getCentre());
        const auto content = panelBounds.reduced(20);
        title.setBounds(content.getX(), panelBounds.getY() + 14,
                        content.getWidth(), 30);
        body.setBounds(content.getX(), panelBounds.getY() + 78,
                       content.getWidth(), 58);
        constexpr int buttonGap = 14;
        const auto buttonWidth = (content.getWidth() - buttonGap) / 2;
        cancel.setBounds(content.getX(), panelBounds.getBottom() - 56,
                         buttonWidth, 36);
        confirm.setBounds(content.getX() + buttonWidth + buttonGap,
                          panelBounds.getBottom() - 56, buttonWidth, 36);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey)
        {
            dismiss(false);
            return true;
        }
        return false;
    }

    juce::Rectangle<int> contentPanelBounds() const noexcept { return panelBounds; }

private:
    void dismiss(bool accepted)
    {
        if (completed) return;
        completed = true;
        setVisible(false);
        auto callback = std::move(completion);
        if (callback) callback(accepted);
    }

    Completion completion;
    bool completed = false;
    juce::Rectangle<int> panelBounds;
    juce::Label title;
    juce::Label body;
    juce::TextButton confirm;
    juce::TextButton cancel { "CANCEL" };
};
}
