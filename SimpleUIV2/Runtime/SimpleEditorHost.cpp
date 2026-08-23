#include "SimpleEditorHost.h"

#include "../Components/SimpleDescriptorControl.h"
#include "../Components/SimpleMacroPanel.h"
#include "../../Modulation/UI/TRModulationWorkspace.h"
#include "../Components/SimpleDetailPanel.h"
#include "../Components/SimplePresetBrowser.h"
#include "../Components/SimpleSettingsPanel.h"
#include "../Components/SimpleVisualSignature.h"
#include "../Preset/TRPresetManager.h"
#include "SimpleGlobalSettings.h"
#include "EditorSurfaceCoordinator.h"
#include "EditorChrome.h"
#include "../Style/SimpleV2LookAndFeel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

#if JUCE_WINDOWS
#include <windows.h>
#endif

namespace TR::SimpleUIV2
{
namespace
{
bool systemReducedMotion() noexcept
{
#if JUCE_WINDOWS
    BOOL animationsEnabled = TRUE;
    if (SystemParametersInfo(SPI_GETCLIENTAREAANIMATION, 0, &animationsEnabled, 0) != FALSE)
        return animationsEnabled == FALSE;
#endif
    return false;
}

const ParameterSpec* findParameterSpec(const SimplePluginDefinition& definition, const std::string& id)
{
    const auto found = std::find_if(definition.parameters.begin(), definition.parameters.end(),
                                    [&](const auto& item) { return item.parameterId == id; });
    return found == definition.parameters.end() ? nullptr : &*found;
}
}

class SimpleEditorHost::Impl
{
    struct DirectGroup
    {
        std::unique_ptr<juce::Label> label;
        std::vector<SimpleDescriptorControl*> controls;
        bool showLabel = false;
    };

public:
    Impl(SimpleEditorHost& host, const SimplePluginDefinition& source,
         std::unique_ptr<SimpleJuceBackend> adapter,
         std::unique_ptr<SimpleAuxiliaryWorkspace> workspace)
        : owner(host), definition(source), backend(std::move(adapter)),
          auxiliaryWorkspace(std::move(workspace))
    {
        owner.setComponentID("simple-editor");
        globalSettings = settingsStore.load();
        updateAppearance();
        owner.setLookAndFeel(&lookAndFeel);
        presetManager = std::make_unique<TRPresetManager>(definition, *backend);
        signature = std::make_unique<SimpleVisualSignature>(definition, *backend);
        signature->setAppearance(appearance);
        owner.addAndMakeVisible(*signature);

        brand.setText(definition.product.displayName, juce::dontSendNotification);
        brand.setComponentID("product-name");
        brand.setBorderSize({});
        brand.setFont(simpleFont(defaultTokens().type.pluginMark, true));
        owner.addAndMakeVisible(brand);

        version.setText("v" + juce::String(definition.product.version), juce::dontSendNotification);
        version.setComponentID("product-version");
        version.setBorderSize({});
        version.setFont(simpleTechnicalFont(defaultTokens().type.contextualChip));
        version.setColour(juce::Label::textColourId, simpleColour(SimpleColourRole::secondaryText, &owner));
        owner.addAndMakeVisible(version);

        preset.setButtonText("DEFAULT");
        EditorChrome::configure(preset, HeaderAction::presets,
                                [this] { openPresetBrowser(); });
        owner.addAndMakeVisible(preset);

        settings.setButtonText(juce::String::charToString(0x2699));
        EditorChrome::configure(settings, HeaderAction::settings,
                                [this] { openSettings(); });
        owner.addAndMakeVisible(settings);

        if (auxiliaryWorkspace != nullptr)
        {
            auxiliaryWorkspace->onCloseRequested = [this]
            {
                closeAuxiliaryWorkspace();
            };
            auxiliaryWorkspace->onPromptRequested = [this](const std::string& promptId)
            {
                openPrompt(promptId);
            };
            auxiliaryWorkspace->setComponentID("auxiliary-workspace");
            EditorChrome::configure(macrosButton, HeaderAction::macros, [this]
            {
                if (surfaceCoordinator.auxiliaryVisible())
                {
                    closeAuxiliaryWorkspace(false);
                    showMacroPanel();
                    return;
                }
                if (surfaceCoordinator.macrosVisible()) { hideMacroPanel(); return; }
                showMacroPanel();
            });
            EditorChrome::configure(matrixButton, HeaderAction::matrix, [this]
            {
                if (surfaceCoordinator.auxiliaryVisible()) { closeAuxiliaryWorkspace(); return; }
                openAuxiliaryWorkspace();
            });
            owner.addAndMakeVisible(macrosButton);
            owner.addAndMakeVisible(matrixButton);
            owner.addChildComponent(*auxiliaryWorkspace);
        }

        owner.addAndMakeVisible(macroPanel);
        macroPanel.setVisible(false);

        for (const auto& page : definition.pages)
        {
            const auto task = page.taskId;
            auto tab = std::make_unique<juce::TextButton>(
                page.label.empty() ? taskName(task) : page.label);
            tab->setComponentID(task == TaskId::io ? "task-tab-i-o" : "task-tab-main");
            tab->onClick = [this, task] { selectTask(task); };
            owner.addAndMakeVisible(*tab);
            tabs.push_back(std::move(tab));
            tabTasks.push_back(task);
        }

        for (std::size_t index = 0; index < definition.macros.size(); ++index)
        {
            const auto& spec = definition.macros[index];
            auto macroCallbacks = routes();
            macroCallbacks.openPrompt = {};
            macroCallbacks.setMacroName = [this, index](const juce::String& name)
            {
                backend->setMacroName(static_cast<int>(index), name);
            };
            auto macro = std::make_unique<SimpleDescriptorControl>(
                spec, *backend, ControlPresentation::macro, macroCallbacks);
            owner.addAndMakeVisible(*macro);
            macros.push_back(std::move(macro));
        }

        pageViewport.setViewedComponent(&pageContent, false);
        pageContent.setComponentID("task-content");
        pageViewport.setComponentID("task-viewport");
        pageViewport.setScrollBarsShown(true, false);
        pageViewport.setScrollBarThickness(defaultTokens().layout.scrollbarThickness);
        pageViewport.setWantsKeyboardFocus(false);
        owner.addAndMakeVisible(pageViewport);
        selectedTask = backend->readUiInstanceState().selectedTask;
        if (findPage(selectedTask) == nullptr && !definition.pages.empty())
            selectedTask = definition.pages.front().taskId;
    }

