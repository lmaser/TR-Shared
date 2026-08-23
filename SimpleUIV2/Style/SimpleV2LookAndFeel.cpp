#include "SimpleV2LookAndFeel.h"

#include <array>
#include <cmath>
#include <utility>

namespace TR::SimpleUIV2
{
namespace
{
juce::Colour colourFromTokens(const ColourTokens& colours, SimpleColourRole role) noexcept
{
    switch (role)
    {
        case SimpleColourRole::background: return juce::Colour(colours.background);
        case SimpleColourRole::surface: return juce::Colour(colours.surface);
        case SimpleColourRole::text: return juce::Colour(colours.text);
        case SimpleColourRole::secondaryText: return juce::Colour(colours.secondaryText);
        case SimpleColourRole::divider: return juce::Colour(colours.divider);
        case SimpleColourRole::accent: return juce::Colour(colours.accent);
        case SimpleColourRole::focus: return juce::Colour(colours.focus);
        case SimpleColourRole::processedSignal: return juce::Colour(colours.processedSignal);
        case SimpleColourRole::meterSignal: return juce::Colour(colours.meterSignal);
        case SimpleColourRole::meterPeak: return juce::Colour(colours.meterPeak);
        case SimpleColourRole::error: return juce::Colour(colours.error);
        case SimpleColourRole::band1: return juce::Colour(colours.band1);
        case SimpleColourRole::band2: return juce::Colour(colours.band2);
        case SimpleColourRole::band3: return juce::Colour(colours.band3);
        case SimpleColourRole::band4: return juce::Colour(colours.band4);
        case SimpleColourRole::band5: return juce::Colour(colours.band5);
        case SimpleColourRole::endpointAResponse: return juce::Colour(colours.endpointAResponse);
        case SimpleColourRole::endpointBResponse: return juce::Colour(colours.endpointBResponse);
        case SimpleColourRole::effectiveResponse: return juce::Colour(colours.effectiveResponse);
    }
    jassertfalse; // Every semantic role must be handled by the active palette.
    return juce::Colour(defaultTokens().colour.text);
}

constexpr ColourTokens darkPalette {
    0xff080b08u, 0xff101510u, 0xffbdf95bu, 0xff739b55u, 0xff2e4a2eu,
    0xffd7ff45u, 0xffd7ff45u, 0xff56d6a0u, 0xff6b936du, 0xffbdf95bu,
    0xffff6b62u,
    0xff7fff2au, 0xff3ddc84u, 0xff2a8fd4u, 0xffd4922au, 0xff9660d0u,
    0xff3b8fd4u, 0xffff70a6u, 0xffe0f0d8u
};

constexpr ColourTokens lightPalette {
    0xfff2f1ebu, 0xffe4e3ddu, 0xff1a1d1bu, 0xff626861u, 0xffa8ada7u,
    0xffe54835u, 0xffe54835u, 0xff7859c7u, 0xff748078u, 0xff333a35u,
    0xffc42c23u,
    0xffe54835u, 0xffe68a2eu, 0xffc39b13u, 0xff1f8a75u, 0xff7859c7u,
    0xff1d64b7u, 0xff9c3475u, 0xff202522u
};

}

juce::Colour simpleColour(SimpleColourRole role, const juce::Component* context) noexcept
{
    if (context != nullptr)
        if (const auto* look = dynamic_cast<const SimpleV2LookAndFeel*>(&context->getLookAndFeel()))
            return look->colour(role);
    return colourFromTokens(lightPalette, role);
}

juce::Font simpleFont(float height, bool bold)
{
    return juce::Font(juce::FontOptions("Arial", height, bold ? juce::Font::bold : juce::Font::plain));
}

juce::Font simpleTechnicalFont(float height, bool bold)
{
    return juce::Font(juce::FontOptions("Consolas", height, bold ? juce::Font::bold : juce::Font::plain));
}

void paintSignatureEdgeMeter(juce::Graphics& graphics, juce::Rectangle<float> bounds,
                             bool leftEdge, float level, float peak, bool clipped,
                             const juce::Component* colourSource)
{
    const auto rail = SignatureMeterGeometry::lane(bounds, leftEdge);
    const auto normalise = [] (float linear)
    {
        const auto db = juce::Decibels::gainToDecibels(juce::jmax(0.0f, linear), -60.0f);
        return juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f);
    };
    graphics.setColour(simpleColour(SimpleColourRole::divider, colourSource).withAlpha(0.58f));
    graphics.fillRect(rail);
    const auto normalisedLevel = normalise(level);
    if (normalisedLevel > 0.0f)
    {
        const auto levelHeight = juce::jmax(1.0f, rail.getHeight() * normalisedLevel);
        graphics.setColour(simpleColour(SimpleColourRole::meterSignal, colourSource));
        graphics.fillRect(rail.withTop(rail.getBottom() - levelHeight));
    }
    if (peak > 0.0001f)
    {
        const auto peakY = rail.getBottom() - rail.getHeight() * normalise(peak);
        graphics.setColour(simpleColour(clipped ? SimpleColourRole::error
                                                : SimpleColourRole::meterPeak,
                                        colourSource));
        graphics.fillRect(rail.getX() - 1.0f, peakY - 0.75f, rail.getWidth() + 2.0f, 1.5f);
    }
}

