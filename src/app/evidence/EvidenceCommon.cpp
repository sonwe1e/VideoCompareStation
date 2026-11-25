#include "evidence/EvidenceCommon.h"

#include "dvs/ui/ReviewController.h"

#include <QString>

#include <Windows.h>

#include <algorithm>
#include <limits>

namespace dvs::app::evidence {

void writeStandardError(std::string_view message) noexcept {
    const HANDLE standardError = GetStdHandle(STD_ERROR_HANDLE);
    if (standardError == nullptr || standardError == INVALID_HANDLE_VALUE) {
        return;
    }
    while (!message.empty()) {
        const std::size_t chunkSize =
            std::min<std::size_t>(message.size(), (std::numeric_limits<DWORD>::max)());
        DWORD written = 0U;
        if (WriteFile(
                standardError, message.data(), static_cast<DWORD>(chunkSize), &written, nullptr) ==
                FALSE ||
            written == 0U) {
            return;
        }
        message.remove_prefix(written);
    }
}

[[nodiscard]] bool hasReviewError(const dvs::ui::ReviewController& controller) {
    return !controller.sourceAErrorKey().isEmpty() || !controller.sourceBErrorKey().isEmpty() ||
           !controller.sourceCErrorKey().isEmpty() || !controller.pairErrorKey().isEmpty();
}

[[nodiscard]] QUrl localFileUrl(const std::filesystem::path& path) {
    return QUrl::fromLocalFile(QString::fromStdWString(path.wstring()));
}

} // namespace dvs::app::evidence
