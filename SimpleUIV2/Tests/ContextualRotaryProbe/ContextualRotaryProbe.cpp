#include "../../Components/SimpleDescriptorControl.h"
#include "../../Style/SimpleV2LookAndFeel.h"

#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace V2 = TR::SimpleUIV2;

namespace
{
constexpr int probeWidth = 920;
constexpr int probeHeight = 190;

void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

class ProbeProcessor final : public juce::AudioProcessor
{
public:
    ProbeProcessor()
        : juce::AudioProcessor(BusesProperties()), apvts(*this, nullptr, "STATE", makeLayout()) {}

    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout()
    {
        std::vector<std::unique_ptr<juce::RangedAudioParameter>> parameters;
        parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { "freq", 1 }, "Frequency",
            juce::NormalisableRange<float> { 20.0f, 20000.0f, 0.01f, 0.25f }, 1480.0f));
        parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { "gain", 1 }, "Gain",
            juce::NormalisableRange<float> { -24.0f, 24.0f, 0.01f }, 7.3f));
        parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { "q", 1 }, "Q",
            juce::NormalisableRange<float> { 0.1f, 10.0f, 0.001f, 0.5f }, 1.0f));
        parameters.push_back(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { "trim", 1 }, "Wet Trim",
            juce::NormalisableRange<float> { -24.0f, 24.0f, 0.01f }, 0.0f));
        parameters.push_back(std::make_unique<juce::AudioParameterChoice>(
            juce::ParameterID { "mode", 1 }, "Mode",
            juce::StringArray { "CLEAN", "WARM", "HARD", "FOLD" }, 0));
        return { parameters.begin(), parameters.end() };
    }

    const juce::String getName() const override { return "Contextual Rotary Probe"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}

    juce::AudioProcessorValueTreeState apvts;
};

class ProbeBackend final : public V2::SimpleJuceBackend
{
public:
    explicit ProbeBackend(ProbeProcessor& owner) : processor(owner) {}

    juce::AudioProcessorValueTreeState& parameters() const noexcept override
    {
        return processor.apvts;
    }

    V2::ParameterSnapshot parameterSnapshot() const override
    {
        V2::ParameterSnapshot result;
        for (const auto* id : { "freq", "gain", "q", "trim", "mode" })
            if (const auto* value = processor.apvts.getRawParameterValue(id))
                result.emplace(id, value->load());
        return result;
    }

    std::optional<juce::String> formatControlValue(std::string_view id,
                                                    double value) const override
    {
        if (id == "freq")
            return value >= 1000.0 ? juce::String(value / 1000.0, 2) + " kHz"
                                   : juce::String(value, 1) + " Hz";
        if (id == "gain" || id == "trim")
        {
            if (std::abs(value) < 0.005) value = 0.0;
            return juce::String(value >= 0.0 ? "+" : "") + juce::String(value, 2) + " dB";
        }
        if (id == "q") return juce::String(value, 3);
        return std::nullopt;
    }

    std::optional<double> parseControlValue(std::string_view id,
                                             const juce::String& source) const override
    {
        auto text = source.trim().replaceCharacter(',', '.');
        auto parsed = text.getDoubleValue();
        if (id == "freq" && text.containsIgnoreCase("k")) parsed *= 1000.0;
        if (id == "freq" || id == "gain" || id == "trim" || id == "q") return parsed;
        return std::nullopt;
    }

    float inputMeterPeak() const noexcept override { return 0.0f; }
    float outputMeterPeak() const noexcept override { return 0.0f; }
    V2::MusicalState readMusicalState() const override { return musical; }
    V2::MusicalState defaultMusicalState() const override { return {}; }
    bool validateMusicalState(const V2::MusicalState&) const noexcept override { return true; }
    void writeMusicalState(const V2::MusicalState& next) override { musical = next; }
    V2::UiInstanceState readUiInstanceState() const override { return instance; }
    void writeUiInstanceState(const V2::UiInstanceState& next) override { instance = next; }

    void setNormalised(const char* id, float value)
    {
        auto* parameter = processor.apvts.getParameter(id);
        require(parameter != nullptr, "Probe modulation parameter is missing");
        parameter->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, value));
    }

private:
    ProbeProcessor& processor;
    V2::MusicalState musical;
    V2::UiInstanceState instance;
};

V2::SimpleControlSpec makeControl(const char* id, const char* label)
{
    V2::SimpleControlSpec spec;
    spec.controlId = id;
    spec.parameterId = id;
    spec.label = label;
    spec.role = V2::ControlRole::knob;
    spec.tooltip = (juce::String("Adjust ") + juce::String(label).toLowerCase()).toStdString();
    return spec;
}