SimpleV2LookAndFeel::SimpleV2LookAndFeel()
{
    applyColours();
}

void SimpleV2LookAndFeel::setAppearance(const EffectiveAppearance& next)
{
    appearance = next;
    applyColours();
}

VisualStyle SimpleV2LookAndFeel::style() const noexcept { return appearance.style; }

juce::Colour SimpleV2LookAndFeel::colour(SimpleColourRole role) const noexcept
{
    if (appearance.style == VisualStyle::dark)
        return colourFromTokens(darkPalette, role);
    if (appearance.style == VisualStyle::light)
        return colourFromTokens(lightPalette, role);
    return colourFromTokens(lightPalette, role);
}

void SimpleV2LookAndFeel::applyColours()
{
    setColour(juce::Label::textColourId, colour(SimpleColourRole::text));
    setColour(juce::TextEditor::backgroundColourId, colour(SimpleColourRole::background));
    setColour(juce::TextEditor::textColourId, colour(SimpleColourRole::text));
    setColour(juce::TextEditor::outlineColourId, colour(SimpleColourRole::divider));
    setColour(juce::TextEditor::focusedOutlineColourId, colour(SimpleColourRole::focus));
    setColour(juce::TextEditor::highlightColourId, colour(SimpleColourRole::accent).withAlpha(0.34f));
    setColour(juce::TextEditor::highlightedTextColourId, colour(SimpleColourRole::text));
    setColour(juce::ComboBox::backgroundColourId, colour(SimpleColourRole::background));
    setColour(juce::ComboBox::textColourId, colour(SimpleColourRole::text));
    setColour(juce::ComboBox::outlineColourId, colour(SimpleColourRole::divider));
    setColour(juce::ComboBox::arrowColourId, colour(SimpleColourRole::text));
    setColour(juce::PopupMenu::backgroundColourId, colour(SimpleColourRole::background));
    setColour(juce::PopupMenu::textColourId, colour(SimpleColourRole::text));
    setColour(juce::PopupMenu::highlightedBackgroundColourId, colour(SimpleColourRole::text));
    setColour(juce::PopupMenu::highlightedTextColourId, colour(SimpleColourRole::background));
    setColour(juce::TextButton::buttonColourId, colour(SimpleColourRole::background));
    setColour(juce::TextButton::buttonOnColourId, colour(SimpleColourRole::text));
    setColour(juce::TextButton::textColourOffId, colour(SimpleColourRole::text));
    setColour(juce::TextButton::textColourOnId, colour(SimpleColourRole::background));
    setColour(juce::ToggleButton::textColourId, colour(SimpleColourRole::text));
    setColour(juce::Slider::thumbColourId, colour(SimpleColourRole::accent));
    setColour(juce::Slider::trackColourId, colour(SimpleColourRole::text));
    setColour(juce::Slider::textBoxTextColourId, colour(SimpleColourRole::text));
    setColour(juce::Slider::textBoxBackgroundColourId, colour(SimpleColourRole::background));
    setColour(juce::Slider::textBoxOutlineColourId, colour(SimpleColourRole::divider));
    setColour(juce::TooltipWindow::backgroundColourId, colour(SimpleColourRole::surface));
    setColour(juce::TooltipWindow::textColourId, colour(SimpleColourRole::text));
    setColour(juce::TooltipWindow::outlineColourId, colour(SimpleColourRole::text));
}

