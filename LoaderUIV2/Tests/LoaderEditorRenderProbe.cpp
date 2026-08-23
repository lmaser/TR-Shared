#if defined(TR_TEST_SAT)
#include "../../../SAT-TR/Source/PluginProcessor.h"
#include "../../../SAT-TR/Source/UIV2/SatBackendBindings.h"
#include "../../../SAT-TR/Source/UIV2/SatV2EditorFactory.h"
using TestProcessor = SATTRAudioProcessor;
static constexpr const char* productName = "SAT-TR";
static constexpr const char* mainCoreControl = "model-A";
static constexpr const char* mainShapeControl = "bias-A";
static constexpr const char* mainControlControl = "detail-A";
static constexpr const char* globalProductControl = "safe-clip";
static constexpr const char* deadControl = "resonance-A";
static constexpr const char* algorithmParameter = "sat_type_a";
static constexpr bool emptyFixtureProducesOutput = true;
#elif defined(TR_TEST_CAB)
#include "../../../CAB-TR/Source/PluginProcessor.h"
using TestProcessor = CABTRAudioProcessor;
static constexpr const char* productName = "CAB-TR";
static constexpr const char* mainCoreControl = "type-A";
static constexpr const char* mainShapeControl = "offset-A";
static constexpr const char* mainControlControl = "envelope-A";
static constexpr const char* globalProductControl = "export-ir";
static constexpr const char* deadControl = "";
static constexpr const char* algorithmParameter = "";
static constexpr bool emptyFixtureProducesOutput = true;
#else
#error Define TR_TEST_SAT or TR_TEST_CAB
#endif

#include "../../SimpleUIV2/Components/SimpleDetailPanel.h"
#include "../../SimpleUIV2/Components/SimpleDescriptorControl.h"
#include "../../SimpleUIV2/Runtime/SimpleGlobalSettings.h"
#include "../../SimpleUIV2/Runtime/SurfaceGeometrySnapshot.h"
#include "../../SimpleUIV2/Style/SimpleV2LookAndFeel.h"
#include "../../SimpleUIV2/Testing/VisibleTextAudit.h"
#include "../../Modulation/UI/TRModulationWorkspace.h"
#include "../../Modulation/Tests/TRModulationJourneyAssertions.h"
#include "../../Curves/UI/TRCurveEditorLayout.h"

#include <cmath>
#include <array>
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

juce::Button* findButton(juce::Component& parent, const juce::String& text)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* button = dynamic_cast<juce::Button*>(child))
            if (button->getButtonText() == text) return button;
        if (auto* nested = findButton(*child, text)) return nested;
    }
    return nullptr;
}

juce::Component* findById(juce::Component& parent, const juce::String& id)
{
    if (parent.getComponentID() == id) return &parent;
    for (auto* child : parent.getChildren())
        if (auto* result = findById(*child, id)) return result;
    return nullptr;
}

juce::Label* findEditableLabel(juce::Component& parent)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* label = dynamic_cast<juce::Label*>(child); label != nullptr && label->isEditable())
            return label;
        if (auto* nested = findEditableLabel(*child)) return nested;
    }
    return nullptr;
}

juce::Slider* findSlider(juce::Component& parent)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* slider = dynamic_cast<juce::Slider*>(child)) return slider;
        if (auto* nested = findSlider(*child)) return nested;
    }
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

void writePng(juce::Component& component, const juce::File& output, float scale = 1.0f)
{
    output.getParentDirectory().createDirectory();
    output.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream(output.createOutputStream());
    const auto image = component.createComponentSnapshot(component.getLocalBounds(), true, scale);
    require(image.getWidth() == juce::roundToInt(static_cast<float>(component.getWidth()) * scale)
                && image.getHeight() == juce::roundToInt(static_cast<float>(component.getHeight()) * scale),
            "Loader snapshot scale produced unexpected pixel dimensions");
    if (stream == nullptr || !juce::PNGImageFormat().writeImageToStream(image, *stream))
        throw std::runtime_error("Could not write editor snapshot");
}

const TR::SimpleUIV2::SurfaceGeometryRegion* findVisibleGeometryRegion(
    const TR::SimpleUIV2::SurfaceGeometrySnapshot& snapshot, const juce::String& id)
{
    const auto found = std::find_if(snapshot.regions.begin(), snapshot.regions.end(),
        [&id](const auto& region) { return region.id == id && region.visible; });
    return found == snapshot.regions.end() ? nullptr : &*found;
}

void addLoaderFamilyGeometryRules(TR::SimpleUIV2::SurfaceGeometrySnapshot& geometry)
{
    using Kind = TR::SimpleUIV2::SurfaceGeometryRuleKind;
    const auto has = [&geometry](const auto& id)
    {
        return findVisibleGeometryRegion(geometry, juce::String(id)) != nullptr;
    };
    const auto rule = [&geometry, &has](Kind kind,
                                       std::initializer_list<juce::String> ids,
                                       int value = 0)
    {
        if (std::all_of(ids.begin(), ids.end(), [&has](const auto& id) { return has(id); }))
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
    rule(Kind::sameTop, { "task-tab-main", "task-tab-i-o" });
    rule(Kind::sameWidth, { "task-tab-main", "task-tab-i-o" });
    rule(Kind::sameHeight, { "task-tab-main", "task-tab-i-o" });

    rule(Kind::sameLeft, { "loader-global-scope-dock", "task-tab-main" });
    rule(Kind::sameRight, { "loader-global-scope-dock", "task-tab-i-o" });
    if (geometry.rootBounds.getWidth() == 480)
        rule(Kind::exactHorizontalInset, { "loader-global-scope-dock", "root" }, 20);
    rule(Kind::sameLeft, { "loader-visual-signature", "loader-task-viewport" });
    rule(Kind::sameRight, { "loader-visual-signature", "loader-task-viewport" });
    rule(Kind::containedIn, { "loader-header-enable", "loader-visual-signature" });
    rule(Kind::containedIn, { "loader-header-accessory", "loader-visual-signature" });
    rule(Kind::sameTop, { "loader-header-enable", "loader-visual-signature" });
    rule(Kind::sameTop, { "loader-header-accessory", "loader-header-enable" });
    rule(Kind::noOverlap, { "loader-header-accessory", "loader-header-enable" });

    const std::initializer_list<juce::String> loaderMacros {
#if defined(TR_TEST_CAB)
        "macro-mix-A", "macro-size-A", "macro-distance-A", "macro-angle-A"
#else
        "macro-drive-A", "macro-character-A", "macro-type-A", "macro-mix-A"
#endif
    };
    if (std::all_of(loaderMacros.begin(), loaderMacros.end(), [&has](const auto& id)
        { return has(id); }))
    {
        TR::SimpleUIV2::addSurfaceGeometryRule(geometry, Kind::sameTop, loaderMacros);
        TR::SimpleUIV2::addSurfaceGeometryRule(geometry, Kind::sameWidth, loaderMacros);
        TR::SimpleUIV2::addSurfaceGeometryRule(geometry, Kind::sameHeight, loaderMacros);
        TR::SimpleUIV2::addSurfaceGeometryRule(
            geometry, Kind::equalHorizontalGaps, loaderMacros);
    }

    rule(Kind::sameTop, { "filter-options-A", "routing-A" });
    rule(Kind::sameWidth, { "filter-options-A", "routing-A" });
    rule(Kind::sameHeight, { "filter-options-A", "routing-A" });
    rule(Kind::equalHorizontalGaps, { "filter-options-A", "routing-A" });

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

    rule(Kind::exactHorizontalInset, { "matrix-source-editor", "root" }, 20);
    rule(Kind::sameTop, { "source-profile", "source-detector-type" });
    rule(Kind::sameWidth, { "source-profile", "source-detector-type",
                            "source-gain", "source-smooth", "source-hp-enabled",
                            "source-lp-enabled", "source-hp-frequency",
                            "source-lp-frequency", "source-hp-slope",
                            "source-lp-slope" });
    rule(Kind::sameLeft, { "source-profile", "source-gain", "source-hp-enabled",
                           "source-hp-frequency", "source-hp-slope",
                           "source-bipolar-center" });
    rule(Kind::sameLeft, { "source-detector-type", "source-smooth",
                           "source-lp-enabled", "source-lp-frequency",
                           "source-lp-slope" });

    rule(Kind::containedIn, { "matrix-curve-editor", "root" });
    rule(Kind::sameTop, { "curve-mode-nodes", "curve-mode-draw",
                          "curve-grid", "curve-snap", "curve-undo", "curve-redo" });
    rule(Kind::sameHeight, { "curve-mode-nodes", "curve-mode-draw",
                             "curve-grid", "curve-snap", "curve-undo", "curve-redo" });
    rule(Kind::sameTop, { "curve-point-x", "curve-point-y" });
    rule(Kind::sameWidth, { "curve-point-x", "curve-point-y" });
    rule(Kind::sameRight, { "curve-point-y", "curve-value", "curve-reset-segment",
                            "curve-reset-point", "curve-delete-point",
                            "curve-reset-linear" });

    rule(Kind::sameTop, { "macros-sidechain-context-0", "macros-sidechain-context-1",
                          "macros-sidechain-context-2", "macros-sidechain-toggle",
                          "macros-sidechain-options" });
    rule(Kind::sameHeight, { "macros-sidechain-context-0", "macros-sidechain-context-1",
                             "macros-sidechain-context-2", "macros-sidechain-toggle",
                             "macros-sidechain-options" });
    rule(Kind::sameWidth, { "macros-sidechain-context-0", "macros-sidechain-context-1",
                            "macros-sidechain-context-2" });
    rule(Kind::equalHorizontalGaps, { "macros-sidechain-context-0",
                                      "macros-sidechain-context-1",
                                      "macros-sidechain-context-2" });
    rule(Kind::noOverlap, { "macros-sidechain-context-0", "macros-sidechain-context-1",
                            "macros-sidechain-context-2", "macros-sidechain-toggle",
                            "macros-sidechain-options" });

    rule(Kind::centredIn, { "detail-panel-frame", "root" });
    rule(Kind::exactHorizontalInset, { "detail-viewport", "detail-panel-frame" }, 20);
    rule(Kind::sameRight, { "detail-close", "detail-viewport", "detail-done" });
    rule(Kind::noOverlap, { "detail-close", "detail-viewport", "detail-done" });
}

void writeGeometry(juce::Component& component, const juce::File& output,
                   const juce::String& profile)
{
    requireVisibleTextFits(component, profile.toStdString());
    auto geometry = TR::SimpleUIV2::captureSurfaceGeometry(component, profile);
    addLoaderFamilyGeometryRules(geometry);
    require(TR::SimpleUIV2::writeSurfaceGeometrySnapshot(
                geometry, output),
            "Could not write loader geometry evidence");
}

void writeCurveEditorGeometry(juce::Component& component, const juce::File& output,
                              const juce::String& profile)
{
    requireVisibleTextFits(component, profile.toStdString());
    using Kind = TR::SimpleUIV2::SurfaceGeometryRuleKind;
    auto geometry = TR::SimpleUIV2::captureSurfaceGeometry(component, profile);
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::sameTop, { "waveshape-undo", "waveshape-redo" });
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::sameWidth, { "waveshape-undo", "waveshape-redo" });
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::sameHeight, { "waveshape-undo", "waveshape-redo" });
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::sameTop, { "waveshape-point-x", "waveshape-point-y" });
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::sameWidth, { "waveshape-point-x", "waveshape-point-y" });
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::sameHeight, { "waveshape-point-x", "waveshape-point-y" });
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::sameLeft,
        { "waveshape-selection", "waveshape-point-x", "waveshape-tension" });
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::sameRight,
        { "waveshape-selection", "waveshape-point-y", "waveshape-tension-value",
          "waveshape-reset-segment", "waveshape-reset-point",
          "waveshape-delete-point", "waveshape-reset" });
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::containedIn,
        { "waveshape-curve-canvas", "root" });
    TR::SimpleUIV2::addSurfaceGeometryRule(
        geometry, Kind::noOverlap,
        { "waveshape-curve-canvas", "waveshape-selection",
          "waveshape-point-x", "waveshape-point-y", "waveshape-tension" });
    require(TR::SimpleUIV2::writeSurfaceGeometrySnapshot(geometry, output),
            "Could not write curve editor geometry evidence");
}