    ~Impl() { owner.setLookAndFeel(nullptr); }

    void selectTask(TaskId task)
    {
        if (findPage(task) == nullptr)
        {
            if (definition.pages.empty()) return;
            task = definition.pages.front().taskId;
        }
        closeDetail();
        if (pageReady)
            pageScrollY[static_cast<std::size_t>(selectedTask)] = pageViewport.getViewPositionY();
        selectedTask = task;
        for (std::size_t index = 0; index < tabs.size(); ++index)
            tabs[index]->setToggleState(
                tabTasks[index] == task, juce::dontSendNotification);

        rows.clear();
        groups.clear();
        fixedActions.clear();
        actionStrip.clear();
        signatureActions.clear();
        byId.clear();
        for (auto& macro : macros)
            byId.emplace(macro->getComponentID().toStdString(), macro.get());
        if (const auto* page = findPage())
            buildDirectRows(*page);

        auto state = backend->readUiInstanceState();
        state.selectedTask = task;
        backend->writeUiInstanceState(state);
        updateConditions(false);
        layout();
        pageViewport.setViewPosition(
            0, pageScrollY[static_cast<std::size_t>(selectedTask)]);
        owner.repaint();
        pageReady = true;
    }

    void layout()
    {
        const auto& layout = defaultTokens().layout;
        if (!surfaceCoordinator.macrosVisible() && !surfaceCoordinator.auxiliaryVisible())
            userSize = { owner.getWidth(), owner.getHeight() };
        if (surfaceCoordinator.macrosVisible())
        {
            macroPanel.setVisible(true);
            macroPanel.setBounds(surfaceCoordinator.baseSize().x, 0,
                                 SimpleMacroPanel::canonicalWidth,
                                 owner.getHeight());
            macroPanel.toFront(false);
        }
        else
            macroPanel.setVisible(false);
        brand.setBounds(20, 7, 210, 40);
        version.setBounds(151, 18, 48, 24);
        const int productWidth = surfaceCoordinator.macrosVisible()
                                     ? surfaceCoordinator.baseSize().x : owner.getWidth();
        settings.setBounds(productWidth - 52, 10, 32, 34);
        matrixButton.setBounds(productWidth - 88, 10, 32, 34);
        macrosButton.setBounds(productWidth - 124, 10, 32, 34);
        preset.setBounds(productWidth - 224, 10, 96, 34);

        const int tabCount = juce::jmax(1, static_cast<int>(tabs.size()));
        constexpr int tabGap = 4;
        const int tabWidth = (layout.canonicalWidth - layout.pagePadding * 2
                              - tabGap * (tabCount - 1)) / tabCount;
        for (int index = 0; index < static_cast<int>(tabs.size()); ++index)
            tabs[static_cast<std::size_t>(index)]->setBounds(
                layout.pagePadding + index * (tabWidth + tabGap), layout.tabsY,
                tabWidth, layout.tabsHeight);

        const float firstCentre = static_cast<float>(layout.macroSideMargin) + layout.macroDiameter * 0.5f;
        const float lastCentre = static_cast<float>(layout.canonicalWidth - layout.macroSideMargin)
                                 - layout.macroDiameter * 0.5f;
        const float step = macros.size() > 1
                               ? (lastCentre - firstCentre) / static_cast<float>(macros.size() - 1)
                               : 0.0f;
        for (std::size_t index = 0; index < macros.size(); ++index)
        {
            const int centre = macros.size() == 1 ? layout.canonicalWidth / 2
                                                  : static_cast<int>(std::lround(firstCentre
                                                                                + step * static_cast<float>(index)));
            macros[index]->setBounds(centre - 48, layout.macroY, 96,
                                     layout.macroDiameter + 42);
        }
        signature->setBounds(layout.pagePadding, layout.signatureY,
                             layout.canonicalWidth - layout.pagePadding * 2,
                             layout.signatureHeight);
        if (!signatureActions.empty())
        {
            constexpr int headerHeight = 20;
            constexpr int actionGap = 6;
            constexpr int actionWidth = 120;
            constexpr int meterClearance = 12;
            const int totalWidth = static_cast<int>(signatureActions.size()) * actionWidth
                                   + static_cast<int>(signatureActions.size() - 1) * actionGap;
            // Keep the action cluster clear of the shared edge-meter lane.
            int x = layout.canonicalWidth - layout.pagePadding - totalWidth - meterClearance;
            for (auto& action : signatureActions)
            {
                action->setBounds(x, layout.signatureY, actionWidth, headerHeight);
                x += actionWidth + actionGap;
            }
        }
        const auto* page = findPage();
        const bool actionsAtBottom = page != nullptr
                                     && page->fixedActionPlacement == FixedActionPlacement::bottom;
        int viewportY = layout.rowsY;
        int viewportBottom = layout.canonicalHeight - layout.pagePadding;
        if (!actionStrip.empty())
        {
            constexpr int actionStripGap = 6;
            constexpr int maxSlotWidth = 160;
            const int macroDeckBottom = layout.macroY + layout.macroDiameter + 42;
            const int stripY = macroDeckBottom + actionStripGap;
            const int stripWidth = layout.canonicalWidth - layout.pagePadding * 2;
            const int itemCount = static_cast<int>(actionStrip.size());
            const int totalGap = actionStripGap * (itemCount - 1);
            const int availablePerSlot = juce::jmax(80, (stripWidth - totalGap) / itemCount);
            const int slotWidth = juce::jmin(maxSlotWidth, availablePerSlot);
            const int usedWidth = slotWidth * itemCount + totalGap;
            int x = layout.pagePadding + juce::jmax(0, (stripWidth - usedWidth) / 2);
            for (auto& item : actionStrip)
            {
                item->setBounds(x, stripY, slotWidth, layout.fixedActionHeight);
                x += slotWidth + actionStripGap;
            }
            viewportY = stripY + layout.fixedActionHeight + actionStripGap;
        }
        if (!fixedActions.empty())
        {
            const int width = layout.canonicalWidth - layout.pagePadding * 2
                              - (actionsAtBottom
                                     ? layout.scrollbarThickness + layout.viewportRightGap
                                     : 0);
            const int totalGap = layout.fixedActionGap
                                 * (static_cast<int>(fixedActions.size()) - 1);
            const int availableWidth = width - totalGap;
            int x = layout.pagePadding;
            const int actionY = actionsAtBottom
                                    ? viewportBottom - layout.fixedActionHeight
                                    : layout.rowsY;
            int totalWeight = 0;
            std::vector<int> weights;
            weights.reserve(fixedActions.size());
            for (const auto& action : fixedActions)
            {
                const auto& spec = action->spec;
                const int routeWeight = spec.promptId.empty() && spec.inspectorId.empty() ? 0 : 4;
                const int weight = actionsAtBottom
                                       ? juce::jmax(6, static_cast<int>(spec.label.size()) + routeWeight + 4)
                                       : 1;
                weights.push_back(weight);
                totalWeight += weight;
            }
            int allocated = 0;
            for (std::size_t index = 0; index < fixedActions.size(); ++index)
            {
                const int actionWidth = index + 1 == fixedActions.size()
                                            ? availableWidth - allocated
                                            : availableWidth * weights[index] / juce::jmax(1, totalWeight);
                auto& action = fixedActions[index];
                action->setBounds(x, actionY, actionWidth, layout.fixedActionHeight);
                x += actionWidth + layout.fixedActionGap;
                allocated += actionWidth;
            }
            if (actionsAtBottom)
                viewportBottom = actionY - layout.fixedActionGap;
            else
                viewportY = actionY + layout.fixedActionHeight + layout.fixedActionGap;
        }
        pageViewport.setBounds(layout.pagePadding, viewportY,
                               layout.canonicalWidth - layout.pagePadding * 2,
                               juce::jmax(0, viewportBottom - viewportY));
        layoutPageContent();

        if (auxiliaryWorkspace != nullptr)
        {
            auxiliaryWorkspace->setBounds(0, 52, owner.getWidth(),
                                           juce::jmax(0, owner.getHeight() - 52));
            if (surfaceCoordinator.auxiliaryVisible())
            {
                const auto guide = auxiliaryWorkspace->getX()
                                 + auxiliaryWorkspace->primaryHeaderActionGuideX();
                if (guide >= 0 && guide < preset.getRight())
                    preset.setBounds(guide, preset.getY(), preset.getRight() - guide,
                                     preset.getHeight());
            }
        }

        if (detailPanel != nullptr) detailPanel->setBounds(owner.getLocalBounds());
        if (presetBrowser != nullptr) presetBrowser->setBounds(owner.getLocalBounds());
        if (settingsPanel != nullptr) settingsPanel->setBounds(owner.getLocalBounds());
    }