juce::Font SimpleV2LookAndFeel::getLabelFont(juce::Label& label) { return label.getFont(); }
juce::Font SimpleV2LookAndFeel::getTextButtonFont(juce::TextButton& button, int)
{
    if (button.getComponentID().contains("-segment-") && button.getWidth() < 72)
        return simpleTechnicalFont(9.5f, true);
    return simpleTechnicalFont(defaultTokens().type.functional, true);
}
void SimpleV2LookAndFeel::drawTooltip(juce::Graphics& g, const juce::String& text, int width, int height)
{
    g.fillAll(colour(SimpleColourRole::surface));
    g.setColour(colour(SimpleColourRole::text));
    g.drawRect(0, 0, width, height, 1);
    g.setFont(simpleFont(defaultTokens().type.tooltip));
    g.drawFittedText(text, 6, 3, width - 12, height - 6, juce::Justification::centredLeft, 3);
}

void SimpleV2LookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& button,
                                                const juce::Colour&, bool over, bool down)
{
    if (button.getComponentID() == "settings-button")
    {
        if (button.hasKeyboardFocus(false))
        {
            const auto focusBounds = button.getLocalBounds().toFloat().reduced(3.0f);
            g.setColour(colour(SimpleColourRole::focus));
            g.drawEllipse(focusBounds, static_cast<float>(defaultTokens().interaction.focusRingWidth));
        }
        return;
    }
    const auto bounds = button.getLocalBounds().toFloat().reduced(0.5f);
    const auto enabled = button.isEnabled();
    const auto fill = button.getToggleState() ? colour(SimpleColourRole::text)
                    : (down || over ? colour(SimpleColourRole::surface).brighter(0.10f)
                                    : colour(SimpleColourRole::background));
    g.setColour(enabled ? fill : colour(SimpleColourRole::background));
    g.fillRect(bounds);
    g.setColour(enabled
                    ? (button.getToggleState() ? colour(SimpleColourRole::text)
                                               : colour(SimpleColourRole::secondaryText).withAlpha(0.72f))
                    : colour(SimpleColourRole::secondaryText).withAlpha(0.28f));
    g.drawRect(bounds, 1.0f);
}

