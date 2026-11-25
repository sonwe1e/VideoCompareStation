#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "evidence/UpgradeSettingsSmoke.h"

#include "dvs/ui/ComparisonSurface.h"
#include "dvs/ui/DesktopApplication.h"
#include "dvs/ui/GraphicsBackend.h"
#include "dvs/ui/ReviewController.h"
#include "dvs/ui/ReviewPreferencesController.h"

#include "ReviewRuntime.h"

#include <QList>
#include <QTimer>
#include <QUrl>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

namespace dvs::app::evidence {

[[nodiscard]] int runUpgradeSettingsSmoke(int& argc, char** argv, const SmokeSources& sources) {
    if (!sources.second.has_value()) {
        writeStandardError("DVS_UPGRADE_SETTINGS_SMOKE_REQUIRES_TWO_SOURCES\n");
        return EXIT_FAILURE;
    }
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
        writeStandardError("DVS_UPGRADE_SETTINGS_UI_LOAD_FAILED\n");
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
        WaitingForPreferences,
        WaitingForGraphics,
        WaitingForFirstFrame,
        WaitingForEffectiveState,
    };
    Stage stage = Stage::WaitingForPreferences;
    bool passed = false;
    bool failed = false;
    std::string failureReason;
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
        dvs::ui::ReviewController& controller = *runtime->controller();
        const dvs::ui::ReviewPreferencesController& preferences = *runtime->preferences();
        switch (stage) {
        case Stage::WaitingForPreferences:
            if (preferences.viewMode() != dvs::ui::ReviewPreferencesController::ViewMode::Wipe ||
                preferences.differenceEdge() !=
                    dvs::ui::ReviewPreferencesController::DifferenceEdge::Edge0And2) {
                return;
            }
            stage = Stage::WaitingForGraphics;
            return;
        case Stage::WaitingForGraphics: {
            if (!controller.graphicsReady()) {
                return;
            }
            const QList<QUrl> automationSources{localFileUrl(sources.first),
                                                localFileUrl(*sources.second)};
            if (!desktop.openSourcesForAutomation(automationSources)) {
                fail("upgrade-settings-open-rejected");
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
                fail("upgrade-settings-media-error");
                return;
            }
            if (controller.currentFrame() != 0) {
                return;
            }
            stage = Stage::WaitingForEffectiveState;
            return;
        case Stage::WaitingForEffectiveState: {
            const std::optional<int> effectiveMode =
                desktop.objectIntPropertyForAutomation("dualVideoSurface", "viewMode");
            const std::optional<int> effectiveEdge =
                desktop.objectIntPropertyForAutomation("dualVideoSurface", "differenceEdge");
            if (!effectiveMode.has_value() || !effectiveEdge.has_value()) {
                return;
            }
            if (*effectiveMode != static_cast<int>(dvs::ui::ComparisonSurface::Wipe) ||
                *effectiveEdge != static_cast<int>(dvs::ui::ComparisonSurface::Edge0And1)) {
                return;
            }
            passed = true;
            desktop.exit(EXIT_SUCCESS);
            return;
        }
        }
    });

    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(15'000);
    QObject::connect(&timeout, &QTimer::timeout, runtime->controller(), [&] {
        fail("upgrade-settings-timeout");
    });
    poll.start();
    timeout.start();
    int result = desktop.exec();
    poll.stop();
    timeout.stop();
    if (!passed) {
        result = EXIT_FAILURE;
        if (!failed) {
            failureReason = "upgrade-settings-incomplete";
        }
        writeStandardError("DVS_UPGRADE_SETTINGS_SMOKE_FAILED " + failureReason + '\n');
    }

    runtime->prepareForSceneGraphRelease();
    desktop.releaseSceneGraph();
    if (!runtime->shutdownAfterSceneGraphRelease()) {
        writeStandardError("DVS_RUNTIME_SHUTDOWN_TIMEOUT\n");
        std::_Exit(EXIT_FAILURE);
    }
    return result;
}

} // namespace dvs::app::evidence