#if defined(TR_TEST_CAB)
juce::File writeDropFixture(const juce::File& outputDirectory)
{
    const auto file = outputDirectory.getChildFile("cab-drop-fixture.wav");
    file.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream(file.createOutputStream());
    require(stream != nullptr, "Could not create CAB drag-and-drop fixture");
    constexpr int sampleCount = 64;
    constexpr int dataBytes = sampleCount * 2;
    stream->write("RIFF", 4);
    stream->writeInt(36 + dataBytes);
    stream->write("WAVEfmt ", 8);
    stream->writeInt(16);
    stream->writeShort(1);
    stream->writeShort(1);
    stream->writeInt(48000);
    stream->writeInt(48000 * 2);
    stream->writeShort(2);
    stream->writeShort(16);
    stream->write("data", 4);
    stream->writeInt(dataBytes);
    for (int index = 0; index < sampleCount; ++index)
        stream->writeShort(static_cast<short>(index == 0 ? 16384 : 0));
    stream->flush();
    return file;
}
#endif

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
                          const juce::File& outputDirectory)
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
        requireVisibleTextFits(editor, controlId.toStdString() + " prompt");
        auto stem = juce::String(productName).toLowerCase() + "-" + pageName.toLowerCase()
                    + "-" + controlId;
        stem = stem.replaceCharacters(" /", "--");
        writePng(editor, outputDirectory.getChildFile(stem + "-prompt-100.png"));
        writePng(editor, outputDirectory.getChildFile(stem + "-prompt-125.png"), 1.25f);
        writePng(editor, outputDirectory.getChildFile(stem + "-prompt-150.png"), 1.5f);
        auto geometry = TR::SimpleUIV2::captureSurfaceGeometry(editor, "detail");
        TR::SimpleUIV2::addSurfaceGeometryRegion(
            geometry, "detail-panel-frame", panel->contentPanelBounds());
        addLoaderFamilyGeometryRules(geometry);
        require(TR::SimpleUIV2::writeSurfaceGeometrySnapshot(
                    geometry, outputDirectory.getChildFile(stem + "-prompt.geometry.json")),
                "Could not write loader routed prompt geometry");
        auto* done = findButton(*panel, "DONE");
        require(done != nullptr, controlId.toStdString() + " prompt has no DONE action");
        done->onClick();
        dispatchPendingMessages();
        require(findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(editor) == nullptr,
                controlId.toStdString() + " prompt did not close");
    }
}

void setGlobalStyle(TR::SimpleUIV2::VisualStyle style)
{
    TR::SimpleUIV2::SimpleGlobalSettings settings;
    TR::SimpleUIV2::GlobalSettings value;
    value.style = style;
    settings.save(value);
}