    void paint(juce::Graphics& g)
    {
        g.fillAll(simpleColour(SimpleColourRole::background, &owner));
        g.setColour(simpleColour(SimpleColourRole::text, &owner));
        g.drawRect(owner.getLocalBounds(), 1);
    }

    void updateConditions(bool relayoutOnVisibilityChange = true)
    {
        if (surfaceCoordinator.auxiliaryVisible() && auxiliaryWorkspace != nullptr)
            auxiliaryWorkspace->refreshWorkspace();
        backend->prepareForUiRefresh();
        backend->updateParameterSnapshot(snapshotCache);
        const auto& snapshot = snapshotCache;
        bool visibilityChanged = false;
        for (const auto& state : resolvePage(definition, selectedTask, snapshot))
            if (const auto found = byId.find(state.controlId); found != byId.end())
            {
                visibilityChanged = visibilityChanged || found->second->isVisible() != state.visible;
                found->second->setVisible(state.visible);
                found->second->setEnabled(
                    state.enabled
                    && backend->isControlAvailable(state.controlId,
                                                   found->second->activeParameterId()));
            }
        if (visibilityChanged && relayoutOnVisibilityChange)
        {
            layoutPageContent();
            keepFocusedControlVisible();
        }
        for (auto& item : macros) item->refresh();
        signature->refresh(snapshot);
        for (auto& item : fixedActions) item->refresh();
        for (auto& item : actionStrip) item->refresh();
        for (auto& item : rows) item->refresh();
        if (detailPanel != nullptr) detailPanel->refresh(snapshot);
        if (presetManager != nullptr && presetPollCountdown-- == 0)
        {
            presetPollCountdown = 3;
            auto text = presetManager->currentName().toUpperCase();
            if (presetManager->isModified(snapshot, backend->readMusicalState())) text += " *";
            if (preset.getButtonText() != text) preset.setButtonText(text);
        }
    }

