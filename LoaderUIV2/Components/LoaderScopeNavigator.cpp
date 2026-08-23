#include "LoaderScopeNavigator.h"

namespace TR::LoaderUIV2
{
namespace V2 = SimpleUIV2;

class LoaderScopeNavigator::SegmentButton final : public juce::Button
{
public:
    SegmentButton(ScopeId scopeIn,
                  std::function<void(ScopeId)> chooseIn,
                  std::function<void(int)> moveIn)
        : juce::Button(scopeName(scopeIn)), scope(scopeIn), choose(std::move(chooseIn)),
          move(std::move(moveIn))
    {
        setWantsKeyboardFocus(true);
        setClickingTogglesState(false);
        setTriggeredOnMouseDown(false);
        onClick = [this] { choose(scope); };
    }

    void setStatus(const ScopeStatus& next)
    {
        status = next;
        const auto detail = status.secondary.empty() ? status.primary : status.secondary;
        setTooltip(juce::String(scopeName(scope)) + " - " + scopeStateName(status.state)
                   + (detail.empty() ? juce::String() : ": " + juce::String(detail)));
        repaint();
    }

    void setAssetDropTarget(bool shouldHighlight)
    {
        if (assetDropTarget == shouldHighlight) return;
        assetDropTarget = shouldHighlight;
        repaint();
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

    void paintButton(juce::Graphics& graphics, bool highlighted, bool down) override
    {
        const bool selected = getToggleState();
        auto bounds = getLocalBounds().toFloat().reduced(0.5f);
        const auto background = V2::simpleColour(
            selected ? V2::SimpleColourRole::text : V2::SimpleColourRole::background, this);
        const auto foreground = V2::simpleColour(
            selected ? V2::SimpleColourRole::background : V2::SimpleColourRole::text, this);
        const auto divider = V2::simpleColour(V2::SimpleColourRole::divider, this);
        const auto accent = V2::simpleColour(V2::SimpleColourRole::accent, this);
        const auto secondary = selected
                                   ? foreground.withAlpha(0.72f)
                                   : V2::simpleColour(V2::SimpleColourRole::secondaryText, this);

        graphics.setColour(background);
        graphics.fillRect(bounds);
        graphics.setColour((highlighted || down) && !selected ? accent : divider);
        graphics.drawRect(bounds, down ? 2.0f : 1.0f);

        if (assetDropTarget)
        {
            graphics.setColour(accent.withAlpha(0.10f));
            graphics.fillRect(bounds.reduced(2.0f));
            graphics.setColour(accent);
            graphics.drawRect(bounds.reduced(1.0f), 2.0f);
        }

        auto textArea = getLocalBounds().reduced(3, 4);
        auto primaryArea = textArea.removeFromTop(20);
        graphics.setColour(foreground);
        graphics.setFont(V2::simpleTechnicalFont(defaultLoaderTokens().type.functional, true));
        graphics.drawText(scopeName(scope), primaryArea,
                          juce::Justification::centred, false);

        const auto dot = juce::Rectangle<float>(bounds.getRight() - 7.0f,
                                                bounds.getBottom() - 7.0f, 3.0f, 3.0f);
        graphics.setColour(status.state == ScopeState::error
                               ? V2::simpleColour(V2::SimpleColourRole::error, this)
                               : secondary);
        if (status.state == ScopeState::empty || status.state == ScopeState::unavailable)
            graphics.drawEllipse(dot.expanded(0.5f), 1.0f);
        else
            graphics.fillEllipse(dot);

        if (hasKeyboardFocus(true))
        {
            graphics.setColour(V2::simpleColour(V2::SimpleColourRole::focus, this));
            graphics.drawRect(getLocalBounds().reduced(2),
                              defaultLoaderTokens().interaction.focusRingWidth);
        }
    }

private:
    ScopeId scope;
    ScopeStatus status;
    std::function<void(ScopeId)> choose;
    std::function<void(int)> move;
    bool assetDropTarget = false;
};

LoaderScopeNavigator::LoaderScopeNavigator()
{
    setComponentID("loader-scope-navigator");
    setWantsKeyboardFocus(false);
    for (std::size_t index = 0; index < segments.size(); ++index)
    {
        const auto scope = scopeAt(index);
        statuses[index] = { scope, ScopeState::empty, "EMPTY", {} };
        segments[index] = std::make_unique<SegmentButton>(
            scope,
            [this](ScopeId chosen) { select(chosen, true, false); },
            [this](int delta) { moveSelection(delta); });
        segments[index]->setStatus(statuses[index]);
        addAndMakeVisible(*segments[index]);
    }
    select(selection, false, false);
}

LoaderScopeNavigator::~LoaderScopeNavigator() = default;

void LoaderScopeNavigator::setStatuses(const std::array<ScopeStatus, 4>& nextStatuses)
{
    for (std::size_t index = 0; index < segments.size(); ++index)
    {
        statuses[index] = nextStatuses[index];
        segments[index]->setStatus(statuses[index]);
    }
}

void LoaderScopeNavigator::setSelectedScope(ScopeId scope, bool moveKeyboardFocus)
{
    select(scope, false, moveKeyboardFocus);
}

void LoaderScopeNavigator::setDropTarget(std::optional<ScopeId> scope)
{
    dropTarget = scope;
    for (std::size_t index = 0; index < segments.size(); ++index)
        segments[index]->setAssetDropTarget(scope.has_value() && scopeAt(index) == *scope);
}

std::optional<ScopeId> LoaderScopeNavigator::scopeAtPosition(juce::Point<int> position) const
{
    for (std::size_t index = 0; index < segments.size(); ++index)
        if (segments[index]->getBounds().contains(position)) return scopeAt(index);
    return std::nullopt;
}

void LoaderScopeNavigator::select(ScopeId scope, bool notify, bool moveKeyboardFocus)
{
    selection = scope;
    for (std::size_t index = 0; index < segments.size(); ++index)
        segments[index]->setToggleState(scopeAt(index) == selection, juce::dontSendNotification);
    if (moveKeyboardFocus && scope != ScopeId::global)
        segments[scopeIndex(selection)]->grabKeyboardFocus();
    if (notify && onScopeChanged)
        onScopeChanged(selection);
}

void LoaderScopeNavigator::moveSelection(int delta)
{
    const int current = static_cast<int>(scopeIndex(selection));
    const int next = (current + delta + 4) % 4;
    if (scopeAt(static_cast<std::size_t>(next)) == ScopeId::global)
    {
        select(ScopeId::global, true, false);
        if (onMoveToGlobal) onMoveToGlobal();
        return;
    }
    select(scopeAt(static_cast<std::size_t>(next)), true, true);
}

void LoaderScopeNavigator::resized()
{
    const auto& tokens = defaultLoaderTokens().layout;
    int y = 0;
    for (std::size_t index = 0; index < segments.size(); ++index)
    {
        segments[index]->setBounds(0, y, getWidth(), tokens.scopeMinimumHitHeight);
        y += tokens.scopeMinimumHitHeight + tokens.scopeSegmentGap;
    }
}

LoaderGlobalScopeDock::LoaderGlobalScopeDock() : juce::Button("GLOBAL")
{
    setComponentID("loader-global-scope-dock");
    setTitle("Global processing and routing");
    setWantsKeyboardFocus(true);
    setClickingTogglesState(false);
    setTriggeredOnMouseDown(false);
    onClick = [this]
    {
        if (onScopeChanged) onScopeChanged(ScopeId::global);
    };
    setStatus(status);
}

LoaderGlobalScopeDock::~LoaderGlobalScopeDock() = default;

void LoaderGlobalScopeDock::setStatus(const ScopeStatus& nextStatus)
{
    status = nextStatus;
    const auto route = status.secondary.empty() ? status.primary : status.secondary;
    setTooltip("GLOBAL - " + juce::String(route));
    setDescription("Global processing and routing: " + juce::String(route));
    repaint();
}

void LoaderGlobalScopeDock::setSelectedScope(ScopeId scope, bool moveKeyboardFocus)
{
    setToggleState(scope == ScopeId::global, juce::dontSendNotification);
    if (moveKeyboardFocus && scope == ScopeId::global) grabKeyboardFocus();
}

bool LoaderGlobalScopeDock::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::upKey || key == juce::KeyPress::leftKey)
    {
        if (onMoveToLoader) onMoveToLoader(ScopeId::loaderC);
        return true;
    }
    if (key == juce::KeyPress::downKey || key == juce::KeyPress::rightKey)
    {
        if (onMoveToLoader) onMoveToLoader(ScopeId::loaderA);
        return true;
    }
    return juce::Button::keyPressed(key);
}

