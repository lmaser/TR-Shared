#pragma once

#include "../Runtime/LoaderUiRuntime.h"
#include "../../SimpleUIV2/Style/SimpleV2LookAndFeel.h"

#include <JuceHeader.h>
#include <array>
#include <functional>
#include <optional>

namespace TR::LoaderUIV2
{
class LoaderScopeNavigator final : public juce::Component
{
public:
    LoaderScopeNavigator();
    ~LoaderScopeNavigator() override;

    void setStatuses(const std::array<ScopeStatus, 4>& nextStatuses);
    void setSelectedScope(ScopeId scope, bool moveKeyboardFocus = false);
    void setDropTarget(std::optional<ScopeId> scope);
    std::optional<ScopeId> scopeAtPosition(juce::Point<int> position) const;
    ScopeId selectedScope() const noexcept { return selection; }
    void resized() override;

    std::function<void(ScopeId)> onScopeChanged;
    std::function<void()> onMoveToGlobal;

private:
    class SegmentButton;
    void select(ScopeId scope, bool notify, bool moveKeyboardFocus);
    void moveSelection(int delta);

    std::array<std::unique_ptr<SegmentButton>, 3> segments;
    std::array<ScopeStatus, 3> statuses;
    ScopeId selection = ScopeId::loaderA;
    std::optional<ScopeId> dropTarget;
};

class LoaderGlobalScopeDock final : public juce::Button
{
public:
    LoaderGlobalScopeDock();
    ~LoaderGlobalScopeDock() override;

    void setStatus(const ScopeStatus& nextStatus);
    void setSelectedScope(ScopeId scope, bool moveKeyboardFocus = false);
    bool keyPressed(const juce::KeyPress& key) override;
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;

    std::function<void(ScopeId)> onScopeChanged;
    std::function<void(ScopeId)> onMoveToLoader;

private:
    ScopeStatus status { ScopeId::global, ScopeState::ready, "GLOBAL", {} };
};
}
