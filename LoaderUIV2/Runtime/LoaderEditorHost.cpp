#include "LoaderEditorHost.h"

#include "../Components/LoaderScopeNavigator.h"
#include "../../Modulation/UI/TRModulationWorkspace.h"
#include "../../SimpleUIV2/Runtime/SimpleEditorHost.h"
#include "../../SimpleUIV2/Components/SimpleDescriptorControl.h"
#include "../../SimpleUIV2/Components/SimpleMacroPanel.h"
#include "../../SimpleUIV2/Components/SimpleDetailPanel.h"
#include "../../SimpleUIV2/Components/SimplePresetBrowser.h"
#include "../../SimpleUIV2/Components/SimpleSettingsPanel.h"
#include "../../SimpleUIV2/Preset/TRPresetManager.h"
#include "../../SimpleUIV2/Runtime/SimpleGlobalSettings.h"
#include "../../SimpleUIV2/Runtime/EditorSurfaceCoordinator.h"
#include "../../SimpleUIV2/Runtime/EditorChrome.h"
#include "../../SimpleUIV2/Style/SimpleV2LookAndFeel.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <unordered_map>

#if JUCE_WINDOWS
#include <windows.h>
#endif

namespace TR::LoaderUIV2
{
namespace V2 = SimpleUIV2;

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

const V2::ParameterSpec* findParameter(const LoaderPluginDefinition& definition,
                                       const std::string& id)
{
    const auto found = std::find_if(definition.parameters.begin(), definition.parameters.end(),
                                    [&](const auto& item) { return item.parameterId == id; });
    return found == definition.parameters.end() ? nullptr : &*found;
}
}