V2::SimpleControlSpec makeChoiceControl()
{
    auto spec = makeControl("mode", "MODE");
    spec.role = V2::ControlRole::choice;
    spec.choiceLabels = { "CLEAN", "WARM", "HARD", "FOLD" };
    spec.choicePresentation = V2::ChoicePresentation::rail;
    return spec;
}

class RotaryWorkbench final : public juce::Component
{
public:
    RotaryWorkbench(ProbeBackend& backend, V2::VisualStyle style)
        : look(), controls {
            std::make_unique<V2::SimpleDescriptorControl>(
                makeControl("freq", "FREQ"), backend, V2::ControlPresentation::contextualRotary),
            std::make_unique<V2::SimpleDescriptorControl>(
                makeControl("gain", "GAIN"), backend, V2::ControlPresentation::contextualRotary),
            std::make_unique<V2::SimpleDescriptorControl>(
                makeControl("q", "Q"), backend, V2::ControlPresentation::contextualRotary),
            std::make_unique<V2::SimpleDescriptorControl>(
                makeControl("trim", "WET TRIM"), backend, V2::ControlPresentation::contextualRotary) }
    {
        V2::EffectiveAppearance appearance;
        appearance.style = style;
        look.setAppearance(appearance);
        setLookAndFeel(&look);
        for (auto& control : controls)
        {
            control->setRotaryDiameter(64);
            addAndMakeVisible(*control);
        }
        setSize(probeWidth, probeHeight);
    }

    ~RotaryWorkbench() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(look.colour(V2::SimpleColourRole::background));
        g.setColour(look.colour(V2::SimpleColourRole::divider));
        g.drawLine(20.0f, 42.0f, static_cast<float>(getWidth() - 20), 42.0f, 1.0f);
        g.setColour(look.colour(V2::SimpleColourRole::text));
        g.setFont(V2::simpleTechnicalFont(12.0f, true));
        g.drawText("SIMPLE UI V2  /  CONTEXTUAL ROTARY", 20, 10, 360, 24,
                   juce::Justification::centredLeft);
        g.setColour(look.colour(V2::SimpleColourRole::secondaryText));
        g.drawText("CONTROLROLE::KNOB  /  SHARED FORMAT + EXACT ENTRY", 460, 10, 440, 24,
                   juce::Justification::centredRight);
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(20, 0).withTrimmedTop(50).withTrimmedBottom(10);
        constexpr int gap = 16;
        const auto width = (area.getWidth() - gap * 3) / 4;
        for (auto& control : controls)
        {
            control->setBounds(area.removeFromLeft(width));
            area.removeFromLeft(gap);
        }
    }

    V2::SimpleDescriptorControl& control(size_t index) { return *controls.at(index); }

private:
    V2::SimpleV2LookAndFeel look;
    std::array<std::unique_ptr<V2::SimpleDescriptorControl>, 4> controls;
};

class ModulationFeedbackWorkbench final : public juce::Component
{
public:
    ModulationFeedbackWorkbench(ProbeBackend& backend, V2::VisualStyle style)
        : rotaryUp(makeControl("freq", "FREQ"), backend,
                   V2::ControlPresentation::contextualRotary),
          rotaryDown(makeControl("q", "Q"), backend,
                     V2::ControlPresentation::contextualRotary),
          continuous(makeControl("gain", "GAIN"), backend,
                     V2::ControlPresentation::row),
          discrete(makeChoiceControl(), backend, V2::ControlPresentation::row)
    {
        V2::EffectiveAppearance appearance;
        appearance.style = style;
        look.setAppearance(appearance);
        setLookAndFeel(&look);
        for (auto* control : { &rotaryUp, &rotaryDown, &continuous, &discrete })
            addAndMakeVisible(*control);
        rotaryUp.setRotaryDiameter(76);
        rotaryDown.setRotaryDiameter(76);
        backend.setNormalised("freq", 0.18f);
        backend.setNormalised("q", 0.72f);
        backend.setNormalised("gain", 0.22f);
        backend.setNormalised("mode", 0.0f);
        for (auto* control : { &rotaryUp, &rotaryDown, &continuous, &discrete })
            control->refresh();
        rotaryUp.setModulationFeedback(true, 0.18f, 0.76f);
        rotaryDown.setModulationFeedback(true, 0.72f, 0.30f);
        continuous.setModulationFeedback(true, 0.22f, 0.78f);
        discrete.setModulationFeedback(true, 0.0f, 2.0f / 3.0f);
        setSize(920, 300);
    }

