#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "evidence/PopupPixelProbe.h"

#include "dvs/ui/ComparisonSurface.h"
#include "dvs/ui/DesktopApplication.h"
#include "dvs/ui/GraphicsBackend.h"
#include "dvs/ui/ReviewController.h"
#include "dvs/ui/ReviewPreferencesController.h"

#include "ReviewRuntime.h"

#include <QElapsedTimer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QTimer>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dvs::app::evidence {
namespace {

struct PopupProbeTarget final {
    std::string_view label;
    std::string_view menuObjectName;
    std::string_view parentMenuObjectName;
};

struct PopupProbeResult final {
    std::string label;
    bool captured = false;
    std::uint64_t sampledPixels = 0U;
    int minAlpha = 0;
    bool passed = false;
    std::string failureReason;
};

[[nodiscard]] PopupProbeResult samplePopupBackground(const std::string_view label,
                                                     const QImage& image) {
    PopupProbeResult result;
    result.label = std::string{label};
    const QImage rgba = image.convertToFormat(QImage::Format_RGBA8888);
    if (rgba.isNull()) {
        result.failureReason = "convert-failed";
        return result;
    }
    result.captured = true;
    // Popup.Window preserves the rounded VcsMenu corners as transparent pixels. Exclude only those
    // four corners so the gate still verifies the top, bottom, left, and right edge centers.
    // VcsMenu uses Theme.radiusLarge (12 logical pixels); retain all straight edge centers.
    constexpr qreal kSafeLogicalCornerExtent = 12.0;
    const int cornerExtent =
        static_cast<int>(std::ceil(kSafeLogicalCornerExtent * rgba.devicePixelRatio()));
    if (cornerExtent <= 0 || rgba.width() <= cornerExtent * 2 ||
        rgba.height() <= cornerExtent * 2) {
        result.failureReason = "no-pixels";
        return result;
    }
    const int horizontalStep = (std::max)(1, rgba.width() / 48);
    const int verticalStep = (std::max)(1, rgba.height() / 48);
    int minimumAlpha = 255;
    std::uint64_t sampledPixels = 0U;
    for (int y = 0; y < rgba.height(); y += verticalStep) {
        const auto* const row = rgba.constScanLine(y);
        const bool inVerticalCorner = y < cornerExtent || y >= rgba.height() - cornerExtent;
        for (int x = 0; x < rgba.width(); x += horizontalStep) {
            const bool inHorizontalCorner = x < cornerExtent || x >= rgba.width() - cornerExtent;
            if (inVerticalCorner && inHorizontalCorner) {
                continue;
            }
            const int offset = x * 4;
            const int alpha = static_cast<int>(row[offset + 3]);
            ++sampledPixels;
            if (alpha < minimumAlpha) {
                minimumAlpha = alpha;
            }
        }
    }
    result.sampledPixels = sampledPixels;
    result.minAlpha = minimumAlpha;
    result.passed = sampledPixels > 0U && minimumAlpha == 255;
    if (!result.passed) {
        result.failureReason = sampledPixels == 0U ? "no-pixels" : "transparent-background";
    }
    return result;
}

} // namespace