void LoaderGlobalScopeDock::paintButton(juce::Graphics& graphics, bool highlighted, bool down)
{
    const bool selected = getToggleState();
    const auto background = V2::simpleColour(
        selected ? V2::SimpleColourRole::text : V2::SimpleColourRole::background, this);
    const auto foreground = V2::simpleColour(
        selected ? V2::SimpleColourRole::background : V2::SimpleColourRole::text, this);
    const auto secondary = selected
                               ? foreground.withAlpha(0.72f)
                               : V2::simpleColour(V2::SimpleColourRole::secondaryText, this);
    const auto divider = V2::simpleColour(V2::SimpleColourRole::divider, this);
    const auto accent = V2::simpleColour(V2::SimpleColourRole::accent, this);
    auto bounds = getLocalBounds().toFloat().reduced(0.5f);

    graphics.setColour(background);
    graphics.fillRect(bounds);
    graphics.setColour((highlighted || down) && !selected ? accent : divider);
    graphics.drawRect(bounds, down ? 2.0f : 1.0f);

    auto textArea = getLocalBounds().reduced(14, 0);
    auto route = textArea.removeFromRight(juce::roundToInt(getWidth() * 0.56f));
    graphics.setFont(V2::simpleTechnicalFont(defaultLoaderTokens().type.functional, true));
    graphics.setColour(foreground);
    graphics.drawText("GLOBAL", textArea, juce::Justification::centredLeft, false);
    graphics.setFont(V2::simpleTechnicalFont(defaultLoaderTokens().type.auxiliary));
    graphics.setColour(secondary);
    graphics.drawFittedText(juce::String(status.secondary).toUpperCase(), route,
                            juce::Justification::centredRight, 1, 0.72f);

    if (hasKeyboardFocus(true))
    {
        graphics.setColour(V2::simpleColour(V2::SimpleColourRole::focus, this));
        graphics.drawRect(getLocalBounds().reduced(2),
                          defaultLoaderTokens().interaction.focusRingWidth);
    }
}
}