    ~ModulationFeedbackWorkbench() override { setLookAndFeel(nullptr); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(look.colour(V2::SimpleColourRole::background));
        g.setColour(look.colour(V2::SimpleColourRole::text));
        g.setFont(V2::simpleTechnicalFont(12.0f, true));
        g.drawText("MODULATION FEEDBACK  /  BASE TO EFFECTIVE", 20, 12, 480, 24,
                   juce::Justification::centredLeft);
        g.setColour(look.colour(V2::SimpleColourRole::secondaryText));
        g.drawText("ROTARY ANNULUS  /  CONTINUOUS FILL  /  DISCRETE CELLS",
                   430, 12, 470, 24, juce::Justification::centredRight);
    }

    void resized() override
    {
        rotaryUp.setBounds(80, 48, 180, 122);
        rotaryDown.setBounds(280, 48, 180, 122);
        continuous.setBounds(500, 62, 380, 54);
        discrete.setBounds(500, 128, 380, 54);
    }

private:
    V2::SimpleV2LookAndFeel look;
    V2::SimpleDescriptorControl rotaryUp;
    V2::SimpleDescriptorControl rotaryDown;
    V2::SimpleDescriptorControl continuous;
    V2::SimpleDescriptorControl discrete;
};

class ProbeWindow final : public juce::DocumentWindow
{
public:
    ProbeWindow() : juce::DocumentWindow("probe", juce::Colours::black, 0) {}
    void closeButtonPressed() override {}
};

void dispatchMessages()
{
    // All interactions exercised by this probe are synchronous JUCE component
    // operations. Keeping this boundary explicit prevents the fixture from
    // depending on modal-loop support.
}

double plainValue(ProbeProcessor& processor, const char* id)
{
    auto* parameter = processor.apvts.getParameter(id);
    require(parameter != nullptr, "Probe parameter is missing");
    return parameter->convertFrom0to1(parameter->getValue());
}

juce::Label& valueLabel(V2::SimpleDescriptorControl& control)
{
    auto* label = dynamic_cast<juce::Label*>(
        control.findChildWithID(juce::String(control.spec.controlId) + "-value"));
    require(label != nullptr, "Contextual rotary value label is missing");
    return *label;
}

void verifyControlGeometry(RotaryWorkbench& workbench)
{
    workbench.control(0).setRotaryDiameter(1);
    auto* clamped = dynamic_cast<juce::Slider*>(workbench.control(0).findChildWithID("freq-slider"));
    require(clamped != nullptr
                && clamped->getWidth() == V2::defaultTokens().interaction.minimumHitTarget,
            "Contextual rotary did not clamp to the shared minimum hit target");
    workbench.control(0).setRotaryDiameter(64);

    for (size_t index = 0; index < 4; ++index)
    {
        auto& control = workbench.control(index);
        require(control.spec.role == V2::ControlRole::knob,
                "Contextual rotary changed the declared control role");
        auto* slider = dynamic_cast<juce::Slider*>(
            control.findChildWithID(juce::String(control.spec.controlId) + "-slider"));
        require(slider != nullptr, "Contextual rotary slider is missing");
        require(slider->getSliderStyle() == juce::Slider::RotaryHorizontalVerticalDrag,
                "Contextual rotary did not create a rotary JUCE slider");
        require(slider->getWidth() == 64 && slider->getHeight() == 64,
                "Contextual rotary diameter is not exact");
        require(slider->getWidth() >= V2::defaultTokens().interaction.minimumHitTarget,
                "Contextual rotary is below minimum hit target");
        require(valueLabel(control).getHeight() == 20,
                "Contextual rotary exact-value box is not 20 pixels high");
    }
}

void verifyMacroVisualParity(ProbeBackend& backend, V2::VisualStyle style)
{
    V2::SimpleV2LookAndFeel look;
    V2::EffectiveAppearance appearance;
    appearance.style = style;
    look.setAppearance(appearance);
    auto spec = makeControl("q", "Q");
    V2::SimpleDescriptorControl macro(spec, backend, V2::ControlPresentation::macro);
    V2::SimpleDescriptorControl contextual(
        spec, backend, V2::ControlPresentation::contextualRotary);
    for (auto* control : { &macro, &contextual })
    {
        control->setLookAndFeel(&look);
        control->setSize(200, 130);
        control->setRotaryDiameter(64);
    }
    const auto macroImage = macro.createComponentSnapshot(macro.getLocalBounds(), true, 1.0f);
    const auto contextualImage = contextual.createComponentSnapshot(
        contextual.getLocalBounds(), true, 1.0f);
    require(macroImage.isValid() && contextualImage.isValid()
                && macroImage.getBounds() == contextualImage.getBounds(),
            "Macro/contextual rotary comparison image is invalid");
    for (int y = 0; y < macroImage.getHeight(); ++y)
        for (int x = 0; x < macroImage.getWidth(); ++x)
            require(macroImage.getPixelAt(x, y) == contextualImage.getPixelAt(x, y),
                    "Contextual rotary diverged from the inherited macro visual grammar");
    macro.setLookAndFeel(nullptr);
    contextual.setLookAndFeel(nullptr);
}

