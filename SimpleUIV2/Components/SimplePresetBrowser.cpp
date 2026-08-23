#include "SimplePresetBrowser.h"

#include "../Style/SimpleV2LookAndFeel.h"

#include <array>

namespace TR::SimpleUIV2
{
SimplePresetBrowser::SimplePresetBrowser(TRPresetManager& source,
                                         std::function<void()> onChanged,
                                         std::function<void()> onClose)
    : manager(source), changed(std::move(onChanged)), close(std::move(onClose))
{
    setComponentID("preset-browser");
    setWantsKeyboardFocus(true);
    title.setText("PRESETS", juce::dontSendNotification);
    title.setComponentID("preset-title");
    title.setFont(simpleFont(20.0f, true));
    factoryLabel.setText("FACTORY / USER LIBRARY", juce::dontSendNotification);
    factoryLabel.setComponentID("preset-library-label");
    factoryLabel.setFont(simpleTechnicalFont(10.5f, true));
    factoryLabel.setColour(juce::Label::textColourId, simpleColour(SimpleColourRole::secondaryText, this));
    userLabel.setText("NAME", juce::dontSendNotification);
    userLabel.setComponentID("preset-name-label");
    userLabel.setFont(simpleTechnicalFont(10.5f, true));
    status.setFont(simpleTechnicalFont(10.5f));
    status.setComponentID("preset-status");
    status.setColour(juce::Label::textColourId, simpleColour(SimpleColourRole::secondaryText, this));
    status.setJustificationType(juce::Justification::centredLeft);

    search.setTextToShowWhenEmpty("SEARCH", simpleColour(SimpleColourRole::secondaryText, this));
    search.setComponentID("preset-search");
    search.setFont(simpleTechnicalFont(11.0f));
    search.onTextChange = [this] { rebuild(); };
    search.onEscapeKey = [this]
    {
        if (search.isEmpty())
        {
            if (close) close();
        }
        else
        {
            search.clear();
        }
    };
    name.setTextToShowWhenEmpty("NEW PRESET NAME", simpleColour(SimpleColourRole::secondaryText, this));
    name.setComponentID("preset-name");
    name.setFont(simpleTechnicalFont(11.0f));
    name.focusGainedCallback = [this] { presetNameEdit.begin(name.getText()); };
    name.onTextChange = [this] { presetNameEdit.update(name.getText()); };
    name.onReturnKey = [this] { commitPresetNameEdit(); };
    name.onEscapeKey = [this] { cancelPresetNameEdit(); };
    name.onFocusLost = [this] { commitPresetNameEdit(); };

    viewport.setComponentID("preset-viewport");
    list.setComponentID("preset-list");
    viewport.setViewedComponent(&list, false);
    viewport.setScrollBarsShown(true, false);
    viewport.setScrollBarThickness(6);

    closeButton.onClick = [this] { if (close) close(); };
    closeButton.setComponentID("preset-close");
    previous.setComponentID("preset-previous");
    previous.setTooltip("Previous preset");
    previous.onClick = [this] { run(manager.navigate(-1), "Preset loaded."); };
    next.setComponentID("preset-next");
    next.setTooltip("Next preset");
    next.onClick = [this] { run(manager.navigate(1), "Preset loaded."); };
    save.onClick = [this]
    {
        const auto presetName = name.getText();
        runWithReplaceOffer(manager.saveAs(presetName), "Preset saved.",
                            [this, presetName] { return manager.saveAs(presetName, true); });
    };
    save.setComponentID("preset-save-as");
    rename.setComponentID("preset-rename");
    remove.setComponentID("preset-delete");
    importButton.setComponentID("preset-import");
    exportButton.setComponentID("preset-export");
    reveal.setComponentID("preset-folder");
    rename.onClick = [this] { run(manager.renameCurrent(name.getText()), "Preset renamed."); };
    remove.onClick = [this] { run(manager.deleteCurrent(), "Preset deleted."); };
    reveal.onClick = [this] { manager.libraryFolder().revealToUser(); };
    importButton.onClick = [this] { chooseImport(); };
    exportButton.onClick = [this] { chooseExport(); };

    const std::array<juce::Component*, 16> components {
        &title, &factoryLabel, &userLabel, &status, &search, &name, &closeButton, &previous,
        &next, &save, &rename, &remove, &importButton, &exportButton, &reveal, &viewport
    };
    for (auto* component : components)
        addAndMakeVisible(component);
    rebuild();
}

void SimplePresetBrowser::commitPresetNameEdit()
{
    if (!presetNameEdit.isActive()) return;
    const auto text = presetNameEdit.pendingValue().trim().substring(0, 64);
    presetNameEdit.confirm({}, [](const juce::String&) { return true; });
    name.setText(text, false);
}

void SimplePresetBrowser::cancelPresetNameEdit()
{
    if (!presetNameEdit.isActive()) return;
    name.setText(presetNameEdit.cancel(), false);
}

void SimplePresetBrowser::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.78f));
    g.setColour(simpleColour(SimpleColourRole::background, this));
    g.fillRect(panelBounds);
    g.setColour(simpleColour(SimpleColourRole::text, this));
    g.drawRect(panelBounds, 1);
    g.setColour(simpleColour(SimpleColourRole::divider, this));
    g.drawLine(static_cast<float>(panelBounds.getX() + 20), static_cast<float>(panelBounds.getY() + 64),
               static_cast<float>(panelBounds.getRight() - 20), static_cast<float>(panelBounds.getY() + 64));
    g.drawLine(static_cast<float>(panelBounds.getX() + 20), static_cast<float>(panelBounds.getBottom() - 170),
               static_cast<float>(panelBounds.getRight() - 20), static_cast<float>(panelBounds.getBottom() - 170));
}

