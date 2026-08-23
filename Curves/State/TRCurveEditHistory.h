#pragma once

#include <cstddef>
#include <utility>
#include <vector>

namespace TR::Curves
{
template <typename State>
class EditHistory
{
public:
    explicit EditHistory(std::size_t maximumEntriesToKeep = 64)
        : maximumEntries(maximumEntriesToKeep)
    {
    }

    void reset(State initial)
    {
        entries.clear();
        entries.push_back(std::move(initial));
        currentIndex = 0;
    }

    bool push(const State& next)
    {
        if (currentIndex >= 0
            && entries[static_cast<std::size_t>(currentIndex)] == next)
            return false;

        entries.resize(static_cast<std::size_t>(currentIndex + 1));
        entries.push_back(next);
        if (entries.size() > maximumEntries)
            entries.erase(entries.begin());
        currentIndex = static_cast<int>(entries.size()) - 1;
        return true;
    }

    const State* restore(int index)
    {
        if (index < 0 || index >= static_cast<int>(entries.size())) return nullptr;
        currentIndex = index;
        return &entries[static_cast<std::size_t>(currentIndex)];
    }

    const State* undo() { return restore(currentIndex - 1); }
    const State* redo() { return restore(currentIndex + 1); }

    bool canUndo() const noexcept { return currentIndex > 0; }
    bool canRedo() const noexcept
    {
        return currentIndex >= 0 && currentIndex + 1 < static_cast<int>(entries.size());
    }
    int index() const noexcept { return currentIndex; }
    int size() const noexcept { return static_cast<int>(entries.size()); }

private:
    std::vector<State> entries;
    std::size_t maximumEntries = 64;
    int currentIndex = -1;
};
}
