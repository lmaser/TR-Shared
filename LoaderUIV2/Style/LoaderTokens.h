#pragma once

#include "../../SimpleUIV2/Style/SimpleTokens.h"

namespace TR::LoaderUIV2
{
struct LoaderLayoutTokens
{
    int canonicalWidth = 480;
    int canonicalHeight = 560;
    int pagePadding = SimpleUIV2::SharedSurfaceLayout::pagePadding;
    int headerHeight = SimpleUIV2::SharedSurfaceLayout::headerHeight;
    int taskTabsY = SimpleUIV2::SharedSurfaceLayout::tabsY;
    int taskTabsHeight = SimpleUIV2::SharedSurfaceLayout::tabsHeight;
    int scopeY = 110;
    int signatureHeight = 140;
    int scopeSelectorWidth = 172;
    int scopeSelectorButtonWidth = 28;
    int scopeSpineWidth = 36;
    int scopeSpineGap = 8;
    int scopeSegmentGap = 4;
    int scopeMinimumHitHeight = 44;
    int globalDockHeight = 44;
    int globalDockGap = 8;
    int globalDockBottomMargin = 8;
    int globalConsoleInset = 20;
    int macroY = 264;
    int macroDiameter = 50;
    int macroSlotWidth = 76;
    int macroSideMargin = 20;
    int rowsY = 370;
    int fixedActionHeight = 36;
    int fixedActionGap = 6;
    int rowHeight = SimpleUIV2::SharedSurfaceLayout::rowHeight;
    int scrollbarThickness = SimpleUIV2::SharedSurfaceLayout::scrollbarThickness;
    int viewportRightGap = SimpleUIV2::SharedSurfaceLayout::viewportRightGap;
};

struct LoaderTokens
{
    SimpleUIV2::TypographyTokens type;
    SimpleUIV2::InteractionTokens interaction;
    LoaderLayoutTokens layout;
};

const LoaderTokens& defaultLoaderTokens() noexcept;
}
