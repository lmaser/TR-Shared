#include "SimpleSpectrumSettingsPopover.h"

#include "../Style/SimpleV2LookAndFeel.h"

namespace TR::SimpleUIV2
{
SimpleSpectrumSettingsPopover::SimpleSpectrumSettingsPopover()
{
    setComponentID("spectrum-settings-popover");
    setTitle("Spectrum display settings");
    setDescription("Visual-only spectrum view, palette and display tilt settings for this song instance");
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    title.setText("SPECTRUM DISPLAY", juce::dontSendNotification);
    context.setText("SESSION  /  VISUAL ONLY", juce::dontSendNotification);
    viewLabel.setText("VIEW", juce::dontSendNotification);
    paletteLabel.setText("PALETTE", juce::dontSendNotification);
    tiltLabel.setText("TILT", juce::dontSendNotification);
    for (auto* label : { &title, &context, &viewLabel, &paletteLabel, &tiltLabel })
    {
        label->setBorderSize({});
        label->setInterceptsMouseClicks(false, false);
        addAndMakeVisible(label);
    }

    view.setComponentID("spectrum-view");
    view.setTitle("Spectrum view");
    view.setDescription("Choose line, heat fill, or both");
    view.addItem("LINE", 1);
    view.addItem("HEAT", 2);
    view.addItem("BOTH", 3);
    view.onChange = [this] { controlChanged(); };
    addAndMakeVisible(view);

    palette.setComponentID("spectrum-palette");
    palette.setTitle("Spectrum heat palette");
    palette.setDescription("Choose the colour palette used by the instantaneous spectrum fill");
    palette.addItem("TR WARM", 1);
    palette.addItem("AURORA", 2);
    palette.addItem("ICE", 3);
    palette.addItem("MONO", 4);
    palette.onChange = [this] { controlChanged(); };
    addAndMakeVisible(palette);

    tilt.setComponentID("spectrum-tilt");
    tilt.setTitle("Spectrum display tilt");
    tilt.setDescription("Tilt the displayed spectrum around 1 kHz without changing audio");
    tilt.setRange(-12.0, 12.0, 0.5);
    tilt.setNumDecimalPlacesToDisplay(1);
    tilt.setTextValueSuffix(" dB/oct");
    tilt.setControlTitle("Spectrum display tilt");
    tilt.setReadoutWidth(82);
    tilt.onValueChange = [this] { controlChanged(); };
    addAndMakeVisible(tilt);

    close.setComponentID("spectrum-settings-close");
    close.setButtonText(juce::String::fromUTF8("\xc3\x97"));
    close.setTitle("Close spectrum settings");
    close.setTooltip("Close spectrum settings");
    close.onClick = [this] { if (onDismiss) onDismiss(); };
    addAndMakeVisible(close);

    setState({});
}

void SimpleSpectrumSettingsPopover::setState(const SpectrumDisplayState& requested)
{
    current = sanitiseSpectrumDisplayState(requested);
    const juce::ScopedValueSetter<bool> guard(suppressCallbacks, true);
    view.setSelectedId(static_cast<int>(current.viewMode) + 1, juce::dontSendNotification);
    palette.setSelectedId(static_cast<int>(current.palette) + 1, juce::dontSendNotification);
    tilt.setValue(current.tiltDbPerOctave, juce::dontSendNotification);
    repaint();
}

std::vector<juce::Component*> SimpleSpectrumSettingsPopover::keyboardFocusOrder()
{
    return { &view, &palette, &tilt, &close };
}

void SimpleSpectrumSettingsPopover::controlChanged()
{
    if (suppressCallbacks) return;
    current.viewMode = static_cast<SpectrumViewMode>(juce::jlimit(0, 2, view.getSelectedId() - 1));
    current.palette = static_cast<SpectrumPalette>(juce::jlimit(0, 3, palette.getSelectedId() - 1));
    current.tiltDbPerOctave = static_cast<float>(tilt.getValue());
    current = sanitiseSpectrumDisplayState(current);
    repaint();
    if (onStateChanged) onStateChanged(current);
}

void SimpleSpectrumSettingsPopover::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    g.setColour(simpleColour(SimpleColourRole::surface, this).withAlpha(0.985f));
    g.fillRoundedRectangle(bounds, 7.0f);
    g.setColour(simpleColour(SimpleColourRole::text, this).withAlpha(0.24f));
    g.drawRoundedRectangle(bounds.reduced(0.5f), 7.0f, 1.0f);

    auto preview = getLocalBounds().reduced(14).removeFromBottom(9).toFloat();
    constexpr int slices = 40;
    for (int index = 0; index < slices; ++index)
    {
        const auto x0 = preview.getX() + preview.getWidth() * static_cast<float>(index) / slices;
        const auto x1 = preview.getX() + preview.getWidth() * static_cast<float>(index + 1) / slices;
        g.setColour(spectrumPaletteColour(current.palette,
                    (static_cast<float>(index) + 0.5f) / slices));
        g.fillRect(juce::Rectangle<float>(x0, preview.getY(), x1 - x0 + 0.5f, preview.getHeight()));
    }
    g.setColour(simpleColour(SimpleColourRole::text, this).withAlpha(0.18f));
    g.drawRoundedRectangle(preview, 2.0f, 1.0f);
}

void SimpleSpectrumSettingsPopover::lookAndFeelChanged()
{
    repaint();
}

void SimpleSpectrumSettingsPopover::resized()
{
    auto area = getLocalBounds().reduced(14);
    auto header = area.removeFromTop(24);
    close.setBounds(header.removeFromRight(26));
    title.setBounds(header.removeFromLeft(150));
    context.setBounds(header);
    area.removeFromTop(8);

    auto row = area.removeFromTop(48);
    auto left = row.removeFromLeft((row.getWidth() - 12) / 2);
    row.removeFromLeft(12);
    viewLabel.setBounds(left.removeFromTop(16));
    view.setBounds(left.removeFromTop(28));
    paletteLabel.setBounds(row.removeFromTop(16));
    palette.setBounds(row.removeFromTop(28));
    area.removeFromTop(9);
    tiltLabel.setBounds(area.removeFromTop(16));
    tilt.setBounds(area.removeFromTop(30));

    title.setFont(simpleTechnicalFont(10.5f, true));
    context.setFont(simpleTechnicalFont(8.5f, true));
    context.setJustificationType(juce::Justification::centredRight);
    for (auto* label : { &viewLabel, &paletteLabel, &tiltLabel })
        label->setFont(simpleTechnicalFont(8.5f, true));
}
}
