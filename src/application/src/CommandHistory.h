#pragma once

#include "dvs/application/RequestContext.h"

#include <compare>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>

namespace dvs::application {

// Owned by the coordinator worker. Keep disjoint, non-adjacent inclusive intervals
// per session and epoch. An unseen ID in a gap is valid even after higher IDs arrive.
class CommandHistory final {
public:
    [[nodiscard]] bool claim(const CommandContext& context) {
        const auto id = context.commandId.value();
        const Key key{context.sessionId, context.sessionEpoch, id};
        const auto right = ranges_.upper_bound(key);
        const auto left = right == ranges_.begin() ? ranges_.end() : std::prev(right);
        const bool hasLeft = left != ranges_.end() && key.sameScope(left->first);
        if (hasLeft && id <= left->second) {
            return false;
        }

        // Within a scope the right start is strictly greater than id. Subtracting
        // ordered endpoints also handles zero and UINT64_MAX without wrapping.
        const bool joinsRight =
            right != ranges_.end() && key.sameScope(right->first) && right->first.start - id == 1U;
        const auto end = joinsRight ? right->second : id;
        if (hasLeft && id - left->second == 1U) {
            left->second = end;
        } else {
            ranges_.emplace_hint(right, key, end);
        }
        if (joinsRight) {
            ranges_.erase(right);
        }
        return true;
    }

    [[nodiscard]] std::size_t recordCount() const noexcept {
        return ranges_.size();
    }

private:
    struct Key final {
        domain::SessionId session;
        domain::SessionEpoch epoch;
        std::uint64_t start;

        [[nodiscard]] auto operator<=>(const Key&) const = default;

        [[nodiscard]] bool sameScope(const Key& other) const noexcept {
            return session == other.session && epoch == other.epoch;
        }
    };

    std::map<Key, std::uint64_t> ranges_;
};

} // namespace dvs::application