class LoaderSignatureView final : public juce::Component,
                                  public juce::SettableTooltipClient
{
    class ScopeStepButton final : public juce::Button
    {
    public:
        ScopeStepButton(bool previousIn, std::function<void(int)> moveIn)
            : juce::Button(previousIn ? "Previous loader" : "Next loader"),
              previous(previousIn), move(std::move(moveIn))
        {
            setWantsKeyboardFocus(true);
            setMouseClickGrabsKeyboardFocus(false);
            setTooltip(previous ? "Previous loader" : "Next loader");
            onClick = [this] { move(previous ? -1 : 1); };
        }

        void paintButton(juce::Graphics& graphics, bool highlighted, bool down) override
        {
            const auto colour = V2::simpleColour(
                highlighted || down ? V2::SimpleColourRole::accent
                                    : V2::SimpleColourRole::text, this);
            const auto centre = getLocalBounds().toFloat().getCentre();
            juce::Path triangle;
            if (previous)
            {
                triangle.startNewSubPath(centre.x - 4.0f, centre.y);
                triangle.lineTo(centre.x + 3.0f, centre.y - 5.0f);
                triangle.lineTo(centre.x + 3.0f, centre.y + 5.0f);
            }
            else
            {
                triangle.startNewSubPath(centre.x + 4.0f, centre.y);
                triangle.lineTo(centre.x - 3.0f, centre.y - 5.0f);
                triangle.lineTo(centre.x - 3.0f, centre.y + 5.0f);
            }
            triangle.closeSubPath();
            graphics.setColour(colour);
            graphics.fillPath(triangle);
            if (hasKeyboardFocus(true))
            {
                graphics.drawHorizontalLine(1, 3.0f, static_cast<float>(getWidth() - 3));
                graphics.drawHorizontalLine(getHeight() - 2, 3.0f,
                                            static_cast<float>(getWidth() - 3));
            }
        }

        bool keyPressed(const juce::KeyPress& key) override
        {
            if (key == juce::KeyPress::leftKey || key == juce::KeyPress::upKey)
            {
                move(-1);
                return true;
            }
            if (key == juce::KeyPress::rightKey || key == juce::KeyPress::downKey)
            {
                move(1);
                return true;
            }
            return juce::Button::keyPressed(key);
        }

        void mouseWheelMove(const juce::MouseEvent&,
                            const juce::MouseWheelDetails& wheel) override
        {
            const auto delta = std::abs(wheel.deltaY) >= std::abs(wheel.deltaX)
                                   ? wheel.deltaY : wheel.deltaX;
            if (delta != 0.0f) move(delta > 0.0f ? -1 : 1);
        }

    private:
        bool previous = false;
        std::function<void(int)> move;
    };

    class HeaderToggleButton final : public juce::Button
    {
    public:
        HeaderToggleButton(juce::String name, juce::String text)
            : juce::Button(std::move(name)), label(std::move(text))
        {
            setClickingTogglesState(true);
            setWantsKeyboardFocus(true);
            setMouseClickGrabsKeyboardFocus(false);
        }

        void paintButton(juce::Graphics& graphics, bool highlighted, bool) override
        {
            const auto accent = V2::simpleColour(V2::SimpleColourRole::accent, this);
            const auto secondary = V2::simpleColour(V2::SimpleColourRole::secondaryText, this);
            const auto centre = juce::Point<float>(static_cast<float>(getWidth() - 10),
                                                   getHeight() * 0.5f);
            const auto circle = juce::Rectangle<float>(12.0f, 12.0f).withCentre(centre);
            graphics.setFont(V2::simpleTechnicalFont(defaultLoaderTokens().type.auxiliary, true));
            graphics.setColour(secondary);
            graphics.drawText(label, 0, 0, getWidth() - 24, getHeight(),
                              juce::Justification::centredRight, false);
            graphics.setColour(getToggleState() ? accent : secondary.withAlpha(highlighted ? 1.0f : 0.78f));
            if (getToggleState()) graphics.fillEllipse(circle); else graphics.drawEllipse(circle, 1.3f);
            if (hasKeyboardFocus(true))
            {
                graphics.setColour(V2::simpleColour(V2::SimpleColourRole::focus, this));
                graphics.drawEllipse(circle.expanded(3.0f),
                                     static_cast<float>(defaultLoaderTokens().interaction.focusRingWidth));
            }
        }

        void setLabel(juce::String next)
        {
            label = std::move(next);
            repaint();
        }

    private:
        juce::String label;
    };

public:
    LoaderSignatureView()
        : previousScope(true, [this](int delta) { if (onScopeDelta) onScopeDelta(delta); }),
          nextScope(false, [this](int delta) { if (onScopeDelta) onScopeDelta(delta); })
    {
        setComponentID("loader-visual-signature");
        setTitle("Loader visual signature");
        setWantsKeyboardFocus(false);
        setInterceptsMouseClicks(true, true);
        setTooltip("INPUT and OUTPUT activity. Click an edge meter to reset its peak.");
        enableButton.setComponentID("loader-header-enable");
        enableButton.setTitle("Enable loader");
        enableButton.setTooltip("Enable loader");
        addAndMakeVisible(enableButton);
        headerAccessoryButton.setComponentID("loader-header-accessory");
        headerAccessoryButton.setVisible(false);
        addAndMakeVisible(headerAccessoryButton);
        previousScope.setComponentID("loader-scope-previous");
        nextScope.setComponentID("loader-scope-next");
        addAndMakeVisible(previousScope);
        addAndMakeVisible(nextScope);
    }

    std::function<void(int)> onScopeDelta;
    std::function<void()> onGraphActivate;

    void setGraphActivationEnabled(bool enabled)
    {
        graphActivationEnabled = enabled;
        setMouseCursor(enabled ? juce::MouseCursor::PointingHandCursor
                               : juce::MouseCursor::NormalCursor);
        setTooltip(enabled
            ? "Click the transfer graph to edit WAVE SHAPE. Edge meters reset their peaks."
            : "INPUT and OUTPUT activity. Click an edge meter to reset its peak.");
    }

    void setEnableParameter(juce::AudioProcessorValueTreeState& parameters,
                            const std::string& parameterId)
    {
        enableAttachment.reset();
        enableButton.setVisible(!parameterId.empty() && parameters.getParameter(parameterId) != nullptr);
        if (enableButton.isVisible())
            enableAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                parameters, parameterId, enableButton);
    }

    void setHeaderAccessoryParameter(juce::AudioProcessorValueTreeState& parameters,
                                     const V2::SimpleControlSpec* spec)
    {
        headerAccessoryAttachment.reset();
        headerAccessoryButton.setVisible(false);
        if (spec == nullptr || spec->parameterId.empty()
            || parameters.getParameter(spec->parameterId) == nullptr)
            return;
        headerAccessoryButton.setLabel(juce::String(spec->label).toUpperCase());
        headerAccessoryButton.setTitle(spec->label);
        headerAccessoryButton.setTooltip(spec->tooltip.empty() ? spec->label : spec->tooltip);
        headerAccessoryButton.setDescription(spec->label);
        headerAccessoryButton.setVisible(true);
        headerAccessoryAttachment =
            std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
                parameters, spec->parameterId, headerAccessoryButton);
    }

    void setHeaderAccessoryVisible(bool visible)
    {
        headerAccessoryButton.setVisible(visible && headerAccessoryAttachment != nullptr);
        resized();
        repaint();
    }

    void resized() override
    {
        const auto& layout = defaultLoaderTokens().layout;
        previousScope.setBounds(0, 0, layout.scopeSelectorButtonWidth, 18);
        nextScope.setBounds(layout.scopeSelectorWidth - layout.scopeSelectorButtonWidth,
                            0, layout.scopeSelectorButtonWidth, 18);
        enableButton.setBounds(getWidth() - 78, 0, 78, 18);
        headerAccessoryButton.setBounds(getWidth() - 148, 0, 66, 18);
    }

    void setSnapshot(LoaderSignatureSnapshot next)
    {
        const bool changed = next.revision != snapshot.revision
                             || next.kind != snapshot.kind || next.state != snapshot.state
                             || next.scope != snapshot.scope || next.primary != snapshot.primary
                             || next.secondary != snapshot.secondary
                             || next.topologyIndex != snapshot.topologyIndex
                             || next.loaderActive != snapshot.loaderActive
                             || std::abs(next.activity - snapshot.activity) > 0.01f;
        snapshot = std::move(next);
        enableButton.setDescription("Enable " + juce::String(snapshot.primary));
        setDescription(juce::String(snapshot.primary) + " " + juce::String(snapshot.secondary));
        if (changed) repaint();
    }

    void setMeterLevels(float input, float output)
    {
        const auto update = [] (float target, float& level, float& peak, int& hold, bool& clipped)
        {
            target = juce::jlimit(0.0f, 2.0f, target);
            level = juce::jmax(target, level * 0.82f);
            if (target >= peak)
            {
                peak = target;
                hold = 45;
            }
            else if (hold > 0)
                --hold;
            else
                peak *= 0.965f;
            clipped = clipped || target >= 1.0f;
        };
        update(input, inputLevel, inputPeak, inputHoldFrames, inputClipped);
        update(output, outputLevel, outputPeak, outputHoldFrames, outputClipped);
        repaint();
    }

    bool hitTest(int x, int y) override
    {
        return V2::SignatureMeterGeometry::hitTest(x, getWidth())
               || (graphActivationEnabled && y >= 18)
               || previousScope.getBounds().contains(x, y)
               || nextScope.getBounds().contains(x, y)
               || enableButton.getBounds().contains(x, y)
               || (headerAccessoryButton.isVisible()
                   && headerAccessoryButton.getBounds().contains(x, y));
    }

    void mouseDown(const juce::MouseEvent& event) override
    {
        if (graphActivationEnabled
            && !V2::SignatureMeterGeometry::hitTest(event.x, getWidth())
            && event.y >= 18)
        {
            if (onGraphActivate) onGraphActivate();
            return;
        }
        if (event.x < getWidth() / 2)
        {
            inputPeak = inputLevel;
            inputHoldFrames = 0;
            inputClipped = false;
        }
        else
        {
            outputPeak = outputLevel;
            outputHoldFrames = 0;
            outputClipped = false;
        }
        repaint();
    }

    void setAssetDropTarget(bool shouldHighlight)
    {
        if (assetDropTarget == shouldHighlight) return;
        assetDropTarget = shouldHighlight;
        repaint();
    }

    void paint(juce::Graphics& graphics) override
    {
        const auto text = V2::simpleColour(V2::SimpleColourRole::text, this);
        const auto secondary = V2::simpleColour(V2::SimpleColourRole::secondaryText, this);
        const auto divider = V2::simpleColour(V2::SimpleColourRole::divider, this);
        const auto accent = V2::simpleColour(V2::SimpleColourRole::accent, this);
        const auto signature = snapshot.state == ScopeState::bypassed
                                   ? secondary.withAlpha(0.68f) : accent;
        auto bounds = getLocalBounds();

        auto meta = bounds.removeFromTop(18);
        if (enableButton.isVisible()) meta.removeFromRight(84);
        if (headerAccessoryButton.isVisible()) meta.removeFromRight(70);
        const auto& layout = defaultLoaderTokens().layout;
        auto left = meta.removeFromLeft(juce::jmin(layout.scopeSelectorWidth, meta.getWidth()));
        left.removeFromLeft(layout.scopeSelectorButtonWidth);
        left.removeFromRight(layout.scopeSelectorButtonWidth);
        graphics.setFont(V2::simpleTechnicalFont(defaultLoaderTokens().type.auxiliary, true));
        graphics.setColour(text);
        graphics.drawFittedText(juce::String(snapshot.primary).toUpperCase(), left,
                                juce::Justification::centredLeft, 1, 0.72f);
        graphics.setColour(secondary);
        graphics.drawFittedText(juce::String(snapshot.secondary).toUpperCase(), meta,
                                juce::Justification::centredRight, 1, 0.72f);

        if (assetDropTarget)
        {
            graphics.setColour(accent.withAlpha(0.10f));
            graphics.fillRect(bounds.withTrimmedTop(18));
            graphics.setColour(accent);
            graphics.drawRect(getLocalBounds().toFloat().reduced(1.0f), 2.0f);
        }

        auto graph = bounds.reduced(0, 2);
        const auto meterBounds = V2::SignatureMeterGeometry::meterBounds(getLocalBounds())
                                     .withTrimmedTop(20.0f);
        V2::paintSignatureEdgeMeter(graphics, meterBounds, true,
                                    inputLevel, inputPeak, inputClipped, this);
        V2::paintSignatureEdgeMeter(graphics, meterBounds, false,
                                    outputLevel, outputPeak, outputClipped, this);
        graph.reduce(9, 0);
        const float baseline = static_cast<float>(graph.getCentreY());
        graphics.setColour(divider);
        graphics.drawHorizontalLine(juce::roundToInt(baseline),
                                    static_cast<float>(graph.getX()),
                                    static_cast<float>(graph.getRight()));

        if (snapshot.kind == SignatureKind::routingTopology)
        {
            paintRouting(graphics, graph, text, secondary, signature);
            return;
        }

        if (snapshot.kind == SignatureKind::dynamicTransfer)
        {
            paintDynamicTransfer(graphics, graph, signature);
            return;
        }

        if (snapshot.kind != SignatureKind::impulseKernel) return;
        if ((snapshot.state == ScopeState::ready || snapshot.state == ScopeState::bypassed)
            && snapshot.secondary == "IDENTITY")
        {
            const float x = static_cast<float>(graph.getX()) + graph.getWidth() * 0.12f;
            graphics.setColour(signature);
            graphics.drawLine(x, baseline - graph.getHeight() * 0.38f,
                              x, baseline + graph.getHeight() * 0.38f, 2.0f);
            return;
        }

        if (snapshot.primaryTraceSize == 0 || snapshot.secondaryTraceSize == 0)
            return;

        const float halfHeight = graph.getHeight() * 0.44f;
        auto pointFor = [&] (const SignaturePoint& point)
        {
            return juce::Point<float>(static_cast<float>(graph.getX()) + point.x * graph.getWidth(),
                                      baseline - juce::jlimit(-1.0f, 1.0f, point.y) * halfHeight);
        };

        juce::Path body;
        body.startNewSubPath(pointFor(snapshot.secondaryTrace[0]));
        for (std::size_t index = 1; index < snapshot.secondaryTraceSize; ++index)
            body.lineTo(pointFor(snapshot.secondaryTrace[index]));
        for (std::size_t index = snapshot.primaryTraceSize; index-- > 0;)
            body.lineTo(pointFor(snapshot.primaryTrace[index]));
        body.closeSubPath();
        graphics.setColour(signature.withAlpha(0.10f));
        graphics.fillPath(body);

        juce::Path upper;
        upper.startNewSubPath(pointFor(snapshot.secondaryTrace[0]));
        for (std::size_t index = 1; index < snapshot.secondaryTraceSize; ++index)
            upper.lineTo(pointFor(snapshot.secondaryTrace[index]));
        juce::Path lower;
        lower.startNewSubPath(pointFor(snapshot.primaryTrace[0]));
        for (std::size_t index = 1; index < snapshot.primaryTraceSize; ++index)
            lower.lineTo(pointFor(snapshot.primaryTrace[index]));
        graphics.setColour(signature);
        graphics.strokePath(upper, juce::PathStrokeType(1.7f));
        graphics.strokePath(lower, juce::PathStrokeType(1.7f));
    }