void verifyPaletteStyles(const juce::File& outputDirectory)
{
    using Role = TR::SimpleUIV2::SimpleColourRole;
    struct ExpectedRole
    {
        Role role;
        std::uint32_t argb[2];
    };
    const ExpectedRole expected[] {
        { Role::background, { 0xfff2f1ebu, 0xff080b08u } },
        { Role::surface, { 0xffe4e3ddu, 0xff101510u } },
        { Role::text, { 0xff1a1d1bu, 0xffbdf95bu } },
        { Role::secondaryText, { 0xff626861u, 0xff739b55u } },
        { Role::divider, { 0xffa8ada7u, 0xff2e4a2eu } },
        { Role::accent, { 0xffe54835u, 0xffd7ff45u } },
        { Role::focus, { 0xffe54835u, 0xffd7ff45u } },
        { Role::processedSignal, { 0xff7859c7u, 0xff56d6a0u } },
        { Role::meterSignal, { 0xff748078u, 0xff6b936du } },
        { Role::meterPeak, { 0xff333a35u, 0xffbdf95bu } },
        { Role::error, { 0xffc42c23u, 0xffff6b62u } }
    };
    const char* names[] { "light", "dark" };

    for (int style = 0; style < 2; ++style)
    {
        setGlobalStyle(static_cast<TR::SimpleUIV2::VisualStyle>(style));
        auto processor = std::make_unique<TestProcessor>();
        processor->prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> meterAudio(2, 512);
        for (int channel = 0; channel < meterAudio.getNumChannels(); ++channel)
            for (int sample = 0; sample < meterAudio.getNumSamples(); ++sample)
                meterAudio.setSample(channel, sample, 0.25f);
        juce::MidiBuffer meterMidi;
        processor->processBlock(meterAudio, meterMidi);
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
        require(editor != nullptr, "Palette editor creation failed");
        editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
        editor->setVisible(true);
        dispatchPendingMessages();
        for (const auto& token : expected)
            require(TR::SimpleUIV2::simpleColour(token.role, editor.get()).getARGB()
                        == token.argb[style],
                    std::string(productName) + " semantic palette mismatch in " + names[style]);
        auto* signature = findById(*editor, "loader-visual-signature");
        require(signature != nullptr && signature->getHeight() == 140,
                "Palette propagation changed loader signature geometry");
        const auto meterImage = signature->createComponentSnapshot(
            signature->getLocalBounds(), true, 1.0f);
        const auto meterColour = TR::SimpleUIV2::simpleColour(Role::meterSignal, signature);
        bool inputMeterFound = false;
        bool outputMeterFound = false;
        for (int y = 0; y < meterImage.getHeight(); ++y)
            for (int x = 0; x < meterImage.getWidth(); ++x)
                if (meterImage.getPixelAt(x, y) == meterColour)
                {
                    inputMeterFound = inputMeterFound || x < 7;
                    outputMeterFound = outputMeterFound || x >= meterImage.getWidth() - 7;
                }
        require(inputMeterFound,
                std::string(productName) + " input edge meter did not render real activity");
        require(outputMeterFound == emptyFixtureProducesOutput,
                std::string(productName) + " output edge meter does not match the empty-loader state");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-palette-" + names[style] + ".png"));
        editor->removeFromDesktop();
        processor->releaseResources();
    }
    setGlobalStyle(TR::SimpleUIV2::VisualStyle::light);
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
        verifyPaletteStyles(outputDirectory);
        auto processor = std::make_unique<TestProcessor>();
        processor->prepareToPlay(48000.0, 512);
#if defined(TR_TEST_SAT)
        {
            SATTR::UIV2::SatBackendBindings profileBackend(*processor);
            auto* model = processor->getValueTreeState().getParameter(algorithmParameter);
            auto* drive = processor->getValueTreeState().getParameter(SATTRAudioProcessor::kParamSatDriveA);
            require(model != nullptr && drive != nullptr, "SAT signature profile parameters missing");
            model->setValueNotifyingHost(model->convertTo0to1(3.0f));
            profileBackend.signatureSnapshot(TR::LoaderUIV2::ScopeId::loaderA);

            constexpr int missIterations = 24;
            const auto missStart = juce::Time::getMillisecondCounterHiRes();
            for (int iteration = 0; iteration < missIterations; ++iteration)
            {
                const auto rawDrive = static_cast<float>((iteration % 12) + 1) / 13.0f;
                drive->setValueNotifyingHost(drive->convertTo0to1(rawDrive));
                profileBackend.signatureSnapshot(TR::LoaderUIV2::ScopeId::loaderA);
            }
            const auto missMs = (juce::Time::getMillisecondCounterHiRes() - missStart)
                                / static_cast<double>(missIterations);

            constexpr int hitIterations = 500;
            const auto hitStart = juce::Time::getMillisecondCounterHiRes();
            for (int iteration = 0; iteration < hitIterations; ++iteration)
                profileBackend.signatureSnapshot(TR::LoaderUIV2::ScopeId::loaderA);
            const auto hitMs = (juce::Time::getMillisecondCounterHiRes() - hitStart)
                               / static_cast<double>(hitIterations);
            std::cout << "SAT transfer signature profile: " << missMs
                      << " ms/cache miss, " << hitMs << " ms/cache hit\n";
            require(missMs < 12.0, "SAT signature cache miss exceeds the UI frame budget");
            require(hitMs < 0.25, "SAT signature cache hit is too expensive for 20 Hz polling");

            auto setRaw = [&](const char* id, float value)
            {
                auto* parameter = processor->getValueTreeState().getParameter(id);
                require(parameter != nullptr, std::string("Missing SAT signature parameter: ") + id);
                parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
            };
            auto requireReadableTransfer = [&](const char* stateName)
            {
                const auto snapshot = profileBackend.signatureSnapshot(
                    TR::LoaderUIV2::ScopeId::loaderA);
                require(snapshot.primaryTraceSize == 128,
                        std::string(stateName) + " transfer trace has the wrong size");
                double covariance = 0.0;
                for (std::size_t point = 0; point < snapshot.primaryTraceSize; ++point)
                {
                    const auto& sample = snapshot.primaryTrace[point];
                    require(std::isfinite(sample.x) && std::isfinite(sample.y),
                            std::string(stateName) + " transfer trace contains non-finite points");
                    covariance += static_cast<double>(sample.x - 0.5f) * sample.y;
                }
                require(covariance > 0.25,
                        std::string(stateName) + " transfer reads as inverted or collapsed");
            };

            setRaw(SATTRAudioProcessor::kParamMixA, 1.0f);
            setRaw(SATTRAudioProcessor::kParamSatBiasA, 0.0f);
            setRaw(SATTRAudioProcessor::kParamSatRawA, 0.0f);
            setRaw(SATTRAudioProcessor::kParamSeriesA, 1.0f);
            for (const int rawModel : { 0, 1, 2, 3, 4, 5, 6, 8 })
            {
                setRaw(algorithmParameter, static_cast<float>(rawModel));
                for (const float rawDrive : { 0.0f, 0.5f, 1.0f })
                {
                    setRaw(SATTRAudioProcessor::kParamSatDriveA, rawDrive);
                    requireReadableTransfer("Built-in SAT model");
                }
            }
            setRaw(algorithmParameter, 4.0f);
            for (const float bias : { -1.0f, 0.0f, 1.0f })
            {
                setRaw(SATTRAudioProcessor::kParamSatBiasA, bias);
                requireReadableTransfer("DIODE BIAS state");
            }
            setRaw(SATTRAudioProcessor::kParamSatBiasA, 0.0f);
            for (const float raw : { 0.0f, 1.0f })
            {
                setRaw(SATTRAudioProcessor::kParamSatRawA, raw);
                requireReadableTransfer("DIODE RAW state");
            }
            setRaw(SATTRAudioProcessor::kParamSatRawA, 0.0f);
            setRaw(SATTRAudioProcessor::kParamMixA, 0.0f);
            requireReadableTransfer("SAT dry identity");
            setRaw(SATTRAudioProcessor::kParamMixA, 1.0f);
            setRaw(algorithmParameter, 3.0f);
        }
#endif
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor->createEditor());
        require(editor != nullptr, "Editor creation failed");
        require(editor->getWidth() == 480 && editor->getHeight() == 560,
                "Loader editor is not 480 x 560");
        editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
        editor->setVisible(true);
        dispatchPendingMessages();

        auto* main = findButton(*editor, "MAIN");
        auto* io = findButton(*editor, "I/O");
        auto* global = findButton(*editor, "GLOBAL");
        require(main != nullptr && io != nullptr && global != nullptr,
                "MAIN, I/O or GLOBAL navigation missing");
        require(findButton(*editor, "CORE") == nullptr
                    && findButton(*editor, "SHAPE") == nullptr
                    && findButton(*editor, "CTRL") == nullptr,
                "Legacy four-task navigation is still visible");

        main->onClick();
        dispatchPendingMessages();
        if (juce::String(algorithmParameter).isNotEmpty())
        {
            auto* algorithm = processor->getValueTreeState().getParameter(algorithmParameter);
            require(algorithm != nullptr, "SAT algorithm parameter missing");
#if defined(TR_TEST_SAT)
            algorithm->setValueNotifyingHost(algorithm->convertTo0to1(8.0f));
            dispatchPendingMessages();
            auto* modelControl = findById(*editor, mainCoreControl);
            auto* modelSlider = modelControl == nullptr ? nullptr : findSlider(*modelControl);
            require(modelSlider != nullptr && std::abs(modelSlider->getValue() - 6.0) < 0.01,
                    "SAT raw OVERDRIVE B does not resolve to visual position 6");
            modelSlider->setValue(7.0, juce::sendNotificationSync);
            dispatchPendingMessages();
            require(std::abs(algorithm->convertFrom0to1(algorithm->getValue()) - 6.0f) < 0.01f,
                    "SAT visual CLIPPER position does not preserve raw value 6");
#endif
            algorithm->setValueNotifyingHost(algorithm->convertTo0to1(3.0f));
            dispatchPendingMessages();
        }
        require(findById(*editor, mainCoreControl) != nullptr
                    && findById(*editor, mainShapeControl) != nullptr
                    && findById(*editor, mainControlControl) != nullptr,
                "MAIN does not aggregate CORE, SHAPE and CTRL controls");
        require(findById(*editor, "enabled-A") == nullptr,
                "Loader enable is duplicated as a MAIN row");
#if defined(TR_TEST_CAB)
        auto* clearAsset = findById(*editor, "clear-A");
        require(clearAsset != nullptr && !clearAsset->isEnabled(),
                "CAB CLEAR must be disabled when loader A has no stored IR");
        processor->stateA.currentFilePath = "missing-fixture.wav";
        dispatchPendingMessages();
        require(clearAsset->isEnabled(),
                "CAB CLEAR must remain available for a stored or missing IR reference");
        processor->stateA.currentFilePath.clear();
        dispatchPendingMessages();
        require(!clearAsset->isEnabled(),
                "CAB CLEAR did not return to disabled after removing the IR reference");
        auto* dropTarget = dynamic_cast<juce::FileDragAndDropTarget*>(editor.get());
        require(dropTarget != nullptr, "CAB editor lost its file drag-and-drop contract");
        const auto dropFixture = writeDropFixture(outputDirectory);
        const juce::StringArray acceptedDrop { dropFixture.getFullPathName() };
        require(dropTarget->isInterestedInFileDrag(acceptedDrop),
                "CAB editor rejects a valid WAV drag before drop");
        dropTarget->filesDropped(acceptedDrop, 100, 180);
        dispatchPendingMessages();
        require(processor->stateA.currentFilePath == dropFixture.getFullPathName(),
                "CAB valid WAV drop did not load into the selected loader");
        const auto rejectedFixture = outputDirectory.getChildFile("cab-drop-invalid.txt");
        require(rejectedFixture.replaceWithText("not an impulse response"),
                "Could not create invalid CAB drop fixture");
        require(!dropTarget->isInterestedInFileDrag(
                    juce::StringArray { rejectedFixture.getFullPathName() }),
                "CAB editor accepts an unsupported drag extension");
        processor->clearImpulseResponse(processor->stateA);
        dispatchPendingMessages();
        require(processor->stateA.currentFilePath.isEmpty(),
                "CAB drop fixture cleanup did not restore an empty loader");
