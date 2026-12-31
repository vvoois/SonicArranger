#pragma once
#include <cstddef>
#include <optional>

namespace sa {
enum class RepeatMode { None, Song, List };

// A standalone module has no list index. Repeating a song restarts the
// selected subsong; repeating a list wraps only at its last entry.
struct FollowingEntry { int index; bool sameSong; };
inline std::optional<FollowingEntry> Following(int index, std::size_t count, RepeatMode repeat) {
    if (repeat == RepeatMode::Song) return FollowingEntry{index, true};
    if (index < 0 || static_cast<std::size_t>(index) >= count) return std::nullopt;
    if (static_cast<std::size_t>(index) + 1 < count) return FollowingEntry{index + 1, false};
    if (repeat == RepeatMode::List) return FollowingEntry{0, false};
    return std::nullopt;
}
inline std::optional<int> Navigate(int index, std::size_t count, int direction, RepeatMode repeat) {
    if (!count) return std::nullopt;
    if (index < 0 || static_cast<std::size_t>(index) >= count)
        return direction > 0 ? 0 : static_cast<int>(count - 1);
    int target = index + direction;
    if (target >= 0 && static_cast<std::size_t>(target) < count) return target;
    if (repeat == RepeatMode::List) return direction > 0 ? 0 : static_cast<int>(count - 1);
    return std::nullopt;
}
} // namespace sa