    TaskId selectedTask = TaskId::core;

    void initialisePersistedSurface()
    {
        restoreInitialSurface();
    }

private:
    SimpleControlCallbacks routes()
    {
        juce::Component::SafePointer<SimpleEditorHost> safeOwner(&owner);
        return {
            [this, safeOwner](const std::string& id)
            {
                juce::MessageManager::callAsync([this, safeOwner, id]
                {
                    if (safeOwner != nullptr) openInspector(id);
                });
            },
            [this, safeOwner](const std::string& id)
            {
                juce::MessageManager::callAsync([this, safeOwner, id]
                {
                    if (safeOwner != nullptr) openPrompt(id);
                });
            },
            [this, safeOwner](const std::string& id)
            {
                if (safeOwner != nullptr && backend->invokeContextualAction(id))
                    updateConditions();
            },
            [this, safeOwner](juce::Component& control)
            {
                if (safeOwner != nullptr) revealPageControl(control);
            }
        };
    }

    const SimplePageSpec* findPage() const { return findPage(selectedTask); }
    const SimplePageSpec* findPage(TaskId task) const
    {
        const auto found = std::find_if(definition.pages.begin(), definition.pages.end(),
                                        [task](const auto& page) { return page.taskId == task; });
        return found == definition.pages.end() ? nullptr : &*found;
    }