#endif
        if (juce::String(deadControl).isNotEmpty())
            require(findById(*editor, deadControl) == nullptr,
                    "A backend-only legacy control is still visible");
        auto* signature = findById(*editor, "loader-visual-signature");
        auto* headerEnable = dynamic_cast<juce::Button*>(findById(*editor, "loader-header-enable"));
        auto* mixMacro = findById(*editor, "macro-mix-A");
        auto* mixSlider = mixMacro == nullptr ? nullptr : findSlider(*mixMacro);
        require(signature != nullptr && signature->getHeight() == 140,
                "Loader signature does not use the 140 px hierarchy");
        require(headerEnable != nullptr, "Loader heading has no enable control");
        require(!headerEnable->getMouseClickGrabsKeyboardFocus(),
                "Pointer activation of loader ENABLE still steals keyboard focus");
        require(mixSlider != nullptr && mixSlider->getWidth() == 50 && mixSlider->getHeight() == 50,
                "Loader macro knob is not 50 px");
        if (juce::String(algorithmParameter).isNotEmpty())
        {
            const auto* drive = findById(*editor, "macro-drive-A");
            const auto* character = findById(*editor, "macro-character-A");
            const auto* type = findById(*editor, "macro-type-A");
            require(drive != nullptr && drive->isVisible()
                        && character != nullptr && character->isVisible()
                        && type != nullptr && type->isVisible(),
                    "SAT nonlinear model does not expose its four-macro hierarchy");
#if defined(TR_TEST_SAT)
            auto* rawHeader = dynamic_cast<juce::Button*>(
                findById(*editor, "loader-header-accessory"));
            require(rawHeader != nullptr,
                    "SAT RAW header component was not constructed");
            require(rawHeader->isVisible(),
                    "SAT RAW header component did not resolve visible for a nonlinear model");
            require(findById(*editor, "raw-A") == nullptr,
                    "SAT RAW is duplicated as a scrollable parameter row");
            require(!rawHeader->getMouseClickGrabsKeyboardFocus(),
                    "Pointer activation of SAT RAW steals keyboard focus");
            const auto rawBefore = rawHeader->getToggleState();
            rawHeader->triggerClick();
            dispatchPendingMessages();
            require(rawHeader->getToggleState() != rawBefore,
                    "SAT RAW header accessory does not change state");
            rawHeader->triggerClick();
            dispatchPendingMessages();
            require(rawHeader->getToggleState() == rawBefore,
                    "SAT RAW header accessory did not restore its opening state");
#endif
        }

