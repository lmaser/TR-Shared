#pragma once

#include <JuceHeader.h>

#include <vector>

namespace TR::SimpleUIV2
{
struct SurfaceGeometryRegion
{
    juce::String id;
    juce::Rectangle<int> bounds;
    bool visible = false;
    bool enabled = false;
};

enum class SurfaceGeometryRuleKind
{
    sameLeft,
    sameRight,
    sameTop,
    sameBottom,
    sameWidth,
    sameHeight,
    sameCentreX,
    sameCentreY,
    centredIn,
    containedIn,
    noOverlap,
    equalHorizontalGaps,
    exactHorizontalInset,
    singleHorizontalSeparator,
    focusKeylines,
    stableTextOrigin
};

inline const char* surfaceGeometryRuleName(SurfaceGeometryRuleKind kind) noexcept
{
    switch (kind)
    {
        case SurfaceGeometryRuleKind::sameLeft: return "same-left";
        case SurfaceGeometryRuleKind::sameRight: return "same-right";
        case SurfaceGeometryRuleKind::sameTop: return "same-top";
        case SurfaceGeometryRuleKind::sameBottom: return "same-bottom";
        case SurfaceGeometryRuleKind::sameWidth: return "same-width";
        case SurfaceGeometryRuleKind::sameHeight: return "same-height";
        case SurfaceGeometryRuleKind::sameCentreX: return "same-centre-x";
        case SurfaceGeometryRuleKind::sameCentreY: return "same-centre-y";
        case SurfaceGeometryRuleKind::centredIn: return "centred-in";
        case SurfaceGeometryRuleKind::containedIn: return "contained-in";
        case SurfaceGeometryRuleKind::noOverlap: return "no-overlap";
        case SurfaceGeometryRuleKind::equalHorizontalGaps: return "equal-horizontal-gaps";
        case SurfaceGeometryRuleKind::exactHorizontalInset: return "exact-horizontal-inset";
        case SurfaceGeometryRuleKind::singleHorizontalSeparator: return "single-horizontal-separator";
        case SurfaceGeometryRuleKind::focusKeylines: return "focus-keylines";
        case SurfaceGeometryRuleKind::stableTextOrigin: return "stable-text-origin";
    }
    return "";
}

struct SurfaceGeometryRule
{
    SurfaceGeometryRuleKind kind = SurfaceGeometryRuleKind::sameLeft;
    std::vector<juce::String> regionIds;
    int value = 0;
};

struct SurfaceGeometrySnapshot
{
    juce::String profile;
    juce::Rectangle<int> rootBounds;
    std::vector<SurfaceGeometryRegion> regions;
    std::vector<SurfaceGeometryRule> rules;
};

inline void collectNamedSurfaceRegions(juce::Component& root,
                                       juce::Component& current,
                                       std::vector<SurfaceGeometryRegion>& regions)
{
    const auto id = current.getComponentID();
    if (id.isNotEmpty())
        regions.push_back({ id,
                            root.getLocalArea(&current, current.getLocalBounds()),
                            current.isShowing(), current.isEnabled() });
    for (auto* child : current.getChildren())
        collectNamedSurfaceRegions(root, *child, regions);
}

inline void addSurfaceGeometryRule(SurfaceGeometrySnapshot& snapshot,
                                   SurfaceGeometryRuleKind kind,
                                   std::initializer_list<juce::String> regionIds,
                                   int value = 0)
{
    SurfaceGeometryRule rule;
    rule.kind = kind;
    rule.regionIds.assign(regionIds.begin(), regionIds.end());
    rule.value = value;
    snapshot.rules.push_back(std::move(rule));
}

inline SurfaceGeometrySnapshot captureSurfaceGeometry(juce::Component& root,
                                                      juce::String profile)
{
    SurfaceGeometrySnapshot snapshot;
    snapshot.profile = std::move(profile);
    snapshot.rootBounds = root.getLocalBounds();
    snapshot.regions.push_back({ "root", snapshot.rootBounds, root.isVisible(), root.isEnabled() });
    for (auto* child : root.getChildren())
        collectNamedSurfaceRegions(root, *child, snapshot.regions);
    return snapshot;
}

inline void addSurfaceGeometryRegion(SurfaceGeometrySnapshot& snapshot,
                                     juce::String id,
                                     juce::Rectangle<int> bounds,
                                     bool visible = true,
                                     bool enabled = true)
{
    snapshot.regions.push_back({ std::move(id), bounds, visible, enabled });
}

inline juce::var surfaceGeometryToVar(const SurfaceGeometrySnapshot& snapshot)
{
    auto root = std::make_unique<juce::DynamicObject>();
    root->setProperty("schema", 1);
    root->setProperty("profile", snapshot.profile);
    root->setProperty("width", snapshot.rootBounds.getWidth());
    root->setProperty("height", snapshot.rootBounds.getHeight());
    juce::Array<juce::var> regions;
    for (const auto& region : snapshot.regions)
    {
        auto item = std::make_unique<juce::DynamicObject>();
        item->setProperty("id", region.id);
        item->setProperty("x", region.bounds.getX());
        item->setProperty("y", region.bounds.getY());
        item->setProperty("width", region.bounds.getWidth());
        item->setProperty("height", region.bounds.getHeight());
        item->setProperty("visible", region.visible);
        item->setProperty("enabled", region.enabled);
        regions.add(juce::var(item.release()));
    }
    root->setProperty("regions", regions);
    juce::Array<juce::var> rules;
    for (const auto& rule : snapshot.rules)
    {
        auto item = std::make_unique<juce::DynamicObject>();
        item->setProperty("kind", surfaceGeometryRuleName(rule.kind));
        juce::Array<juce::var> ids;
        for (const auto& id : rule.regionIds) ids.add(id);
        item->setProperty("ids", ids);
        item->setProperty("value", rule.value);
        rules.add(juce::var(item.release()));
    }
    root->setProperty("rules", rules);
    return juce::var(root.release());
}

inline bool writeSurfaceGeometrySnapshot(const SurfaceGeometrySnapshot& snapshot,
                                         const juce::File& output)
{
    output.getParentDirectory().createDirectory();
    output.deleteFile();
    return output.replaceWithText(juce::JSON::toString(surfaceGeometryToVar(snapshot), true));
}
}