    void buildDirectRows(const SimplePageSpec& page)
    {
        for (const auto& spec : page.fixedActions)
        {
            const auto presentation = page.fixedActionPlacement == FixedActionPlacement::bottom
                                          ? ControlPresentation::row
                                          : ControlPresentation::compact;
            auto control = std::make_unique<SimpleDescriptorControl>(
                spec, *backend, presentation, routes());
            byId.emplace(spec.controlId, control.get());
            owner.addAndMakeVisible(*control);
            fixedActions.push_back(std::move(control));
        }
        for (const auto& spec : page.actionStrip)
        {
            auto control = std::make_unique<SimpleDescriptorControl>(
                spec, *backend, ControlPresentation::compact, routes());
            byId.emplace(spec.controlId, control.get());
            owner.addAndMakeVisible(*control);
            actionStrip.push_back(std::move(control));
        }
        for (const auto& spec : page.signatureActions)
        {
            auto control = std::make_unique<SimpleDescriptorControl>(
                spec, *backend, ControlPresentation::compact, routes());
            byId.emplace(spec.controlId, control.get());
            owner.addAndMakeVisible(*control);
            signatureActions.push_back(std::move(control));
        }
        for (const auto& groupSpec : page.groups)
        {
            DirectGroup group;
            group.showLabel = groupSpec.labelVisibility == GroupLabelVisibility::visible;
            group.label = std::make_unique<juce::Label>();
            group.label->setComponentID("group-label-" + juce::String(groupSpec.groupId));
            group.label->setText(groupSpec.label, juce::dontSendNotification);
            group.label->setBorderSize({});
            group.label->setFont(simpleTechnicalFont(defaultTokens().type.auxiliary, true));
            group.label->setColour(juce::Label::textColourId,
                                   simpleColour(SimpleColourRole::secondaryText, &owner));
            pageContent.addAndMakeVisible(*group.label);
            for (const auto& spec : groupSpec.controls)
                group.controls.push_back(addRow(spec));
            groups.push_back(std::move(group));
        }
    }

    SimpleDescriptorControl* addRow(const SimpleControlSpec& spec)
    {
        auto control = std::make_unique<SimpleDescriptorControl>(
            spec, *backend, ControlPresentation::row, routes());
        auto* result = control.get();
        byId.emplace(spec.controlId, control.get());
        pageContent.addAndMakeVisible(*control);
        rows.push_back(std::move(control));
        return result;
    }

    void openInspector(const std::string& id)
    {
        const auto found = std::find_if(definition.inspectors.begin(), definition.inspectors.end(),
                                        [&](const auto& item) { return item.inspectorId == id; });
        if (found != definition.inspectors.end()) openPanel(found->title, found->groups);
    }

    void layoutPageContent()
    {
        const auto& layout = defaultTokens().layout;
        const int width = juce::jmax(
            100, pageViewport.getWidth() - layout.scrollbarThickness - layout.viewportRightGap);
        int y = 0;
        for (auto& group : groups)
        {
            const bool anyVisible = std::any_of(
                group.controls.begin(), group.controls.end(),
                [](const auto* control) { return control->isVisible(); });
            group.label->setVisible(group.showLabel && anyVisible);
            if (!anyVisible) continue;
            if (group.showLabel)
            {
                group.label->setBounds(0, y, width, layout.groupLabelHeight);
                y += layout.groupLabelHeight;
            }
            for (auto* control : group.controls)
            {
                if (!control->isVisible()) continue;
                control->setBounds(0, y, width, layout.rowHeight);
                y += layout.rowHeight;
            }
            if (group.showLabel) y += layout.groupGap;
        }
        pageContent.setSize(width, juce::jmax(pageViewport.getHeight(), y));
    }

    void keepFocusedControlVisible()
    {
        auto* focused = juce::Component::getCurrentlyFocusedComponent();
        if (focused == nullptr || !pageContent.isParentOf(focused)) return;
        auto* descriptor = dynamic_cast<SimpleDescriptorControl*>(focused);
        if (descriptor == nullptr)
            descriptor = dynamic_cast<SimpleDescriptorControl*>(focused->getParentComponent());
        auto* reveal = descriptor != nullptr ? static_cast<juce::Component*>(descriptor) : focused;
        auto bounds = pageContent.getLocalArea(reveal, reveal->getLocalBounds());
        if (descriptor != nullptr && !descriptor->spec.parameterId.empty())
            for (const auto& group : groups)
            {
                bool foundOwner = false;
                for (auto* candidate : group.controls)
                {
                    if (candidate == descriptor)
                    {
                        foundOwner = true;
                        continue;
                    }
                    if (!foundOwner || !candidate->isVisible()) continue;
                    const auto isDependent = std::any_of(
                        candidate->spec.visibleWhen.begin(), candidate->spec.visibleWhen.end(),
                        [&](const auto& condition)
                        {
                            return condition.parameterId == descriptor->spec.parameterId;
                        });
                    if (isDependent)
                        bounds = bounds.getUnion(
                            pageContent.getLocalArea(candidate, candidate->getLocalBounds()));
                }
            }
        const int top = pageViewport.getViewPositionY();
        const int bottom = top + pageViewport.getViewHeight();
        if (bounds.getY() < top)
            pageViewport.setViewPosition(0, juce::jmax(0, bounds.getY() - 4));
        else if (bounds.getBottom() + 4 > bottom)
            pageViewport.setViewPosition(
                0, bounds.getBottom() + 4 - pageViewport.getViewHeight());
    }