#if defined(TR_TEST_SAT)
        {
            auto* algorithm = processor->getValueTreeState().getParameter(algorithmParameter);
            const std::array<std::pair<int, const char*>, 8> modelCaptures {{
                { 0, "clean" }, { 1, "tape" }, { 2, "tube" }, { 3, "transistor" },
                { 4, "diode" }, { 5, "overdrive-a" }, { 8, "overdrive-b" }, { 6, "clipper" }
            }};
            require(algorithm != nullptr && signature != nullptr,
                    "SAT model signature capture prerequisites are missing");
            for (const auto& [rawModel, name] : modelCaptures)
            {
                algorithm->setValueNotifyingHost(algorithm->convertTo0to1(
                    static_cast<float>(rawModel)));
                dispatchPendingMessages();
                writePng(*signature, outputDirectory.getChildFile(
                    "SAT-TR-signature-" + juce::String(name) + ".png"));
            }
            algorithm->setValueNotifyingHost(algorithm->convertTo0to1(3.0f));
            dispatchPendingMessages();

            auto* modelControl = findById(*editor, mainCoreControl);
            auto* modelSlider = modelControl == nullptr ? nullptr : findSlider(*modelControl);
            require(modelSlider != nullptr, "SAT composed model selector is missing");
            const auto rawLegacyBefore = algorithm->convertFrom0to1(algorithm->getValue());
            modelSlider->setValue(8.0, juce::sendNotificationSync);
            dispatchPendingMessages();
            require(processor->isWaveShapeEnabled(0),
                    "Visual WAVE SHAPE choice did not enable loader A");
            require(std::abs(algorithm->convertFrom0to1(algorithm->getValue())
                             - rawLegacyBefore) < 0.001f,
                    "Visual WAVE SHAPE choice mutated legacy sat_type_a");
            for (const auto* id : { "macro-waveshape-morph-A", "macro-waveshape-bias-A",
                                    "macro-waveshape-series-A", "macro-mix-A" })
                require(findById(*editor, id) != nullptr && findById(*editor, id)->isShowing(),
                        std::string("WAVE SHAPE contextual macro missing: ") + id);
            require(findById(*editor, "macro-drive-A") != nullptr
                        && !findById(*editor, "macro-drive-A")->isShowing(),
                    "DRIVE remains visible in WAVE SHAPE");
            require(findById(*editor, "loader-header-accessory") != nullptr
                        && !findById(*editor, "loader-header-accessory")->isShowing(),
                    "RAW remains visible in WAVE SHAPE");

            std::vector<TR::Modulation::UI::DestinationOption> destinationFixture {
                { "loader:a:drive", "A", "DRIVE", true, {}, 0 },
                { "waveshape:a:morph", "A", "MORPH", false, "", 1 },
                { "loader:b:drive", "B", "DRIVE", true, {}, 2 },
                { "waveshape:b:bias", "B", "BIAS X", false, "", 3 }
            };
            SATTR::UIV2::SatBackendBindings destinationBackend(*processor);
            require(destinationBackend.refreshModulationDestinationOptions(destinationFixture),
                    "WAVE SHAPE destination availability did not refresh");
            require(!destinationFixture[0].available
                        && destinationFixture[0].unavailableReason == "LEGACY MODEL ONLY"
                        && destinationFixture[1].available
                        && destinationFixture[2].available
                        && !destinationFixture[3].available,
                    "DRIVE/WAVE SHAPE destination availability is not loader-contextual");

            auto* waveMorph = processor->getValueTreeState().getParameter(
                SATTRAudioProcessor::kParamWaveShapeMorphA);
            require(waveMorph != nullptr, "WAVE SHAPE morph parameter is missing");
            const auto savedMorph = waveMorph->getValue();
            waveMorph->setValueNotifyingHost(0.0f);
            SATTR::UIV2::SatBackendBindings waveBackend(*processor);
            const auto waveSnapshot = waveBackend.signatureSnapshot(
                TR::LoaderUIV2::ScopeId::loaderA);
            require(waveSnapshot.primaryTraceSize == 128
                        && waveSnapshot.referenceTraceASize == 128
                        && waveSnapshot.referenceTraceBSize == 128,
                    "WAVE SHAPE signature lacks dominant plus A/B reference traces");
            for (std::size_t point = 0; point < waveSnapshot.primaryTraceSize; ++point)
                require(std::abs(waveSnapshot.primaryTrace[point].y
                                 - waveSnapshot.referenceTraceA[point].y) <= 1.0e-6f,
                        "WAVE SHAPE dominant trace is not exactly A at MORPH 0");
            waveMorph->setValueNotifyingHost(1.0f);
            const auto waveSnapshotB = waveBackend.signatureSnapshot(
                TR::LoaderUIV2::ScopeId::loaderA);
            for (std::size_t point = 0; point < waveSnapshotB.primaryTraceSize; ++point)
                require(std::abs(waveSnapshotB.primaryTrace[point].y
                                 - waveSnapshotB.referenceTraceB[point].y) <= 1.0e-6f,
                        "WAVE SHAPE dominant trace is not exactly B at MORPH 1");
            waveMorph->setValueNotifyingHost(savedMorph);
            writePng(*editor, outputDirectory.getChildFile("SAT-TR-waveshape-main-100.png"));

            const auto stateBeforeEditor = processor->waveShapeState();
            const auto now = juce::Time::getCurrentTime();
            juce::MouseEvent graphClick(
                juce::Desktop::getInstance().getMainMouseSource(),
                { static_cast<float>(signature->getWidth()) * 0.5f, 72.0f },
                juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                signature, signature, now,
                { static_cast<float>(signature->getWidth()) * 0.5f, 72.0f }, now, 1, false);
            signature->mouseDown(graphClick);
            dispatchPendingMessages();
            auto* waveWorkspace = findById(*editor, "signature-workspace");
            require(waveWorkspace != nullptr && waveWorkspace->isShowing()
                        && editor->getWidth() == 1040 && editor->getHeight() == 680,
                    "WAVE SHAPE graph click did not open the fixed 1040x680 workspace");
            require(TR::Curves::UI::CurveEditorLayout::calculate(
                        juce::Rectangle<int>(0, 0, 1040, 628)).exact(),
                    "Shared curve editor geometry contract is not mathematically exact");
            auto* curveCanvas = findById(*waveWorkspace, "waveshape-curve-canvas");
            require(curveCanvas != nullptr
                        && curveCanvas->getBounds() == juce::Rectangle<int>(20, 102, 760, 480),
                    "WAVE SHAPE curve canvas lost the exact 760x480 shared grid cell");
            auto* selection = findById(*waveWorkspace, "waveshape-selection");
            auto* undoWave = findById(*waveWorkspace, "waveshape-undo");
            auto* redoWave = findById(*waveWorkspace, "waveshape-redo");
            require(selection != nullptr && selection->getBounds() == juce::Rectangle<int>(792, 114, 216, 34)
                        && undoWave != nullptr && redoWave != nullptr
                        && undoWave->getBounds() == juce::Rectangle<int>(780, 63, 116, 34)
                        && redoWave->getBounds() == juce::Rectangle<int>(904, 63, 116, 34),
                    "WAVE SHAPE inspector or history controls escaped the shared 760/240 grid");
            for (const auto* id : { "waveshape-point-x", "waveshape-point-y",
                                    "waveshape-tension-value" })
            {
                auto* numeric = dynamic_cast<juce::Label*>(findById(*waveWorkspace, id));
                const auto expected = numeric != nullptr
                    ? TR::SimpleUIV2::simpleColour(
                        TR::SimpleUIV2::SimpleColourRole::secondaryText, numeric)
                    : juce::Colours::transparentBlack;
                const auto actual = numeric != nullptr
                    ? numeric->findColour(juce::Label::textColourId)
                    : juce::Colours::transparentBlack;
                require(numeric != nullptr && actual == expected,
                        std::string("WAVE SHAPE numeric field is not palette-semantic: ") + id
                            + " actual=" + actual.toDisplayString(true).toStdString()
                            + " expected=" + expected.toDisplayString(true).toStdString());
            }
            auto* editableY = dynamic_cast<juce::Label*>(
                findById(*waveWorkspace, "waveshape-point-y"));
            require(editableY != nullptr, "WAVE SHAPE Y exact field is missing");
            const auto stableYBounds = editableY->getBounds();
            const auto originalYText = editableY->getText();
            editableY->showEditor();
            auto* yEditor = editableY->getCurrentTextEditor();
            const auto selectedToken = TR::Curves::UI::numericTokenRange(originalYText);
            require(yEditor != nullptr
                        && yEditor->getBounds() == editableY->getLocalBounds()
                        && yEditor->getHighlightedText()
                            == originalYText.substring(selectedToken.getStart(),
                                                      selectedToken.getEnd()),
                    "WAVE SHAPE Y editor moved, resized, or selected its unit text");
            yEditor->setText("0.125", true);
            yEditor->onEscapeKey();
            dispatchPendingMessages();
            require(editableY->getBounds() == stableYBounds
                        && editableY->getText() == originalYText,
                    "WAVE SHAPE Escape moved the field or failed to restore its value");
            editableY->showEditor();
            yEditor = editableY->getCurrentTextEditor();
            require(yEditor != nullptr, "WAVE SHAPE Y editor did not reopen");
            const auto originalToken = TR::Curves::UI::numericTokenRange(originalYText);
            yEditor->setText(originalYText.substring(originalToken.getStart(),
                                                     originalToken.getEnd()), true);
            yEditor->onReturnKey();
            dispatchPendingMessages();
            require(editableY->getBounds() == stableYBounds
                        && editableY->getText() == originalYText,
                    "WAVE SHAPE Return moved the field or failed exact commit: text="
                        + editableY->getText().toStdString()
                        + " bounds=" + editableY->getBounds().toString().toStdString()
                        + " expected=" + stableYBounds.toString().toStdString());
            auto* bipolarButton = dynamic_cast<juce::Button*>(
                findById(*waveWorkspace, "waveshape-bipolar"));
            auto* cancelWave = dynamic_cast<juce::Button*>(
                findById(*waveWorkspace, "waveshape-cancel"));
            auto* applyWave = dynamic_cast<juce::Button*>(
                findById(*waveWorkspace, "waveshape-apply"));
            require(bipolarButton != nullptr && cancelWave != nullptr && applyWave != nullptr,
                    "WAVE SHAPE editor actions are incomplete");
            bipolarButton->triggerClick();
            dispatchPendingMessages();
            require(processor->waveShapeState() == stateBeforeEditor,
                    "Editing WAVE SHAPE draft changed processor state before Apply");
            writePng(*editor,
                     outputDirectory.getChildFile("SAT-TR-waveshape-editor-100.png"));
            writePng(*editor,
                     outputDirectory.getChildFile("SAT-TR-waveshape-editor-150.png"), 1.5f);
            writeCurveEditorGeometry(
                *editor,
                outputDirectory.getChildFile("SAT-TR-waveshape-editor.geometry.json"),
                "curve-editor-waveshape");
            cancelWave->triggerClick();
            dispatchPendingMessages();
            require(processor->waveShapeState() == stateBeforeEditor
                        && editor->getWidth() == 480 && editor->getHeight() == 560,
                    "WAVE SHAPE Cancel mutated state or failed exact size restoration");

            signature = findById(*editor, "loader-visual-signature");
            juce::MouseEvent secondGraphClick(
                juce::Desktop::getInstance().getMainMouseSource(),
                { static_cast<float>(signature->getWidth()) * 0.5f, 72.0f },
                juce::ModifierKeys::leftButtonModifier, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                signature, signature, now,
                { static_cast<float>(signature->getWidth()) * 0.5f, 72.0f }, now, 1, false);
            signature->mouseDown(secondGraphClick);
            dispatchPendingMessages();
            waveWorkspace = findById(*editor, "signature-workspace");
            bipolarButton = dynamic_cast<juce::Button*>(findById(*waveWorkspace, "waveshape-bipolar"));
            applyWave = dynamic_cast<juce::Button*>(findById(*waveWorkspace, "waveshape-apply"));
            bipolarButton->triggerClick();
            applyWave->triggerClick();
            dispatchPendingMessages();
            require(processor->waveShapeState().loaders[0].polarity
                        == SATTR::WaveShape::PolarityMode::bipolar,
                    "WAVE SHAPE Apply did not commit the draft");
            require(editor->getWidth() == 480 && editor->getHeight() == 560,
                    "WAVE SHAPE Apply did not restore exact product size");
            require(processor->setWaveShapeState(stateBeforeEditor),
                    "Could not restore WAVE SHAPE probe state");
            SATTR::UIV2::SatBackendBindings restoreBackend(*processor);
            require(restoreBackend.invokeContextualAction("select-legacy-model-a-3"),
                    "Could not return probe to legacy TRANSISTOR");
            dispatchPendingMessages();
        }