void SimpleV2LookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& button, bool over, bool down)
{
    if (button.getComponentID() == "settings-button")
    {
        g.setColour((over || down) ? colour(SimpleColourRole::focus)
                                   : colour(SimpleColourRole::text));
        const auto centre = button.getLocalBounds().toFloat().getCentre();
        constexpr int teeth = 8;
        constexpr float tipRadius = 10.8f;
        constexpr float rootRadius = 8.0f;
        constexpr float pitch = juce::MathConstants<float>::twoPi / static_cast<float>(teeth);
        juce::Path gear;
        bool firstPoint = true;
        for (int index = 0; index < teeth; ++index)
        {
            const auto toothCentre = -juce::MathConstants<float>::halfPi
                                     + pitch * static_cast<float>(index);
            const std::array<std::pair<float, float>, 4> profile {
                std::pair { toothCentre - pitch * 0.30f, rootRadius },
                std::pair { toothCentre - pitch * 0.18f, tipRadius },
                std::pair { toothCentre + pitch * 0.18f, tipRadius },
                std::pair { toothCentre + pitch * 0.30f, rootRadius }
            };
            for (const auto [angle, radius] : profile)
            {
                const auto point = centre + juce::Point<float>(std::cos(angle), std::sin(angle)) * radius;
                if (firstPoint)
                {
                    gear.startNewSubPath(point);
                    firstPoint = false;
                }
                else
                    gear.lineTo(point);
            }
        }
        gear.closeSubPath();
        g.fillPath(gear);
        g.setColour(colour(SimpleColourRole::background));
        g.fillEllipse(juce::Rectangle<float>(7.6f, 7.6f).withCentre(centre));
        return;
    }
    if (button.getComponentID() == "preset-previous"
        || button.getComponentID() == "preset-next")
    {
        g.setColour((over || down) ? colour(SimpleColourRole::focus)
                                   : colour(SimpleColourRole::text));
        const auto centre = button.getLocalBounds().toFloat().getCentre();
        const auto direction = button.getComponentID() == "preset-previous" ? -1.0f : 1.0f;
        juce::Path chevron;
        chevron.startNewSubPath(centre.x - direction * 3.0f, centre.y - 5.0f);
        chevron.lineTo(centre.x + direction * 2.0f, centre.y);
        chevron.lineTo(centre.x - direction * 3.0f, centre.y + 5.0f);
        g.strokePath(chevron, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
        return;
    }
    g.setFont(getTextButtonFont(button, button.getHeight()));
    g.setColour(!button.isEnabled() ? colour(SimpleColourRole::secondaryText).withAlpha(0.55f)
                                    : (button.getToggleState() ? colour(SimpleColourRole::background)
                                                               : colour(SimpleColourRole::text)));
    // Functional controls must preserve their complete value. An ellipsis can
    // hide the selected mode or numeric range, so fit the full string within
    // the shared minimum type scale instead of silently replacing its tail.
    g.drawFittedText(button.getButtonText(), button.getLocalBounds().reduced(4),
                     juce::Justification::centred, 1, 0.82f);
}

void SimpleV2LookAndFeel::drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                                            float position, float start, float end, juce::Slider&)
{
    const float diameter = static_cast<float>(juce::jmin(width, height)) - 4.0f;
    const auto bounds = juce::Rectangle<float>(x + (width - diameter) * 0.5f,
                                                y + (height - diameter) * 0.5f, diameter, diameter);
    g.setColour(colour(SimpleColourRole::surface));
    g.fillEllipse(bounds.reduced(5.0f));
    g.setColour(colour(SimpleColourRole::text));
    g.drawEllipse(bounds, 1.5f);
    g.setColour(colour(SimpleColourRole::divider));
    g.drawEllipse(bounds.reduced(6.0f), 1.0f);
    const auto angle = start + position * (end - start);
    const auto centre = bounds.getCentre();
    const auto radius = bounds.getWidth() * 0.32f;
    g.setColour(colour(SimpleColourRole::accent));
    g.drawLine(centre.x, centre.y, centre.x + std::sin(angle) * radius,
               centre.y - std::cos(angle) * radius, 2.2f);
}

void SimpleV2LookAndFeel::drawLinearSlider(juce::Graphics& g, int, int y, int, int height,
                                            float sliderPos, float, float, juce::Slider::SliderStyle,
                                            juce::Slider& slider)
{
    const float cy = y + height * 0.5f;
    constexpr float radius = 7.0f;
    g.setColour(slider.isEnabled() ? colour(SimpleColourRole::accent)
                                   : colour(SimpleColourRole::secondaryText).withAlpha(0.52f));
    if (appearance.style == VisualStyle::light)
        g.fillEllipse(sliderPos - radius * 0.72f, cy - radius * 0.72f, radius * 1.44f, radius * 1.44f);
    else
    {
        juce::Path diamond;
        diamond.startNewSubPath(sliderPos, cy - radius);
        diamond.lineTo(sliderPos + radius, cy);
        diamond.lineTo(sliderPos, cy + radius);
        diamond.lineTo(sliderPos - radius, cy);
        diamond.closeSubPath();
        g.fillPath(diamond);
    }
}

