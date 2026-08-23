#pragma once

#include "SimpleUiRuntime.h"

#include <algorithm>
#include <vector>

namespace TR::SimpleUIV2
{
enum class SurfaceFamily
{
    simple,
    loader,
    matrix
};

enum class SlotPolicy
{
    compact,
    semantic
};

struct SurfaceGridProfile
{
    SurfaceFamily family = SurfaceFamily::simple;
    int horizontalInset = 20;
    int rowGap = 6;
    int cellGap = 6;
    int rowHeight = 42;
    SlotPolicy conditionalSlotPolicy = SlotPolicy::semantic;
};

inline constexpr SurfaceGridProfile simpleSurfaceGrid() noexcept
{
    return { SurfaceFamily::simple, 20, 6, 6, 42, SlotPolicy::semantic };
}

inline constexpr SurfaceGridProfile loaderSurfaceGrid() noexcept
{
    return { SurfaceFamily::loader, 20, 6, 6, 42, SlotPolicy::semantic };
}

inline constexpr SurfaceGridProfile matrixSurfaceGrid() noexcept
{
    return { SurfaceFamily::matrix, 20, 8, 8, 44, SlotPolicy::semantic };
}

inline Bounds surfaceContentFrame(Bounds bounds,
                                  const SurfaceGridProfile& profile) noexcept
{
    bounds.x += profile.horizontalInset;
    bounds.width = std::max(0, bounds.width - profile.horizontalInset * 2);
    return bounds;
}

// Residual pixels are assigned from left to right. The complete input width is
// consumed exactly: no unexplained trailing gutter is permitted.
inline std::vector<Bounds> calculateSurfaceCells(Bounds bounds, int count, int gap)
{
    std::vector<Bounds> cells;
    if (count <= 0 || bounds.empty()) return cells;

    gap = std::max(0, gap);
    const auto available = std::max(0, bounds.width - gap * (count - 1));
    const auto base = available / count;
    auto residual = available % count;
    auto x = bounds.x;
    cells.reserve(static_cast<std::size_t>(count));
    for (int index = 0; index < count; ++index)
    {
        const auto width = base + (residual-- > 0 ? 1 : 0);
        cells.push_back({ x, bounds.y, width, bounds.height });
        x += width + gap;
    }
    return cells;
}

inline bool cellsConsumeFrameExactly(const std::vector<Bounds>& cells,
                                     Bounds frame,
                                     int gap) noexcept
{
    if (cells.empty()) return false;
    if (cells.front().x != frame.x
        || cells.back().right() != frame.right()) return false;
    for (std::size_t index = 1; index < cells.size(); ++index)
        if (cells[index].x - cells[index - 1].right() != gap) return false;
    return true;
}
}