#endif
        writePng(*editor, outputDirectory.getChildFile(juce::String(productName) + "-main.png"));
        auto* previousLoader = dynamic_cast<juce::Button*>(
            findById(*editor, "loader-scope-previous"));
        auto* nextLoader = dynamic_cast<juce::Button*>(
            findById(*editor, "loader-scope-next"));
        require(previousLoader != nullptr && nextLoader != nullptr
                    && previousLoader->isShowing() && nextLoader->isShowing(),
                "Circular loader selector is missing from the signature header");
        const auto previousBounds = signature->getLocalArea(
            previousLoader, previousLoader->getLocalBounds());
        const auto nextBounds = signature->getLocalArea(nextLoader, nextLoader->getLocalBounds());
        require(previousBounds == juce::Rectangle<int>(0, 0, 28, 18)
                    && nextBounds == juce::Rectangle<int>(144, 0, 28, 18),
                "Loader selector does not use the contractual compact 172 px span");
        require(findById(*editor, "loader-scope-navigator") == nullptr,
                "Legacy loader scope spine remains visible");
        require(signature != nullptr && signature->getX() == 20
                    && signature->getWidth() == 440,
                "Loader signature does not share exact 20 px bilateral margins");
        nextLoader->triggerClick();
        dispatchPendingMessages();
        require(signature->getDescription().startsWithIgnoreCase("B /"),
                "Next loader triangle did not select B from A");
        previousLoader->triggerClick();
        previousLoader->triggerClick();
        dispatchPendingMessages();
        require(signature->getDescription().startsWithIgnoreCase("C /"),
                "Previous loader triangle did not wrap from A to C");
        nextLoader->triggerClick();
        dispatchPendingMessages();
        require(signature->getDescription().startsWithIgnoreCase("A /"),
                "Next loader triangle did not wrap from C to A");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-main-125.png"), 1.25f);
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-main-150.png"), 1.5f);
        writeGeometry(*editor, outputDirectory.getChildFile(
                                  juce::String(productName) + "-main.geometry.json"),
                      "loader-main");
        auto* macrosButton = dynamic_cast<juce::Button*>(
            findById(*editor, "macros-panel-button"));
        auto* matrixButton = dynamic_cast<juce::Button*>(
            findById(*editor, "matrix-workspace-button"));
        require(macrosButton != nullptr && matrixButton != nullptr,
                "Loader MACROS/MATRIX header actions are missing");
        macrosButton->onClick();
        dispatchPendingMessages();
        auto* macroPanel = findById(*editor, "macro-panel");
        auto* matrix = findById(*editor, "modulation-workspace");
        require(macroPanel != nullptr && macroPanel->isShowing(),
                "First loader MACROS click did not open the compact Macro panel");
        require(matrix == nullptr || !matrix->isShowing(),
                "First loader MACROS click skipped the compact panel");
        require(editor->getWidth() == 680 && editor->getHeight() == 560,
                "Loader compact Macro panel did not preserve the 480x560 product surface");
        require(macroPanel->getBounds() == juce::Rectangle<int>(480, 0, 200, 560),
                "Loader compact Macro panel is not a full-height dock");
        auto* panelMacroName = dynamic_cast<juce::Label*>(
            findById(*macroPanel, "panel-macro-0-label"));
        require(panelMacroName != nullptr
                    && TR::Modulation::Tests::auditStableInlineEditorVisualContract(
                        *panelMacroName),
                "Loader compact Macro name moves or paints a focus box while editing");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-macros-100.png"));
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-macros-125.png"), 1.25f);
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-macros-150.png"), 1.5f);
        for (int macroIndex = 0; macroIndex < 8; ++macroIndex)
        {
            const auto valueId = "panel-macro-" + juce::String(macroIndex) + "-value";
            const auto* valueLabel = dynamic_cast<juce::Label*>(findById(*editor, valueId));
            const auto actual = valueLabel == nullptr ? juce::String("<missing>")
                                                       : valueLabel->getText();
            require(actual == "0.0 %",
                    "Loader compact Macro values must use the shared percentage format; got '"
                        + actual.toStdString() + "'");
        }
        writeGeometry(*editor, outputDirectory.getChildFile(
                                  juce::String(productName) + "-macros-100.geometry.json"),
                      "macro-panel-loader");
        matrixButton->onClick();
        dispatchPendingMessages();
        matrix = findById(*editor, "modulation-workspace");
        require(matrix != nullptr && matrix->isShowing(),
                "Loader MATRIX action did not open Matrix");
        auto* presetButton = findById(*editor, "preset-button");
        auto* addRouteButton = findById(*editor, "matrix-add-route");
        require(presetButton != nullptr && addRouteButton != nullptr
                    && editor->getLocalArea(presetButton, presetButton->getLocalBounds()).getX()
                       == editor->getLocalArea(addRouteButton,
                                               addRouteButton->getLocalBounds()).getX(),
                "Loader Matrix DEFAULT and ADD ROUTE do not share an exact left guide");
        auto* firstMacroCard = findById(*matrix, "macro-card-1");
        require(firstMacroCard != nullptr
                    && TR::Modulation::Tests::auditSingleMacroTelemetryBaseline(
                        *firstMacroCard),
                "Loader Matrix Macro card paints more than one lower baseline");
        for (const auto* id : { "task-tab-main", "task-tab-i-o",
                                "loader-scope-navigator", "loader-visual-signature",
                                "loader-global-scope-dock", "loader-task-viewport" })
        {
            const auto* baseComponent = findById(*editor, id);
            require(baseComponent == nullptr || !baseComponent->isShowing(),
                    std::string("Loader Matrix leaked base component: ") + id);
        }
        require(editor->getWidth() == 1040 && editor->getHeight() == 680,
                "Loader Matrix did not request its canonical 1040x680 size");
        const auto matrixSizeJourney = TR::Modulation::Tests::auditMatrixSizeJourney(
            { 480, 560 }, { editor->getWidth(), editor->getHeight() }, { 480, 560 });
        require(matrixSizeJourney.preferredSizeCanonical
                    && matrixSizeJourney.openSizeCanonical,
                "Loader Matrix does not use the shared canonical size contract");
        const auto matrixAudit = dynamic_cast<TR::Modulation::UI::ModulationWorkspace*>(matrix)
            ->auditLayout();
        require(matrixAudit.horizontalInsetsExact
                    && matrixAudit.leftInset == 20 && matrixAudit.rightInset == 20,
                "Loader Matrix does not preserve exact bilateral workspace margins");
        auto* modulationWorkspace = dynamic_cast<TR::Modulation::UI::ModulationWorkspace*>(matrix);
        require(modulationWorkspace != nullptr && modulationWorkspace->addRoute()
                    && modulationWorkspace->openCurveEditor(),
                "Loader Matrix could not open a real route transfer curve editor");
        dispatchPendingMessages();
        auto* macroCurveEditor = findById(*matrix, "matrix-curve-editor");
        auto* macroCurveSelection = findById(*matrix, "curve-selection");
        auto* macroCurveNodes = findById(*matrix, "curve-mode-nodes");
        auto* macroCurveDraw = findById(*matrix, "curve-mode-draw");
        auto* macroCurveUndo = findById(*matrix, "curve-undo");
        auto* macroCurveRedo = findById(*matrix, "curve-redo");
        const auto macroEditorBounds = macroCurveEditor == nullptr ? juce::Rectangle<int>()
                                                                   : macroCurveEditor->getBounds();
        const auto macroSelectionBounds = macroCurveSelection == nullptr ? juce::Rectangle<int>()
            : matrix->getLocalArea(macroCurveSelection, macroCurveSelection->getLocalBounds());
        const auto macroNodesBounds = macroCurveNodes == nullptr ? juce::Rectangle<int>()
            : matrix->getLocalArea(macroCurveNodes, macroCurveNodes->getLocalBounds());
        const auto macroDrawBounds = macroCurveDraw == nullptr ? juce::Rectangle<int>()
            : matrix->getLocalArea(macroCurveDraw, macroCurveDraw->getLocalBounds());
        const auto macroUndoBounds = macroCurveUndo == nullptr ? juce::Rectangle<int>()
            : matrix->getLocalArea(macroCurveUndo, macroCurveUndo->getLocalBounds());
        const auto macroRedoBounds = macroCurveRedo == nullptr ? juce::Rectangle<int>()
            : matrix->getLocalArea(macroCurveRedo, macroCurveRedo->getLocalBounds());
        require(macroCurveEditor != nullptr
                    && macroEditorBounds == juce::Rectangle<int>(20, 58, 1000, 524)
                    && macroCurveSelection != nullptr
                    && macroSelectionBounds == juce::Rectangle<int>(792, 114, 216, 34)
                    && macroCurveNodes != nullptr && macroCurveDraw != nullptr
                    && macroCurveUndo != nullptr && macroCurveRedo != nullptr
                    && macroNodesBounds == juce::Rectangle<int>(20, 63, 82, 34)
                    && macroDrawBounds == juce::Rectangle<int>(108, 63, 82, 34)
                    && macroUndoBounds == juce::Rectangle<int>(780, 63, 116, 34)
                    && macroRedoBounds == juce::Rectangle<int>(904, 63, 116, 34),
                std::string("MACROS curve editor grid mismatch: editor=")
                    + macroEditorBounds.toString().toStdString()
                    + " selection=" + macroSelectionBounds.toString().toStdString()
                    + " nodes=" + macroNodesBounds.toString().toStdString()
                    + " draw=" + macroDrawBounds.toString().toStdString()
                    + " undo=" + macroUndoBounds.toString().toStdString()
                    + " redo=" + macroRedoBounds.toString().toStdString());
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-curve-editor-100.png"));
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-curve-editor-150.png"), 1.5f);
        writeGeometry(*editor, outputDirectory.getChildFile(
                                  juce::String(productName) + "-curve-editor.geometry.json"),
                      "curve-editor-loader");
        auto* curveReturn = dynamic_cast<juce::Button*>(findById(*matrix, "matrix-return"));
        require(curveReturn != nullptr, "MACROS curve editor lost RETURN");
        curveReturn->onClick();
        dispatchPendingMessages();
        require(!modulationWorkspace->curveEditorVisible() && matrix->isShowing(),
                "MACROS curve editor RETURN did not restore Matrix");