void SimpleV2LookAndFeel::drawToggleButton(juce::Graphics& g, juce::ToggleButton& button, bool over, bool)
{
    const auto centre = juce::Point<float>(10.0f, button.getHeight() * 0.5f);
    juce::Path diamond;
    diamond.startNewSubPath(centre.x, centre.y - 7.0f);
    diamond.lineTo(centre.x + 7.0f, centre.y);
    diamond.lineTo(centre.x, centre.y + 7.0f);
    diamond.lineTo(centre.x - 7.0f, centre.y);
    diamond.closeSubPath();
    g.setColour(button.getToggleState() ? colour(SimpleColourRole::accent)
                                        : colour(SimpleColourRole::secondaryText).withAlpha(over ? 1.0f : 0.72f));
    if (appearance.style == VisualStyle::light)
    {
        const auto bounds = juce::Rectangle<float>(centre.x - 6.0f, centre.y - 6.0f, 12.0f, 12.0f);
        if (button.getToggleState()) g.fillEllipse(bounds); else g.drawEllipse(bounds, 1.2f);
    }
    else if (button.getToggleState()) g.fillPath(diamond);
    else g.strokePath(diamond, juce::PathStrokeType(1.2f));
    g.setColour(colour(SimpleColourRole::text));
    g.setFont(simpleTechnicalFont(defaultTokens().type.functional, true));
    g.drawText(button.getButtonText(), 24, 0, button.getWidth() - 24, button.getHeight(),
               juce::Justification::centredLeft);
}

void SimpleV2LookAndFeel::drawComboBox(juce::Graphics& g, int width, int height,
                                       bool isButtonDown, int, int, int, int,
                                       juce::ComboBox& box)
{
    auto bounds = juce::Rectangle<float>(0.5f, 0.5f,
                                          static_cast<float>(width - 1),
                                          static_cast<float>(height - 1));
    g.setColour(colour(SimpleColourRole::background));
    g.fillRect(bounds);
    g.setColour(colour(SimpleColourRole::divider));
    g.drawRect(bounds, 1.0f);

    auto caret = juce::Rectangle<float>(static_cast<float>(width - 30), 0.0f,
                                        30.0f, static_cast<float>(height));
    juce::Path arrow;
    const auto centre = caret.getCentre();
    arrow.startNewSubPath(centre.x - 4.0f, centre.y - 2.0f);
    arrow.lineTo(centre.x, centre.y + 2.0f);
    arrow.lineTo(centre.x + 4.0f, centre.y - 2.0f);
    g.setColour(colour(box.isEnabled() ? SimpleColourRole::text
                                       : SimpleColourRole::secondaryText)
                    .withAlpha(isButtonDown ? 1.0f : 0.84f));
    g.strokePath(arrow, juce::PathStrokeType(1.5f));
}

void SimpleV2LookAndFeel::positionComboBoxText(juce::ComboBox& box, juce::Label& label)
{
    label.setBounds(10, 1, juce::jmax(0, box.getWidth() - 42),
                    juce::jmax(0, box.getHeight() - 2));
    label.setFont(simpleTechnicalFont(defaultTokens().type.functional));
    label.setJustificationType(juce::Justification::centredLeft);
    label.setColour(juce::Label::textColourId,
                    colour(box.isEnabled() ? SimpleColourRole::text
                                           : SimpleColourRole::secondaryText));
}

void SimpleV2LookAndFeel::drawPopupMenuBackground(juce::Graphics& g, int width, int height)
{
    g.fillAll(colour(SimpleColourRole::background));
    g.setColour(colour(SimpleColourRole::divider));
    g.drawRect(0, 0, width, height, 1);
}

