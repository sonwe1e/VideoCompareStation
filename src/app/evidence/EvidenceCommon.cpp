#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "evidence/EvidenceCommon.h"

#include "dvs/application/PlaybackTrace.h"
#include "dvs/platform/TraceSink.h"
#include "dvs/ui/ReviewController.h"

#include "PlaybackTraceEnvironment.h"
#include "ReviewRuntime.h"

#include <QString>

#include <Windows.h>
#include <algorithm>
#include <limits>
#include <memory>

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

[[nodiscard]] double brightPixelRatio(const QImage& source, std::uint64_t& sampledPixels) {
    const QImage image = source.convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull()) {
        sampledPixels = 0U;
        return 0.0;
    }
    const int horizontalStep = (std::max)(1, image.width() / 192);
    const int verticalStep = (std::max)(1, image.height() / 108);
    std::uint64_t brightPixels = 0U;
    sampledPixels = 0U;
    for (int y = 0; y < image.height(); y += verticalStep) {
        const auto* const row = image.constScanLine(y);
        for (int x = 0; x < image.width(); x += horizontalStep) {
            const int offset = x * 4;
            const unsigned int intensity = static_cast<unsigned int>(row[offset]) +
                                           static_cast<unsigned int>(row[offset + 1]) +
                                           static_cast<unsigned int>(row[offset + 2]);
            ++sampledPixels;
            if (intensity >= 96U) {
                ++brightPixels;
            }
        }
    }
    return sampledPixels == 0U
               ? 0.0
               : static_cast<double>(brightPixels) / static_cast<double>(sampledPixels);
}

void installPlaybackTrace(dvs::app::ReviewRuntime& runtime) {
    const std::optional<std::filesystem::path> tracePath =
        dvs::app::playbackTracePathFromEnvironment();
    if (!tracePath.has_value()) {
        return;
    }
    auto sink = std::make_shared<dvs::platform::FileTraceSink>(*tracePath);
    dvs::application::PlaybackTrace::instance().installSink(sink.get());
    dvs::application::PlaybackTrace::instance().enable(dvs::application::traceNowMicroseconds);
    runtime.setTraceSink(std::move(sink));
}

} // namespace dvs::app::evidence
