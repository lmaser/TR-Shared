#if defined(TR_TEST_ECHO)
#include "../../../ECHO-TR/Source/PluginProcessor.h"
using TestProcessor = ECHOTRAudioProcessor;
static constexpr const char* productName = "ECHO-TR";
static constexpr const char* criticalMainControl = "engine-control";
#elif defined(TR_TEST_DISP)
#include "../../../DISP-TR/Source/PluginProcessor.h"
using TestProcessor = DisperserAudioProcessor;
static constexpr const char* productName = "DISP-TR";
static constexpr const char* criticalMainControl = "series-control";
#elif defined(TR_TEST_FREQ)
#include "../../../FREQ-TR/Source/PluginProcessor.h"
using TestProcessor = FREQTRAudioProcessor;
static constexpr const char* productName = "FREQ-TR";
static constexpr const char* criticalMainControl = "mod-control";
#elif defined(TR_TEST_GRA)
#include "../../../GRA-TR/Source/PluginProcessor.h"
using TestProcessor = GRATRAudioProcessor;
static constexpr const char* productName = "GRA-TR";
static constexpr const char* criticalMainControl = "smooth-control";
#elif defined(TR_TEST_STRE)
#include "../../../STRE-TR/Source/PluginProcessor.h"
using TestProcessor = STRETRAudioProcessor;
static constexpr const char* productName = "STRE-TR";
static constexpr const char* criticalMainControl = "engine-control";
#else
#error Define a TR_TEST_* simple product macro
#endif

#include "../Components/SimpleDetailPanel.h"
#include "../Components/SimpleDescriptorControl.h"
#include "../Components/SimpleVisualSignature.h"
#include "../Runtime/SimpleGlobalSettings.h"
#include "../Runtime/SurfaceGeometrySnapshot.h"
#include "../Style/SimpleV2LookAndFeel.h"
#include "../Testing/VisibleTextAudit.h"
#include "../../Modulation/UI/TRModulationWorkspace.h"
#include "../../Modulation/Tests/TRModulationJourneyAssertions.h"

#include <cmath>
#include <iostream>
#include <stdexcept>

#if JUCE_WINDOWS
#include <windows.h>
#endif