void SimplePresetBrowser::resized()
{
    const int panelHeight = juce::jmin(620, juce::jmax(320, getHeight() - 20));
    panelBounds = juce::Rectangle<int>(430, panelHeight).withCentre(getLocalBounds().getCentre());
    const auto x = panelBounds.getX() + 20;
    const auto width = panelBounds.getWidth() - 40;
    // Align search with the visible list content, not the scrollbar lane.
    const auto contentRight = panelBounds.getRight() - 28;
    const auto footerTop = panelBounds.getBottom() - 170;
    title.setBounds(x, panelBounds.getY() + 15, 180, 36);
    closeButton.setBounds(panelBounds.getRight() - 54, panelBounds.getY() + 16, 34, 34);
    factoryLabel.setBounds(x, panelBounds.getY() + 76, 128, 32);
    previous.setBounds(x + 132, panelBounds.getY() + 76, 32, 32);
    next.setBounds(x + 168, panelBounds.getY() + 76, 32, 32);
    search.setBounds(contentRight - 178, panelBounds.getY() + 76, 178, 32);
    viewport.setBounds(x, panelBounds.getY() + 116, width, footerTop - panelBounds.getY() - 128);

    userLabel.setBounds(x, footerTop + 12, 60, 32);
    name.setBounds(x + 66, footerTop + 12, width - 66, 32);
    save.setBounds(x, footerTop + 54, 124, 34);
    rename.setBounds(x + 132, footerTop + 54, 124, 34);
    remove.setBounds(x + 264, footerTop + 54, 126, 34);
    importButton.setBounds(x, footerTop + 96, 124, 34);
    exportButton.setBounds(x + 132, footerTop + 96, 124, 34);
    reveal.setBounds(x + 264, footerTop + 96, 126, 34);
    status.setBounds(x, footerTop + 134, width, 24);
    if (confirmation != nullptr) confirmation->setBounds(getLocalBounds());
    rebuild();
}

void SimplePresetBrowser::mouseDown(const juce::MouseEvent& event)
{
    if (!panelBounds.contains(event.getPosition()) && close) close();
}

bool SimplePresetBrowser::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        if (close) close();
        return true;
    }
    return false;
}