private:
    void paintDynamicTransfer(juce::Graphics& graphics, juce::Rectangle<int> graph,
                              juce::Colour accent)
    {
        const float halfHeight = graph.getHeight() * 0.43f;
        const float baseline = static_cast<float>(graph.getCentreY());
        const auto pointFor = [&] (const SignaturePoint& point)
        {
            return juce::Point<float>(static_cast<float>(graph.getX()) + point.x * graph.getWidth(),
                                      baseline - juce::jlimit(-1.0f, 1.0f, point.y) * halfHeight);
        };

        if (snapshot.primaryTraceSize < 2) return;

        graphics.setColour(V2::simpleColour(V2::SimpleColourRole::divider, this).withAlpha(0.52f));
        graphics.drawVerticalLine(graph.getCentreX(), static_cast<float>(graph.getY()),
                                  static_cast<float>(graph.getBottom()));

        const auto referencePath = [&] (const auto& trace, std::size_t size)
        {
            juce::Path path;
            if (size < 2) return path;
            path.startNewSubPath(pointFor(trace[0]));
            for (std::size_t index = 1; index < size; ++index)
                path.lineTo(pointFor(trace[index]));
            return path;
        };
        const auto referenceA = referencePath(snapshot.referenceTraceA,
                                              snapshot.referenceTraceASize);
        const auto referenceB = referencePath(snapshot.referenceTraceB,
                                              snapshot.referenceTraceBSize);
        graphics.setColour(accent.withAlpha(0.30f));
        if (!referenceA.isEmpty())
            graphics.strokePath(referenceA, juce::PathStrokeType(1.15f));
        graphics.setColour(V2::simpleColour(V2::SimpleColourRole::focus, this).withAlpha(0.34f));
        if (!referenceB.isEmpty())
            graphics.strokePath(referenceB, juce::PathStrokeType(1.15f));

        juce::Path transfer;
        transfer.startNewSubPath(pointFor(snapshot.primaryTrace[0]));
        for (std::size_t index = 1; index < snapshot.primaryTraceSize; ++index)
            transfer.lineTo(pointFor(snapshot.primaryTrace[index]));
        juce::Path body(transfer);
        body.lineTo(static_cast<float>(graph.getRight()), baseline);
        body.lineTo(static_cast<float>(graph.getX()), baseline);
        body.closeSubPath();
        graphics.setColour(accent.withAlpha(0.075f));
        graphics.fillPath(body);
        graphics.setColour(accent);
        graphics.strokePath(transfer, juce::PathStrokeType(2.4f,
            juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void paintRouting(juce::Graphics& graphics, juce::Rectangle<int> graph,
                      juce::Colour text, juce::Colour secondary, juce::Colour accent)
    {
        const float y = static_cast<float>(graph.getCentreY());
        const std::array<float, 3> x {
            static_cast<float>(graph.getX()) + graph.getWidth() * 0.22f,
            static_cast<float>(graph.getX()) + graph.getWidth() * 0.50f,
            static_cast<float>(graph.getX()) + graph.getWidth() * 0.78f
        };
        auto connect = [&] (int first, int second)
        {
            graphics.drawLine(x[static_cast<std::size_t>(first)] + 9.0f, y,
                              x[static_cast<std::size_t>(second)] - 9.0f, y, 1.2f);
        };
        graphics.setColour(secondary);
        if (snapshot.topologyIndex == 0) { connect(0, 1); connect(1, 2); }
        else if (snapshot.topologyIndex == 2) connect(0, 1);
        else if (snapshot.topologyIndex == 3) connect(1, 2);
        else if (snapshot.topologyIndex == 4) connect(1, 2);
        else if (snapshot.topologyIndex == 5) connect(0, 1);

        constexpr char labels[] = { 'A', 'B', 'C' };
        for (std::size_t index = 0; index < x.size(); ++index)
        {
            const auto node = juce::Rectangle<float>(x[index] - 8.0f, y - 8.0f, 16.0f, 16.0f);
            graphics.setColour(snapshot.loaderActive[index] ? accent.withAlpha(0.14f)
                                                            : secondary.withAlpha(0.06f));
            graphics.fillEllipse(node);
            graphics.setColour(snapshot.loaderActive[index] ? accent : secondary);
            graphics.drawEllipse(node, 1.4f);
            graphics.setColour(text);
            graphics.drawText(juce::String::charToString(labels[index]), node.toNearestInt(),
                              juce::Justification::centred, false);
        }
    }

    LoaderSignatureSnapshot snapshot;
    HeaderToggleButton enableButton { "Loader enable", "ENABLE" };
    HeaderToggleButton headerAccessoryButton { "Loader header accessory", "" };
    ScopeStepButton previousScope;
    ScopeStepButton nextScope;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enableAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> headerAccessoryAttachment;
    float inputLevel = 0.0f;
    float outputLevel = 0.0f;
    float inputPeak = 0.0f;
    float outputPeak = 0.0f;
    int inputHoldFrames = 0;
    int outputHoldFrames = 0;
    bool inputClipped = false;
    bool outputClipped = false;
    bool assetDropTarget = false;
    bool graphActivationEnabled = false;
};

class LoaderEditorHost::Impl
{
    struct DirectGroup
    {
        std::unique_ptr<juce::Label> label;
        std::vector<V2::SimpleDescriptorControl*> controls;
        bool showLabel = false;
    };

public:
    Impl(LoaderEditorHost& host,
         const LoaderPluginDefinition& source,
         std::unique_ptr<LoaderJuceBackend> adapter,
         std::unique_ptr<V2::SimpleAuxiliaryWorkspace> workspace,
         std::unique_ptr<V2::SimpleAuxiliaryWorkspace> graphWorkspace)
        : owner(host), definition(source), backend(std::move(adapter)),
          auxiliaryWorkspace(std::move(workspace)),
          signatureWorkspace(std::move(graphWorkspace))
    {
        jassert(backend != nullptr);
        jassert(!hasValidationErrors(validateDefinition(definition)));
        owner.setComponentID("loader-editor");

        globalSettings = settingsStore.load();
        updateAppearance();
        owner.setLookAndFeel(&lookAndFeel);
        presetManager = std::make_unique<V2::TRPresetManager>(
            definition.product, definition.preset, *backend);

        brand.setText(definition.product.displayName, juce::dontSendNotification);
        brand.setComponentID("product-name");
        brand.setBorderSize({});
        brand.setFont(V2::simpleFont(defaultLoaderTokens().type.pluginMark, true));
        owner.addAndMakeVisible(brand);

        version.setText("v" + juce::String(definition.product.version), juce::dontSendNotification);
        version.setComponentID("product-version");
        version.setBorderSize({});
        version.setFont(V2::simpleTechnicalFont(defaultLoaderTokens().type.contextualChip));
        owner.addAndMakeVisible(version);

        preset.setButtonText("DEFAULT");
        V2::EditorChrome::configure(preset, V2::HeaderAction::presets,
                                    [this] { openPresetBrowser(); });
        owner.addAndMakeVisible(preset);

        settings.setButtonText(juce::String::charToString(0x2699));
        V2::EditorChrome::configure(settings, V2::HeaderAction::settings,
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
                openPrompt(promptId, true);
            };
            auxiliaryWorkspace->setComponentID("auxiliary-workspace");
            V2::EditorChrome::configure(macrosButton, V2::HeaderAction::macros, [this]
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
            V2::EditorChrome::configure(matrixButton, V2::HeaderAction::matrix, [this]
            {
                if (surfaceCoordinator.auxiliaryVisible()
                    && activeWorkspace == auxiliaryWorkspace.get())
                {
                    closeAuxiliaryWorkspace();
                    return;
                }
                if (surfaceCoordinator.auxiliaryVisible()) closeAuxiliaryWorkspace(false);
                openAuxiliaryWorkspace();
            });
            owner.addAndMakeVisible(macrosButton);
            owner.addAndMakeVisible(matrixButton);
            owner.addChildComponent(*auxiliaryWorkspace);
        }
        if (signatureWorkspace != nullptr)
        {
            signatureWorkspace->onCloseRequested = [this] { closeAuxiliaryWorkspace(); };
            signatureWorkspace->onPromptRequested = [this](const std::string& promptId)
            {
                openPrompt(promptId, true);
            };
            signatureWorkspace->setComponentID("signature-workspace");
            owner.addChildComponent(*signatureWorkspace);
        }

        owner.addAndMakeVisible(macroPanel);
        macroPanel.setVisible(false);

        constexpr std::array<const char*, 2> modeLabels { "MAIN", "I/O" };
        for (int index = 0; index < 2; ++index)
        {
            auto tab = std::make_unique<juce::TextButton>(modeLabels[static_cast<std::size_t>(index)]);
            tab->setComponentID(index == 0 ? "task-tab-main" : "task-tab-i-o");
            tab->onClick = [this, index]
            {
                selectTask(index == 0 ? V2::TaskId::core : V2::TaskId::io);
            };
            owner.addAndMakeVisible(*tab);
            taskTabs.push_back(std::move(tab));
        }

        signatureView.onScopeDelta = [this](int delta) { moveLoaderScope(delta); };
        signatureView.onGraphActivate = [this] { openSignatureWorkspace(); };
        globalScopeDock.onScopeChanged = [this](ScopeId) { openGlobalConsole(); };
        globalScopeDock.onMoveToLoader = [this](ScopeId scope)
        {
            selectScope(scope);
        };
        owner.addAndMakeVisible(globalScopeDock);
        owner.addAndMakeVisible(signatureView);

        pageViewport.setViewedComponent(&pageContent, false);
        pageContent.setComponentID("loader-task-content");
        pageViewport.setComponentID("loader-task-viewport");
        pageViewport.setScrollBarsShown(true, false);
        pageViewport.setScrollBarThickness(defaultLoaderTokens().layout.scrollbarThickness);
        pageViewport.setWantsKeyboardFocus(false);
        owner.addAndMakeVisible(pageViewport);

        const auto state = backend->readLoaderUiInstanceState();
        selectedTask = state.selectedTask == V2::TaskId::io ? V2::TaskId::io
                                                             : V2::TaskId::core;
        selectedScope = state.selectedScope == ScopeId::global ? ScopeId::loaderA
                                                                : state.selectedScope;
    }

    ~Impl() { owner.setLookAndFeel(nullptr); }

    void initialise()
    {
        rebuildScopeView();
        rebuildMacros();
        rebuildPage();
        syncNavigation();
        updateConditions(false);
        layout();
        pageReady = true;
        restoreInitialSurface();
    }

    void selectTask(V2::TaskId task)
    {
        task = task == V2::TaskId::io ? V2::TaskId::io : V2::TaskId::core;
        if (task == selectedTask && pageReady) return;
        saveScrollPosition();
        closeDetail();
        selectedTask = task;
        rebuildPage();
        persistNavigation();
        syncNavigation();
        updateConditions(false);
        layout();
        restoreScrollPosition();
        owner.repaint();
        pageReady = true;
    }

    void selectScope(ScopeId scope)
    {
        if (scope == ScopeId::global)
        {
            openGlobalConsole();
            return;
        }
        if (scope == selectedScope && pageReady) return;
        saveScrollPosition();
        closeDetail();
        selectedScope = scope;
        rebuildScopeView();
        rebuildMacros();
        rebuildPage();
        persistNavigation();
        syncNavigation();
        updateConditions(false);
        layout();
        restoreScrollPosition();
        owner.repaint();
        pageReady = true;
    }

    void moveLoaderScope(int delta)
    {
        constexpr int loaderCount = 3;
        const int current = static_cast<int>(scopeIndex(selectedScope));
        const int next = (current + (delta < 0 ? -1 : 1) + loaderCount) % loaderCount;
        selectScope(scopeAt(static_cast<std::size_t>(next)));
    }

    void layout()
    {
        const auto& tokens = defaultLoaderTokens();
        if (!surfaceCoordinator.macrosVisible() && !surfaceCoordinator.auxiliaryVisible())
            userSize = { owner.getWidth(), owner.getHeight() };
        const int productWidth = surfaceCoordinator.macrosVisible()
                                     ? surfaceCoordinator.baseSize().x : owner.getWidth();
        const auto plan = computeLoaderLayout(productWidth, owner.getHeight(), tokens);
        if (surfaceCoordinator.macrosVisible())
        {
            macroPanel.setVisible(true);
            macroPanel.setBounds(productWidth, 0, V2::SimpleMacroPanel::canonicalWidth,
                                 owner.getHeight());
            macroPanel.toFront(false);
        }
        else
            macroPanel.setVisible(false);
        brand.setBounds(20, 7, 210, 40);
        version.setBounds(151, 18, 70, 24);
        settings.setBounds(productWidth - 52, 10, 32, 34);
        matrixButton.setBounds(productWidth - 88, 10, 32, 34);
        macrosButton.setBounds(productWidth - 124, 10, 32, 34);
        preset.setBounds(productWidth - 248, 10, 120, 34);

        constexpr int taskGap = 4;
        const int taskWidth = (plan.taskTabs.width - taskGap) / 2;
        int taskX = plan.taskTabs.x;
        for (auto& tab : taskTabs)
        {
            tab->setBounds(taskX, plan.taskTabs.y, taskWidth, plan.taskTabs.height);
            taskX += taskWidth + taskGap;
        }

        globalScopeDock.setBounds(plan.globalDock.x, plan.globalDock.y,
                                  plan.globalDock.width, plan.globalDock.height);
        signatureView.setBounds(plan.signature.x, plan.signature.y,
                                plan.signature.width, plan.signature.height);

        std::vector<V2::SimpleDescriptorControl*> visibleMacros;
        visibleMacros.reserve(macros.size());
        for (auto& macro : macros)
            if (macro->isVisible()) visibleMacros.push_back(macro.get());

        const float firstCentre = static_cast<float>(plan.macroDeck.x + tokens.layout.macroSideMargin)
                                  + tokens.layout.macroDiameter * 0.5f;
        const float lastCentre = static_cast<float>(plan.macroDeck.x + plan.macroDeck.width
                                                     - tokens.layout.macroSideMargin)
                                 - tokens.layout.macroDiameter * 0.5f;
        const float step = visibleMacros.size() > 1
                               ? (lastCentre - firstCentre) / static_cast<float>(visibleMacros.size() - 1)
                               : 0.0f;
        for (std::size_t index = 0; index < visibleMacros.size(); ++index)
        {
            const int centre = visibleMacros.size() == 1
                                   ? plan.macroDeck.x + plan.macroDeck.width / 2
                                   : static_cast<int>(std::lround(
                                         firstCentre + step * static_cast<float>(index)));
            visibleMacros[index]->setBounds(centre - tokens.layout.macroSlotWidth / 2,
                                            tokens.layout.macroY,
                                            tokens.layout.macroSlotWidth,
                                            tokens.layout.macroDiameter + 42);
        }

        if (!fixedActions.empty())
        {
            const int totalGap = tokens.layout.fixedActionGap
                                 * (static_cast<int>(fixedActions.size()) - 1);
            const int actionWidth = (plan.content.width - totalGap)
                                    / static_cast<int>(fixedActions.size());
            int x = plan.content.x;
            for (auto& action : fixedActions)
            {
                action->setBounds(x, tokens.layout.rowsY, actionWidth,
                                  tokens.layout.fixedActionHeight);
                x += actionWidth + tokens.layout.fixedActionGap;
            }
        }

        const int viewportY = fixedActions.empty()
                                  ? tokens.layout.rowsY
                                  : tokens.layout.rowsY + tokens.layout.fixedActionHeight
                                        + tokens.layout.fixedActionGap;
        pageViewport.setBounds(plan.content.x, viewportY,
                               plan.content.width,
                               juce::jmax(0, plan.content.y + plan.content.height - viewportY));
        layoutPageContent();

        if (detailPanel != nullptr) detailPanel->setBounds(owner.getLocalBounds());
        if (presetBrowser != nullptr) presetBrowser->setBounds(owner.getLocalBounds());
        if (settingsPanel != nullptr) settingsPanel->setBounds(owner.getLocalBounds());
        if (auxiliaryWorkspace != nullptr)
            auxiliaryWorkspace->setBounds(0, 52, owner.getWidth(),
                                           juce::jmax(0, owner.getHeight() - 52));
        if (signatureWorkspace != nullptr)
            signatureWorkspace->setBounds(0, 52, owner.getWidth(),
                                           juce::jmax(0, owner.getHeight() - 52));
        if (activeWorkspace != nullptr && surfaceCoordinator.auxiliaryVisible())
        {
            const auto guide = activeWorkspace->getX()
                             + activeWorkspace->primaryHeaderActionGuideX();
            if (guide >= 0 && guide < preset.getRight())
                preset.setBounds(guide, preset.getY(), preset.getRight() - guide,
                                 preset.getHeight());
        }
    }

    void paint(juce::Graphics& graphics)
    {
        graphics.fillAll(V2::simpleColour(V2::SimpleColourRole::background, &owner));
        graphics.setColour(V2::simpleColour(V2::SimpleColourRole::text, &owner));
        graphics.drawRect(owner.getLocalBounds(), 1);
    }

    void updateConditions(bool relayoutOnVisibilityChange = true)
    {
        backend->prepareForUiRefresh();
        backend->updateParameterSnapshot(snapshotCache);
        bool visibilityChanged = false;
        const auto updateResolvedTask = [&](V2::TaskId task)
        {
            for (const auto& state : V2::resolvePage(scopeView, task, snapshotCache))
            {
                const auto found = controlsById.find(state.controlId);
                if (found == controlsById.end()) continue;
                visibilityChanged = visibilityChanged || found->second->isVisible() != state.visible;
                found->second->setVisible(state.visible);
                found->second->setEnabled(
                    state.enabled
                    && backend->isControlAvailable(found->second->spec.controlId,
                                                    found->second->activeParameterId()));
            }
        };
        if (selectedTask == V2::TaskId::io)
            updateResolvedTask(V2::TaskId::io);
        else
            for (const auto task : { V2::TaskId::core, V2::TaskId::shape, V2::TaskId::control })
                updateResolvedTask(task);
        if (const auto* scope = activeScope(); scope != nullptr && !scope->headerAccessories.empty())
        {
            const auto& accessory = scope->headerAccessories.front();
            const bool visible = std::all_of(accessory.visibleWhen.begin(), accessory.visibleWhen.end(),
                                             [&](const auto& condition)
                                             {
                                                 return V2::evaluateCondition(condition, snapshotCache);
                                             });
            signatureView.setHeaderAccessoryVisible(visible);
        }
        else
            signatureView.setHeaderAccessoryVisible(false);
        if (visibilityChanged && relayoutOnVisibilityChange) layout();
        for (auto& item : macros) item->refresh();
        for (auto& item : fixedActions) item->refresh();
        for (auto& item : rows) item->refresh();
        if (detailPanel != nullptr) detailPanel->refresh(snapshotCache);

        const auto statuses = backend->scopeStatuses();
        globalScopeDock.setStatus(statuses[scopeIndex(ScopeId::global)]);
        signatureView.setSnapshot(backend->signatureSnapshot(selectedScope));
        const auto loader = selectedScope == ScopeId::global
                                ? -1 : static_cast<int>(scopeIndex(selectedScope));
        signatureView.setGraphActivationEnabled(signatureWorkspace != nullptr
            && signatureWorkspace->canOpenContext(loader));
        signatureView.setMeterLevels(backend->inputMeterPeak(), backend->outputMeterPeak());
        if (presetManager != nullptr && presetPollCountdown-- == 0)
        {
            presetPollCountdown = 3;
            auto text = presetManager->currentName().toUpperCase();
            if (presetManager->isModified(snapshotCache, backend->readMusicalState())) text += " *";
            if (preset.getButtonText() != text) preset.setButtonText(text);
        }
        enforceAuxiliaryWorkspacePresentation();
    }

    void enforceAuxiliaryWorkspacePresentation()
    {
        if (!surfaceCoordinator.auxiliaryVisible() || activeWorkspace == nullptr) return;

        bool corrected = false;
        for (const auto& [component, wasVisible] : productSurfaceVisibility)
        {
            juce::ignoreUnused(wasVisible);
            if (component == nullptr || !component->isVisible()) continue;
            component->setVisible(false);
            corrected = true;
        }

        if (!activeWorkspace->isVisible())
        {
            activeWorkspace->setVisible(true);
            corrected = true;
        }

        if (!corrected) return;
        activeWorkspace->toFront(false);
        layout();
        owner.repaint();
    }

    bool isInterestedInFileDrag(const juce::StringArray& files) const
    {
        for (const auto scope : { ScopeId::loaderA, ScopeId::loaderB, ScopeId::loaderC })
            if (backend->canAcceptAssetDrop(scope, files)) return true;
        return false;
    }

    void updateFileDrag(const juce::StringArray& files, int x, int y)
    {
        const auto target = dropScopeAt({ x, y });
        signatureView.setAssetDropTarget(target.has_value()
                                         && backend->canAcceptAssetDrop(*target, files));
    }

    void clearFileDrag() { signatureView.setAssetDropTarget(false); }

    void dropFiles(const juce::StringArray& files, int x, int y)
    {
        const auto target = dropScopeAt({ x, y });
        clearFileDrag();
        if (!target.has_value() || !backend->canAcceptAssetDrop(*target, files)) return;
        if (backend->loadDroppedAsset(*target, files))
        {
            selectScope(*target);
            updateConditions();
        }
    }

private:
    std::optional<ScopeId> dropScopeAt(juce::Point<int> point) const
    {
        juce::ignoreUnused(point);
        return std::optional<ScopeId>(selectedScope);
    }

    V2::SimpleControlCallbacks routes()
    {
        juce::Component::SafePointer<LoaderEditorHost> safeOwner(&owner);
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
                if (safeOwner != nullptr) revealControl(control);
            }
        };
    }

    const ScopeSpec* activeScope() const
    {
        const auto found = std::find_if(definition.scopes.begin(), definition.scopes.end(),
                                        [&](const auto& item)
                                        {
                                            return item.scopeId == selectedScope;
                                        });
        return found == definition.scopes.end() ? nullptr : &*found;
    }

    const V2::SimplePageSpec* pageFor(const ScopeSpec& scope, V2::TaskId task) const
    {
        const auto found = std::find_if(scope.pages.begin(), scope.pages.end(),
                                        [&](const auto& page)
                                        {
                                            return page.taskId == task;
                                        });
        return found == scope.pages.end() ? nullptr : &*found;
    }

    void rebuildScopeView()
    {
        scopeView = {};
        scopeView.product = definition.product;
        scopeView.parameters = definition.parameters;
        scopeView.prompts = definition.prompts;
        scopeView.inspectors = definition.inspectors;
        scopeView.preset = definition.preset;
        if (const auto* scope = activeScope())
        {
            scopeView.macros = scope->macros;
            scopeView.pages = scope->pages;
            signatureView.setEnableParameter(backend->parameters(), scope->enableParameterId);
            signatureView.setHeaderAccessoryParameter(
                backend->parameters(),
                scope->headerAccessories.empty() ? nullptr : &scope->headerAccessories.front());
        }
        else
        {
            signatureView.setEnableParameter(backend->parameters(), {});
            signatureView.setHeaderAccessoryParameter(backend->parameters(), nullptr);
        }
    }

    void rebuildMacros()
    {
        macros.clear();
        controlsById.clear();
        if (const auto* scope = activeScope())
            for (const auto& spec : scope->macros)
            {
                auto callbacks = routes();
                callbacks.openPrompt = {};
                auto item = std::make_unique<V2::SimpleDescriptorControl>(
                    spec, *backend, V2::ControlPresentation::macro, std::move(callbacks));
                item->setMacroDiameter(defaultLoaderTokens().layout.macroDiameter);
                controlsById.emplace(spec.controlId, item.get());
                owner.addAndMakeVisible(*item);
                macros.push_back(std::move(item));
            }
    }

    void rebuildPage()
    {
        rows.clear();
        groups.clear();
        fixedActions.clear();
        controlsById.clear();
        for (auto& macro : macros)
            controlsById.emplace(macro->spec.controlId, macro.get());
        const auto* scope = activeScope();
        if (scope == nullptr) return;
        if (selectedTask == V2::TaskId::io)
        {
            if (const auto* page = pageFor(*scope, V2::TaskId::io)) buildRows(*page, true);
            return;
        }
        for (const auto task : { V2::TaskId::core, V2::TaskId::shape, V2::TaskId::control })
            if (const auto* page = pageFor(*scope, task)) buildRows(*page, false);
    }

    void addInlineGroup(const std::vector<V2::SimpleControlSpec>& specs,
                        const std::string& label = {}, bool showLabel = false)
    {
        if (specs.empty()) return;
        DirectGroup group;
        group.showLabel = showLabel;
        group.label = std::make_unique<juce::Label>();
        group.label->setText(label, juce::dontSendNotification);
        group.label->setBorderSize({});
        group.label->setFont(V2::simpleTechnicalFont(defaultLoaderTokens().type.auxiliary, true));
        group.label->setColour(juce::Label::textColourId,
                               V2::simpleColour(V2::SimpleColourRole::secondaryText, &owner));
        pageContent.addAndMakeVisible(*group.label);
        for (const auto& spec : specs)
        {
            auto item = std::make_unique<V2::SimpleDescriptorControl>(
                spec, *backend, V2::ControlPresentation::row, routes());
            auto* pointer = item.get();
            controlsById.emplace(spec.controlId, pointer);
            pageContent.addAndMakeVisible(*item);
            rows.push_back(std::move(item));
            group.controls.push_back(pointer);
        }
        groups.push_back(std::move(group));
    }

    void buildRows(const V2::SimplePageSpec& page, bool pinFixedActions)
    {
        if (pinFixedActions)
            for (const auto& spec : page.fixedActions)
            {
                auto item = std::make_unique<V2::SimpleDescriptorControl>(
                    spec, *backend, V2::ControlPresentation::row, routes());
                controlsById.emplace(spec.controlId, item.get());
                owner.addAndMakeVisible(*item);
                fixedActions.push_back(std::move(item));
            }
        else
            addInlineGroup(page.fixedActions);

        for (const auto& groupSpec : page.groups)
            addInlineGroup(groupSpec.controls, groupSpec.label,
                           groupSpec.labelVisibility == V2::GroupLabelVisibility::visible);
    }

    void layoutPageContent()
    {
        const auto& layoutTokens = defaultLoaderTokens().layout;
        const int width = juce::jmax(100, pageViewport.getWidth()
                                            - layoutTokens.scrollbarThickness
                                            - layoutTokens.viewportRightGap);
        int y = 0;
        for (auto& group : groups)
        {
            const bool anyVisible = std::any_of(group.controls.begin(), group.controls.end(),
                                                [](const auto* item) { return item->isVisible(); });
            group.label->setVisible(group.showLabel && anyVisible);
            if (!anyVisible) continue;
            if (group.showLabel)
            {
                group.label->setBounds(0, y, width, 20);
                y += 20;
            }
            for (auto* item : group.controls)
            {
                if (!item->isVisible()) continue;
                item->setBounds(0, y, width, layoutTokens.rowHeight);
                y += layoutTokens.rowHeight;
            }
            if (group.showLabel) y += 6;
        }
        pageContent.setSize(width, juce::jmax(pageViewport.getHeight(), y));
    }

    void revealControl(juce::Component& control)
    {
        if (!pageContent.isParentOf(&control)) return;
        const auto bounds = pageContent.getLocalArea(&control, control.getLocalBounds());
        const int top = pageViewport.getViewPositionY();
        const int bottom = top + pageViewport.getViewHeight();
        if (bounds.getY() < top)
            pageViewport.setViewPosition(0, juce::jmax(0, bounds.getY() - 4));
        else if (bounds.getBottom() > bottom)
            pageViewport.setViewPosition(0, bounds.getBottom() - pageViewport.getViewHeight() + 4);
    }

    void openInspector(const std::string& id)
    {
        const auto found = std::find_if(definition.inspectors.begin(), definition.inspectors.end(),
                                        [&](const auto& item) { return item.inspectorId == id; });
        if (found != definition.inspectors.end()) openPanel(found->title, found->groups);
    }

    void openPrompt(const std::string& id, bool aggregatedContext = false)
    {
        const auto found = std::find_if(definition.prompts.begin(), definition.prompts.end(),
                                        [&](const auto& item) { return item.promptId == id; });
        if (found == definition.prompts.end()) return;
        V2::SimpleGroupSpec group;
        group.groupId = found->promptId;
        group.label = "PARAMETERS";
        group.nestingDepth = 1;
        group.controls = found->controls.empty() ? promptControls(*found) : found->controls;
        auto visibleTitle = juce::String(found->title);
        if (!aggregatedContext)
        {
            const auto suffix = " " + juce::String(scopeName(selectedScope));
            if (visibleTitle.endsWithIgnoreCase(suffix))
                visibleTitle = visibleTitle.dropLastCharacters(suffix.length());
        }
        openPanel(visibleTitle.toStdString(), { std::move(group) });
    }

    std::vector<V2::SimpleGroupSpec> globalConsoleGroups() const
    {
        const auto found = std::find_if(definition.scopes.begin(), definition.scopes.end(),
                                        [](const auto& scope)
                                        {
                                            return scope.scopeId == ScopeId::global;
                                        });
        if (found == definition.scopes.end()) return {};

        std::vector<V2::SimpleGroupSpec> result;
        auto append = [&](std::string id, std::string label,
                          std::vector<V2::SimpleControlSpec> controls)
        {
            if (controls.empty()) return;
            V2::SimpleGroupSpec group;
            group.groupId = std::move(id);
            group.label = std::move(label);
            group.labelVisibility = V2::GroupLabelVisibility::visible;
            group.nestingDepth = 1;
            group.controls = std::move(controls);
            result.push_back(std::move(group));
        };
        auto pageControls = [&](V2::TaskId task, bool includeFixed)
        {
            std::vector<V2::SimpleControlSpec> controls;
            if (const auto* page = pageFor(*found, task))
            {
                if (includeFixed)
                    controls.insert(controls.end(), page->fixedActions.begin(), page->fixedActions.end());
                for (const auto& group : page->groups)
                    controls.insert(controls.end(), group.controls.begin(), group.controls.end());
            }
            return controls;
        };

        auto level = found->macros;
        const auto core = pageControls(V2::TaskId::core, true);
        level.insert(level.end(), core.begin(), core.end());
        append("global-level-quality", "LEVEL / QUALITY", std::move(level));
        append("global-colour", "COLOR / MATCH", pageControls(V2::TaskId::shape, true));
        append("global-alignment", "ALIGNMENT", pageControls(V2::TaskId::control, true));
        append("global-routing-safety", "ROUTING / SAFETY", pageControls(V2::TaskId::io, true));
        return result;
    }

    void openGlobalConsole()
    {
        const auto panelGroups = globalConsoleGroups();
        if (panelGroups.empty()) return;
        openPanel("GLOBAL", panelGroups, V2::SimpleDetailPanelLayout::editorInset,
                  defaultLoaderTokens().layout.globalConsoleInset);
        globalConsoleOpen = true;
        syncNavigation();
    }

    std::vector<V2::SimpleControlSpec> promptControls(const V2::SimplePromptSpec& prompt) const
    {
        std::vector<V2::SimpleControlSpec> controls;
        for (const auto& id : prompt.parameterIds)
        {
            V2::SimpleControlSpec control;
            control.controlId = "prompt-" + id;
            control.parameterId = id;
            control.tooltip = id;
            if (const auto* parameterSpec = findParameter(definition, id))
                control.domain = parameterSpec->domain;
            if (auto* parameter = backend->parameters().getParameter(id))
            {
                control.label = parameter->getName(32).toUpperCase().toStdString();
                control.tooltip = parameter->getName(64).toStdString();
                control.role = parameter->isBoolean()
                                   ? V2::ControlRole::toggle
                                   : (parameter->isDiscrete() ? V2::ControlRole::choice
                                                              : V2::ControlRole::knob);
            }
            else
            {
                control.label = juce::String(id).replaceCharacter('_', ' ').toUpperCase().toStdString();
            }
            controls.push_back(std::move(control));
        }
        return controls;
    }

    void openPanel(const std::string& title, std::vector<V2::SimpleGroupSpec> panelGroups,
                   V2::SimpleDetailPanelLayout panelLayout = V2::SimpleDetailPanelLayout::contentSized,
                   int panelInset = 20)
    {
        closeOverlays();
        closeDetail();
        juce::Component::SafePointer<LoaderEditorHost> safeOwner(&owner);
        detailPanel = std::make_unique<V2::SimpleDetailPanel>(
            *backend, title, std::move(panelGroups), routes(), [this, safeOwner]
            {
                juce::MessageManager::callAsync([this, safeOwner]
                {
                    if (safeOwner != nullptr) closeDetail();
                });
            }, panelLayout, panelInset);
        owner.addAndMakeVisible(*detailPanel);
        detailPanel->setBounds(owner.getLocalBounds());
        detailPanel->refresh(snapshotCache);
        detailPanel->toFront(true);
        detailPanel->grabKeyboardFocus();
    }

    void closeDetail()
    {
        detailPanel.reset();
        if (globalConsoleOpen)
        {
            globalConsoleOpen = false;
            globalScopeDock.setSelectedScope(selectedScope);
            globalScopeDock.grabKeyboardFocus();
        }
    }

    void openPresetBrowser()
    {
        closeDetail();
        closeOverlays();
        juce::Component::SafePointer<LoaderEditorHost> safeOwner(&owner);
        presetBrowser = std::make_unique<V2::SimplePresetBrowser>(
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
        juce::Component::SafePointer<LoaderEditorHost> safeOwner(&owner);
        settingsPanel = std::make_unique<V2::SimpleSettingsPanel>(
            globalSettings, definition.product.supportUrl,
            [this, safeOwner](const V2::GlobalSettings& preview)
            {
                if (safeOwner == nullptr) return;
                setAppearanceFrom(preview);
                owner.sendLookAndFeelChange();
                owner.repaint();
            },
            [this, safeOwner](const V2::GlobalSettings& accepted)
            {
                if (safeOwner == nullptr) return;
                globalSettings = accepted;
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
        owner.setSize(baseSize.x + V2::SimpleMacroPanel::canonicalWidth, baseSize.y);
        layout();
        macroPanel.toFront(false);
        owner.repaint();
        persistSurface(V2::UiSurface::mainWithMacros);
    }

    void hideMacroPanel()
    {
        const auto fallback = juce::Point<int> { defaultLoaderTokens().layout.canonicalWidth,
                                                 defaultLoaderTokens().layout.canonicalHeight };
        const auto restore = surfaceCoordinator.hideMacros(fallback);
        if (restore.x <= 0 || restore.y <= 0) return;
        macroPanel.setVisible(false);
        macrosButton.setToggleState(false, juce::dontSendNotification);
        matrixButton.setToggleState(false, juce::dontSendNotification);
        owner.setSize(restore.x, restore.y);
        layout();
        owner.repaint();
        persistSurface(V2::UiSurface::main);
    }

    void openAuxiliaryWorkspace(int macroToFocus = -1)
    {
        if (auxiliaryWorkspace == nullptr
            || !surfaceCoordinator.openAuxiliary({ owner.getWidth(), owner.getHeight() })) return;
        closeOverlays();
        closeDetail();
        macroPanel.setVisible(false);
        activeWorkspace = auxiliaryWorkspace.get();
        setProductSurfaceVisible(false);
        macrosButton.setToggleState(false, juce::dontSendNotification);
        matrixButton.setToggleState(true, juce::dontSendNotification);
        persistSurface(V2::UiSurface::matrix);

        const auto requested = activeWorkspace->preferredEditorSize();
        if (requested.x > 0 && requested.y > 0
            && requested != juce::Point<int> { owner.getWidth(), owner.getHeight() })
            owner.setSize(requested.x, requested.y);

        activeWorkspace->setVisible(true);
        activeWorkspace->refreshWorkspace();
        if (macroToFocus >= 0) activeWorkspace->focusMacro(macroToFocus);
        activeWorkspace->toFront(true);
        activeWorkspace->grabKeyboardFocus();
        layout();
    }

    void openSignatureWorkspace()
    {
        if (signatureWorkspace == nullptr || surfaceCoordinator.auxiliaryVisible()
            || selectedScope == ScopeId::global)
            return;
        const auto loader = static_cast<int>(scopeIndex(selectedScope));
        if (!signatureWorkspace->canOpenContext(loader)
            || !signatureWorkspace->beginContext(loader))
            return;
        if (!surfaceCoordinator.openAuxiliary({ owner.getWidth(), owner.getHeight() }))
            return;
        closeOverlays();
        closeDetail();
        macroPanel.setVisible(false);
        activeWorkspace = signatureWorkspace.get();
        setProductSurfaceVisible(false);
        macrosButton.setToggleState(false, juce::dontSendNotification);
        matrixButton.setToggleState(false, juce::dontSendNotification);
        const auto requested = activeWorkspace->preferredEditorSize();
        if (requested.x > 0 && requested.y > 0
            && requested != juce::Point<int> { owner.getWidth(), owner.getHeight() })
            owner.setSize(requested.x, requested.y);
        activeWorkspace->setVisible(true);
        activeWorkspace->refreshWorkspace();
        activeWorkspace->toFront(true);
        activeWorkspace->grabKeyboardFocus();
        layout();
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
            for (auto& tab : taskTabs) capture(tab.get());
            capture(&globalScopeDock);
            capture(&signatureView);
            for (auto& macro : macros) capture(macro.get());
            for (auto& action : fixedActions) capture(action.get());
            capture(&pageViewport);
            return;
        }

        for (const auto& [component, wasVisible] : productSurfaceVisibility)
            if (component != nullptr) component->setVisible(wasVisible);
        productSurfaceVisibility.clear();
    }

    void closeAuxiliaryWorkspace(bool restorePreviousSurface = true)
    {
        if (activeWorkspace == nullptr || !surfaceCoordinator.auxiliaryVisible()) return;
        const auto result = surfaceCoordinator.closeAuxiliary(
            restorePreviousSurface,
            { defaultLoaderTokens().layout.canonicalWidth,
              defaultLoaderTokens().layout.canonicalHeight });
        macroPanel.setVisible(false);
        macrosButton.setToggleState(false, juce::dontSendNotification);
        matrixButton.setToggleState(false, juce::dontSendNotification);
        activeWorkspace->setVisible(false);
        activeWorkspace = nullptr;
        setProductSurfaceVisible(true);
        if (result.restoreSize.x > 0 && result.restoreSize.y > 0)
            owner.setSize(result.restoreSize.x, result.restoreSize.y);
        layout();
        if (result.reopenMacros)
            showMacroPanel();
        else
            persistSurface(V2::UiSurface::main);
    }

    void persistSurface(V2::UiSurface surface)
    {
        auto state = backend->readLoaderUiInstanceState();
        state.surface = surface;
        backend->writeLoaderUiInstanceState(state);
    }

    void restoreInitialSurface()
    {
        const auto surface = backend->readLoaderUiInstanceState().surface;
        if (surface == V2::UiSurface::mainWithMacros)
            showMacroPanel();
        else if (surface == V2::UiSurface::matrix)
            openAuxiliaryWorkspace();
        else
            persistSurface(V2::UiSurface::main);
    }

    void updateAppearance() { setAppearanceFrom(globalSettings); }

    void setAppearanceFrom(const V2::GlobalSettings& settingsValue)
    {
        appearance.style = settingsValue.style;
        appearance.motion = V2::MotionIntensity::full;
        appearance.paletteId = "base";
        appearance.visualResponse = !systemReducedMotion();
        if (!appearance.visualResponse) appearance.motion = V2::MotionIntensity::off;
        lookAndFeel.setAppearance(appearance);
        version.setColour(juce::Label::textColourId,
                          V2::simpleColour(V2::SimpleColourRole::secondaryText, &owner));
    }

    std::size_t navigationIndex() const noexcept
    {
        return scopeIndex(selectedScope) * 2 + (selectedTask == V2::TaskId::io ? 1u : 0u);
    }

    void saveScrollPosition()
    {
        if (pageReady) scrollPositions[navigationIndex()] = pageViewport.getViewPositionY();
    }

    void restoreScrollPosition()
    {
        pageViewport.setViewPosition(0, scrollPositions[navigationIndex()]);
    }

    void persistNavigation()
    {
        auto state = backend->readLoaderUiInstanceState();
        state.selectedTask = selectedTask;
        state.selectedScope = selectedScope;
        backend->writeLoaderUiInstanceState(state);
    }

    void syncNavigation()
    {
        for (int index = 0; index < 2; ++index)
            taskTabs[static_cast<std::size_t>(index)]->setToggleState(
                index == (selectedTask == V2::TaskId::io ? 1 : 0), juce::dontSendNotification);
        globalScopeDock.setSelectedScope(globalConsoleOpen ? ScopeId::global : selectedScope);
        const auto statuses = backend->scopeStatuses();
        globalScopeDock.setStatus(statuses[scopeIndex(ScopeId::global)]);
    }

    LoaderEditorHost& owner;
    const LoaderPluginDefinition& definition;
    std::unique_ptr<LoaderJuceBackend> backend;
    V2::SimplePluginDefinition scopeView;
    V2::SimpleGlobalSettings settingsStore;
    V2::GlobalSettings globalSettings;
    V2::SimpleV2LookAndFeel lookAndFeel;
    V2::EffectiveAppearance appearance;
    std::unique_ptr<V2::TRPresetManager> presetManager;
    juce::Label brand;
    juce::Label version;
    juce::TextButton preset;
    juce::TextButton settings;
    Modulation::UI::ModulationHeaderButton macrosButton;
    Modulation::UI::ModulationHeaderButton matrixButton {
        Modulation::UI::ModulationHeaderButton::Action::matrix
    };
    std::vector<std::unique_ptr<juce::TextButton>> taskTabs;
    LoaderGlobalScopeDock globalScopeDock;
    LoaderSignatureView signatureView;
    std::vector<std::unique_ptr<V2::SimpleDescriptorControl>> macros;
    std::vector<std::unique_ptr<V2::SimpleDescriptorControl>> fixedActions;
    juce::Viewport pageViewport;
    juce::Component pageContent;
    std::vector<std::unique_ptr<V2::SimpleDescriptorControl>> rows;
    std::vector<DirectGroup> groups;
    std::array<int, 6> scrollPositions {};
    bool pageReady = false;
    unsigned presetPollCountdown = 0;
    V2::ParameterSnapshot snapshotCache;
    std::unordered_map<std::string, V2::SimpleDescriptorControl*> controlsById;
    std::unique_ptr<V2::SimpleDetailPanel> detailPanel;
    std::unique_ptr<V2::SimplePresetBrowser> presetBrowser;
    std::unique_ptr<V2::SimpleSettingsPanel> settingsPanel;
    std::unique_ptr<V2::SimpleAuxiliaryWorkspace> auxiliaryWorkspace;
    std::unique_ptr<V2::SimpleAuxiliaryWorkspace> signatureWorkspace;
    V2::SimpleAuxiliaryWorkspace* activeWorkspace = nullptr;
    V2::EditorSurfaceCoordinator surfaceCoordinator;
    V2::SimpleMacroPanel macroPanel { *backend };
    juce::Point<int> userSize;
    std::vector<std::pair<juce::Component*, bool>> productSurfaceVisibility;
    bool globalConsoleOpen = false;
    V2::TaskId selectedTask = V2::TaskId::core;
    ScopeId selectedScope = ScopeId::loaderA;
};

LoaderEditorHost::LoaderEditorHost(juce::AudioProcessor& processor,
                                   const LoaderPluginDefinition& definition,
                                   std::unique_ptr<LoaderJuceBackend> backend,
                                   std::unique_ptr<V2::SimpleAuxiliaryWorkspace> auxiliaryWorkspace,
                                   std::unique_ptr<V2::SimpleAuxiliaryWorkspace> signatureWorkspace)
    : juce::AudioProcessorEditor(processor),
      impl(std::make_unique<Impl>(*this, definition, std::move(backend),
                                  std::move(auxiliaryWorkspace),
                                  std::move(signatureWorkspace)))
{
    setResizable(false, false);
    setSize(defaultLoaderTokens().layout.canonicalWidth,
            defaultLoaderTokens().layout.canonicalHeight);
    impl->initialise();
    startTimerHz(20);
}

LoaderEditorHost::~LoaderEditorHost() { stopTimer(); }
void LoaderEditorHost::paint(juce::Graphics& graphics) { impl->paint(graphics); }
void LoaderEditorHost::resized() { impl->layout(); }
void LoaderEditorHost::timerCallback() { impl->updateConditions(); }
bool LoaderEditorHost::isInterestedInFileDrag(const juce::StringArray& files)
{
    return impl->isInterestedInFileDrag(files);
}
void LoaderEditorHost::fileDragEnter(const juce::StringArray& files, int x, int y)
{
    impl->updateFileDrag(files, x, y);
}
void LoaderEditorHost::fileDragMove(const juce::StringArray& files, int x, int y)
{
    impl->updateFileDrag(files, x, y);
}
void LoaderEditorHost::fileDragExit(const juce::StringArray&) { impl->clearFileDrag(); }
void LoaderEditorHost::filesDropped(const juce::StringArray& files, int x, int y)
{
    impl->dropFiles(files, x, y);
}
}