[[nodiscard]] int runPopupPixelProbe(int& argc, char** argv, const SmokeSources& sources) {
    dvs::ui::configureGraphicsBackend();
    dvs::ui::DesktopApplication desktop{
        argc,
        argv,
        dvs::ui::DesktopApplicationOptions{
            .smokeMode = true,
            .preferSoftwareDevice = true,
        },
    };
    std::unique_ptr<dvs::app::ReviewRuntime> runtime = dvs::app::ReviewRuntime::create();
    if (!runtime || runtime->controller() == nullptr || runtime->preferences() == nullptr ||
        !desktop.load(*runtime->controller(),
                      *runtime->preferences(),
                      [&runtime](dvs::ui::ComparisonSurface& surface) {
                          return runtime->attachSurface(surface);
                      })) {
        writeStandardError("DVS_POPUP_PIXEL_UI_LOAD_FAILED\n");
        if (runtime) {
            runtime->prepareForSceneGraphRelease();
            desktop.releaseSceneGraph();
            if (!runtime->shutdownAfterSceneGraphRelease()) {
                writeStandardError("DVS_RUNTIME_SHUTDOWN_TIMEOUT\n");
                std::_Exit(EXIT_FAILURE);
            }
        }
        return EXIT_FAILURE;
    }

    enum class Stage : std::uint8_t {
        WaitingForGraphics,
        WaitingForFirstFrame,
        ProbingMenus,
        Completed,
    };

    std::vector<PopupProbeTarget> probeTargets{
        {.label = "file", .menuObjectName = "fileMenu", .parentMenuObjectName = {}},
    };
    if (sources.second.has_value()) {
        probeTargets.push_back(
            {.label = "compare", .menuObjectName = "compareMenu", .parentMenuObjectName = {}});
    }
    if (sources.third.has_value()) {
        probeTargets.push_back({.label = "layout",
                                .menuObjectName = "layoutMenu",
                                .parentMenuObjectName = "compareMenu"});
    }
    probeTargets.push_back(
        {.label = "source", .menuObjectName = "sourceMenu-0", .parentMenuObjectName = {}});

    Stage stage = Stage::WaitingForGraphics;
    std::vector<PopupProbeResult> results;
    bool completed = false;
    bool failed = false;
    std::string failureReason;
    std::size_t probeIndex = 0U;
    QElapsedTimer probeDelay;
    bool probeMenuOpened = false;

    const auto fail = [&](std::string reason) {
        if (!failed) {
            failed = true;
            failureReason = std::move(reason);
            desktop.exit(EXIT_FAILURE);
        }
    };

    QTimer poll;
    poll.setInterval(5);
    QObject::connect(&poll, &QTimer::timeout, runtime->controller(), [&] {
        if (failed || completed) {
            return;
        }
        dvs::ui::ReviewController& controller = *runtime->controller();
        if (hasReviewError(controller) && !controller.busy() && stage != Stage::ProbingMenus) {
            fail("media-error:" + controller.lastErrorTechnicalDetail().toStdString());
            return;
        }

        switch (stage) {
        case Stage::WaitingForGraphics: {
            if (!controller.graphicsReady()) {
                return;
            }
            QList<QUrl> automationSources{localFileUrl(sources.first)};
            if (sources.second.has_value()) {
                automationSources.push_back(localFileUrl(*sources.second));
            }
            if (sources.third.has_value()) {
                automationSources.push_back(localFileUrl(*sources.third));
            }
            if (!desktop.openSourcesForAutomation(automationSources)) {
                fail("open-rejected");
                return;
            }
            stage = Stage::WaitingForFirstFrame;
            return;
        }
        case Stage::WaitingForFirstFrame:
            if (controller.busy()) {
                return;
            }
            if (hasReviewError(controller)) {
                fail("media-error:" + controller.lastErrorTechnicalDetail().toStdString());
                return;
            }
            if (!sources.second.has_value()) {
                PopupProbeResult disabledCompare;
                disabledCompare.label = "compare-disabled";
                disabledCompare.minAlpha = 255;
                disabledCompare.passed = !desktop.openMenuForAutomation("compareMenu") &&
                                         !desktop.menuIsOpenForAutomation("compareMenu");
                if (!disabledCompare.passed) {
                    disabledCompare.failureReason = "disabled-menu-opened";
                }
                results.push_back(std::move(disabledCompare));
            }
            stage = Stage::ProbingMenus;
            probeIndex = 0U;
            probeMenuOpened = false;
            return;
        case Stage::ProbingMenus: {
            if (probeIndex >= probeTargets.size()) {
                stage = Stage::Completed;
                completed = true;
                desktop.exit(EXIT_SUCCESS);
                return;
            }
            const auto& target = probeTargets[probeIndex];
            if (!probeMenuOpened) {
                // Lazy-init retry timer for menu open.
                if (!probeDelay.isValid()) {
                    probeDelay.start();
                }
                // Open parent menu first if needed.
                if (!target.parentMenuObjectName.empty()) {
                    if (!desktop.menuIsOpenForAutomation(target.parentMenuObjectName)) {
                        if (!desktop.openMenuForAutomation(target.parentMenuObjectName)) {
                            if (probeDelay.hasExpired(5000)) {
                                fail(std::string{target.label} + "-parent-open-rejected");
                                return;
                            }
                            return;
                        }
                    }
                }
                if (!desktop.openMenuForAutomation(target.menuObjectName)) {
                    // Retry for up to 5 seconds (the source menu may need QML rendering time).
                    if (probeDelay.hasExpired(5000)) {
                        fail(std::string{target.label} + "-open-rejected");
                        return;
                    }
                    return;
                }
                probeMenuOpened = true;
                probeDelay.restart();
                return;
            }
            // Wait for the popup window to be created and rendered.
            if (probeDelay.elapsed() < 200) {
                return;
            }
            // Capture the popup window.
            const std::optional<QImage> popupImage =
                desktop.capturePopupWindowForAutomation(target.menuObjectName);
            PopupProbeResult probeResult;
            probeResult.label = std::string{target.label};
            if (popupImage.has_value()) {
                probeResult = samplePopupBackground(target.label, *popupImage);
            } else {
                probeResult.captured = false;
                probeResult.failureReason = "popup-window-not-found";
            }
            results.push_back(probeResult);

            // Close menus.
            static_cast<void>(desktop.closeMenuForAutomation(target.menuObjectName));
            if (!target.parentMenuObjectName.empty()) {
                static_cast<void>(desktop.closeMenuForAutomation(target.parentMenuObjectName));
            }
            // Also close any remaining open menus to reset state.
            for (const auto* const name :
                 {"fileMenu", "compareMenu", "analyzeMenu", "viewMenu", "sourceMenu-0"}) {
                if (desktop.menuIsOpenForAutomation(name)) {
                    static_cast<void>(desktop.closeMenuForAutomation(name));
                }
            }

            ++probeIndex;
            probeMenuOpened = false;
            // Reset the retry timer for the next probe target.
            probeDelay = QElapsedTimer{};
            return;
        }
        case Stage::Completed:
            return;
        }
    });

    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(30'000);
    QObject::connect(&timeout, &QTimer::timeout, runtime->controller(), [&] {
        fail("popup-pixel-probe-timeout");
    });
    poll.start();
    timeout.start();
    int result = desktop.exec();
    poll.stop();
    timeout.stop();

    if (!completed && !failed) {
        failed = true;
        failureReason = "popup-pixel-probe-incomplete";
        result = EXIT_FAILURE;
    }

    // Build JSON report.
    QJsonArray probeArray;
    bool allPassed = true;
    for (const auto& probeResult : results) {
        QJsonObject entry;
        entry.insert(QStringLiteral("name"), QString::fromStdString(probeResult.label));
        entry.insert(QStringLiteral("captured"), probeResult.captured);
        entry.insert(QStringLiteral("sampled_pixels"),
                     static_cast<double>(probeResult.sampledPixels));
        entry.insert(QStringLiteral("min_alpha"), probeResult.minAlpha);
        entry.insert(QStringLiteral("pass"), probeResult.passed);
        if (!probeResult.passed) {
            entry.insert(QStringLiteral("failure"),
                         QString::fromStdString(probeResult.failureReason));
            allPassed = false;
        }
        probeArray.append(entry);
    }
    QJsonObject report;
    report.insert(QStringLiteral("probes"), probeArray);
    report.insert(QStringLiteral("passed"), completed && allPassed && !failed);
    if (failed) {
        report.insert(QStringLiteral("failure"), QString::fromStdString(failureReason));
    }
    const auto encodedReport = QJsonDocument{report}.toJson(QJsonDocument::Compact);
    writeStandardError("DVS_POPUP_PIXEL_RESULT " + encodedReport.toStdString() + '\n');

    runtime->prepareForSceneGraphRelease();
    desktop.releaseSceneGraph();
    if (!runtime->shutdownAfterSceneGraphRelease()) {
        writeStandardError("DVS_RUNTIME_SHUTDOWN_TIMEOUT\n");
        std::_Exit(EXIT_FAILURE);
    }
    return result;
}

} // namespace dvs::app::evidence
