#include "SimpleSettingsPanel.h"

#include "../Style/SimpleV2LookAndFeel.h"

#include <array>

namespace TR::SimpleUIV2
{
namespace
{
constexpr auto koFiUrl = "https://ko-fi.com/nemester";
}

SimpleSettingsPanel::SimpleSettingsPanel(GlobalSettings initialGlobal,
                                         juce::String url,
                                         Apply onPreview,
                                         Apply onApply,
                                         std::function<void()> onCancel,
                                         std::function<void()> onClose,
                                         bool showSpectrumControls)
    : global(std::move(initialGlobal)), supportUrl(std::move(url)),
      preview(std::move(onPreview)), apply(std::move(onApply)),
      cancelAction(std::move(onCancel)), close(std::move(onClose)),
      spectrumControlsVisible(showSpectrumControls)
{
    setComponentID("settings-panel");
    setWantsKeyboardFocus(true);
    title.setText("APPEARANCE", juce::dontSendNotification);
    title.setComponentID("settings-title");
    title.setFont(simpleFont(20.0f, true));
    context.setText("by NMSTR", juce::dontSendNotification);
    context.setFont(simpleTechnicalFont(10.5f, true));
    context.setColour(juce::Label::textColourId, simpleColour(SimpleColourRole::secondaryText, this));
    context.setComponentID("settings-maker");
    styleLabel.setText("STYLE", juce::dontSendNotification);
    styleLabel.setComponentID("settings-style-label");
    spectrumLabel.setText("SPECTRUM", juce::dontSendNotification);
    spectrumLabel.setComponentID("settings-spectrum-label");
    for (auto* label : { &styleLabel, &spectrumLabel })
    {
        label->setFont(simpleTechnicalFont(10.5f, true));
        label->setColour(juce::Label::textColourId, simpleColour(SimpleColourRole::secondaryText, this));
    }

    light.setRadioGroupId(318);
    light.setComponentID("settings-light");
    dark.setComponentID("settings-dark");
    dark.setRadioGroupId(318);
    light.setClickingTogglesState(false);
    dark.setClickingTogglesState(false);
    light.onClick = [this] { chooseStyle(VisualStyle::light); };
    dark.onClick = [this] { chooseStyle(VisualStyle::dark); };
    inputSpectrum.setToggleState(global.showInputSpectrum, juce::dontSendNotification);
    outputSpectrum.setToggleState(global.showOutputSpectrum, juce::dontSendNotification);
    inputSpectrum.onClick = [this]
    {
        global.showInputSpectrum = inputSpectrum.getToggleState();
        previewChanges();
    };
    outputSpectrum.onClick = [this]
    {
        global.showOutputSpectrum = outputSpectrum.getToggleState();
        previewChanges();
    };
    closeButton.onClick = [this] { dismiss(); };
    closeButton.setComponentID("settings-close");
    inputSpectrum.setComponentID("settings-input-spectrum");
    outputSpectrum.setComponentID("settings-output-spectrum");
    report.setComponentID("settings-github");
    koFi.setComponentID("settings-kofi");
    cancel.setComponentID("settings-cancel");
    applyButton.setComponentID("settings-apply");
    cancel.onClick = [this] { dismiss(); };
    applyButton.onClick = [this]
    {
        if (apply) apply(global);
        committed = true;
        if (close) close();
    };
    report.onClick = [this] { openSupport(); };
    koFi.onClick = [this] { openKoFi(); };

    const std::array<juce::Component*, 13> components {
        &title, &context, &styleLabel, &spectrumLabel, &closeButton,
        &light, &dark, &inputSpectrum, &outputSpectrum,
        &report, &koFi, &cancel, &applyButton
    };
    for (auto* component : components)
        addAndMakeVisible(component);
    spectrumLabel.setVisible(spectrumControlsVisible);
    inputSpectrum.setVisible(spectrumControlsVisible);
    outputSpectrum.setVisible(spectrumControlsVisible);
    updateStyleButtons();
}

void SimpleSettingsPanel::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.78f));
    g.setColour(simpleColour(SimpleColourRole::background, this));
    g.fillRect(panelBounds);
    g.setColour(simpleColour(SimpleColourRole::text, this));
    g.drawRect(panelBounds, 1);
    g.setColour(simpleColour(SimpleColourRole::divider, this));
    g.drawLine(static_cast<float>(panelBounds.getX() + 20), static_cast<float>(panelBounds.getY() + 68),
               static_cast<float>(panelBounds.getRight() - 20), static_cast<float>(panelBounds.getY() + 68));
}

