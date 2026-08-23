#pragma once

#include <cstdint>

namespace TR::SimpleUIV2
{
// Values shared by every fixed TR surface. Family-specific layout structs may
// add geometry, but these shell constants have one source of truth.
namespace SharedSurfaceLayout
{
inline constexpr int pagePadding = 20;
inline constexpr int headerHeight = 64;
inline constexpr int tabsY = 68;
inline constexpr int tabsHeight = 36;
inline constexpr int rowHeight = 42;
inline constexpr int scrollbarThickness = 6;
inline constexpr int viewportRightGap = 2;
inline constexpr int workspaceHorizontalInset = 20;
// Shared visual baseline for bottom-row actions across adjacent product docks.
inline constexpr int footerActionCentreFromBottom = 33;
}

struct TypographyTokens
{
    float pluginMark = 29.0f;
    float functional = 12.0f;
    float macroValue = 13.0f;
    float contextualChip = 11.0f;
    float tooltip = 12.0f;
    float selectorMetadata = 11.0f;
    float auxiliary = 10.5f;
};

struct InteractionTokens
{
    int minimumHitTarget = 24;
    int preferredHitTarget = 28;
    int focusRingWidth = 2;
    int tooltipDelayMs = 525;
};

struct LayoutTokens
{
    int canonicalWidth = 448;
    int canonicalHeight = 560;
    int minimumWidth = 420;
    int pagePadding = SharedSurfaceLayout::pagePadding;
    int itemGap = 5;
    int headerHeight = SharedSurfaceLayout::headerHeight;
    int tabsY = SharedSurfaceLayout::tabsY;
    int tabsHeight = SharedSurfaceLayout::tabsHeight;
    int signatureY = 110;
    int signatureHeight = 72;
    int macroY = 194;
    int macroDiameter = 76;
    int macroSideMargin = 20;
    int macroDeckHeight = 278;
    int rowsY = 330;
    int fixedActionHeight = 36;
    int fixedActionGap = 6;
    int rowHeight = SharedSurfaceLayout::rowHeight;
    int linearTrackInset = 10;
    int taskRailCentreCompensation = 4;
    int thumbToValueClearance = 19;
    int segmentedRailX = 98;
    int segmentedRailWidth = 220;
    int segmentedLabelClearance = 16;
    int segmentedItemGap = 4;
    int segmentedOuterInset = 8;
    int groupLabelHeight = 20;
    int groupGap = 6;
    int scrollbarThickness = SharedSurfaceLayout::scrollbarThickness;
    int viewportRightGap = SharedSurfaceLayout::viewportRightGap;
    int groupMinimumHeight = 96;
};

struct ColourTokens
{
    std::uint32_t background = 0xff1a1716u;
    std::uint32_t surface = 0xff26211fu;
    std::uint32_t text = 0xffeee8e3u;
    std::uint32_t secondaryText = 0xffab9d97u;
    std::uint32_t divider = 0xff554843u;
    std::uint32_t accent = 0xfff04b3eu;
    std::uint32_t focus = 0xfff04b3eu;
    std::uint32_t processedSignal = 0xfff29a5bu;
    std::uint32_t meterSignal = 0xff927b72u;
    std::uint32_t meterPeak = 0xffd8cbc4u;
    std::uint32_t error = 0xffff6b62u;
    std::uint32_t band1 = 0xfff04b3eu;
    std::uint32_t band2 = 0xfff29a5bu;
    std::uint32_t band3 = 0xffe3c65du;
    std::uint32_t band4 = 0xff72b9a1u;
    std::uint32_t band5 = 0xff8f83d8u;
    // Snapshot-comparison roles deliberately do not reuse any band colour.
    // Colour is reinforced by line style at the consumer, so A/B/Effective
    // remain distinguishable for colour-vision deficiencies and overlap.
    std::uint32_t endpointAResponse = 0xff4f9dffu;
    std::uint32_t endpointBResponse = 0xffff6faeu;
    std::uint32_t effectiveResponse = 0xfff7f2edu;
};

struct SimpleTokens
{
    TypographyTokens type;
    InteractionTokens interaction;
    LayoutTokens layout;
    ColourTokens colour;
};

const SimpleTokens& defaultTokens() noexcept;
}