void SimplePresetBrowser::rebuild()
{
    presetButtons.clear();
    list.removeAllChildren();
    const auto filter = search.getText().trim();
    int y = 0;
    bool hasUserPreset = false;
    for (const auto& item : manager.presets())
    {
        if (filter.isNotEmpty() && !item.name.containsIgnoreCase(filter)) continue;
        hasUserPreset |= !item.factory;
        auto button = std::make_unique<juce::TextButton>(
            (item.factory ? "FACTORY  " : "USER     ") + item.name);
        button->setToggleState(item.name == manager.currentName(), juce::dontSendNotification);
        const auto presetName = item.name;
        button->onClick = [this, presetName] { run(manager.load(presetName), "Preset loaded."); };
        list.addAndMakeVisible(*button);
        button->setBounds(0, y, juce::jmax(360, viewport.getWidth() - 8), 38);
        y += 42;
        presetButtons.push_back(std::move(button));
    }
    if (!hasUserPreset && filter.isEmpty())
    {
        auto empty = std::make_unique<juce::TextButton>("USER     NO USER PRESETS YET");
        empty->setEnabled(false);
        list.addAndMakeVisible(*empty);
        empty->setBounds(0, y, juce::jmax(360, viewport.getWidth() - 8), 38);
        y += 42;
        presetButtons.push_back(std::move(empty));
    }
    list.setSize(juce::jmax(360, viewport.getWidth() - 8), juce::jmax(y, 44));
    previous.setEnabled(manager.canNavigate(-1));
    next.setEnabled(manager.canNavigate(1));
    rename.setEnabled(manager.currentIsUserPreset());
    remove.setEnabled(manager.currentIsUserPreset());
}

void SimplePresetBrowser::run(const juce::Result& result, const juce::String& success)
{
    status.setText(result.wasOk() ? success : result.getErrorMessage(), juce::dontSendNotification);
    status.setColour(juce::Label::textColourId,
                     simpleColour(result.wasOk() ? SimpleColourRole::secondaryText : SimpleColourRole::error, this));
    if (result.wasOk())
    {
        name.clear();
        rebuild();
        if (changed) changed();
    }
}

void SimplePresetBrowser::runWithReplaceOffer(const juce::Result& result, const juce::String& success,
                                               std::function<juce::Result()> replaceAction)
{
    if (result.wasOk() || result.getErrorMessage() != "A preset with that name already exists.")
    {
        run(result, success);
        return;
    }
    juce::Component::SafePointer<SimplePresetBrowser> safe(this);
    confirmation = std::make_unique<SimpleConfirmationPanel>(
        "REPLACE PRESET?",
        "A user preset with this name already exists. Replace it atomically?",
        "REPLACE",
        [safe, replaceAction = std::move(replaceAction), success](bool accepted)
        {
            if (accepted && safe != nullptr) safe->run(replaceAction(), success);
            juce::MessageManager::callAsync([safe]
            {
                if (safe != nullptr) safe->confirmation.reset();
            });
        });
    confirmation->setBounds(getLocalBounds());
    addAndMakeVisible(*confirmation);
    confirmation->toFront(true);
}

void SimplePresetBrowser::chooseImport()
{
    chooser = std::make_unique<juce::FileChooser>("Import TR preset", juce::File(), "*.trpreset");
    juce::Component::SafePointer<SimplePresetBrowser> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [safe](const juce::FileChooser& fileChooser)
    {
        if (safe != nullptr && fileChooser.getResult() != juce::File())
        {
            const auto source = fileChooser.getResult();
            safe->runWithReplaceOffer(
                safe->manager.importPreset(source), "Preset imported.",
                [safe, source]
                {
                    return safe != nullptr ? safe->manager.importPreset(source, true)
                                           : juce::Result::fail("Preset browser closed.");
                });
        }
    });
}

void SimplePresetBrowser::chooseExport()
{
    chooser = std::make_unique<juce::FileChooser>(
        "Export TR preset", manager.libraryFolder().getChildFile(manager.currentName() + ".trpreset"), "*.trpreset");
    juce::Component::SafePointer<SimplePresetBrowser> safe(this);
    chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                             | juce::FileBrowserComponent::warnAboutOverwriting,
                         [safe](const juce::FileChooser& fileChooser)
    {
        if (safe != nullptr && fileChooser.getResult() != juce::File())
            safe->run(safe->manager.exportCurrent(fileChooser.getResult()), "Preset exported.");
    });
}
}
