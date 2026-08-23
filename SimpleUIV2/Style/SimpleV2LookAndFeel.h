#pragma once

#include "SimpleTokens.h"
#include "../Runtime/SimpleUiRuntime.h"

#include <JuceHeader.h>
#include <utility>

namespace TR::SimpleUIV2
{
enum class SimpleColourRole
{
    background, surface, text, secondaryText, divider, accent, focus,
    processedSignal, meterSignal, meterPeak, error,
    band1, band2, band3, band4, band5,
    endpointAResponse, endpointBResponse, effectiveResponse
};

class SimpleV2LookAndFeel;
juce::Colour simpleColour(SimpleColourRole role, const juce::Component* context = nullptr) noexcept;
juce::Font simpleFont(float height, bool bold = false);
juce::Font simpleTechnicalFont(float height, bool bold = false);

template <typename Callback>
void showSimplePopupMenuAsync(juce::PopupMenu& menu,
                              juce::Component& target,
                              juce::PopupMenu::Options options,
                              Callback&& callback)
{
    menu.setLookAndFeel(&target.getLookAndFeel());
    menu.showMenuAsync(options.withTargetComponent(&target),
                       std::forward<Callback>(callback));
}

struct SignatureMeterGeometry
{
    static constexpr float laneWidth = 8.0f;
    static constexpr float hitWidth = 12.0f;
    static constexpr float horizontalInset = 1.0f;
    static constexpr float verticalInset = 3.0f;

    static juce::Rectangle<float> meterBounds(juce::Rectangle<int> owner)
    {
        return owner.toFloat().reduced(horizontalInset, verticalInset);
    }

    static juce::Rectangle<float> lane(juce::Rectangle<float> bounds, bool leftEdge)
    {
        auto result = bounds.withWidth(laneWidth);
        if (!leftEdge) result.setX(bounds.getRight() - laneWidth);
        return result;
    }

    static bool hitTest(int x, int width) noexcept
    {
        return x < hitWidth || x >= width - hitWidth;
    }
};

void paintSignatureEdgeMeter(juce::Graphics&, juce::Rectangle<float>, bool leftEdge,
                             float level, float peak, bool clipped,
                             const juce::Component* colourSource);

class SimpleV2LookAndFeel final : public juce::LookAndFeel_V4
{
public:
    SimpleV2LookAndFeel();
    void setAppearance(const EffectiveAppearance& appearance);
    juce::Colour colour(SimpleColourRole role) const noexcept;
    VisualStyle style() const noexcept;

    juce::Font getLabelFont(juce::Label& label) override;
    juce::Font getTextButtonFont(juce::TextButton&, int) override;
    void drawTooltip(juce::Graphics&, const juce::String&, int, int) override;

    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool, bool) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawRotarySlider(juce::Graphics&, int, int, int, int, float, float, float, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int, int, int, int, float, float, float,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool, bool) override;
    void drawComboBox(juce::Graphics&, int width, int height, bool isButtonDown,
                      int buttonX, int buttonY, int buttonW, int buttonH,
                      juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    void drawPopupMenuBackground(juce::Graphics&, int width, int height) override;
    void drawPopupMenuItem(juce::Graphics&, const juce::Rectangle<int>& area,
                           bool isSeparator, bool isActive, bool isHighlighted,
                           bool isTicked, bool hasSubMenu, const juce::String& text,
                           const juce::String& shortcutKeyText,
                           const juce::Drawable* icon,
                           const juce::Colour* textColour) override;
    juce::Font getPopupMenuFont() override;
    void getIdealPopupMenuItemSize(const juce::String& text, bool isSeparator,
                                   int standardMenuItemHeight,
                                   int& idealWidth, int& idealHeight) override;
    int getMenuWindowFlags() override { return 0; }
    int getPopupMenuBorderSize() override { return 1; }
    void drawScrollbar(juce::Graphics&, juce::ScrollBar&, int, int, int, int, bool,
                       int, int, bool, bool) override;
    int getMinimumScrollbarThumbSize(juce::ScrollBar&) override { return 18; }
    int getScrollbarButtonSize(juce::ScrollBar&) override { return 0; }

private:
    void applyColours();
    EffectiveAppearance appearance;
};
}
