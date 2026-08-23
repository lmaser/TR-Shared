#include "SimpleDetailPanel.h"

#include "../Style/SimpleTokens.h"
#include "../Style/SimpleV2LookAndFeel.h"

#include <algorithm>

namespace TR::SimpleUIV2
{
SimpleDetailPanel::SimpleDetailPanel(SimpleJuceBackend& backendToUse, juce::String name,
                                     std::vector<SimpleGroupSpec> groupsToUse,
                                     SimpleControlCallbacks routes, std::function<void()> onClose,
                                     SimpleDetailPanelLayout layout, int editorInset)
    : backend(backendToUse), panelTitle(std::move(name)), specs(std::move(groupsToUse)),
      callbacks(std::move(routes)), closeAction(std::move(onClose)), panelLayout(layout),
      panelInset(juce::jmax(0, editorInset))
{
    setComponentID("detail-panel");
    setWantsKeyboardFocus(true);
    setFocusContainerType(juce::Component::FocusContainerType::keyboardFocusContainer);

    title.setText(panelTitle.toUpperCase(), juce::dontSendNotification);
    title.setComponentID("detail-title");
    title.setBorderSize({});
    title.setFont(simpleTechnicalFont(18.0f, true));
    addAndMakeVisible(title);

    closeButton.setTooltip("Close detail");
    closeButton.setComponentID("detail-close");
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible(closeButton);
    doneButton.onClick = [this] { close(); };
    doneButton.setComponentID("detail-done");
    addAndMakeVisible(doneButton);

    viewport.setViewedComponent(&content, false);
    content.setComponentID("detail-content");
    viewport.setComponentID("detail-viewport");
    viewport.setScrollBarsShown(true, false);
    viewport.setScrollBarThickness(defaultTokens().layout.scrollbarThickness);
    addAndMakeVisible(viewport);

    for (const auto& groupSpec : specs)
    {
        GroupView group;
        group.showLabel = groupSpec.labelVisibility != GroupLabelVisibility::hidden;
        group.label = std::make_unique<juce::Label>();
        group.label->setText(groupSpec.label, juce::dontSendNotification);
        group.label->setBorderSize({});
        group.label->setFont(simpleTechnicalFont(defaultTokens().type.auxiliary, true));
        group.label->setColour(juce::Label::textColourId, simpleColour(SimpleColourRole::secondaryText, this));
        content.addAndMakeVisible(*group.label);
        for (const auto& controlSpec : groupSpec.controls)
        {
            auto control = std::make_unique<SimpleDescriptorControl>(
                controlSpec, backend, ControlPresentation::detail, callbacks);
            content.addAndMakeVisible(*control);
            group.controls.push_back(std::move(control));
        }
        groups.push_back(std::move(group));
    }
}

void SimpleDetailPanel::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.82f));
    g.setColour(simpleColour(SimpleColourRole::background, this));
    g.fillRect(panelBounds);
    g.setColour(simpleColour(SimpleColourRole::text, this));
    g.drawRect(panelBounds, 1);
    g.setColour(simpleColour(SimpleColourRole::divider, this));
    const int headerHeight = panelLayout == SimpleDetailPanelLayout::editorInset ? 50 : 56;
    g.drawLine(static_cast<float>(panelBounds.getX() + 20),
               static_cast<float>(panelBounds.getY() + headerHeight),
               static_cast<float>(panelBounds.getRight() - 20),
               static_cast<float>(panelBounds.getY() + headerHeight), 1.0f);
    if (panelLayout == SimpleDetailPanelLayout::editorInset)
        g.drawLine(static_cast<float>(panelBounds.getX() + 20),
                   static_cast<float>(panelBounds.getBottom() - 46),
                   static_cast<float>(panelBounds.getRight() - 20),
                   static_cast<float>(panelBounds.getBottom() - 46), 1.0f);
}