int changedPixels(const juce::Image& before, const juce::Image& after,
                  juce::Rectangle<int> area)
{
    area = area.getIntersection(before.getBounds()).getIntersection(after.getBounds());
    int changed = 0;
    for (int y = area.getY(); y < area.getBottom(); ++y)
        for (int x = area.getX(); x < area.getRight(); ++x)
            if (before.getPixelAt(x, y) != after.getPixelAt(x, y)) ++changed;
    return changed;
}

void verifyModulationFeedback(ProbeBackend& backend, V2::VisualStyle style)
{
    V2::SimpleV2LookAndFeel look;
    V2::EffectiveAppearance appearance;
    appearance.style = style;
    look.setAppearance(appearance);

    auto rowSpec = makeControl("gain", "GAIN");
    V2::SimpleDescriptorControl row(rowSpec, backend, V2::ControlPresentation::row);
    row.setLookAndFeel(&look);
    row.setSize(520, 54);
    const auto rowBefore = row.createComponentSnapshot(row.getLocalBounds(), true, 1.0f);
    row.setModulationFeedback(true, 0.20f, 0.80f);
    const auto rowAfter = row.createComponentSnapshot(row.getLocalBounds(), true, 1.0f);
    const auto rail = row.meterRailBounds().expanded(2, 6);
    require(changedPixels(rowBefore, rowAfter, rail) > rail.getWidth(),
            "Continuous modulation did not create a readable filled rail");
    require(changedPixels(rowBefore, rowAfter,
                          row.getLocalBounds().withHeight(rail.getY())) == 0,
            "Continuous modulation escaped above the parameter rail");

    row.setModulationFeedback(true, 0.20f, 0.20f);
    const auto rowRest = row.createComponentSnapshot(row.getLocalBounds(), true, 1.0f);
    require(changedPixels(rowBefore, rowRest, rail) > 0
                && changedPixels(rowBefore, rowRest, rail)
                       < changedPixels(rowBefore, rowAfter, rail) / 3,
            "Assigned-at-rest modulation is missing or visually overstates its range");

    V2::SimpleDescriptorControl rotary(rowSpec, backend,
                                       V2::ControlPresentation::contextualRotary);
    rotary.setLookAndFeel(&look);
    rotary.setSize(180, 130);
    rotary.setRotaryDiameter(76);
    const auto rotaryBefore = rotary.createComponentSnapshot(
        rotary.getLocalBounds(), true, 1.0f);
    rotary.setModulationFeedback(true, 0.15f, 0.72f);
    const auto rotaryAfter = rotary.createComponentSnapshot(
        rotary.getLocalBounds(), true, 1.0f);
    require(changedPixels(rotaryBefore, rotaryAfter,
                          rotary.getLocalBounds().withHeight(80)) > 80,
            "Rotary modulation did not create a readable annular sector");

    auto choiceSpec = makeChoiceControl();
    V2::SimpleDescriptorControl choice(choiceSpec, backend, V2::ControlPresentation::row);
    choice.setLookAndFeel(&look);
    choice.setSize(520, 54);
    const auto choiceBefore = choice.createComponentSnapshot(
        choice.getLocalBounds(), true, 1.0f);
    choice.setModulationFeedback(true, 0.0f, 2.0f / 3.0f);
    const auto choiceAfter = choice.createComponentSnapshot(
        choice.getLocalBounds(), true, 1.0f);
    require(changedPixels(choiceBefore, choiceAfter,
                          choice.meterRailBounds().expanded(2, 6)) > 80,
            "Discrete modulation did not fill the traversed choice cells");

    row.setLookAndFeel(nullptr);
    rotary.setLookAndFeel(nullptr);
    choice.setLookAndFeel(nullptr);
}