#if defined(TR_TEST_SAT)
        {
            auto* contextB = dynamic_cast<juce::Button*>(
                findById(*editor, "macros-sidechain-context-1"));
            auto* sidechainToggle = dynamic_cast<juce::Button*>(
                findById(*editor, "macros-sidechain-toggle"));
            auto* sidechainOptions = dynamic_cast<juce::Button*>(
                findById(*editor, "macros-sidechain-options"));
            require(contextB != nullptr && sidechainToggle != nullptr
                        && sidechainOptions != nullptr,
                    "SAT Matrix lost loader-specific Sidechain controls");
            contextB->onClick();
            dispatchPendingMessages();
            require(contextB->getToggleState(),
                    "SAT Matrix did not select loader B Sidechain context");
            const auto sidechainB = processor->getValueTreeState().getParameter(
                SATTRAudioProcessor::kParamSidechainB);
            require(sidechainB != nullptr, "SAT loader B Sidechain parameter is missing");
            const auto sidechainBefore = sidechainB->getValue() >= 0.5f;
            sidechainToggle->onClick();
            dispatchPendingMessages();
            require((sidechainB->getValue() >= 0.5f) != sidechainBefore,
                    "SAT Matrix Sidechain toggle did not affect loader B");
            sidechainOptions->onClick();
            dispatchPendingMessages();
            auto* sidechainPanel = findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(*editor);
            require(sidechainPanel != nullptr,
                    "SAT Matrix OPTIONS did not open loader B Sidechain prompt");
            auto* sidechainTitle = dynamic_cast<juce::Label*>(
                findById(*sidechainPanel, "detail-title"));
            require(sidechainTitle != nullptr
                        && sidechainTitle->getText().containsIgnoreCase("SIDECHAIN B"),
                    "SAT Matrix opened the wrong loader Sidechain prompt");
            auto* done = findButton(*sidechainPanel, "DONE");
            require(done != nullptr, "SAT Sidechain prompt has no DONE action");
            done->onClick();
            dispatchPendingMessages();
            sidechainB->setValueNotifyingHost(sidechainBefore ? 1.0f : 0.0f);
            contextB = dynamic_cast<juce::Button*>(
                findById(*editor, "macros-sidechain-context-1"));
            require(contextB != nullptr && contextB->getToggleState(),
                    "SAT Matrix lost loader B context after closing Sidechain options");
        }
#endif
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-matrix-100.png"));
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-matrix-125.png"), 1.25f);
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-matrix-150.png"), 1.5f);
        writeGeometry(*editor, outputDirectory.getChildFile(
                                  juce::String(productName) + "-matrix-100.geometry.json"),
                      "matrix-wide");

        auto* sourcesButton = dynamic_cast<juce::Button*>(
            findById(*matrix, "matrix-sources"));
        auto* matrixReturn = dynamic_cast<juce::Button*>(
            findById(*matrix, "matrix-return"));
        require(sourcesButton != nullptr && matrixReturn != nullptr,
                "Loader Matrix does not expose the shared SOURCES and RETURN actions");
        sourcesButton->onClick();
        dispatchPendingMessages();
        auto* sourceEditor = findById(*matrix, "matrix-source-editor");
        auto* taskMain = findById(*editor, "task-tab-main");
        auto* taskIo = findById(*editor, "task-tab-i-o");
        require(sourceEditor != nullptr && sourceEditor->isShowing()
                    && editor->getWidth() == 1040 && editor->getHeight() == 680,
                "Loader SOURCES must preserve the canonical 1040x680 surface");
        require(taskMain != nullptr && taskIo != nullptr
                    && !taskMain->isShowing() && !taskIo->isShowing(),
                "Loader SOURCES leaked the hidden product surface over the workspace");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-sources-100.png"));
        writeGeometry(*editor, outputDirectory.getChildFile(
                                  juce::String(productName) + "-sources-100.geometry.json"),
                      "sources-analysis");
        matrixReturn->onClick();
        dispatchPendingMessages();
        require(!sourceEditor->isShowing() && matrix->isShowing(),
                "Loader SOURCES RETURN must restore Matrix without changing size");

        matrixButton->onClick();
        dispatchPendingMessages();
        require(!matrix->isShowing(), "Loader Matrix did not close");
        const auto restoredMatrixJourney = TR::Modulation::Tests::auditMatrixSizeJourney(
            { 680, 560 }, { 1040, 680 }, { editor->getWidth(), editor->getHeight() });
        require(restoredMatrixJourney.returnRestoresExactSize,
                "Loader Matrix Return did not restore MAIN + MACROS");
        require(findById(*editor, "task-tab-main")->isShowing()
                    && findById(*editor, "loader-visual-signature")->isShowing()
                    && macroPanel->isShowing(),
                "Closing loader Matrix did not restore the originating Macro surface");
        macrosButton->onClick();
        dispatchPendingMessages();
        require(findById(*editor, "macro-panel-open-matrix") == nullptr,
                "Loader Macro panel still duplicates the global Matrix action");
        require(editor->getWidth() == 480 && !macroPanel->isShowing(),
                "Loader MACROS action did not close its panel");
        matrixButton->onClick();
        dispatchPendingMessages();
        require(matrix->isShowing(), "Loader MATRIX action did not open from MAIN");
        macrosButton->onClick();
        dispatchPendingMessages();
        require(!matrix->isShowing() && macroPanel->isShowing()
                    && editor->getWidth() == 680,
                "Loader MACROS action did not switch MATRIX to MAIN + MACROS");
        macrosButton->onClick();
        dispatchPendingMessages();
        require(editor->getWidth() == 480 && !macroPanel->isShowing(),
                "Loader MACROS action did not restore MAIN");
        verifyRoutedOverlays(*editor, "MAIN", outputDirectory);
        const bool wasEnabled = headerEnable->getToggleState();
        headerEnable->triggerClick();
        dispatchPendingMessages();
        require(headerEnable->getToggleState() != wasEnabled,
                "Loader heading enable does not change state");
        writePng(*editor, outputDirectory.getChildFile(juce::String(productName) + "-enabled.png"));

        io->onClick();
        dispatchPendingMessages();
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-io-100.png"));
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-io-125.png"), 1.25f);
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-io-150.png"), 1.5f);
        writeGeometry(*editor, outputDirectory.getChildFile(
                                  juce::String(productName) + "-io.geometry.json"),
                      "loader-io");
        require(findById(*editor, "filter-options-A") != nullptr
                    && findById(*editor, "routing-A") != nullptr
                    && findById(*editor, "input-A") != nullptr
                    && findById(*editor, "output-A") != nullptr
                    && findById(*editor, "pan-A") != nullptr,
                "I/O is missing a critical local route");
        verifyRoutedOverlays(*editor, "I-O", outputDirectory);

        global->onClick();
        dispatchPendingMessages();
        auto* panel = findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(*editor);
        require(panel != nullptr, "GLOBAL console did not open");
        auto globalGeometry = TR::SimpleUIV2::captureSurfaceGeometry(*editor, "detail");
        TR::SimpleUIV2::addSurfaceGeometryRegion(
            globalGeometry, "detail-panel-frame", panel->contentPanelBounds());
        addLoaderFamilyGeometryRules(globalGeometry);
        require(TR::SimpleUIV2::writeSurfaceGeometrySnapshot(
                    globalGeometry, outputDirectory.getChildFile(
                        juce::String(productName) + "-global.geometry.json")),
                "Could not write GLOBAL console geometry evidence");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-global-100.png"));
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-global-125.png"), 1.25f);
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-global-150.png"), 1.5f);
        require(panel->contentPanelBounds() == juce::Rectangle<int>(20, 20, 440, 520),
                "GLOBAL console margins are not symmetric 20 px");
        require(findById(*panel, "global-input") != nullptr
                    && findById(*panel, "global-mix") != nullptr
                    && findById(*panel, "global-output") != nullptr
                    && findById(*panel, "align-action") != nullptr
                    && findById(*panel, "dry-align") != nullptr
                    && findById(*panel, "global-routing") != nullptr
                    && findById(*panel, globalProductControl) != nullptr,
                "GLOBAL console lost a critical control or action");
        auto* alignControl = findById(*panel, "align-action");
        auto* dryAlignControl = findById(*panel, "dry-align");
        auto* alignButton = alignControl == nullptr ? nullptr
                                                    : findDirectChild<juce::TextButton>(*alignControl);
        auto* dryAlignButton = dryAlignControl == nullptr ? nullptr
                                                          : findDirectChild<juce::ToggleButton>(*dryAlignControl);
        require(alignButton != nullptr && dryAlignButton != nullptr
                    && alignButton->getButtonText() == "LOADER AUTO ALIGN"
                    && dryAlignButton->getButtonText() == "ALIGN + DI",
                "Loader alignment actions use ambiguous or inconsistent labels");
        const auto alignFont = alignButton->getLookAndFeel().getTextButtonFont(
            *alignButton, alignButton->getHeight());
        juce::GlyphArrangement alignGlyphs;
        alignGlyphs.addLineOfText(alignFont, alignButton->getButtonText(), 0.0f, 0.0f);
        require(alignGlyphs.getBoundingBox(0, -1, true).getWidth() + 16.0f
                    <= static_cast<float>(alignButton->getWidth()),
                "LOADER AUTO ALIGN label is clipped");
        require(alignControl->getDescription().containsIgnoreCase("not host compensation"),
                "Loader auto-alignment is not distinguished from host compensation");
        auto* alignParameter = processor->getValueTreeState().getParameter("align");
        require(alignParameter != nullptr, "Loader alignment parameter is missing");
        alignParameter->setValueNotifyingHost(0.0f);
        require(static_cast<bool>(alignButton->onClick),
                "LOADER AUTO ALIGN has no command callback");
        alignButton->onClick();
        require(processor->getValueTreeState().getRawParameterValue("align")->load() > 0.5f,
                "LOADER AUTO ALIGN does not synchronously arm its backend action");
        dispatchPendingMessages();
        const auto dryAlignBefore = dryAlignButton->getToggleState();
        dryAlignButton->triggerClick();
        dispatchPendingMessages();
        require(dryAlignButton->getToggleState() != dryAlignBefore,
                "ALIGN + DI does not change its persistent state");
