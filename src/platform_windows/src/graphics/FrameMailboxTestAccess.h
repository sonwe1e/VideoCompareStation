#pragma once

#include <mutex>

namespace dvs::platform {

class FrameMailbox;

// Hold the production mutex during a scene-graph draw without changing its try-lock path.
class FrameMailboxTestAccess final {
public:
    [[nodiscard]] static std::unique_lock<std::mutex> lock(FrameMailbox& mailbox);
};

} // namespace dvs::platform