void verifyExactEntry(ProbeProcessor& processor, RotaryWorkbench& workbench)
{
    auto& frequency = workbench.control(0);
    auto& label = valueLabel(frequency);
    const auto before = plainValue(processor, "freq");
    label.showEditor();
    dispatchMessages();
    require(std::abs(plainValue(processor, "freq") - before) < 0.001,
            "Opening exact entry changed the parameter");
    auto* editor = label.getCurrentTextEditor();
    require(editor != nullptr, "Exact-value TextEditor did not open");
    require(editor->getBounds() == label.getLocalBounds(),
            "Exact-value editor moved or resized the value box");
    editor->setText("2.50 kHz", true);
    dispatchMessages();
    label.hideEditor(false);
    dispatchMessages();
    require(std::abs(plainValue(processor, "freq") - 2500.0) < 0.05,
            "Semantic kHz exact entry did not round-trip");
    frequency.refresh();
    require(frequency.displayValue() == "2.50 kHz",
            "Semantic formatter did not restore the exact frequency label");

    const std::array<std::pair<size_t, juce::String>, 2> remaining {
        std::pair<size_t, juce::String> { 1, "-12.25 dB" },
        std::pair<size_t, juce::String> { 2, "1.414" } };
    for (const auto& [index, text] : remaining)
    {
        auto& nextLabel = valueLabel(workbench.control(index));
        nextLabel.showEditor();
        dispatchMessages();
        nextLabel.getCurrentTextEditor()->setText(text, true);
        dispatchMessages();
        nextLabel.hideEditor(false);
        dispatchMessages();
    }
    require(std::abs(plainValue(processor, "gain") + 12.25) < 0.01,
            "Signed gain exact entry did not round-trip");
    require(std::abs(plainValue(processor, "q") - 1.414) < 0.001,
            "Unitless Q exact entry did not round-trip");
}

void writeSnapshot(juce::Component& component, const juce::File& output)
{
    output.getParentDirectory().createDirectory();
    output.deleteFile();
    const auto image = component.createComponentSnapshot(component.getLocalBounds(), true, 1.0f);
    require(image.isValid() && image.getWidth() == component.getWidth()
                && image.getHeight() == component.getHeight(),
            "Contextual rotary snapshot is invalid");
    std::unique_ptr<juce::FileOutputStream> stream(output.createOutputStream());
    require(stream != nullptr && juce::PNGImageFormat().writeImageToStream(image, *stream),
            "Could not write contextual rotary snapshot");
}

juce::String styleName(V2::VisualStyle style)
{
    if (style == V2::VisualStyle::dark) return "dark";
    return "light";
}
}

int main(int argc, char** argv)
{
    try
    {
        juce::ScopedJuceInitialiser_GUI initialiseGui;
        const auto output = argc > 1 ? juce::File(argv[1])
                                     : juce::File::getCurrentWorkingDirectory();
        require(output.createDirectory(), "Could not create output directory");

        ProbeProcessor processor;
        ProbeBackend backend(processor);
        for (const auto style : { V2::VisualStyle::light, V2::VisualStyle::dark })
        {
            verifyMacroVisualParity(backend, style);
            verifyModulationFeedback(backend, style);
            RotaryWorkbench workbench(backend, style);
            ProbeWindow window;
            window.setContentNonOwned(&workbench, true);
            window.setTopLeftPosition(-4000, -4000);
            window.setVisible(true);
            workbench.control(1).grabKeyboardFocus();
            dispatchMessages();
            require(workbench.control(1).hasKeyboardFocus(true),
                    "Focused contextual rotary did not acquire keyboard focus");
            require(!workbench.control(0).hasKeyboardFocus(true)
                        && !workbench.control(2).hasKeyboardFocus(true)
                        && !workbench.control(3).hasKeyboardFocus(true),
                    "Contextual rotary focus leaked to another descriptor");
            verifyControlGeometry(workbench);
            if (style == V2::VisualStyle::light) verifyExactEntry(processor, workbench);
            workbench.control(1).grabKeyboardFocus();
            dispatchMessages();
            writeSnapshot(workbench, output.getChildFile(
                "f3-contextual-rotary-" + styleName(style) + "-focus.png"));
            window.setContentNonOwned(nullptr, false);

            ModulationFeedbackWorkbench feedback(backend, style);
            ProbeWindow feedbackWindow;
            feedbackWindow.setContentNonOwned(&feedback, true);
            feedbackWindow.setTopLeftPosition(-4000, -4000);
            feedbackWindow.setVisible(true);
            writeSnapshot(feedback, output.getChildFile(
                "f4-modulation-feedback-" + styleName(style) + ".png"));
            feedbackWindow.setContentNonOwned(nullptr, false);
        }

        std::cout << "SimpleUIV2 contextual rotary F4 probe passed: role independence, "
                     "exact entry and continuous/discrete modulation feedback.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "SimpleUIV2 contextual rotary F3 probe failed: " << error.what() << '\n';
        return 1;
    }
}