#if defined(TR_TEST_SAT)
        auto* oversamplingControl = findById(*panel, "oversampling");
        auto* oversamplingParameter = processor->getValueTreeState().getParameter("oversample");
        require(oversamplingControl != nullptr && oversamplingParameter != nullptr,
                "SAT GLOBAL oversampling route is missing");
        oversamplingParameter->setValueNotifyingHost(oversamplingParameter->convertTo0to1(4.0f));
        dispatchPendingMessages();
        const auto* oversamplingValue = findEditableLabel(*oversamplingControl);
        require(oversamplingValue != nullptr && oversamplingValue->getText() == "x16 EXP.",
                "SAT raw oversampling index 4 is not rendered as x16 EXP.");
#endif
        auto* limitMode = findById(*panel, "limit-mode");
        auto* limitQuality = findById(*panel, "limit-quality");
        auto* limitThreshold = findById(*panel, "limit-threshold");
        require(limitMode != nullptr && limitQuality != nullptr && limitThreshold != nullptr,
                "GLOBAL limiter mode/quality/threshold route is incomplete");
        auto* viewport = dynamic_cast<juce::Viewport*>(findById(*panel, "detail-viewport"));
        require(viewport != nullptr && viewport->getViewedComponent() != nullptr
                    && viewport->getViewedComponent()->getHeight() > viewport->getHeight(),
                "GLOBAL console body is not independently scrollable");
        require(limitMode->getY() < limitQuality->getY()
                    && limitQuality->getY() < limitThreshold->getY(),
                "GLOBAL limiter controls are not in mode/quality/threshold order");
        require(!limitQuality->isEnabled() && !limitThreshold->isEnabled(),
                "GLOBAL limiter dependants must be disabled while mode is NONE");
        auto* qualityParameter = processor->getValueTreeState().getParameter("lim_quality");
        auto* modeParameter = processor->getValueTreeState().getParameter("lim_mode");
        require(qualityParameter != nullptr && modeParameter != nullptr,
                "GLOBAL limiter parameters are missing");
        qualityParameter->setValueNotifyingHost(qualityParameter->convertTo0to1(2.0f));
        modeParameter->setValueNotifyingHost(modeParameter->convertTo0to1(1.0f));
        dispatchPendingMessages();
        require(!limitQuality->isEnabled() && limitThreshold->isEnabled(),
                "WET must force Fast editing while keeping threshold available");
        require(std::abs(processor->getValueTreeState().getRawParameterValue("lim_quality")->load()
                         - 2.0f) < 0.01f,
                "WET mode overwrote the stored limiter quality");
        viewport->setViewPosition(0, viewport->getViewedComponent()->getHeight() - viewport->getHeight());
        dispatchPendingMessages();
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-global-limiter-wet.png"));
        modeParameter->setValueNotifyingHost(modeParameter->convertTo0to1(2.0f));
        dispatchPendingMessages();
        require(limitQuality->isEnabled() && limitThreshold->isEnabled(),
                "GLOBAL limiter dependants did not enable in GLOBAL mode");
        require(std::abs(processor->getValueTreeState().getRawParameterValue("lim_quality")->load()
                         - 2.0f) < 0.01f,
                "GLOBAL did not restore the stored limiter quality");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-global-limiter-global.png"));
        viewport->setViewPosition(0, 0);
        dispatchPendingMessages();
        auto* globalInput = findById(*panel, "global-input");
        auto* globalMix = findById(*panel, "global-mix");
        const auto* inputValue = globalInput == nullptr ? nullptr : findEditableLabel(*globalInput);
        const auto* mixValue = globalMix == nullptr ? nullptr : findEditableLabel(*globalMix);
        require(inputValue != nullptr && inputValue->getText() == "0.0 dB"
                    && mixValue != nullptr && mixValue->getText() == "100.0%",
                "GLOBAL console values are not semantically formatted");
        const auto maximumViewY = viewport->getViewedComponent()->getHeight() - viewport->getHeight();
        require(maximumViewY > 0, "GLOBAL console has no measurable scroll range");
        viewport->setViewPosition(0, 0);
        dispatchPendingMessages();
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-global-top.png"));
        viewport->setViewPosition(0, maximumViewY / 2);
        dispatchPendingMessages();
        require(viewport->getViewPositionY() > 0
                    && viewport->getViewPositionY() < maximumViewY,
                "GLOBAL console did not reach its middle position");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-global-middle.png"));
        viewport->setViewPosition(0, maximumViewY);
        dispatchPendingMessages();
        require(viewport->getViewPositionY() == maximumViewY,
                "GLOBAL console did not reach its bottom position");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-global-bottom.png"));
        viewport->setViewPosition(0, 0);

        auto* done = findButton(*panel, "DONE");
        require(done != nullptr, "GLOBAL console has no DONE action");
        done->onClick();
        dispatchPendingMessages();
        require(findDirectChild<TR::SimpleUIV2::SimpleDetailPanel>(*editor) == nullptr,
                "GLOBAL console did not close");

        auto recreateEditor = [&]
        {
            editor->setVisible(false);
            editor->removeFromDesktop();
            editor.reset(processor->createEditor());
            require(editor != nullptr, "Loader editor recreation failed");
            editor->addToDesktop(juce::ComponentPeer::windowIsTemporary);
            editor->setVisible(true);
            dispatchPendingMessages();
        };

        macrosButton = dynamic_cast<juce::Button*>(findById(*editor, "macros-panel-button"));
        require(macrosButton != nullptr, "Loader MACROS action missing before persistence journey");
        macrosButton->onClick();
        dispatchPendingMessages();
        require(editor->getWidth() == 680 && editor->getHeight() == 560,
                "Loader MAIN + MACROS did not reach its canonical size before persistence");
        recreateEditor();
        macroPanel = findById(*editor, "macro-panel");
        require(editor->getWidth() == 680 && editor->getHeight() == 560
                    && macroPanel != nullptr && macroPanel->isShowing(),
                "Loader MAIN + MACROS was not restored after editor recreation");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-surface-restored-macros.png"));

        matrixButton = dynamic_cast<juce::Button*>(findById(*editor, "matrix-workspace-button"));
        require(matrixButton != nullptr, "Loader MATRIX action missing before persistence journey");
        matrixButton->onClick();
        dispatchPendingMessages();
        require(editor->getWidth() == 1040 && editor->getHeight() == 680,
                "Loader MATRIX did not reach its canonical size before persistence");
        recreateEditor();
        matrix = findById(*editor, "modulation-workspace");
        require(editor->getWidth() == 1040 && editor->getHeight() == 680
                    && matrix != nullptr && matrix->isShowing(),
                "Loader MATRIX was not restored after editor recreation");
        writePng(*editor, outputDirectory.getChildFile(
                              juce::String(productName) + "-surface-restored-matrix.png"));

        matrixButton = dynamic_cast<juce::Button*>(findById(*editor, "matrix-workspace-button"));
        require(matrixButton != nullptr, "Loader MATRIX action missing after recreation");
        matrixButton->onClick();
        dispatchPendingMessages();
        require(editor->getWidth() == 480 && editor->getHeight() == 560,
                "Closing restored loader MATRIX did not return to canonical MAIN");
        recreateEditor();
        macroPanel = findById(*editor, "macro-panel");
        matrix = findById(*editor, "modulation-workspace");
        require(editor->getWidth() == 480 && editor->getHeight() == 560
                    && (macroPanel == nullptr || !macroPanel->isShowing())
                    && (matrix == nullptr || !matrix->isShowing()),
                "Loader MAIN was not restored after editor recreation");

        editor->removeFromDesktop();
        processor->releaseResources();

        std::cout << productName
                  << " editor render probe passed: MAIN/I-O, complete GLOBAL console, 20 px margins and scroll.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << productName << " editor render probe failed: " << error.what() << '\n';
        return 1;
    }
}