void SimpleSettingsPanel::resized()
{
    panelBounds = juce::Rectangle<int>(430, spectrumControlsVisible ? 530 : 440)
                      .withCentre(getLocalBounds().getCentre());
    const auto x = panelBounds.getX() + 20;
    const auto width = panelBounds.getWidth() - 40;
    title.setBounds(x, panelBounds.getY() + 14, 220, 30);
    context.setBounds(x, panelBounds.getY() + 42, 300, 22);
    closeButton.setBounds(panelBounds.getRight() - 54, panelBounds.getY() + 17, 34, 34);
    styleLabel.setBounds(x, panelBounds.getY() + 80, width, 24);
    light.setBounds(x, panelBounds.getY() + 108, width, 44);
    dark.setBounds(x, panelBounds.getY() + 158, width, 44);
    if (spectrumControlsVisible)
    {
        spectrumLabel.setBounds(x, panelBounds.getY() + 214, width, 24);
        inputSpectrum.setBounds(x, panelBounds.getY() + 242, width, 36);
        outputSpectrum.setBounds(x, panelBounds.getY() + 284, width, 36);
        report.setBounds(x + (width - 210) / 2, panelBounds.getY() + 340, 210, 34);
        koFi.setBounds(x + (width - 210) / 2, panelBounds.getY() + 380, 210, 34);
    }
    else
    {
        report.setBounds(x + (width - 210) / 2, panelBounds.getY() + 264, 210, 34);
        koFi.setBounds(x + (width - 210) / 2, panelBounds.getY() + 304, 210, 34);
    }
    cancel.setBounds(x, panelBounds.getBottom() - 56, 188, 36);
    applyButton.setBounds(x + 202, panelBounds.getBottom() - 56, 188, 36);
    if (confirmation != nullptr) confirmation->setBounds(getLocalBounds());
}

void SimpleSettingsPanel::lookAndFeelChanged()
{
    context.setColour(juce::Label::textColourId,
                      simpleColour(SimpleColourRole::secondaryText, this));
    for (auto* label : { &styleLabel, &spectrumLabel })
        label->setColour(juce::Label::textColourId,
                         simpleColour(SimpleColourRole::secondaryText, this));
    repaint();
}

void SimpleSettingsPanel::mouseDown(const juce::MouseEvent& event)
{
    if (!panelBounds.contains(event.getPosition())) dismiss();
}

bool SimpleSettingsPanel::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        dismiss();
        return true;
    }
    return false;
}

void SimpleSettingsPanel::chooseStyle(VisualStyle style)
{
    global.style = style;
    updateStyleButtons();
    previewChanges();
}

void SimpleSettingsPanel::updateStyleButtons()
{
    const auto selected = global.style;
    light.setToggleState(selected == VisualStyle::light, juce::dontSendNotification);
    dark.setToggleState(selected == VisualStyle::dark, juce::dontSendNotification);
}

void SimpleSettingsPanel::previewChanges()
{
    if (preview) preview(global);
}

void SimpleSettingsPanel::dismiss()
{
    if (!committed && cancelAction) cancelAction();
    if (close) close();
}

void SimpleSettingsPanel::openSupport()
{
    if (supportUrl.isEmpty()) return;
    openExternalConfirmation("OPEN SUPPORT PAGE?",
                             "Your browser will open the product support or GitHub report page.",
                             supportUrl);
}

void SimpleSettingsPanel::openKoFi()
{
    openExternalConfirmation("OPEN KO-FI PAGE?",
                             "Your browser will open the NMSTR Ko-fi support page.",
                             koFiUrl);
}

void SimpleSettingsPanel::openExternalConfirmation(juce::String heading,
                                                    juce::String message,
                                                    juce::String url)
{
    juce::Component::SafePointer<SimpleSettingsPanel> safe(this);
    confirmation = std::make_unique<SimpleConfirmationPanel>(
        std::move(heading), std::move(message), "OPEN",
        [safe, url = std::move(url)](bool accepted)
        {
            if (accepted) juce::URL(url).launchInDefaultBrowser();
            juce::MessageManager::callAsync([safe]
            {
                if (safe != nullptr) safe->confirmation.reset();
            });
        });
    confirmation->setBounds(getLocalBounds());
    addAndMakeVisible(*confirmation);
    confirmation->toFront(true);
}
}
