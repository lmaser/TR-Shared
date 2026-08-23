#pragma once

#include "../../SimpleUIV2/Style/SimpleTokens.h"

namespace TR::SpecialistUIV2
{
// EQ keeps its graph and dock geometry specialist, while sharing the family
// typography and interaction language with SimpleUIV2.
namespace Layout
{
inline constexpr int editorMinimumWidth = 874;
inline constexpr int editorMinimumHeight = 560;
inline constexpr int editorDefaultWidth = 1040;
inline constexpr int editorDefaultHeight = 680;
inline constexpr int editorMaximumWidth = 1600;
inline constexpr int editorMaximumHeight = 1040;
inline constexpr int dockMinimumHeight = 156;
inline constexpr int dockCanonicalHeight = 160;
inline constexpr int dockMaximumHeight = 164;
inline constexpr int canonicalSelectorHeight = 34;
inline constexpr int graphHorizontalInset = 42;
inline constexpr int editorSideInset = 24;
inline constexpr int editorTopInset = 16;
inline constexpr int editorHeaderHeight = 40;
inline constexpr int editorFooterHeight = 16;
inline constexpr int graphDockGap = 6;
inline constexpr int graphToolbarHeight = 34;
inline constexpr int graphBottomClearance = 24;
}

namespace Shape
{
inline constexpr float graphCornerRadius = 8.0f;
inline constexpr float compactControlCornerRadius = 4.0f;
inline constexpr float nodeNormalDiameter = 16.0f;
inline constexpr float nodeSelectedDiameter = 20.0f;
inline constexpr float nodeSelectedKeylineDiameter = 26.0f;
inline constexpr float nodeHoverKeylineDiameter = 22.0f;
inline constexpr float nodeHitDiameter = 36.0f;
inline constexpr float generatedNodeDiameter = 8.0f;
}

namespace Type
{
inline float graphLabel() noexcept { return SimpleUIV2::defaultTokens().type.auxiliary; }
inline float graphReadout() noexcept { return SimpleUIV2::defaultTokens().type.auxiliary; }
inline float graphLegend() noexcept { return SimpleUIV2::defaultTokens().type.auxiliary; }
inline float compactControl() noexcept { return SimpleUIV2::defaultTokens().type.auxiliary; }
}
}