    void revealPageControl(juce::Component& control)
    {
        if (!pageContent.isParentOf(&control)) return;
        const auto bounds = pageContent.getLocalArea(&control, control.getLocalBounds());
        const int top = pageViewport.getViewPositionY();
        const int bottom = top + pageViewport.getViewHeight();
        if (bounds.getY() < top)
            pageViewport.setViewPosition(0, juce::jmax(0, bounds.getY() - 4));
        else if (bounds.getBottom() > bottom)
            pageViewport.setViewPosition(
                0, bounds.getBottom() - pageViewport.getViewHeight() + 4);
    }

    void openPrompt(const std::string& id)
    {
        if (id == "macro-routes")
        {
            openAuxiliaryWorkspace();
            return;
        }
        const auto found = std::find_if(definition.prompts.begin(), definition.prompts.end(),
                                        [&](const auto& item) { return item.promptId == id; });
        if (found == definition.prompts.end()) return;
        SimpleGroupSpec group;
        group.groupId = found->promptId;
        group.label = "PARAMETERS";
        group.nestingDepth = 1;
        group.controls = found->controls.empty() ? promptControls(*found) : found->controls;
        openPanel(found->title, { std::move(group) });
    }

    std::vector<SimpleControlSpec> promptControls(const SimplePromptSpec& prompt) const
    {
        std::vector<SimpleControlSpec> controls;
        for (const auto& id : prompt.parameterIds)
        {
            SimpleControlSpec control;
            control.controlId = "prompt-" + id;
            control.parameterId = id;
            control.tooltip = id;
            if (const auto* declared = findParameterSpec(definition, id)) control.domain = declared->domain;
            if (auto* parameter = backend->parameters().getParameter(id))
            {
                control.label = parameter->getName(32).toUpperCase().toStdString();
                control.tooltip = parameter->getName(64).toStdString();
                control.role = parameter->isBoolean() ? ControlRole::toggle
                                                      : (parameter->isDiscrete() ? ControlRole::choice
                                                                                 : ControlRole::knob);
            }
            else
            {
                control.label = juce::String(id).replaceCharacter('_', ' ').toUpperCase().toStdString();
            }
            controls.push_back(std::move(control));
        }
        return controls;
    }

    void openPanel(const std::string& titleText, std::vector<SimpleGroupSpec> panelGroups)
    {
        closeOverlays();
        closeDetail();
        juce::Component::SafePointer<SimpleEditorHost> safeOwner(&owner);
        detailPanel = std::make_unique<SimpleDetailPanel>(
            *backend, titleText, std::move(panelGroups), routes(), [this, safeOwner]
            {
                juce::MessageManager::callAsync([this, safeOwner]
                {
                    if (safeOwner != nullptr) closeDetail();
                });
            });
        owner.addChildComponent(*detailPanel);
        detailPanel->setBounds(owner.getLocalBounds());
        detailPanel->refresh(backend->parameterSnapshot());
        detailPanel->setVisible(true);
        detailPanel->toFront(true);
    }

    void closeDetail()
    {
        detailPanel.reset();
    }

    void openPresetBrowser()
    {
        closeDetail();
        closeOverlays();
        juce::Component::SafePointer<SimpleEditorHost> safeOwner(&owner);
        presetBrowser = std::make_unique<SimplePresetBrowser>(
            *presetManager,
            [this, safeOwner]
            {
                if (safeOwner != nullptr)
                {
                    updateConditions();
                    owner.repaint();
                }
            },
            [this, safeOwner]
            {
                juce::MessageManager::callAsync([this, safeOwner]
                {
                    if (safeOwner != nullptr) presetBrowser.reset();
                });
            });
        owner.addAndMakeVisible(*presetBrowser);
        presetBrowser->setBounds(owner.getLocalBounds());
        presetBrowser->toFront(true);
        presetBrowser->grabKeyboardFocus();
    }

    void openSettings()
    {
        closeDetail();
        closeOverlays();
        juce::Component::SafePointer<SimpleEditorHost> safeOwner(&owner);
        settingsPanel = std::make_unique<SimpleSettingsPanel>(
            globalSettings, definition.product.supportUrl,
            [this, safeOwner](const GlobalSettings& previewGlobal)
            {
                if (safeOwner == nullptr) return;
                setAppearanceFrom(previewGlobal);
                owner.sendLookAndFeelChange();
                owner.repaint();
            },
            [this, safeOwner](const GlobalSettings& nextGlobal)
            {
                if (safeOwner == nullptr) return;
                globalSettings = nextGlobal;
                settingsStore.save(globalSettings);
                updateAppearance();
                owner.sendLookAndFeelChange();
                owner.repaint();
            },
            [this, safeOwner]
            {
                if (safeOwner == nullptr) return;
                updateAppearance();
                owner.sendLookAndFeelChange();
                owner.repaint();
            },
            [this, safeOwner]
            {
                juce::MessageManager::callAsync([this, safeOwner]
                {
                    if (safeOwner != nullptr) settingsPanel.reset();
                });
            });
        owner.addAndMakeVisible(*settingsPanel);
        settingsPanel->setBounds(owner.getLocalBounds());
        settingsPanel->sendLookAndFeelChange();
        settingsPanel->toFront(true);
        settingsPanel->grabKeyboardFocus();
    }