void SimpleDetailPanel::resized()
{
    int logicalRows = 0;
    for (const auto& group : groups)
    {
        const auto visible = static_cast<int>(std::count_if(group.controls.begin(), group.controls.end(),
                                                            [](const auto& item) { return item->isVisible(); }));
        if (visible > 0) logicalRows += (group.showLabel ? 1 : 0) + visible;
    }
    if (panelLayout == SimpleDetailPanelLayout::editorInset)
        panelBounds = getLocalBounds().reduced(panelInset);
    else
    {
        const int desiredHeight = juce::jlimit(300, 620, 118 + logicalRows * 42);
        const int height = juce::jmin(desiredHeight, juce::jmax(300, getHeight() - 20));
        panelBounds = juce::Rectangle<int>(430, height).withCentre(getLocalBounds().getCentre());
    }
    if (panelLayout == SimpleDetailPanelLayout::editorInset)
    {
        title.setBounds(panelBounds.getX() + 20, panelBounds.getY() + 7,
                        panelBounds.getWidth() - 80, 36);
        closeButton.setBounds(panelBounds.getRight() - 48, panelBounds.getY() + 11, 28, 28);
        doneButton.setBounds(panelBounds.getRight() - 112, panelBounds.getBottom() - 39, 92, 32);
        viewport.setBounds(panelBounds.getX() + 20, panelBounds.getY() + 50,
                           panelBounds.getWidth() - 40, panelBounds.getHeight() - 96);
    }
    else
    {
        title.setBounds(panelBounds.getX() + 20, panelBounds.getY() + 12,
                        panelBounds.getWidth() - 80, 36);
        closeButton.setBounds(panelBounds.getRight() - 48, panelBounds.getY() + 12, 28, 28);
        doneButton.setBounds(panelBounds.getRight() - 112, panelBounds.getBottom() - 49, 92, 32);
        viewport.setBounds(panelBounds.getX() + 20, panelBounds.getY() + 66,
                           panelBounds.getWidth() - 40, panelBounds.getHeight() - 126);
    }
    layoutContent();
}

void SimpleDetailPanel::layoutContent()
{
    const int width = juce::jmax(
        100, viewport.getWidth() - viewport.getScrollBarThickness()
                 - defaultTokens().layout.viewportRightGap);
    int y = 0;
    for (auto& group : groups)
    {
        bool anyVisible = false;
        for (const auto& control : group.controls) anyVisible |= control->isVisible();
        group.label->setVisible(group.showLabel && anyVisible);
        if (!anyVisible) continue;
        if (group.showLabel)
        {
            group.label->setBounds(0, y, width, 24);
            y += 24;
        }
        for (auto& control : group.controls)
        {
            if (!control->isVisible()) continue;
            control->setBounds(0, y, width, 42);
            y += 42;
        }
        y += 8;
    }
    content.setSize(width, juce::jmax(viewport.getHeight(), y));
}

void SimpleDetailPanel::refresh(const ParameterSnapshot& snapshot)
{
    bool visibilityChanged = false;
    for (std::size_t groupIndex = 0; groupIndex < groups.size(); ++groupIndex)
        for (std::size_t controlIndex = 0; controlIndex < groups[groupIndex].controls.size(); ++controlIndex)
        {
            auto& control = groups[groupIndex].controls[controlIndex];
            const auto& spec = specs[groupIndex].controls[controlIndex];
            const bool visible = std::all_of(spec.visibleWhen.begin(), spec.visibleWhen.end(),
                                             [&](const auto& condition) { return evaluateCondition(condition, snapshot); });
            const bool enabled = std::all_of(spec.enabledWhen.begin(), spec.enabledWhen.end(),
                                             [&](const auto& condition) { return evaluateCondition(condition, snapshot); });
            visibilityChanged |= control->isVisible() != visible;
            control->setVisible(visible);
            control->setEnabled(enabled);
            control->refresh();
        }
    if (visibilityChanged) resized();
}

bool SimpleDetailPanel::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey) { close(); return true; }
    return false;
}

void SimpleDetailPanel::close()
{
    if (closeAction) closeAction();
}
}