namespace
{
void require(bool value, const std::string& message)
{
    if (!value) throw std::runtime_error(message);
}

void requireVisibleTextFits(juce::Component& root, const std::string& context)
{
    const auto failures = TR::SimpleUIV2::Tests::auditVisibleText(root);
    if (!failures.empty())
        throw std::runtime_error(context + ": " + failures.front().toStdString());
}

juce::Component* findById(juce::Component& parent, const juce::String& id)
{
    if (parent.getComponentID() == id) return &parent;
    for (auto* child : parent.getChildren())
        if (auto* result = findById(*child, id)) return result;
    return nullptr;
}

juce::Button* findButton(juce::Component& parent, const juce::String& text)
{
    if (auto* button = dynamic_cast<juce::Button*>(&parent))
        if (button->getButtonText() == text) return button;
    for (auto* child : parent.getChildren())
        if (auto* result = findButton(*child, text)) return result;
    return nullptr;
}

template <typename ComponentType>
ComponentType* findDirectChild(juce::Component& parent)
{
    for (auto* child : parent.getChildren())
        if (auto* result = dynamic_cast<ComponentType*>(child)) return result;
    return nullptr;
}

void dispatchPendingMessages()
{
#if JUCE_WINDOWS
    const auto deadline = juce::Time::getMillisecondCounter() + 100;
    MSG message {};
    while (juce::Time::getMillisecondCounter() < deadline)
    {
        bool dispatched = false;
        while (PeekMessage(&message, nullptr, 0, 0, PM_REMOVE) != FALSE)
        {
            TranslateMessage(&message);
            DispatchMessage(&message);
            dispatched = true;
        }
        if (!dispatched) juce::Thread::sleep(1);
    }
#endif
}

void setGlobalStyle(TR::SimpleUIV2::VisualStyle style)
{
    TR::SimpleUIV2::SimpleGlobalSettings settings;
    TR::SimpleUIV2::GlobalSettings value;
    value.style = style;
    settings.save(value);
}

void setPlainValue(juce::AudioProcessorValueTreeState& state,
                   const juce::String& parameterId, float value)
{
    auto* parameter = state.getParameter(parameterId);
    require(parameter != nullptr, "Missing parameter: " + parameterId.toStdString());
    parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
}

void writeSnapshot(juce::Component& component, const juce::File& output, float scale)
{
    output.getParentDirectory().createDirectory();
    output.deleteFile();
    const auto image = component.createComponentSnapshot(component.getLocalBounds(), true, scale);
    require(image.isValid(), "Invalid component snapshot");
    require(image.getWidth() == static_cast<int>(std::lround(component.getWidth() * scale))
                && image.getHeight() == static_cast<int>(std::lround(component.getHeight() * scale)),
            "DPI snapshot dimensions do not match the requested scale");
    std::unique_ptr<juce::FileOutputStream> stream(output.createOutputStream());
    require(stream != nullptr && juce::PNGImageFormat().writeImageToStream(image, *stream),
            "Could not write component snapshot");
}

const TR::SimpleUIV2::SurfaceGeometryRegion* findGeometryRegion(
    const TR::SimpleUIV2::SurfaceGeometrySnapshot& snapshot, const juce::String& id)
{
    const auto found = std::find_if(snapshot.regions.begin(), snapshot.regions.end(),
        [&id](const auto& region) { return region.id == id && region.visible; });
    return found == snapshot.regions.end() ? nullptr : &*found;
}

void addSimpleFamilyGeometryRules(TR::SimpleUIV2::SurfaceGeometrySnapshot& geometry)
{
    using Kind = TR::SimpleUIV2::SurfaceGeometryRuleKind;
    const auto has = [&geometry](const char* id)
    {
        return findGeometryRegion(geometry, id) != nullptr;
    };
    const auto rule = [&geometry, &has](Kind kind,
                                       std::initializer_list<juce::String> ids,
                                       int value = 0)
    {
        if (std::all_of(ids.begin(), ids.end(), [&has](const auto& id)
            { return has(id.toRawUTF8()); }))
            TR::SimpleUIV2::addSurfaceGeometryRule(geometry, kind, ids, value);
    };

    rule(Kind::sameTop, { "preset-button", "macros-panel-button",
                          "matrix-workspace-button", "settings-button" });
    rule(Kind::sameHeight, { "preset-button", "macros-panel-button",
                             "matrix-workspace-button", "settings-button" });
    rule(Kind::sameCentreY, { "preset-button", "macros-panel-button",
                              "matrix-workspace-button", "settings-button" });
    rule(Kind::equalHorizontalGaps, { "preset-button", "macros-panel-button",
                                      "matrix-workspace-button", "settings-button" });
    if (geometry.rootBounds.getWidth() != 1040)
        rule(Kind::sameRight, { "settings-button", "task-tab-i-o" });
    rule(Kind::sameTop, { "task-tab-main", "task-tab-i-o" });
    rule(Kind::sameWidth, { "task-tab-main", "task-tab-i-o" });
    rule(Kind::sameHeight, { "task-tab-main", "task-tab-i-o" });

    if (const auto* signature = findGeometryRegion(geometry, "visual-signature"))
    {
#if defined(TR_TEST_STRE) || defined(TR_TEST_GRA)
        constexpr bool hasSignatureAction = true;
#else
        constexpr bool hasSignatureAction = false;
#endif
        const auto localPlot = TR::SimpleUIV2::SimpleVisualSignature::plotBounds(
            signature->bounds.withPosition(0, 0), hasSignatureAction).toNearestInt();
        const auto plot = localPlot.translated(signature->bounds.getX(), signature->bounds.getY());
        TR::SimpleUIV2::addSurfaceGeometryRegion(geometry, "signature-plot-frame", plot);
        TR::SimpleUIV2::addSurfaceGeometryRegion(
            geometry, "signature-baseline",
            { plot.getX(), plot.getCentreY() - 1, plot.getWidth(), 2 });
        rule(Kind::centredIn, { "signature-baseline", "signature-plot-frame" });
        rule(Kind::exactHorizontalInset,
             { "signature-plot-frame", "visual-signature" }, 9);
    }

    rule(Kind::sameLeft, { "visual-signature", "task-viewport" });
    rule(Kind::sameRight, { "visual-signature", "task-viewport" });

#if defined(TR_TEST_ECHO)
    const std::initializer_list<juce::String> primaryMacros {
        "macro-time", "macro-feedback", "macro-replicate", "macro-mix"
    };
#elif defined(TR_TEST_STRE)
    const std::initializer_list<juce::String> primaryMacros {
        "macro-amount", "macro-pitch", "macro-window", "macro-mix"
    };
#elif defined(TR_TEST_GRA)
    const std::initializer_list<juce::String> primaryMacros {
        "macro-time", "macro-pitch", "macro-scan", "macro-mix"
    };
#elif defined(TR_TEST_DISP)
    const std::initializer_list<juce::String> primaryMacros {
        "macro-frequency", "macro-stages", "macro-feedback", "macro-mix"
    };
#else
    const std::initializer_list<juce::String> primaryMacros {
        "macro-frequency", "macro-engine", "macro-feedback", "macro-mix"
    };
#endif
    if (std::all_of(primaryMacros.begin(), primaryMacros.end(), [&has](const auto& id)
        { return has(id.toRawUTF8()); }))
    {
        TR::SimpleUIV2::addSurfaceGeometryRule(geometry, Kind::sameTop, primaryMacros);
        TR::SimpleUIV2::addSurfaceGeometryRule(geometry, Kind::sameWidth, primaryMacros);
        TR::SimpleUIV2::addSurfaceGeometryRule(geometry, Kind::sameHeight, primaryMacros);
        TR::SimpleUIV2::addSurfaceGeometryRule(
            geometry, Kind::equalHorizontalGaps, primaryMacros);
    }

    rule(Kind::sameTop,
         { "filter-options-action", "routing-options-action", "latency-options-action" });
    rule(Kind::sameWidth,
         { "filter-options-action", "routing-options-action", "latency-options-action" });
    rule(Kind::sameHeight,
         { "filter-options-action", "routing-options-action", "latency-options-action" });
    rule(Kind::equalHorizontalGaps,
         { "filter-options-action", "routing-options-action", "latency-options-action" });
    rule(Kind::sameTop, { "filter-options-action", "routing-options-action" });
    rule(Kind::sameWidth, { "filter-options-action", "routing-options-action" });
    rule(Kind::sameHeight, { "filter-options-action", "routing-options-action" });

    rule(Kind::containedIn, { "trigger-control", "visual-signature" });
    rule(Kind::sameTop, { "trigger-control", "visual-signature" });
    rule(Kind::containedIn, { "auto-control", "visual-signature" });
    rule(Kind::sameTop, { "auto-control", "trigger-control" });
    rule(Kind::sameWidth, { "auto-control", "trigger-control" });
    rule(Kind::sameHeight, { "auto-control", "trigger-control" });

    rule(Kind::sameLeft, { "series-control", "shape-control", "mod-control" });
    rule(Kind::sameWidth, { "series-control", "shape-control", "mod-control" });
    rule(Kind::sameHeight, { "series-control", "shape-control", "mod-control" });
    rule(Kind::sameLeft, { "mod-control", "harm-control", "engine-bias-control",
                           "engine-focus-control" });
    rule(Kind::sameWidth, { "mod-control", "harm-control", "engine-bias-control",
                            "engine-focus-control" });
    rule(Kind::sameHeight, { "mod-control", "harm-control", "engine-bias-control",
                             "engine-focus-control" });
    rule(Kind::containedIn, { "mod-control-inline-toggle", "mod-control" });

    rule(Kind::centredIn, { "detail-panel-frame", "root" });
    rule(Kind::exactHorizontalInset, { "detail-viewport", "detail-panel-frame" }, 20);
    rule(Kind::sameRight, { "detail-close", "detail-viewport", "detail-done" });
    rule(Kind::noOverlap, { "detail-close", "detail-viewport", "detail-done" });

    rule(Kind::containedIn, { "macro-panel", "root" });
    rule(Kind::sameWidth, { "panel-macro-0", "panel-macro-1", "panel-macro-2",
                            "panel-macro-3", "panel-macro-4", "panel-macro-5",
                            "panel-macro-6", "panel-macro-7" });
    rule(Kind::sameHeight, { "panel-macro-0", "panel-macro-1", "panel-macro-2",
                             "panel-macro-3", "panel-macro-4", "panel-macro-5",
                             "panel-macro-6", "panel-macro-7" });
    rule(Kind::noOverlap, { "panel-macro-0", "panel-macro-1", "panel-macro-2",
                            "panel-macro-3", "panel-macro-4", "panel-macro-5",
                            "panel-macro-6", "panel-macro-7" });

    rule(Kind::sameTop, { "macro-card-1", "macro-card-2", "macro-card-3", "macro-card-4",
                          "macro-card-5", "macro-card-6", "macro-card-7", "macro-card-8" });
    rule(Kind::sameWidth, { "macro-card-1", "macro-card-2", "macro-card-3", "macro-card-4",
                            "macro-card-5", "macro-card-6", "macro-card-7", "macro-card-8" });
    rule(Kind::sameHeight, { "macro-card-1", "macro-card-2", "macro-card-3", "macro-card-4",
                             "macro-card-5", "macro-card-6", "macro-card-7", "macro-card-8" });
    rule(Kind::equalHorizontalGaps,
         { "macro-card-1", "macro-card-2", "macro-card-3", "macro-card-4",
           "macro-card-5", "macro-card-6", "macro-card-7", "macro-card-8" });
    rule(Kind::exactHorizontalInset, { "matrix-route-list", "root" }, 20);
    rule(Kind::sameLeft, { "matrix-title", "matrix-route-list", "matrix-status-left" });
    rule(Kind::sameRight, { "matrix-return", "matrix-route-list", "matrix-status-right" });
    rule(Kind::sameTop, { "matrix-sources", "matrix-add-route", "matrix-return" });
    rule(Kind::sameWidth, { "matrix-sources", "matrix-add-route", "matrix-return" });
    rule(Kind::sameHeight, { "matrix-sources", "matrix-add-route", "matrix-return" });
    rule(Kind::equalHorizontalGaps, { "matrix-sources", "matrix-add-route", "matrix-return" });
    rule(Kind::sameLeft, { "preset-button", "matrix-add-route" });
    rule(Kind::sameLeft, { "macros-sidechain-toggle", "matrix-title" });
}

void writeGeometry(juce::Component& component, const juce::File& imageOutput,
                   const juce::String& profile)
{
    requireVisibleTextFits(component, profile.toStdString());
    const auto output = imageOutput.getSiblingFile(
        imageOutput.getFileNameWithoutExtension() + ".geometry.json");
    auto geometry = TR::SimpleUIV2::captureSurfaceGeometry(component, profile);
    addSimpleFamilyGeometryRules(geometry);
    require(TR::SimpleUIV2::writeSurfaceGeometrySnapshot(geometry, output),
            "Could not write geometry snapshot: " + output.getFullPathName().toStdString());
}

void verifyCoreSurface(juce::AudioProcessorEditor& editor)
{
    auto* main = findButton(editor, "MAIN");
    auto* io = findButton(editor, "I/O");
    require(main != nullptr && io != nullptr, "MAIN/I-O navigation is incomplete");
    require(findButton(editor, "CORE") == nullptr && findButton(editor, "SHAPE") == nullptr
                && findButton(editor, "CTRL") == nullptr,
            "Legacy task navigation remains visible");
    require(main->getToggleState() && !io->getToggleState(), "MAIN must be selected initially");
    require(std::abs(main->getWidth() - io->getWidth()) <= 1, "MAIN/I-O tab widths diverge");
    require(findById(editor, "visual-signature") != nullptr, "Visual signature is missing");
    require(findById(editor, criticalMainControl) != nullptr,
            std::string("Critical MAIN control missing: ") + criticalMainControl);
    const auto plainPlot = TR::SimpleUIV2::SimpleVisualSignature::plotBounds(
        { 0, 0, 408, 72 }, false);
    require(plainPlot.getCentreY() == 36.0f,
            "Signature without header actions is not mathematically centred");
    const auto actionPlot = TR::SimpleUIV2::SimpleVisualSignature::plotBounds(
        { 0, 0, 408, 72 }, true);
    require(actionPlot.getY() == 21.0f && actionPlot.getBottom() == 71.0f
                && actionPlot.getCentreY() == 46.0f,
            "Signature activation lane geometry changed unexpectedly");
#if defined(TR_TEST_GRA)
    auto* autoCapture = findById(editor, "auto-control");
    auto* trigger = findById(editor, "trigger-control");
    require(autoCapture != nullptr && trigger != nullptr
                && autoCapture->isShowing() && trigger->isShowing(),
            "GRA AUTO/TRIGGER signature actions are not both reachable");
    require(autoCapture->getY() == trigger->getY()
                && autoCapture->getWidth() == trigger->getWidth()
                && autoCapture->getHeight() == trigger->getHeight(),
            "GRA AUTO/TRIGGER signature actions do not share one cell contract");
#elif defined(TR_TEST_DISP)
    require(findById(editor, "series-control") != nullptr
                && findById(editor, "shape-control") != nullptr,
            "DISP topology controls are missing from MAIN");
    require(findById(editor, "reverse-control") == nullptr,
            "Retired DISP Reverse control is visible");
#elif defined(TR_TEST_FREQ)
    auto* modulation = findById(editor, "mod-control");
    auto* harmonicToggle = findById(editor, "mod-control-inline-toggle");
    require(modulation != nullptr && harmonicToggle != nullptr
                && modulation->isShowing() && harmonicToggle->isShowing()
                && modulation->isParentOf(harmonicToggle),
            "FREQ HARM is not integrated inside the MOD row");
    require(findById(editor, "harm-control") != nullptr
                && findById(editor, "engine-bias-control") != nullptr
                && findById(editor, "engine-focus-control") != nullptr,
            "FREQ HARM/BIAS/RECTIFY direct controls are incomplete");
#endif
}

void verifyPrompt(juce::AudioProcessorEditor& editor, const juce::String& action,
                  const std::initializer_list<const char*>& controlIds,
                  const juce::File& output)
{
    auto* button = findButton(editor, action);
    require(button != nullptr, action.toStdString() + " action missing");
    button->onClick();
    dispatchPendingMessages();
    auto* panel = findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(editor);
    require(panel != nullptr, action.toStdString() + " prompt did not open");
    for (const auto* id : controlIds)
        require(findById(*panel, id) != nullptr,
                action.toStdString() + " prompt missing " + id);
    requireVisibleTextFits(editor, action.toStdString() + " prompt");
    writeSnapshot(editor, output, 1.0f);
    auto geometry = TR::SimpleUIV2::captureSurfaceGeometry(editor, "detail");
    TR::SimpleUIV2::addSurfaceGeometryRegion(
        geometry, "detail-panel-frame", panel->contentPanelBounds());
    addSimpleFamilyGeometryRules(geometry);
    require(TR::SimpleUIV2::writeSurfaceGeometrySnapshot(
                geometry, output.getSiblingFile(output.getFileNameWithoutExtension()
                                                 + ".geometry.json")),
            action.toStdString() + " geometry snapshot failed");
    auto* done = findButton(*panel, "DONE");
    require(done != nullptr, action.toStdString() + " prompt has no DONE action");
    done->onClick();
    dispatchPendingMessages();
    require(findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(editor) == nullptr,
            action.toStdString() + " prompt did not close");
}

void collectRoutedControlIds(juce::Component& component, std::vector<juce::String>& result)
{
    if (auto* control = dynamic_cast<TR::SimpleUIV2::SimpleDescriptorControl*>(&component);
        control != nullptr && control->isShowing())
    {
        const auto routeId = control->getComponentID() + "-route";
        if (findById(*control, routeId) != nullptr
            && std::find(result.begin(), result.end(), control->getComponentID()) == result.end())
            result.push_back(control->getComponentID());
    }
    for (auto* child : component.getChildren())
        collectRoutedControlIds(*child, result);
}

void verifyRoutedOverlays(juce::AudioProcessorEditor& editor,
                          const juce::String& pageName,
                          const juce::File& outputDirectory,
                          const juce::String& prefix)
{
    std::vector<juce::String> controlIds;
    collectRoutedControlIds(editor, controlIds);
    for (const auto& controlId : controlIds)
    {
        auto* control = findById(editor, controlId);
        auto* route = control == nullptr ? nullptr
                                         : dynamic_cast<juce::Button*>(
                                               findById(*control, controlId + "-route"));
        if (route == nullptr || !route->isEnabled()) continue;
        route->onClick();
        dispatchPendingMessages();
        auto* panel = findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(editor);
        require(panel != nullptr,
                pageName.toStdString() + " route did not open a shared detail panel: "
                    + controlId.toStdString());
        auto stem = prefix + "-" + pageName.toLowerCase() + "-" + controlId;
        stem = stem.replaceCharacters(" /", "--");
        const auto image = outputDirectory.getChildFile(stem + "-prompt-100.png");
        writeSnapshot(editor, image, 1.0f);
        writeSnapshot(editor, outputDirectory.getChildFile(stem + "-prompt-125.png"), 1.25f);
        writeSnapshot(editor, outputDirectory.getChildFile(stem + "-prompt-150.png"), 1.5f);
        auto geometry = TR::SimpleUIV2::captureSurfaceGeometry(editor, "detail");
        TR::SimpleUIV2::addSurfaceGeometryRegion(
            geometry, "detail-panel-frame", panel->contentPanelBounds());
        addSimpleFamilyGeometryRules(geometry);
        require(TR::SimpleUIV2::writeSurfaceGeometrySnapshot(
                    geometry, outputDirectory.getChildFile(stem + "-prompt.geometry.json")),
                "Could not write routed prompt geometry");
        auto* done = findButton(*panel, "DONE");
        require(done != nullptr, controlId.toStdString() + " prompt has no DONE action");
        done->onClick();
        dispatchPendingMessages();
        require(findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(editor) == nullptr,
                controlId.toStdString() + " prompt did not close");
    }
}

#if defined(TR_TEST_FREQ) || defined(TR_TEST_STRE)
void verifyAlignmentJourney(TestProcessor& processor, juce::AudioProcessorEditor& editor,
                            const juce::File& output)
{
    auto* align = processor.apvts.getParameter("align");
    auto* pdc = processor.apvts.getParameter("pdc");
    require(align != nullptr && pdc != nullptr, "Alignment parameters are missing");
    require(processor.apvts.getRawParameterValue("align")->load() > 0.5f
                && processor.apvts.getRawParameterValue("pdc")->load() > 0.5f,
            "Fresh instance is not compensated");

    setPlainValue(processor.apvts, "align", 1.0f);
    setPlainValue(processor.apvts, "pdc", 0.0f);
    auto* route = findById(editor, "latency-options-action");
    auto* routeButton = route == nullptr ? nullptr : findDirectChild<juce::Button>(*route);
    require(routeButton != nullptr, "ALIGNMENT action is not clickable");
    routeButton->onClick();
    dispatchPendingMessages();
    require(processor.apvts.getRawParameterValue("align")->load() > 0.5f
                && processor.apvts.getRawParameterValue("pdc")->load() < 0.5f,
            "Opening ALIGNMENT rewrote a mixed stored state");

    auto* panel = findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(editor);
    auto* mode = panel == nullptr ? nullptr : findById(*panel, "compensated-alignment-control");
    auto* live = panel == nullptr ? nullptr : dynamic_cast<juce::Button*>(
        findById(*panel, "compensated-alignment-control-segment-0"));
    auto* compensated = panel == nullptr ? nullptr : dynamic_cast<juce::Button*>(
        findById(*panel, "compensated-alignment-control-segment-1"));
    require(mode != nullptr && live != nullptr && compensated != nullptr,
            "ALIGNMENT mode controls are incomplete");
    require(!live->getToggleState() && !compensated->getToggleState()
                && mode->getDescription().containsIgnoreCase("DRY/WET ALIGN ON")
                && mode->getDescription().containsIgnoreCase("HOST COMP OFF"),
            "Align-on/PDC-off state is not announced as exact CUSTOM state");
    writeSnapshot(editor, output.getSiblingFile(output.getFileNameWithoutExtension()
                                                    + "-custom-align-on.png"), 1.0f);

    setPlainValue(processor.apvts, "align", 0.0f);
    setPlainValue(processor.apvts, "pdc", 1.0f);
    dispatchPendingMessages();
    require(!live->getToggleState() && !compensated->getToggleState()
                && mode->getDescription().containsIgnoreCase("DRY/WET ALIGN OFF")
                && mode->getDescription().containsIgnoreCase("HOST COMP ON"),
            "Align-off/PDC-on state is not announced as exact CUSTOM state");
    live->onClick();
    dispatchPendingMessages();
    require(processor.apvts.getRawParameterValue("align")->load() < 0.5f
                && processor.apvts.getRawParameterValue("pdc")->load() < 0.5f
                && live->getToggleState(),
            "LIVE did not write and display the uncompensated pair");
    compensated->onClick();
    dispatchPendingMessages();
    require(processor.apvts.getRawParameterValue("align")->load() > 0.5f
                && processor.apvts.getRawParameterValue("pdc")->load() > 0.5f
                && compensated->getToggleState(),
            "COMPENSATED did not write and display the compensated pair");
    require(findById(*panel, "align-control") != nullptr
                && findById(*panel, "pdc-control") != nullptr
                && findById(*panel, "max-window-control") != nullptr,
            "Advanced alignment controls are incomplete");
    writeSnapshot(editor, output, 1.0f);
    auto* done = findButton(*panel, "DONE");
    require(done != nullptr, "ALIGNMENT prompt has no DONE action");
    done->onClick();
    dispatchPendingMessages();
}

void verifyAlignmentRecall(const juce::File& output)
{
    auto source = std::make_unique<TestProcessor>();
    setPlainValue(source->apvts, "align", 1.0f);
    setPlainValue(source->apvts, "pdc", 0.0f);
    juce::MemoryBlock storedState;
    source->getStateInformation(storedState);

    auto restored = std::make_unique<TestProcessor>();
    restored->setStateInformation(storedState.getData(), static_cast<int>(storedState.getSize()));
    require(restored->apvts.getRawParameterValue("align")->load() > 0.5f
                && restored->apvts.getRawParameterValue("pdc")->load() < 0.5f,
            "State recall did not preserve the mixed alignment pair");
    restored->prepareToPlay(48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(restored->createEditor());
    require(editor != nullptr, "Restored alignment editor creation failed");
    editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
    editor->setVisible(true);
    dispatchPendingMessages();
    auto* io = findButton(*editor, "I/O");
    require(io != nullptr, "Restored alignment I/O route is missing");
    io->onClick();
    dispatchPendingMessages();
    auto* route = findById(*editor, "latency-options-action");
    auto* routeButton = route == nullptr ? nullptr : findDirectChild<juce::Button>(*route);
    require(routeButton != nullptr, "Restored ALIGNMENT route is not clickable");
    routeButton->onClick();
    dispatchPendingMessages();
    auto* panel = findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(*editor);
    auto* mode = panel == nullptr ? nullptr : findById(*panel, "compensated-alignment-control");
    require(mode != nullptr && mode->getDescription().containsIgnoreCase("CUSTOM")
                && restored->apvts.getRawParameterValue("align")->load() > 0.5f
                && restored->apvts.getRawParameterValue("pdc")->load() < 0.5f,
            "Opening restored ALIGNMENT mutated or concealed CUSTOM");
    writeSnapshot(*editor, output, 1.0f);
    editor->setVisible(false);
    editor->removeFromDesktop();
    restored->releaseResources();
}
#endif

void verifyStyle(TR::SimpleUIV2::VisualStyle style, const char* styleName,
                 const juce::File& outputDirectory, bool exerciseJourneys)
{
    setGlobalStyle(style);
    auto processor = std::make_unique<TestProcessor>();
    processor->prepareToPlay(48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
    require(editor != nullptr, "Editor creation failed");
    require(editor->getWidth() == 448 && editor->getHeight() == 560,
            "Simple editor is not 448 x 560");
    editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
    editor->setVisible(true);
    dispatchPendingMessages();
    verifyCoreSurface(*editor);

    const auto prefix = juce::String(productName).toLowerCase() + "-" + styleName;
    writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-main-100.png"), 1.0f);
    writeGeometry(*editor, outputDirectory.getChildFile(prefix + "-main-100.png"),
                  "simple-main");
    if (exerciseJourneys)
        verifyRoutedOverlays(*editor, "MAIN", outputDirectory, prefix);
    if (exerciseJourneys)
    {
        auto* macrosButton = dynamic_cast<juce::Button*>(
            findById(*editor, "macros-panel-button"));
        auto* matrixButton = dynamic_cast<juce::Button*>(
            findById(*editor, "matrix-workspace-button"));
        require(macrosButton != nullptr && matrixButton != nullptr,
                "Shared MACROS/MATRIX header actions are missing");
        macrosButton->onClick();
        dispatchPendingMessages();
        auto* macroPanel = findById(*editor, "macro-panel");
        auto* matrix = findById(*editor, "modulation-workspace");
        require(macroPanel != nullptr && macroPanel->isShowing(),
                "First MACROS click did not open the compact Macro panel");
        require(matrix == nullptr || !matrix->isShowing(),
                "First MACROS click skipped the compact panel and opened Matrix");
        require(editor->getWidth() == 648 && editor->getHeight() == 560,
                "Simple compact Macro panel did not preserve the 448x560 product surface");
        require(macroPanel->getBounds() == juce::Rectangle<int>(448, 0, 200, 560),
                "Simple compact Macro panel is not a full-height dock");
        auto* panelMacroName = dynamic_cast<juce::Label*>(
            findById(*macroPanel, "panel-macro-0-label"));
        require(panelMacroName != nullptr
                    && TR::Modulation::Tests::auditStableInlineEditorVisualContract(
                        *panelMacroName),
                "Simple compact Macro name moves or paints a focus box while editing");
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-macros-100.png"), 1.0f);
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-macros-125.png"), 1.25f);
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-macros-150.png"), 1.5f);
        panelMacroName->showEditor();
        dispatchPendingMessages();
        writeSnapshot(*editor,
                      outputDirectory.getChildFile(prefix + "-macros-name-edit-100.png"),
                      1.0f);
        writeSnapshot(*editor,
                      outputDirectory.getChildFile(prefix + "-macros-name-edit-150.png"),
                      1.5f);
        panelMacroName->hideEditor(false);
        dispatchPendingMessages();
        writeGeometry(*editor, outputDirectory.getChildFile(prefix + "-macros-100.png"),
                      "macro-panel-simple");
        for (int macroIndex = 0; macroIndex < 8; ++macroIndex)
        {
            const auto valueId = "panel-macro-" + juce::String(macroIndex) + "-value";
            const auto* valueLabel = dynamic_cast<juce::Label*>(findById(*editor, valueId));
            const auto actual = valueLabel == nullptr ? juce::String("<missing>")
                                                       : valueLabel->getText();
            require(actual == "0.0 %",
                    "Simple compact Macro values must use the shared percentage format; got '"
                        + actual.toStdString() + "'");
        }

        matrixButton->onClick();
        dispatchPendingMessages();
        matrix = findById(*editor, "modulation-workspace");
        require(matrix != nullptr && matrix->isShowing(), "MACROS workspace did not open");
        const auto matrixSizeJourney = TR::Modulation::Tests::auditMatrixSizeJourney(
            { 448, 560 }, { editor->getWidth(), editor->getHeight() }, { 448, 560 });
        require(matrixSizeJourney.preferredSizeCanonical
                    && matrixSizeJourney.openSizeCanonical,
                "Simple Matrix did not open at the shared canonical 1040x680 size");
        const auto matrixAudit = dynamic_cast<TR::Modulation::UI::ModulationWorkspace*>(matrix)
            ->auditLayout();
        require(matrixAudit.horizontalInsetsExact
                    && matrixAudit.leftInset == 20 && matrixAudit.rightInset == 20,
                "Simple Matrix does not preserve exact bilateral workspace margins");
        require(matrixAudit.mode == TR::Modulation::UI::WorkspaceLayoutMode::wide
                    && matrixAudit.inspectorBounds.isEmpty(),
                "Simple Matrix must use the single canonical wide composition");
        auto* presetButton = findById(*editor, "preset-button");
        auto* addRouteButton = findById(*editor, "matrix-add-route");
        require(presetButton != nullptr && addRouteButton != nullptr
                    && editor->getLocalArea(presetButton, presetButton->getLocalBounds()).getX()
                       == editor->getLocalArea(addRouteButton,
                                               addRouteButton->getLocalBounds()).getX(),
                "Simple Matrix DEFAULT and ADD ROUTE do not share an exact left guide");
        auto* matrixMacroName = dynamic_cast<juce::Label*>(
            findById(*matrix, "macro-name-1"));
        auto* firstMacroCard = findById(*matrix, "macro-card-1");
        require(firstMacroCard != nullptr
                    && TR::Modulation::Tests::auditSingleMacroTelemetryBaseline(
                        *firstMacroCard),
                "Matrix Macro card paints more than one lower baseline");
        require(matrixMacroName != nullptr
                    && TR::Modulation::Tests::auditStableInlineEditorVisualContract(
                        *matrixMacroName),
                "Matrix Macro name moves or paints a focus box while editing");
        for (const auto* id : { "task-tab-main", "task-tab-i-o", "visual-signature",
                                "task-viewport" })
        {
            const auto* baseComponent = findById(*editor, id);
            require(baseComponent == nullptr || !baseComponent->isShowing(),
                    std::string("Matrix leaked base product component: ") + id);
        }
        const auto matrixProfile = editor->getWidth() >= 900 ? "matrix-wide"
                                 : editor->getWidth() >= 720 ? "matrix-medium"
                                                            : "matrix-compact";
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-matrix-100.png"), 1.0f);
        matrixMacroName->showEditor();
        dispatchPendingMessages();
        writeSnapshot(*editor,
                      outputDirectory.getChildFile(prefix + "-matrix-name-edit-100.png"),
                      1.0f);
        writeSnapshot(*editor,
                      outputDirectory.getChildFile(prefix + "-matrix-name-edit-150.png"),
                      1.5f);
        matrixMacroName->hideEditor(false);
        dispatchPendingMessages();
        writeGeometry(*editor, outputDirectory.getChildFile(prefix + "-matrix-100.png"),
                      matrixProfile);

        auto* sourcesButton = dynamic_cast<juce::Button*>(
            findById(*matrix, "matrix-sources"));
        auto* matrixReturn = dynamic_cast<juce::Button*>(
            findById(*matrix, "matrix-return"));
        require(sourcesButton != nullptr && matrixReturn != nullptr,
                "Matrix does not expose the shared SOURCES and RETURN actions");
        if (sourcesButton != nullptr && matrixReturn != nullptr)
        {
            sourcesButton->onClick();
            dispatchPendingMessages();
            auto* sourceEditor = findById(*matrix, "matrix-source-editor");
            require(sourceEditor != nullptr && sourceEditor->isShowing()
                        && editor->getWidth() == 1040 && editor->getHeight() == 680,
                    "SOURCES must preserve the canonical 1040x680 workspace surface");
            writeSnapshot(*editor,
                          outputDirectory.getChildFile(prefix + "-sources-100.png"), 1.0f);
            matrixReturn->onClick();
            dispatchPendingMessages();
            require(!sourceEditor->isShowing() && matrix->isShowing(),
                    "SOURCES RETURN must restore Matrix without changing surface size");
        }
        matrixButton->onClick();
        dispatchPendingMessages();
        require(!matrix->isShowing(), "MACROS workspace did not close");
        const auto restoredMatrixJourney = TR::Modulation::Tests::auditMatrixSizeJourney(
            { 648, 560 }, { 1040, 680 }, { editor->getWidth(), editor->getHeight() });
        require(restoredMatrixJourney.returnRestoresExactSize,
                "Simple Matrix Return did not restore MAIN + MACROS");
        require(findById(*editor, "task-tab-main")->isShowing()
                    && findById(*editor, "visual-signature")->isShowing()
                    && macroPanel->isShowing(),
                "Closing Matrix did not restore the previous Macro surface");

        macrosButton->onClick();
        dispatchPendingMessages();
        require(editor->getWidth() == 448 && !macroPanel->isShowing(),
                "MACROS action did not close the compact panel");
        require(findById(*editor, "macro-panel-open-matrix") == nullptr,
                "Compact Macro panel still duplicates the global Matrix action");
        matrixButton->onClick();
        dispatchPendingMessages();
        require(matrix->isShowing(), "MATRIX action did not open Matrix from MAIN");
        matrixButton->onClick();
        dispatchPendingMessages();
        require(editor->getWidth() == 448 && !macroPanel->isShowing(),
                "MATRIX action did not restore MAIN");

        matrixButton->onClick();
        dispatchPendingMessages();
        macrosButton->onClick();
        dispatchPendingMessages();
        require(!matrix->isShowing() && macroPanel->isShowing()
                    && editor->getWidth() == 648,
                "MACROS action did not switch MATRIX to MAIN + MACROS");
        macrosButton->onClick();
        dispatchPendingMessages();
    }
#if defined(TR_TEST_DISP)
    require(findById(*editor, "reverse-control") == nullptr,
            "Retired DISP Reverse control is still exposed in MAIN");
    const auto* legacyReverse = processor->apvts.getRawParameterValue(
        DisperserAudioProcessor::kParamReverse);
    require(legacyReverse != nullptr && legacyReverse->load() < 0.5f,
            "Retired DISP Reverse compatibility parameter is not safely inactive");
#endif
    if (exerciseJourneys)
    {
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-main-125.png"), 1.25f);
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-main-150.png"), 1.5f);
    }

    auto* io = findButton(*editor, "I/O");
    require(io != nullptr, "I/O action missing");
    io->onClick();
    dispatchPendingMessages();
    require(io->getToggleState(), "I/O selection failed");
    require(findById(*editor, "filter-options-action") != nullptr
                && findById(*editor, "routing-options-action") != nullptr,
            "I/O fixed actions are missing");
    for (const auto* id : { "input-control", "output-control", "pan-control", "mix-mode-control",
                            "lim-mode-control", "lim-quality-control", "lim-threshold-control" })
        require(findById(*editor, id) != nullptr, std::string("Common I/O control missing: ") + id);
    writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-io-100.png"), 1.0f);
    writeGeometry(*editor, outputDirectory.getChildFile(prefix + "-io-100.png"),
                  "simple-io");
    if (exerciseJourneys)
        verifyRoutedOverlays(*editor, "I-O", outputDirectory, prefix);
    if (exerciseJourneys)
    {
#if defined(TR_TEST_FREQ) || defined(TR_TEST_STRE)
        verifyAlignmentJourney(*processor, *editor,
            outputDirectory.getChildFile(prefix + "-alignment-compensated.png"));
#endif
        auto* limitMode = findById(*editor, "lim-mode-control");
        auto* limitQuality = findById(*editor, "lim-quality-control");
        auto* limitThreshold = findById(*editor, "lim-threshold-control");
        require(limitMode != nullptr && limitQuality != nullptr && limitThreshold != nullptr,
                "Limiter state controls are incomplete");
        setPlainValue(processor->apvts, "lim_quality", 2.0f);
        setPlainValue(processor->apvts, "lim_mode", 0.0f);
        dispatchPendingMessages();
        require(!limitQuality->isEnabled() && !limitThreshold->isEnabled(),
                "NONE must disable limiter quality and threshold");
        setPlainValue(processor->apvts, "lim_mode", 1.0f);
        dispatchPendingMessages();
        require(!limitQuality->isEnabled() && limitThreshold->isEnabled(),
                "WET must force Fast editing while keeping threshold available (quality="
                    + std::to_string(limitQuality->isEnabled()) + ", threshold="
                    + std::to_string(limitThreshold->isEnabled()) + ", mode="
                    + std::to_string(processor->apvts.getRawParameterValue("lim_mode")->load()) + ")");
        require(std::abs(processor->apvts.getRawParameterValue("lim_quality")->load() - 2.0f) < 0.01f,
                "WET mode overwrote the stored limiter quality");
        auto* limiterViewport = dynamic_cast<juce::Viewport*>(findById(*editor, "task-viewport"));
        require(limiterViewport != nullptr && limiterViewport->getViewedComponent() != nullptr,
                "I/O limiter viewport is missing");
        limiterViewport->setViewPosition(
            0, limiterViewport->getViewedComponent()->getHeight() - limiterViewport->getHeight());
        dispatchPendingMessages();
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-io-limiter-wet.png"), 1.0f);
        setPlainValue(processor->apvts, "lim_mode", 2.0f);
        dispatchPendingMessages();
        require(limitQuality->isEnabled() && limitThreshold->isEnabled(),
                "GLOBAL must enable limiter quality and threshold");
        require(std::abs(processor->apvts.getRawParameterValue("lim_quality")->load() - 2.0f) < 0.01f,
                "GLOBAL did not restore the stored limiter quality");
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-io-limiter-global.png"), 1.0f);
        limiterViewport->setViewPosition(0, 0);
        dispatchPendingMessages();
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-io-125.png"), 1.25f);
        writeSnapshot(*editor, outputDirectory.getChildFile(prefix + "-io-150.png"), 1.5f);
        verifyPrompt(*editor, "FILTER OPTIONS",
                     { "prompt-filter-hp", "prompt-filter-hp-inline-toggle",
                       "prompt-filter-hp-inline-choice-0",
                       "prompt-filter-lp", "prompt-filter-lp-inline-toggle",
                       "prompt-filter-lp-inline-choice-0",
                       "prompt-filter-tilt", "prompt-filter-position" },
                     outputDirectory.getChildFile(prefix + "-filter-prompt.png"));
        verifyPrompt(*editor, "ROUTING",
                     { "routing-input-control", "routing-output-control", "routing-sum-control",
                       "routing-polarity-control", "routing-stereo-control" },
                     outputDirectory.getChildFile(prefix + "-routing-prompt.png"));
    }
#if defined(TR_TEST_FREQ) || defined(TR_TEST_STRE)
    if (exerciseJourneys)
        verifyAlignmentRecall(outputDirectory.getChildFile(prefix + "-alignment-restored-custom.png"));
#endif

    if (exerciseJourneys)
    {
        auto recreateEditor = [&]
        {
            editor->setVisible(false);
            editor->removeFromDesktop();
            editor.reset(processor->createEditor());
            require(editor != nullptr, "Editor recreation failed during surface persistence journey");
            editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
            editor->setVisible(true);
            dispatchPendingMessages();
        };

        auto* mainTab = dynamic_cast<juce::Button*>(findById(*editor, "task-tab-main"));
        require(mainTab != nullptr, "MAIN tab is missing before surface persistence journey");
        mainTab->onClick();
        dispatchPendingMessages();

        auto* macrosButton = dynamic_cast<juce::Button*>(findById(*editor, "macros-panel-button"));
        require(macrosButton != nullptr, "MACROS action is missing before persistence journey");
        macrosButton->onClick();
        dispatchPendingMessages();
        require(editor->getWidth() == 648 && editor->getHeight() == 560,
                "MAIN + MACROS did not reach its canonical size before persistence");

        recreateEditor();
        auto* macroPanel = findById(*editor, "macro-panel");
        require(editor->getWidth() == 648 && editor->getHeight() == 560
                    && macroPanel != nullptr && macroPanel->isShowing(),
                "MAIN + MACROS surface was not restored after editor recreation");
        writeSnapshot(*editor,
                      outputDirectory.getChildFile(prefix + "-surface-restored-macros.png"),
                      1.0f);

        auto* matrixButton = dynamic_cast<juce::Button*>(findById(*editor, "matrix-workspace-button"));
        require(matrixButton != nullptr, "MATRIX action is missing before persistence journey");
        matrixButton->onClick();
        dispatchPendingMessages();
        require(editor->getWidth() == 1040 && editor->getHeight() == 680,
                "MATRIX did not reach its canonical size before persistence");

        recreateEditor();
        auto* matrix = findById(*editor, "modulation-workspace");
        require(editor->getWidth() == 1040 && editor->getHeight() == 680
                    && matrix != nullptr && matrix->isShowing(),
                "MATRIX surface was not restored after editor recreation");
        writeSnapshot(*editor,
                      outputDirectory.getChildFile(prefix + "-surface-restored-matrix.png"),
                      1.0f);

        matrixButton = dynamic_cast<juce::Button*>(findById(*editor, "matrix-workspace-button"));
        require(matrixButton != nullptr, "MATRIX action is missing after editor recreation");
        matrixButton->onClick();
        dispatchPendingMessages();
        require(editor->getWidth() == 448 && editor->getHeight() == 560,
                "Closing restored MATRIX did not return to canonical MAIN");

        recreateEditor();
        macroPanel = findById(*editor, "macro-panel");
        matrix = findById(*editor, "modulation-workspace");
        require(editor->getWidth() == 448 && editor->getHeight() == 560
                    && (macroPanel == nullptr || !macroPanel->isShowing())
                    && (matrix == nullptr || !matrix->isShowing()),
                "MAIN surface was not restored after editor recreation");
    }
    editor->setVisible(false);
    editor->removeFromDesktop();
    processor->releaseResources();
}
}

int main(int argc, char** argv)
{
    try
    {
        juce::ScopedJuceInitialiser_GUI initialiseGui;
        const auto outputDirectory = argc > 1 ? juce::File(argv[1])
                                               : juce::File::getCurrentWorkingDirectory();
        require(outputDirectory.createDirectory(), "Could not create output directory");
        verifyStyle(TR::SimpleUIV2::VisualStyle::light, "light", outputDirectory, true);
        verifyStyle(TR::SimpleUIV2::VisualStyle::dark, "dark", outputDirectory, false);
        setGlobalStyle(TR::SimpleUIV2::VisualStyle::light);
        std::cout << productName
                  << " family render probe passed: MAIN/I-O, prompts, palettes and 100/125/150 DPI.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << productName << " family render probe failed: " << error.what() << '\n';
        return 1;
    }
}