    void closeOverlays()
    {
        presetBrowser.reset();
        settingsPanel.reset();
    }

    void openAuxiliaryWorkspace(int macroToFocus = -1)
    {
        if (auxiliaryWorkspace == nullptr
            || !surfaceCoordinator.openAuxiliary({ owner.getWidth(), owner.getHeight() })) return;
        closeOverlays();
        closeDetail();
        macroPanel.setVisible(false);
        setProductSurfaceVisible(false);
        macrosButton.setToggleState(false, juce::dontSendNotification);
        matrixButton.setToggleState(true, juce::dontSendNotification);
        persistSurface(UiSurface::matrix);

        const auto requested = auxiliaryWorkspace->preferredEditorSize();
        if (requested.x > 0 && requested.y > 0
            && requested != juce::Point<int> { owner.getWidth(), owner.getHeight() })
            owner.setSize(requested.x, requested.y);

        auxiliaryWorkspace->setVisible(true);
        auxiliaryWorkspace->refreshWorkspace();
        if (macroToFocus >= 0) auxiliaryWorkspace->focusMacro(macroToFocus);
        auxiliaryWorkspace->toFront(true);
        auxiliaryWorkspace->grabKeyboardFocus();
        layout();
        // layout() may update the parent geometry; keep the auxiliary surface
        // explicitly visible after that pass.
        auxiliaryWorkspace->setVisible(true);
    }

    void showMacroPanel()
    {
        if (auxiliaryWorkspace == nullptr
            || !surfaceCoordinator.showMacros({ owner.getWidth(), owner.getHeight() })) return;
        closeOverlays();
        auxiliaryWorkspace->refreshWorkspace();
        macroPanel.setMacroNames(auxiliaryWorkspace->macroNames());
        macrosButton.setToggleState(true, juce::dontSendNotification);
        matrixButton.setToggleState(false, juce::dontSendNotification);
        const auto baseSize = surfaceCoordinator.baseSize();
        owner.setSize(baseSize.x + SimpleMacroPanel::canonicalWidth, baseSize.y);
        layout();
        macroPanel.toFront(false);
        owner.repaint();
        persistSurface(UiSurface::mainWithMacros);
    }

    void hideMacroPanel()
    {
        const auto fallback = juce::Point<int> { defaultTokens().layout.canonicalWidth,
                                                 defaultTokens().layout.canonicalHeight };
        const auto restore = surfaceCoordinator.hideMacros(fallback);
        if (restore.x <= 0 || restore.y <= 0) return;
        macroPanel.setVisible(false);
        macrosButton.setToggleState(false, juce::dontSendNotification);
        matrixButton.setToggleState(false, juce::dontSendNotification);
        owner.setSize(restore.x, restore.y);
        layout();
        owner.repaint();
        persistSurface(UiSurface::main);
    }

    void setProductSurfaceVisible(bool visible)
    {
        if (!visible)
        {
            productSurfaceVisibility.clear();
            const auto capture = [this](juce::Component* component)
            {
                if (component == nullptr) return;
                productSurfaceVisibility.emplace_back(component, component->isVisible());
                component->setVisible(false);
            };
            for (auto& tab : tabs) capture(tab.get());
            capture(signature.get());
            for (auto& macro : macros) capture(macro.get());
            for (auto& action : fixedActions) capture(action.get());
            for (auto& action : actionStrip) capture(action.get());
            for (auto& action : signatureActions) capture(action.get());
            capture(&pageViewport);
            return;
        }

        for (const auto& [component, wasVisible] : productSurfaceVisibility)
            if (component != nullptr) component->setVisible(wasVisible);
        productSurfaceVisibility.clear();
    }

    void closeAuxiliaryWorkspace(bool restorePreviousSurface = true)
    {
        if (auxiliaryWorkspace == nullptr) return;
        if (!surfaceCoordinator.auxiliaryVisible())
        {
            hideMacroPanel();
            return;
        }
        const auto result = surfaceCoordinator.closeAuxiliary(
            restorePreviousSurface,
            { defaultTokens().layout.canonicalWidth, defaultTokens().layout.canonicalHeight });
        matrixButton.setToggleState(false, juce::dontSendNotification);
        auxiliaryWorkspace->setVisible(false);
        setProductSurfaceVisible(true);
        if (result.restoreSize.x > 0 && result.restoreSize.y > 0)
            owner.setSize(result.restoreSize.x, result.restoreSize.y);
        macrosButton.grabKeyboardFocus();
        layout();
        if (result.reopenMacros)
            showMacroPanel();
        else
        {
            macrosButton.setToggleState(false, juce::dontSendNotification);
            persistSurface(UiSurface::main);
        }
    }