void SimpleV2LookAndFeel::drawPopupMenuItem(juce::Graphics& g,
                                             const juce::Rectangle<int>& area,
                                             bool isSeparator,
                                             bool isActive,
                                             bool isHighlighted,
                                             bool isTicked,
                                             bool hasSubMenu,
                                             const juce::String& text,
                                             const juce::String& shortcutKeyText,
                                             const juce::Drawable* icon,
                                             const juce::Colour* textColour)
{
    if (isSeparator)
    {
        g.setColour(colour(SimpleColourRole::divider));
        g.fillRect(area.reduced(10, 0).withHeight(1).withCentre(area.getCentre()));
        return;
    }

    const auto row = area.reduced(1, 0);
    if (isHighlighted && isActive)
    {
        g.setColour(colour(SimpleColourRole::text));
        g.fillRect(row);
    }

    auto foreground = textColour != nullptr ? *textColour
                                             : colour(SimpleColourRole::text);
    if (!isActive)
        foreground = colour(SimpleColourRole::secondaryText).withAlpha(0.52f);
    else if (isHighlighted)
        foreground = colour(SimpleColourRole::background);
    else if (isTicked)
        foreground = colour(SimpleColourRole::accent);

    auto content = row.reduced(11, 0);
    if (icon != nullptr)
    {
        const auto iconArea = content.removeFromLeft(18).toFloat().reduced(2.0f);
        icon->drawWithin(g, iconArea, juce::RectanglePlacement::centred, 1.0f);
        content.removeFromLeft(4);
    }

    g.setColour(foreground);
    g.setFont(simpleTechnicalFont(defaultTokens().type.functional, isTicked));

    if (hasSubMenu)
    {
        auto arrowArea = content.removeFromRight(14).toFloat();
        juce::Path arrow;
        const auto centre = arrowArea.getCentre();
        arrow.startNewSubPath(centre.x - 2.5f, centre.y - 4.0f);
        arrow.lineTo(centre.x + 1.5f, centre.y);
        arrow.lineTo(centre.x - 2.5f, centre.y + 4.0f);
        g.strokePath(arrow, juce::PathStrokeType(1.4f));
    }

    if (shortcutKeyText.isNotEmpty())
    {
        auto shortcutArea = content.removeFromRight(
            juce::jmin(content.getWidth() / 2, 92));
        g.setFont(simpleTechnicalFont(defaultTokens().type.auxiliary));
        g.drawText(shortcutKeyText, shortcutArea, juce::Justification::centredRight);
    }

    g.setFont(simpleTechnicalFont(defaultTokens().type.functional, isTicked));
    g.drawFittedText(text, content, juce::Justification::centredLeft, 1, 0.92f);
}

juce::Font SimpleV2LookAndFeel::getPopupMenuFont()
{
    return simpleTechnicalFont(defaultTokens().type.functional);
}

void SimpleV2LookAndFeel::getIdealPopupMenuItemSize(const juce::String& text,
                                                     bool isSeparator,
                                                     int,
                                                     int& idealWidth,
                                                     int& idealHeight)
{
    if (isSeparator)
    {
        idealWidth = 32;
        idealHeight = 8;
        return;
    }

    const auto font = getPopupMenuFont();
    juce::GlyphArrangement glyphs;
    glyphs.addLineOfText(font, text, 0.0f, 0.0f);
    idealWidth = juce::jmax(
        80, juce::roundToInt(std::ceil(
                glyphs.getBoundingBox(0, glyphs.getNumGlyphs(), true).getWidth())) + 30);
    idealHeight = 28;
}

void SimpleV2LookAndFeel::drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y,
                                        int width, int height, bool vertical, int thumbStart,
                                        int thumbSize, bool over, bool down)
{
    const auto track = juce::Rectangle<int>(x, y, width, height).toFloat();
    g.setColour(colour(SimpleColourRole::divider).withAlpha(0.28f));
    if (vertical)
        g.fillRect(track.withSizeKeepingCentre(1.0f, track.getHeight()));
    else
        g.fillRect(track.withSizeKeepingCentre(track.getWidth(), 1.0f));

    g.setColour(colour(SimpleColourRole::secondaryText)
                    .withAlpha(down ? 1.0f : (over ? 0.86f : 0.62f)));
    if (vertical)
        g.fillRect(juce::Rectangle<float>(
            static_cast<float>(x + width / 2 - 1), static_cast<float>(thumbStart),
            3.0f, static_cast<float>(thumbSize)));
    else
        g.fillRect(juce::Rectangle<float>(
            static_cast<float>(thumbStart), static_cast<float>(y + height / 2 - 1),
            static_cast<float>(thumbSize), 3.0f));
}
}
