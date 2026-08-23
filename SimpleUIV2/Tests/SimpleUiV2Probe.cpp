#include "../TRSimpleUIV2.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace V2 = TR::SimpleUIV2;

namespace
{
void require(bool value, const std::string& message) { if (!value) throw std::runtime_error(message); }

const V2::ResolvedControl& resolved(const std::vector<V2::ResolvedControl>& items, const std::string& id)
{
    for (const auto& item : items) if (item.controlId == id) return item;
    throw std::runtime_error("Missing resolved control: " + id);
}

void verifyItems(const std::vector<V2::LayoutItem>& items, const V2::Bounds& parent)
{
    for (std::size_t i = 0; i < items.size(); ++i)
    {
        require(parent.contains(items[i].bounds) && !items[i].bounds.empty(), "Invalid bounds: " + items[i].id);
        for (std::size_t j = i + 1; j < items.size(); ++j)
            require(!items[i].bounds.intersects(items[j].bounds), "Overlap: " + items[i].id + "/" + items[j].id);
}

}

struct Binding final : V2::ParameterBinding
{
    explicit Binding(int& value) : count(value) { ++count; }
    ~Binding() override { --count; }
    int& count;
};
}

int main()
{
    try
    {
        static_assert(V2::TR_SHARED_UI_V2_API_VERSION == 0x00020024u);
        V2::SimpleControlSpec::CompositePairSpec alignmentPair;
        alignmentPair.firstParameterId = "align";
        alignmentPair.secondParameterId = "pdc";
        alignmentPair.firstLabel = "DRY/WET ALIGN";
        alignmentPair.secondLabel = "HOST COMP";
        require(V2::resolveCompositePairState(alignmentPair, 0.0, 0.0)
                    == V2::CompositePairState::firstChoice
                    && V2::resolveCompositePairState(alignmentPair, 1.0, 1.0)
                           == V2::CompositePairState::secondChoice
                    && V2::resolveCompositePairState(alignmentPair, 1.0, 0.0)
                           == V2::CompositePairState::mixed
                    && V2::resolveCompositePairState(alignmentPair, 0.0, 1.0)
                           == V2::CompositePairState::mixed
                    && V2::resolveCompositePairState(
                           alignmentPair, std::numeric_limits<double>::quiet_NaN(), 1.0)
                           == V2::CompositePairState::unavailable,
                "Composite-pair state resolution failed");
        const auto standardAlignment = V2::makeCompensatedAlignmentControl();
        require(standardAlignment.controlId == "compensated-alignment-control"
                    && standardAlignment.choiceLabels
                           == std::vector<std::string> { "LIVE", "COMPENSATED" }
                    && standardAlignment.compositePair.has_value()
                    && standardAlignment.compositePair->firstParameterId == "align"
                    && standardAlignment.compositePair->secondParameterId == "pdc",
                "Shared compensated-alignment control drifted");
        V2::SimpleControlSpec contextual;
        contextual.controlId = "contextual-value";
        contextual.parameterId = "band_1_value";
        contextual.parameterAlternatives = { "band_2_value", "band_3_value" };
        require(V2::resolveAllowedControlParameter(contextual, "band_2_value") == "band_2_value"
                    && V2::resolveAllowedControlParameter(contextual, "unknown") == "band_1_value"
                    && V2::resolveAllowedControlParameter(contextual, {}) == "band_1_value",
                "Contextual parameter allowlist resolution failed");
        V2::SimpleControlSpec remappedChoice;
        remappedChoice.controlId = "model";
        remappedChoice.role = V2::ControlRole::choice;
        remappedChoice.choiceLabels = { "A", "B", "C", "D" };
        remappedChoice.choiceValues = { 0.0, 3.0, 1.0, 2.0 };
        require(V2::hasChoiceValueRemap(remappedChoice)
                    && V2::choiceDisplayIndexForValue(remappedChoice, 3.0) == 1
                    && V2::choiceDisplayIndexForValue(remappedChoice, 1.0) == 2
                    && V2::choiceRawValueForDisplayIndex(remappedChoice, 3) == 2.0,
                "Choice display/raw remapping failed");
        auto invalidChoiceContract = V2::makeFixtureDefinition({});
        auto& invalidChoice = invalidChoiceContract.pages.front().groups.front().controls.front();
        invalidChoice.role = V2::ControlRole::choice;
        invalidChoice.choiceLabels = { "A", "B" };
        invalidChoice.choiceValues = { 0.0 };
        require(V2::hasValidationErrors(V2::validateDefinition(invalidChoiceContract)),
                "Incomplete choice value remapping was accepted");
        auto invalidContextContract = V2::makeFixtureDefinition({});
        auto& invalidContext = invalidContextContract.pages.front().groups.front().controls.front();
        invalidContext.parameterAlternatives = { invalidContext.parameterId, invalidContext.parameterId };
        require(V2::hasValidationErrors(V2::validateDefinition(invalidContextContract)),
                "Duplicate contextual parameter alternatives were accepted");
        auto compositeContract = V2::makeFixtureDefinition({});
        compositeContract.parameters.push_back(
            { "align", V2::StateDomain::musicalParameter, V2::ParameterAccess::direct, {} });
        compositeContract.parameters.push_back(
            { "pdc", V2::StateDomain::musicalParameter, V2::ParameterAccess::direct, {} });
        V2::SimpleControlSpec alignmentControl;
        alignmentControl.controlId = "compensated-alignment";
        alignmentControl.label = "ALIGNMENT";
        alignmentControl.role = V2::ControlRole::choice;
        alignmentControl.choiceLabels = { "LIVE", "COMPENSATED" };
        alignmentControl.choicePresentation = V2::ChoicePresentation::segmented;
        alignmentControl.tooltip = "Set dry/wet alignment and host compensation together";
        alignmentControl.compositePair = alignmentPair;
        compositeContract.pages.back().groups.front().controls.push_back(alignmentControl);
        require(!V2::hasValidationErrors(V2::validateDefinition(compositeContract)),
                "Valid composite-pair control rejected");
        auto fiveSegmentContract = V2::makeFixtureDefinition({});
        auto& fiveSegment = fiveSegmentContract.pages.front().groups.front().controls.front();
        fiveSegment.role = V2::ControlRole::choice;
        fiveSegment.choicePresentation = V2::ChoicePresentation::segmented;
        fiveSegment.choiceLabels = { "ONE", "TWO", "THREE", "FOUR", "FIVE" };
        fiveSegment.segmentedFillAvailable = true;
        require(!V2::hasValidationErrors(V2::validateDefinition(fiveSegmentContract)),
                "Valid five-segment specialist selector rejected");
        fiveSegment.choiceLabels.push_back("SIX");
        require(V2::hasValidationErrors(V2::validateDefinition(fiveSegmentContract)),
                "Six-segment selector exceeded the compact contract without an error");
        compositeContract.pages.back().groups.front().controls.back()
            .compositePair->secondParameterId = "missing_pdc";
        require(V2::hasValidationErrors(V2::validateDefinition(compositeContract)),
                "Composite pair with an unknown parameter accepted");
        V2::SimpleControlSpec ioInput;
        ioInput.controlId = "input-control";
        ioInput.parameterId = "input";
        V2::SimpleControlSpec ioOutput;
        ioOutput.controlId = "output-control";
        ioOutput.parameterId = "output";
        const auto ioGroups = V2::makeCommonIoGroups(ioInput, ioOutput);
        require(ioGroups.size() == 4
                    && ioGroups[0].groupId == "io-levels" && ioGroups[0].controls.size() == 2
                    && ioGroups[1].groupId == "io-image" && ioGroups[1].controls.size() == 1
                    && ioGroups[2].groupId == "io-mix" && ioGroups[2].controls.size() == 2
                    && ioGroups[3].groupId == "io-limiter" && ioGroups[3].controls.size() == 3,
                "Common I/O builder structure changed");
        const auto& limiter = ioGroups[3].controls;
        require(limiter[1].enabledWhen.size() == 1
                    && limiter[1].enabledWhen.front().parameterId == "lim_mode"
                    && limiter[1].enabledWhen.front().comparison == V2::Comparison::equal
                    && limiter[1].enabledWhen.front().value == 2.0
                    && limiter[1].unavailableReason.find("Wet always uses Fast") != std::string::npos,
                "LIMIT QUALITY must only be editable in GLOBAL mode");
        require(limiter[2].enabledWhen.size() == 1
                    && limiter[2].enabledWhen.front().parameterId == "lim_mode"
                    && limiter[2].enabledWhen.front().comparison == V2::Comparison::notEqual
                    && limiter[2].enabledWhen.front().value == 0.0,
                "LIMIT THRESHOLD must remain editable in WET and GLOBAL modes");
        const auto filterControls = V2::makeCanonicalFilterStageControls("filter", {
            "hp_on", "hp_freq", "hp_slope", "lp_on", "lp_freq", "lp_slope", "tilt" });
        require(filterControls.size() == 7
                    && filterControls[0].label == "HP ON"
                    && filterControls[1].label == "HP FREQ"
                    && filterControls[2].label == "HP SLOPE"
                    && filterControls[3].label == "LP ON"
                    && filterControls[4].label == "LP FREQ"
                    && filterControls[5].label == "LP SLOPE"
                    && filterControls[6].label == "TILT",
                "Canonical filter builder order changed");
        require(!filterControls[1].inlineToggle.has_value()
                    && !filterControls[1].inlineChoice.has_value()
                    && filterControls[1].capability == V2::CapabilityTag::highPass
                    && filterControls[4].capability == V2::CapabilityTag::lowPass
                    && filterControls[2].choiceLabels.size() == 3,
                "Canonical filter builder regressed to compact inline semantics");
        const auto noVoices = V2::computeGrainRibbonGeometry({ 0.5f, 0.5f, 0.2f, 0.4f, 0.6f, 0.0f, 0.5f, 0.0f, 0.5f });
        require(noVoices.baseline == 0.5f && noVoices.readHeads.empty(),
                "Inactive grain ribbon must contain one baseline and no voices");
        const auto oneVoice = V2::computeGrainRibbonGeometry({ 0.0f, 0.5f, 0.25f, 0.0f, 0.0f,
                                                                1.0f / 3.0f, 0.2f, 0.0f, 0.5f });
        const auto threeVoices = V2::computeGrainRibbonGeometry({ 1.0f, 1.0f, 0.1f, 0.5f, 0.9f,
                                                                  1.0f, 0.9f, 1.0f, 1.0f });
        require(oneVoice.readHeads.size() == 1 && threeVoices.readHeads.size() == 3,
                "Grain ribbon voice-count quantization failed");
        require(oneVoice.end - oneVoice.start < threeVoices.end - threeVoices.start,
                "Grain lifetime does not change envelope width");
        require(threeVoices.start >= 0.0f && threeVoices.end <= 1.0f
                    && threeVoices.sourceStart >= 0.0f && threeVoices.sourceEnd <= 1.0f,
                "Grain ribbon master geometry escaped its single band");
        for (const auto& head : threeVoices.readHeads)
            require(head.cursor >= threeVoices.start && head.cursor <= threeVoices.end,
                    "Grain ribbon geometry escaped its single band");
        constexpr float signatureWidth = 408.0f;
        constexpr float signatureHeight = 72.0f;
        require(threeVoices.baseline * signatureHeight == 36.0f,
                "Grain ribbon baseline moved away from the 72 px band centre");
        require(threeVoices.start * signatureWidth >= 12.0f
                    && threeVoices.end * signatureWidth <= signatureWidth - 12.0f,
                "Grain ribbon violated the canonical 12 px envelope guard");
        require(threeVoices.sourceStart * signatureWidth >= 20.0f
                    && threeVoices.sourceEnd * signatureWidth <= signatureWidth - 20.0f,
                "Grain ribbon violated the source-span safety guard");
        require(threeVoices.direction == V2::GrainDirection::backAndForth,
                "Back-and-forth direction decoding failed");
        require(threeVoices.pitchTilt > 0.99f,
                "Positive pitch must produce a clearly signed read-head inclination");
        const auto negativePitch = V2::computeGrainRibbonGeometry({ 0.5f, 0.5f, 0.4f, 0.0f, 0.0f,
                                                                     1.0f / 3.0f, 0.5f, 0.0f, 0.0f });
        require(negativePitch.pitchTilt < -0.99f,
                "Negative pitch must produce the opposite read-head inclination");
        const auto neutralPitch = V2::computeGrainRibbonGeometry({ 0.5f, 0.5f, 0.4f, 0.0f, 0.0f,
                                                                    1.0f / 3.0f, 0.5f, 0.0f, 0.5f });
        const auto oneSemitonePitch = V2::computeGrainRibbonGeometry({ 0.5f, 0.5f, 0.4f, 0.0f, 0.0f,
                                                                       1.0f / 3.0f, 0.5f, 0.0f,
                                                                       0.5f + 1.0f / 48.0f });
        const auto residualPitch = V2::computeGrainRibbonGeometry({ 0.5f, 0.5f, 0.4f, 0.0f, 0.0f,
                                                                     1.0f / 3.0f, 0.5f, 0.0f, 0.500001f });
        require(std::abs(neutralPitch.pitchTilt) < 0.000001f
                    && oneSemitonePitch.pitchTilt > 0.20f
                    && residualPitch.pitchTilt < 0.01f,
                "Pitch inclination must be perceptible at one semitone and converge cleanly at zero");

        const std::array<float, 9> forwardCurrent {
            0.2f, 0.4f, 0.20f, 0.0f, 0.0f, 1.0f / 3.0f, 0.2f, 0.0f, 0.5f };
        auto forwardTarget = forwardCurrent;
        forwardTarget[0] = 0.8f;
        forwardTarget[2] = 0.30f;
        const auto forwardDisplay = V2::updateGrainRibbonDisplayValues(
            forwardCurrent, forwardTarget, true);
        require(forwardDisplay[0] > forwardCurrent[0] && forwardDisplay[0] < forwardTarget[0]
                    && forwardDisplay[2] > forwardCurrent[2] && forwardDisplay[2] < forwardTarget[2],
                "Causal forward interpolation failed");

        auto wrappedTarget = forwardCurrent;
        wrappedTarget[2] = 0.05f;
        const auto wrappedDisplay = V2::updateGrainRibbonDisplayValues(
            { 0.2f, 0.4f, 0.90f, 0.0f, 0.0f, 1.0f / 3.0f, 0.2f, 0.0f, 0.5f },
            wrappedTarget, true);
        require(wrappedDisplay[2] == wrappedTarget[2],
                "Forward phase wrap must snap to observed DSP phase");

        auto voiceCountTarget = forwardTarget;
        voiceCountTarget[3] = 0.55f;
        voiceCountTarget[5] = 2.0f / 3.0f;
        const auto voiceCountDisplay = V2::updateGrainRibbonDisplayValues(
            forwardCurrent, voiceCountTarget, true);
        require(voiceCountDisplay[5] == voiceCountTarget[5]
                    && voiceCountDisplay[2] == voiceCountTarget[2]
                    && voiceCountDisplay[3] == voiceCountTarget[3],
                "Voice-count changes must not invent intermediate voices or phases");

        auto reverseCurrent = forwardCurrent;
        reverseCurrent[2] = 0.80f;
        reverseCurrent[7] = 0.5f;
        auto reverseTarget = reverseCurrent;
        reverseTarget[2] = 0.70f;
        const auto reverseDisplay = V2::updateGrainRibbonDisplayValues(
            reverseCurrent, reverseTarget, true);
        require(reverseDisplay[2] < reverseCurrent[2] && reverseDisplay[2] > reverseTarget[2],
                "Causal reverse interpolation failed");
        reverseTarget[2] = 0.90f;
        require(V2::updateGrainRibbonDisplayValues(reverseCurrent, reverseTarget, true)[2]
                    == reverseTarget[2],
                "Reverse phase moving in the wrong direction must snap");
        require(V2::updateGrainRibbonDisplayValues(forwardCurrent, forwardTarget, false)
                    == forwardTarget,
                "Reduced motion must adopt the complete snapshot without interpolation");

        auto grainContract = V2::makeFixtureDefinition({});
        grainContract.signatureModel = V2::SignatureModel::grainRibbon;
        grainContract.signature.clear();
        for (const auto* role : { "grainLifetime", "sourceSpan", "phaseA", "phaseB", "phaseC",
                                  "voiceCount", "taper", "direction", "pitch" })
            grainContract.signature.push_back({ role, grainContract.macros.front().parameterId });
        require(!V2::hasValidationErrors(V2::validateDefinition(grainContract)),
                "Complete grain-ribbon role contract rejected");
        grainContract.signature.pop_back();
        require(V2::hasValidationErrors(V2::validateDefinition(grainContract)),
                "Incomplete grain-ribbon role contract accepted");
        V2::ControlValuePolicy stepped { 64.0, 2048.0, 0.0, 512.0,
                                         { 64.0, 128.0, 256.0, 512.0, 1024.0, 2048.0 } };
        require(V2::constrainControlValue(stepped, 700.0) == 512.0
                    && V2::constrainControlValue(stepped, 900.0) == 1024.0
                    && V2::constrainControlValue(stepped, 9999.0) == 2048.0,
                "Non-uniform control snapping failed");
        V2::ControlValuePolicy interval { 16.0, 2048.0, 1.0, 1024.0, {} };
        require(V2::constrainControlValue(interval, 2048.8) == 2048.0
                    && V2::constrainControlValue(interval, 63.6) == 64.0,
                "Contextual range or interval failed");
        auto backendContract = V2::makeFixtureDefinition({});
        backendContract.parameters.front().access = V2::ParameterAccess::backendOnly;
        require(V2::hasValidationErrors(V2::validateDefinition(backendContract)),
                "Unjustified backend-only parameter accepted");
        backendContract.parameters.front().backendJustification =
            "Fixture backend consumes this state outside the visible surface";
        require(!V2::hasValidationErrors(V2::validateDefinition(backendContract)),
                "Justified backend-only parameter rejected");
        const auto fixtures = V2::makeContractFixtures();
        require(fixtures.size() >= 10, "Fixture matrix incomplete");
        bool sidechain = false, noSidechain = false, filters = false, substitution = false, inspector = false;
        bool rows4 = false, rows8 = false, rows12 = false, macroRoute = false;
        for (const auto& fixture : fixtures)
        {
            const auto issues = V2::validateDefinition(fixture.definition);
            if (V2::hasValidationErrors(issues))
            {
                for (const auto& issue : issues)
                    std::cerr << fixture.name << ": " << issue.code << " at " << issue.path << " - " << issue.message << '\n';
                throw std::runtime_error("Fixture validation failed: " + fixture.name);
            }
            sidechain |= fixture.definition.capabilities.hasSidechain;
            noSidechain |= !fixture.definition.capabilities.hasSidechain;
            filters |= fixture.definition.capabilities.hasIndependentHighLowPass;
            substitution |= fixture.definition.capabilities.hasModeSubstitution;
            inspector |= !fixture.definition.inspectors.empty();
            rows4 |= fixture.name == "direct-rows-4";
            rows8 |= fixture.name == "direct-rows-8";
            rows12 |= fixture.name == "direct-rows-12";
            if (fixture.name == "macro-route")
                macroRoute = !fixture.definition.macros.empty()
                             && fixture.definition.macros.front().promptId == "macro-options";
            require(fixture.definition.pages.size() == 2
                        && fixture.definition.pages[0].label == "MAIN"
                        && fixture.definition.pages[1].label == "I/O",
                    "Fixture escaped the MAIN/I/O family model");
            for (const auto task : { V2::TaskId::core, V2::TaskId::io })
            {
                for (const int width : { 420, 448 })
                {
                    const auto layout = V2::computeLayout(fixture.definition, task, width, 560);
                    require(layout.canvas.contains(layout.header) && layout.canvas.contains(layout.tabs)
                            && layout.canvas.contains(layout.macroDeck) && layout.canvas.contains(layout.content)
                            && layout.canvas.contains(layout.content), "Shell escapes canvas");
                    verifyItems(layout.macros, layout.macroDeck);
                    verifyItems(layout.groups, layout.content);
                }
            }
        }
        require(sidechain && noSidechain && filters && substitution && inspector
                    && rows4 && rows8 && rows12 && macroRoute,
                "Capability or scalability coverage incomplete");

        V2::FixtureOptions options;
        options.sidechain = options.independentFilters = options.modeSubstitution = options.inspector = options.contextualAction = true;
        const auto definition = V2::makeFixtureDefinition(options);
        auto controls = V2::resolvePage(definition, V2::TaskId::core, { { "mode", 0.0 } });
        require(resolved(controls, "detail-a-control").visible && !resolved(controls, "detail-b-control").visible,
                "Mode A visibility failed");
        controls = V2::resolvePage(definition, V2::TaskId::core, { { "mode", 1.0 } });
        require(!resolved(controls, "detail-a-control").visible
                && resolved(controls, "detail-a-control").substitutedBy == "detail-b-control"
                && resolved(controls, "detail-b-control").visible, "Mode substitution failed");

        int live = 0;
        {
            V2::SimpleBindingStore store;
            store.bind(definition, [&](const std::string&, const std::string&) { return std::make_unique<Binding>(live); });
            require(store.size() == static_cast<std::size_t>(live) && store.size() > definition.macros.size(), "Binding traversal failed");
            store.clear();
            require(live == 0, "Bindings survived clear");
        }

        V2::SimpleUiStateStore state;
        state.global().style = V2::VisualStyle::light;
        require(state.effectiveAppearance(false).style == V2::VisualStyle::light,
                "Global style resolution failed");
        require(state.effectiveAppearance(true).motion == V2::MotionIntensity::off
                && !state.effectiveAppearance(true).visualResponse, "Reduced motion failed");

        state.musical().values = { { "midi_channel", 4.0 }, { "ui_task", 2.0 } };
        auto presetDefinition = definition;
        presetDefinition.preset.musicalStateWhitelist = { "midi_channel" };
        const auto payload = V2::makePresetPayload(presetDefinition,
                                                   { { "macro_1", 0.5 }, { "ui_palette", 9.0 } }, state.musical());
        require(payload.parameters.size() == 1 && payload.parameters.count("macro_1") == 1, "Preset parameter leak");
        require(payload.musicalState.size() == 1 && payload.musicalState.count("midi_channel") == 1, "Preset state leak");

        auto textPresetDefinition = definition;
        textPresetDefinition.preset.musicalStateWhitelist = { "assetPath" };
        V2::MusicalState textState;
        textState.textValues.emplace("assetPath", "C:/IRs/cab.wav");
        const auto textPayload = V2::makePresetPayload(textPresetDefinition, {}, textState);
        require(textPayload.musicalTextState.size() == 1
                    && textPayload.musicalTextState.at("assetPath") == "C:/IRs/cab.wav"
                    && textPayload.musicalState.empty(),
                "Text musical state was not preserved in preset payload");

        const auto& tokens = V2::defaultTokens();
        const auto simpleGrid = V2::simpleSurfaceGrid();
        require(simpleGrid.horizontalInset == 20
                    && simpleGrid.conditionalSlotPolicy == V2::SlotPolicy::semantic,
                "Simple surface-grid profile drifted");
        const auto simpleFrame = V2::surfaceContentFrame({ 0, 0, 448, 42 }, simpleGrid);
        const auto simpleCells = V2::calculateSurfaceCells(simpleFrame, 5, simpleGrid.cellGap);
        require(simpleCells.size() == 5
                    && V2::cellsConsumeFrameExactly(simpleCells, simpleFrame, simpleGrid.cellGap),
                "Simple semantic cells do not consume the shared frame exactly");
        for (std::size_t index = 1; index < simpleCells.size(); ++index)
            require(std::abs(simpleCells[index].width
                             - simpleCells[index - 1].width) <= 1,
                    "Simple semantic-cell residual exceeds one logical pixel");
        require(tokens.type.functional >= 12.0f && tokens.type.tooltip >= 12.0f, "Typography below contract");
        require(tokens.interaction.minimumHitTarget >= 24 && tokens.interaction.preferredHitTarget >= 28
                && tokens.interaction.focusRingWidth >= 2, "Interaction tokens below contract");
        require(tokens.layout.segmentedRailX == 98
                    && tokens.layout.segmentedRailWidth >= 220
                    && tokens.layout.segmentedLabelClearance >= 12,
                "Segmented-control rail escaped the shared layout contract");
        require(tokens.colour.background == 0xff1a1716u
                    && tokens.colour.accent == 0xfff04b3eu
                    && tokens.colour.processedSignal == 0xfff29a5bu
                    && tokens.colour.endpointAResponse == 0xff4f9dffu
                    && tokens.colour.endpointBResponse == 0xffff6faeu
                    && tokens.colour.effectiveResponse == 0xfff7f2edu
                    && tokens.colour.endpointAResponse != tokens.colour.endpointBResponse
                    && tokens.colour.endpointAResponse != tokens.colour.effectiveResponse
                    && tokens.colour.endpointBResponse != tokens.colour.effectiveResponse
                    && tokens.colour.endpointAResponse != tokens.colour.band1
                    && tokens.colour.endpointAResponse != tokens.colour.band2
                    && tokens.colour.endpointAResponse != tokens.colour.band3
                    && tokens.colour.endpointAResponse != tokens.colour.band4
                    && tokens.colour.endpointAResponse != tokens.colour.band5
                    && tokens.colour.endpointBResponse != tokens.colour.band1
                    && tokens.colour.endpointBResponse != tokens.colour.band2
                    && tokens.colour.endpointBResponse != tokens.colour.band3
                    && tokens.colour.endpointBResponse != tokens.colour.band4
                    && tokens.colour.endpointBResponse != tokens.colour.band5
                    && tokens.colour.effectiveResponse != tokens.colour.band1
                    && tokens.colour.effectiveResponse != tokens.colour.band2
                    && tokens.colour.effectiveResponse != tokens.colour.band3
                    && tokens.colour.effectiveResponse != tokens.colour.band4
                    && tokens.colour.effectiveResponse != tokens.colour.band5,
                "LIGHT semantic palette drifted from the compiled contract");

        auto invalid = definition;
        invalid.inspectors.front().groups.front().nestingDepth = 2;
        require(V2::hasValidationErrors(V2::validateDefinition(invalid)), "Deep nesting accepted");

        auto legacyMainFooter = definition;
        auto footerControl = legacyMainFooter.pages.front().groups.front().controls.front();
        footerControl.controlId = "legacy-main-footer-control";
        legacyMainFooter.pages.front().fixedActions.push_back(std::move(footerControl));
        require(V2::hasValidationErrors(V2::validateDefinition(legacyMainFooter)),
                "Persistent MAIN parameter footer accepted");

        auto splitMeters = definition;
        auto& ioPage = splitMeters.pages.back();
        ioPage.groups.front().controls.front().meterSource = V2::MeterSource::input;
        auto output = ioPage.groups.front().controls.front();
        output.controlId = "output-control";
        output.parameterId = "output_gain";
        output.label = "OUTPUT";
        output.meterSource = V2::MeterSource::output;
        splitMeters.parameters.push_back({ "output_gain", V2::StateDomain::musicalParameter,
                                           V2::ParameterAccess::direct, {} });
        ioPage.groups.push_back({ "io-output", "OUTPUT", { output }, {}, 0 });
        require(V2::hasValidationErrors(V2::validateDefinition(splitMeters)),
                "Separated INPUT/OUTPUT meters accepted");

        auto inlineToggleDefinition = definition;
        inlineToggleDefinition.parameters.push_back({ "inline_mode", V2::StateDomain::musicalParameter,
                                                       V2::ParameterAccess::direct, {} });
        auto& inlineOwner = inlineToggleDefinition.pages.front().groups.front().controls.front();
        inlineOwner.inlineToggle = V2::SimpleControlSpec::InlineToggleSpec {
            "inline_mode", "MODE", "Change the primary control law",
            V2::StateDomain::musicalParameter
        };
        require(!V2::hasValidationErrors(V2::validateDefinition(inlineToggleDefinition)),
                "Valid inline toggle rejected");
        inlineOwner.inlineToggle->parameterId = "missing_inline_mode";
        require(V2::hasValidationErrors(V2::validateDefinition(inlineToggleDefinition)),
                "Unknown inline-toggle parameter accepted");

        auto inlineChoiceDefinition = definition;
        inlineChoiceDefinition.parameters.push_back({ "inline_slope", V2::StateDomain::musicalParameter,
                                                       V2::ParameterAccess::direct, {} });
        auto& inlineChoiceOwner = inlineChoiceDefinition.pages.front().groups.front().controls.front();
        inlineChoiceOwner.inlineChoice = V2::SimpleControlSpec::InlineChoiceSpec {
            "inline_slope", { "6", "12", "24" }, "Filter slope",
            V2::StateDomain::musicalParameter
        };
        require(!V2::hasValidationErrors(V2::validateDefinition(inlineChoiceDefinition)),
                "Valid inline choice rejected");
        inlineChoiceOwner.inlineChoice->labels = { "ONLY" };
        require(V2::hasValidationErrors(V2::validateDefinition(inlineChoiceDefinition)),
                "Single-label inline choice accepted");

        auto filterBandDefinition = definition;
        filterBandDefinition.parameters.push_back({ "filter_hp_on", V2::StateDomain::musicalParameter,
                                                     V2::ParameterAccess::direct, {} });
        filterBandDefinition.parameters.push_back({ "filter_hp_freq", V2::StateDomain::musicalParameter,
                                                     V2::ParameterAccess::direct, {} });
        filterBandDefinition.parameters.push_back({ "filter_hp_slope", V2::StateDomain::musicalParameter,
                                                     V2::ParameterAccess::direct, {} });
        auto filterBand = inlineChoiceOwner;
        filterBand.controlId = "filter-hp-row";
        filterBand.parameterId = "filter_hp_freq";
        filterBand.inlineToggle = V2::SimpleControlSpec::InlineToggleSpec {
            "filter_hp_on", "ON", "Enable high-pass filter", V2::StateDomain::musicalParameter, true
        };
        filterBand.inlineChoice = V2::SimpleControlSpec::InlineChoiceSpec {
            "filter_hp_slope", { "6", "12", "24" }, "High-pass slope",
            V2::StateDomain::musicalParameter
        };
        filterBandDefinition.prompts.push_back({ "filter-options", "Filter options",
                                                  { "filter_hp_on", "filter_hp_freq", "filter_hp_slope" },
                                                  { filterBand } });
        V2::SimpleControlSpec filterRoute;
        filterRoute.controlId = "filter-options-route";
        filterRoute.label = "FILTER OPTIONS";
        filterRoute.role = V2::ControlRole::action;
        filterRoute.promptId = "filter-options";
        filterBandDefinition.pages.back().fixedActions.push_back(filterRoute);
        const auto filterBandIssues = V2::validateDefinition(filterBandDefinition);
        for (const auto& issue : filterBandIssues)
            if (issue.severity == V2::IssueSeverity::error)
                std::cerr << "filter-band: " << issue.code << " at " << issue.path
                          << " - " << issue.message << '\n';
        require(!V2::hasValidationErrors(filterBandIssues), "Valid one-row filter band rejected");
        filterBandDefinition.prompts.back().controls.front().inlineChoice.reset();
        require(V2::hasValidationErrors(V2::validateDefinition(filterBandDefinition)),
                "Split or incomplete filter-band composition accepted");

        std::cout << "SimpleUIV2 probe passed: " << fixtures.size()
                  << " fixtures; conditions, bindings, state, preset filtering, tokens and layout.\n";
        return 0;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "SimpleUIV2 probe failed: " << exception.what() << '\n';
        return 1;
    }
}