    void persistSurface(UiSurface surface)
    {
        auto state = backend->readUiInstanceState();
        state.surface = surface;
        state.editorBaseWidth = defaultTokens().layout.canonicalWidth;
        state.editorBaseHeight = defaultTokens().layout.canonicalHeight;
        backend->writeUiInstanceState(state);
    }

    void restoreInitialSurface()
    {
        const auto surface = backend->readUiInstanceState().surface;
        if (surface == UiSurface::mainWithMacros)
            showMacroPanel();
        else if (surface == UiSurface::matrix)
            openAuxiliaryWorkspace();
        else
            persistSurface(UiSurface::main);
    }

    void updateAppearance()
    {
        setAppearanceFrom(globalSettings);
    }

    void setAppearanceFrom(const GlobalSettings& sourceGlobal)
    {
        appearance.style = sourceGlobal.style;
        appearance.motion = MotionIntensity::full;
        appearance.paletteId = "base";
        appearance.visualResponse = true;
        if (systemReducedMotion())
        {
            appearance.motion = MotionIntensity::off;
            appearance.visualResponse = false;
        }
        lookAndFeel.setAppearance(appearance);
        version.setColour(juce::Label::textColourId, simpleColour(SimpleColourRole::secondaryText, &owner));
        if (signature != nullptr) signature->setAppearance(appearance);
    }

    SimpleEditorHost& owner;
    const SimplePluginDefinition& definition;
    std::unique_ptr<SimpleJuceBackend> backend;
    SimpleGlobalSettings settingsStore;
    GlobalSettings globalSettings;
    SimpleV2LookAndFeel lookAndFeel;
    EffectiveAppearance appearance;
    std::unique_ptr<TRPresetManager> presetManager;
    std::unique_ptr<SimpleVisualSignature> signature;
    juce::Label brand;
    juce::Label version;
    juce::TextButton preset;
    juce::TextButton settings;
    Modulation::UI::ModulationHeaderButton macrosButton;
    Modulation::UI::ModulationHeaderButton matrixButton {
        Modulation::UI::ModulationHeaderButton::Action::matrix
    };
    std::vector<std::unique_ptr<juce::TextButton>> tabs;
    std::vector<TaskId> tabTasks;
    std::vector<std::unique_ptr<SimpleDescriptorControl>> macros;
    std::vector<std::unique_ptr<SimpleDescriptorControl>> fixedActions;
    std::vector<std::unique_ptr<SimpleDescriptorControl>> actionStrip;
    std::vector<std::unique_ptr<SimpleDescriptorControl>> signatureActions;
    juce::Viewport pageViewport;
    juce::Component pageContent;
    std::vector<std::unique_ptr<SimpleDescriptorControl>> rows;
    std::vector<DirectGroup> groups;
    std::array<int, 4> pageScrollY {};
    bool pageReady = false;
    unsigned presetPollCountdown = 0;
    ParameterSnapshot snapshotCache;
    std::unordered_map<std::string, SimpleDescriptorControl*> byId;
    std::unique_ptr<SimpleDetailPanel> detailPanel;
    std::unique_ptr<SimplePresetBrowser> presetBrowser;
    std::unique_ptr<SimpleSettingsPanel> settingsPanel;
    std::unique_ptr<SimpleAuxiliaryWorkspace> auxiliaryWorkspace;
    EditorSurfaceCoordinator surfaceCoordinator;
    SimpleMacroPanel macroPanel { *backend };
    juce::Point<int> userSize;
    std::vector<std::pair<juce::Component*, bool>> productSurfaceVisibility;
};

SimpleEditorHost::SimpleEditorHost(juce::AudioProcessor& processor,
                                   const SimplePluginDefinition& definition,
                                   std::unique_ptr<SimpleJuceBackend> backend,
                                   std::unique_ptr<SimpleAuxiliaryWorkspace> auxiliaryWorkspace)
    : juce::AudioProcessorEditor(processor),
      impl(std::make_unique<Impl>(*this, definition, std::move(backend),
                                  std::move(auxiliaryWorkspace)))
{
    setResizable(false, false);
    impl->selectTask(impl->selectedTask);
    setSize(defaultTokens().layout.canonicalWidth, defaultTokens().layout.canonicalHeight);
    impl->initialisePersistedSurface();
    startTimerHz(20);
}

SimpleEditorHost::~SimpleEditorHost() { stopTimer(); }
void SimpleEditorHost::paint(juce::Graphics& g) { impl->paint(g); }
void SimpleEditorHost::resized() { impl->layout(); }
void SimpleEditorHost::timerCallback() { impl->updateConditions(); }
}
