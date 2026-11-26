#include "evidence/ImageFolderEvidence.h"

#include "dvs/application/PlaybackTrace.h"
#include "dvs/application/SessionSnapshot.h"
#include "dvs/media/StillImageDecoder.h"
#include "dvs/platform/ProcessTelemetry.h"
#include "dvs/platform/TraceSink.h"
#include "dvs/ui/ComparisonSurface.h"
#include "dvs/ui/DesktopApplication.h"
#include "dvs/ui/GraphicsBackend.h"
#include "dvs/ui/ImageFolderPairModel.h"
#include "dvs/ui/ImageReviewController.h"
#include "dvs/ui/PairMetricsController.h"
#include "dvs/ui/PreviewThumbnailController.h"
#include "dvs/ui/ReviewController.h"
#include "dvs/ui/ReviewPreferencesController.h"
#include "dvs/ui/SourceListModel.h"
#include "dvs/ui/StartupMilestone.h"

#include "PlaybackTraceEnvironment.h"
#include "ReviewRuntime.h"

#include <QCryptographicHash>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStringList>
#include <QTimer>
#include <QUrl>

#include <Windows.h>
#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

namespace dvs::app::evidence {
// P4 image-folder evidence entry (T0 baseline). Loads two folders, walks every paired row,
// records the committed image state (paths, sizes, hashes, generation, error text), the
// synchronous open cost, and the UI event-loop gaps caused by GUI-thread decoding. Corrupt /
// missing / different-size / alpha-only fixtures intentionally expose the current behavior —
// including a stale previous pair surviving a failed open — so the "wrong object" symptom is
// reproducible evidence before T1/T2 change any behavior.
struct ImageRowEvidence final {
    int row = -1;
    std::string fileName;
    std::string leftPath;
    std::string rightPath;
    bool hasLeft = false;
    bool hasRight = false;
    bool opened = false;
    bool hasPair = false;
    int primaryWidth = 0;
    int primaryHeight = 0;
    int secondaryWidth = 0;
    int secondaryHeight = 0;
    std::string leftSha256;
    std::string rightSha256;
    qint64 openMilliseconds = -1;
    int contentGeneration = -1;
    std::string errorText;
};

[[nodiscard]] std::optional<ImageFolderInvocation> parseImageFolderInvocation(const int argc,
                                                                              char** const argv) {
    if (argc != 4 || argv == nullptr || std::string_view{argv[1]} != "--ui-image-folder") {
        return std::nullopt;
    }
    return ImageFolderInvocation{
        .left = std::filesystem::path{argv[2]},
        .right = std::filesystem::path{argv[3]},
    };
}

[[nodiscard]] std::string fileSha256Hex(const std::filesystem::path& path) {
    QFile file(QString::fromStdString(path.string()));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    const QByteArray bytes = file.readAll();
    if (bytes.isEmpty()) {
        return {};
    }
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex())
        .toStdString();
}

[[nodiscard]] int
runImageFolderEvidence(int& argc, char** argv, const ImageFolderInvocation& invocation) {
    constexpr std::size_t kMaximumImagePairs = 4096U;
    dvs::ui::configureGraphicsBackend();
    dvs::ui::DesktopApplication desktop{
        argc,
        argv,
        dvs::ui::DesktopApplicationOptions{
            .smokeMode = false,
            .preferSoftwareDevice = false,
            .preferHighRefreshScreen = true,
        },
    };
    std::unique_ptr<dvs::app::ReviewRuntime> runtime = dvs::app::ReviewRuntime::create();
    if (!runtime || runtime->controller() == nullptr || runtime->preferences() == nullptr ||
        !desktop.load(*runtime->controller(),
                      *runtime->preferences(),
                      [&runtime](dvs::ui::ComparisonSurface& surface) {
                          return runtime->attachSurface(surface);
                      })) {
        writeStandardError("DVS_IMAGE_UI_LOAD_FAILED\n");
        if (runtime) {
            runtime->prepareForSceneGraphRelease();
            desktop.releaseSceneGraph();
            static_cast<void>(runtime->shutdownAfterSceneGraphRelease());
        }
        return EXIT_FAILURE;
    }
    installPlaybackTrace(*runtime);

    enum class ImageStage : std::uint8_t {
        WaitingForGraphics,
        WaitingForFolderFirstPair,
        IteratingRows,
        WaitingForRowOpen,
        SingleSideProbe,
        WaitingForSingleSideOpen,
        DifferenceProbe,
        WaitingForDiffPairOpen,
        WaitingForDiff,
        CancelProbe,
        WaitingForReopen,
        Completed,
    };
    ImageStage stage = ImageStage::WaitingForGraphics;
    bool failed = false;
    bool completed = false;
    std::string failureReason;
    QElapsedTimer folderLoadTimer;
    QElapsedTimer openTimer;
    QElapsedTimer diffTimer;
    QElapsedTimer uiLoopHeartbeat;
    qint64 lastHeartbeatTimeMilliseconds = -1;
    std::vector<qint64> uiLoopGapMicroseconds;
    std::size_t peakWorkingSetBytes = 0U;
    std::size_t baselineThreads = 0U;
    std::size_t peakThreads = 0U;
    qint64 loadFoldersMilliseconds = -1;
    std::vector<ImageRowEvidence> rows;
    int iterateRow = 1;
    int folderFirstRow = -1;
    int waitingRow = -1;
    int diffPairRow = -1;
    int completeCountValue = 0;
    int missingCountValue = 0;
    int conflictCountValue = 0;
    int singleSideRow = -1;
    bool singleSideOpened = false;
    bool singleSideAttempted = false;
    std::string singleSideError;
    qint64 diffRecomputeMilliseconds = -1;
    int diffMaxAbsDifference = -1;
    double diffMeanAbsDifference = -1.0;
    bool diffHasResult = false;
    bool diffResampled = false;
    bool diffAlphaOnly = false;
    bool cancelClosed = false;
    bool cancelReopened = false;
    int cancelReopenGeneration = -1;
    QElapsedTimer settleTimer;

    const auto fail = [&](std::string reason) {
        if (!failed) {
            failed = true;
            failureReason = std::move(reason);
            desktop.exit(EXIT_FAILURE);
        }
    };

    auto* const review =
        qobject_cast<dvs::ui::ImageReviewController*>(desktop.imageReviewForAutomation());
    auto* const model =
        qobject_cast<dvs::ui::ImageFolderPairModel*>(desktop.folderPairModelForAutomation());

    // Row index and open time are the evidence record's own fields; the assignments below
    // pin the order, and the int/qint64 pair is inherent to the row/evidence shape.
    // Row index and open time are the evidence record's own fields; the assignments below
    // pin the order, and the int/qint64 pair is inherent to the row/evidence shape.
    const auto captureRow = [&](const int row, const qint64 openMilliseconds, const bool opened) {
        ImageRowEvidence evidence;
        evidence.row = row;
        evidence.opened = opened;
        evidence.openMilliseconds = openMilliseconds;
        if (model != nullptr) {
            const QModelIndex index = model->index(row, 0);
            evidence.fileName = model->data(index, dvs::ui::ImageFolderPairModel::FileNameRole)
                                    .toString()
                                    .toStdString();
            const QUrl leftUrl =
                model->data(index, dvs::ui::ImageFolderPairModel::LeftPathRole).toUrl();
            const QUrl rightUrl =
                model->data(index, dvs::ui::ImageFolderPairModel::RightPathRole).toUrl();
            evidence.hasLeft =
                model->data(index, dvs::ui::ImageFolderPairModel::HasLeftRole).toBool();
            evidence.hasRight =
                model->data(index, dvs::ui::ImageFolderPairModel::HasRightRole).toBool();
            if (leftUrl.isLocalFile()) {
                evidence.leftPath = leftUrl.toLocalFile().toStdString();
            }
            if (rightUrl.isLocalFile()) {
                evidence.rightPath = rightUrl.toLocalFile().toStdString();
            }
        }
        if (review != nullptr) {
            evidence.hasPair = review->hasPair();
            evidence.primaryWidth = review->primaryWidth();
            evidence.primaryHeight = review->primaryHeight();
            evidence.secondaryWidth = review->secondaryWidth();
            evidence.secondaryHeight = review->secondaryHeight();
            evidence.contentGeneration = review->contentGeneration();
            evidence.errorText = review->errorText().toStdString();
        }
        if (evidence.errorText.empty() && model != nullptr) {
            evidence.errorText = model->errorText().toStdString();
        }
        if (!evidence.leftPath.empty()) {
            evidence.leftSha256 = fileSha256Hex(std::filesystem::path{evidence.leftPath});
        }
        if (!evidence.rightPath.empty()) {
            evidence.rightSha256 = fileSha256Hex(std::filesystem::path{evidence.rightPath});
        }
        rows.push_back(std::move(evidence));
    };

    QTimer poll;
    poll.setInterval(5);
    QObject::connect(&poll, &QTimer::timeout, runtime->controller(), [&] {
        dvs::ui::ReviewController& controller = *runtime->controller();
        if (failed || completed) {
            return;
        }
        if (stage != ImageStage::WaitingForGraphics && hasReviewError(controller) &&
            !controller.busy()) {
            fail("media-error:" + controller.lastErrorTechnicalDetail().toStdString());
            return;
        }
        switch (stage) {
        case ImageStage::WaitingForGraphics: {
            if (!controller.graphicsReady()) {
                return;
            }
            baselineThreads = dvs::platform::sampleCurrentProcessTelemetry().threadCount;
            peakThreads = baselineThreads;
            uiLoopHeartbeat.start();
            lastHeartbeatTimeMilliseconds = -1;
            folderLoadTimer.start();
            if (!desktop.loadFolderComparisonForAutomation(
                    QUrl::fromLocalFile(QString::fromStdString(invocation.left.string())),
                    QUrl::fromLocalFile(QString::fromStdString(invocation.right.string())))) {
                fail("folder-load-rejected");
                return;
            }
            loadFoldersMilliseconds = folderLoadTimer.elapsed();
            if (model == nullptr || model->pairCount() <= 0 ||
                model->pairCount() > static_cast<int>(kMaximumImagePairs)) {
                fail("folder-pair-count-invalid");
                return;
            }
            completeCountValue = model->completeCount();
            missingCountValue = model->missingCount();
            conflictCountValue = model->conflictCount();
            folderFirstRow = model->firstCompleteRow();
            if (folderFirstRow < 0) {
                // No complete pair: the sidebar still gets a row walk with every row
                // reporting opened=false.
                stage = ImageStage::IteratingRows;
                iterateRow = 0;
                return;
            }
            // Folder load accepted the first candidate asynchronously; wait for its actual
            // commit before the uniform row walk starts (T4 pending/committed boundary).
            stage = ImageStage::WaitingForFolderFirstPair;
            return;
        }
        case ImageStage::WaitingForFolderFirstPair: {
            if (model == nullptr) {
                fail("folder-model-missing");
                return;
            }
            if (model->openPending()) {
                return;
            }
            if (model->currentPair() != folderFirstRow) {
                fail("first-pair-open-rejected:" + model->errorText().toStdString());
                return;
            }
            stage = ImageStage::IteratingRows;
            iterateRow = 0;
            return;
        }
        case ImageStage::IteratingRows: {
            if (model == nullptr) {
                fail("folder-model-missing");
                return;
            }
            if (iterateRow >= model->pairCount()) {
                stage = ImageStage::SingleSideProbe;
                return;
            }
            const int row = iterateRow;
            const bool complete =
                model->data(model->index(row, 0), dvs::ui::ImageFolderPairModel::HasBothRole)
                    .toBool();
            if (!complete) {
                captureRow(row, 0, false);
                ++iterateRow;
                return;
            }
            openTimer.start();
            if (!model->openPairAt(row)) {
                fail("row-open-rejected:" + model->errorText().toStdString());
                return;
            }
            waitingRow = row;
            stage = ImageStage::WaitingForRowOpen;
            return;
        }
        case ImageStage::WaitingForRowOpen: {
            if (model == nullptr) {
                fail("folder-model-missing");
                return;
            }
            if (model->openPending()) {
                return;
            }
            captureRow(waitingRow, openTimer.elapsed(), model->currentPair() == waitingRow);
            ++iterateRow;
            stage = ImageStage::IteratingRows;
            return;
        }
        case ImageStage::SingleSideProbe: {
            if (model == nullptr) {
                fail("folder-model-missing");
                return;
            }
            if (singleSideAttempted) {
                stage = ImageStage::DifferenceProbe;
                return;
            }
            for (int row = 0; row < model->pairCount(); ++row) {
                const bool hasLeft =
                    model->data(model->index(row, 0), dvs::ui::ImageFolderPairModel::HasLeftRole)
                        .toBool();
                const bool hasRight =
                    model->data(model->index(row, 0), dvs::ui::ImageFolderPairModel::HasRightRole)
                        .toBool();
                if (hasLeft == hasRight) {
                    continue;
                }
                singleSideRow = row;
                singleSideAttempted = true;
                openTimer.start();
                if (!model->openSingleSideAt(row)) {
                    singleSideOpened = false;
                    singleSideError = model->errorText().toStdString();
                    stage = ImageStage::DifferenceProbe;
                    return;
                }
                stage = ImageStage::WaitingForSingleSideOpen;
                return;
            }
            singleSideAttempted = true;
            stage = ImageStage::DifferenceProbe;
            return;
        }
        case ImageStage::WaitingForSingleSideOpen: {
            if (model == nullptr) {
                fail("folder-model-missing");
                return;
            }
            if (model->openPending()) {
                return;
            }
            singleSideOpened = model->currentPair() == singleSideRow;
            if (!singleSideOpened) {
                singleSideError = model->errorText().toStdString();
            }
            stage = ImageStage::DifferenceProbe;
            return;
        }
        case ImageStage::DifferenceProbe: {
            if (diffPairRow < 0) {
                if (model == nullptr) {
                    fail("folder-model-missing");
                    return;
                }
                diffPairRow = model->firstCompleteRow();
                if (diffPairRow < 0) {
                    fail("no-complete-pair-for-diff");
                    return;
                }
                if (!model->openPairAt(diffPairRow)) {
                    fail("diff-pair-open-rejected:" + model->errorText().toStdString());
                    return;
                }
                stage = ImageStage::WaitingForDiffPairOpen;
                return;
            }
            stage = ImageStage::WaitingForDiffPairOpen;
            return;
        }
        case ImageStage::WaitingForDiffPairOpen: {
            if (model == nullptr || review == nullptr) {
                fail("image-review-missing");
                return;
            }
            if (model->openPending()) {
                return;
            }
            if (model->currentPair() != diffPairRow) {
                fail("diff-pair-open-rejected:" + model->errorText().toStdString());
                return;
            }
            // T2: unequal-size pairs only compute a diff after the explicit resample opt-in.
            // T4: this request runs on the loader worker and the probe measures commit latency.
            review->setResampleAllowed(true);
            diffTimer.start();
            review->setCompareMode(static_cast<int>(dvs::ui::ImageReviewController::AbsDifference));
            stage = ImageStage::WaitingForDiff;
            return;
        }
        case ImageStage::WaitingForDiff: {
            if (review == nullptr) {
                fail("image-review-missing");
                return;
            }
            if (review->diffPending()) {
                return;
            }
            diffRecomputeMilliseconds = diffTimer.elapsed();
            diffMaxAbsDifference = review->maxAbsDifference();
            diffMeanAbsDifference = review->meanAbsDifference();
            diffHasResult = review->hasDiffResult();
            diffResampled = review->diffResampled();
            diffAlphaOnly = review->alphaDifferenceOnly();
            review->setCompareMode(static_cast<int>(dvs::ui::ImageReviewController::SideBySide));
            review->setResampleAllowed(false);
            stage = ImageStage::CancelProbe;
            return;
        }
        case ImageStage::CancelProbe: {
            if (review == nullptr) {
                fail("image-review-missing");
                return;
            }
            if (!cancelClosed) {
                review->closeAll();
                cancelClosed = !review->hasPrimary() && !review->hasSecondary();
                return;
            }
            if (!cancelReopened) {
                if (model == nullptr || diffPairRow < 0) {
                    fail("folder-model-missing");
                    return;
                }
                if (!model->openPairAt(diffPairRow)) {
                    fail("cancel-reopen-rejected:" + model->errorText().toStdString());
                    return;
                }
                stage = ImageStage::WaitingForReopen;
                return;
            }
            stage = ImageStage::Completed;
            completed = true;
            desktop.exit(EXIT_SUCCESS);
            return;
        }
        case ImageStage::WaitingForReopen: {
            if (model == nullptr || review == nullptr) {
                fail("image-review-missing");
                return;
            }
            if (model->openPending()) {
                return;
            }
            cancelReopened = review->hasPair() && model->currentPair() == diffPairRow;
            cancelReopenGeneration = review->contentGeneration();
            stage = ImageStage::CancelProbe;
            return;
        }
        case ImageStage::Completed:
            return;
        }
    });

    QTimer heartbeatTimer;
    heartbeatTimer.setInterval(1);
    QObject::connect(&heartbeatTimer, &QTimer::timeout, runtime->controller(), [&] {
        const qint64 now = uiLoopHeartbeat.elapsed();
        if (lastHeartbeatTimeMilliseconds >= 0) {
            uiLoopGapMicroseconds.push_back((now - lastHeartbeatTimeMilliseconds) * 1000);
        }
        lastHeartbeatTimeMilliseconds = now;
    });

    dvs::platform::ProcessTelemetrySampler telemetrySampler;

    QTimer timeout;
    timeout.setSingleShot(true);
    timeout.setInterval(90 * 1000);
    QObject::connect(
        &timeout, &QTimer::timeout, runtime->controller(), [&] { fail("image-evidence-timeout"); });

    poll.start();
    heartbeatTimer.start();
    timeout.start();
    int result = desktop.exec();
    poll.stop();
    heartbeatTimer.stop();
    timeout.stop();
    const dvs::platform::ProcessTelemetry telemetryPeaks = telemetrySampler.stopAndTakePeaks();
    peakWorkingSetBytes = std::max(peakWorkingSetBytes, telemetryPeaks.workingSetBytes);
    peakThreads = std::max(peakThreads, telemetryPeaks.threadCount);

    QElapsedTimer shutdownTimer;
    shutdownTimer.start();
    runtime->prepareForSceneGraphRelease();
    desktop.releaseSceneGraph();
    const bool shutdownCompleted = runtime->shutdownAfterSceneGraphRelease();
    const qint64 shutdownMilliseconds = shutdownTimer.elapsed();
    if (!shutdownCompleted || shutdownMilliseconds > 7000) {
        result = EXIT_FAILURE;
    }

    const auto summarizeGaps = [](std::vector<qint64>& samples) {
        std::ranges::sort(samples);
        return TailSummary{
            .p50 = samples.empty() ? -1 : samples[samples.size() / 2U],
            .p95 = samples.empty() ? -1
                                   : samples[static_cast<std::size_t>(samples.size() * 95U / 100U)],
            .p99 = samples.empty() ? -1
                                   : samples[static_cast<std::size_t>(samples.size() * 99U / 100U)],
            .maximum = samples.empty() ? -1 : samples.back(),
        };
    };
    const TailSummary gaps = summarizeGaps(uiLoopGapMicroseconds);

    QJsonObject report;
    const auto addNumber = [&report](const QString& key, const auto value) {
        report.insert(key, static_cast<double>(value));
    };
    report.insert(QStringLiteral("passed"), result == EXIT_SUCCESS);
    if (failed) {
        report.insert(QStringLiteral("failure"), QString::fromStdString(failureReason));
    }
    addNumber(QStringLiteral("screen_refresh_hz"), desktop.activeScreenRefreshRate());
    report.insert(QStringLiteral("left_folder"), QString::fromStdString(invocation.left.string()));
    report.insert(QStringLiteral("right_folder"),
                  QString::fromStdString(invocation.right.string()));
    addNumber(QStringLiteral("pair_count"), model == nullptr ? 0 : model->pairCount());
    addNumber(QStringLiteral("complete_count"), completeCountValue);
    addNumber(QStringLiteral("missing_count"), missingCountValue);
    addNumber(QStringLiteral("conflict_count"), conflictCountValue);
    report.insert(QStringLiteral("single_side_probe"),
                  QJsonObject{
                      {QStringLiteral("attempted"), singleSideAttempted},
                      {QStringLiteral("row"), singleSideRow},
                      {QStringLiteral("opened"), singleSideOpened},
                      {QStringLiteral("error"), QString::fromStdString(singleSideError)},
                  });
    addNumber(QStringLiteral("load_folders_ms"), loadFoldersMilliseconds);
    QJsonArray rowArray;
    for (const ImageRowEvidence& row : rows) {
        rowArray.append(QJsonObject{
            {QStringLiteral("row"), row.row},
            {QStringLiteral("fileName"), QString::fromStdString(row.fileName)},
            {QStringLiteral("hasLeft"), row.hasLeft},
            {QStringLiteral("hasRight"), row.hasRight},
            {QStringLiteral("opened"), row.opened},
            {QStringLiteral("hasPair"), row.hasPair},
            {QStringLiteral("primaryWidth"), row.primaryWidth},
            {QStringLiteral("primaryHeight"), row.primaryHeight},
            {QStringLiteral("secondaryWidth"), row.secondaryWidth},
            {QStringLiteral("secondaryHeight"), row.secondaryHeight},
            {QStringLiteral("leftSha256"), QString::fromStdString(row.leftSha256)},
            {QStringLiteral("rightSha256"), QString::fromStdString(row.rightSha256)},
            {QStringLiteral("open_ms"), static_cast<double>(row.openMilliseconds)},
            {QStringLiteral("contentGeneration"), row.contentGeneration},
            {QStringLiteral("errorText"), QString::fromStdString(row.errorText)},
        });
    }
    report.insert(QStringLiteral("rows"), rowArray);
    report.insert(
        QStringLiteral("diff_probe"),
        QJsonObject{
            {QStringLiteral("max_abs_difference"), diffMaxAbsDifference},
            {QStringLiteral("mean_abs_difference"), diffMeanAbsDifference},
            {QStringLiteral("recompute_ms"), static_cast<double>(diffRecomputeMilliseconds)},
            {QStringLiteral("has_diff_result"), diffHasResult},
            {QStringLiteral("diff_resampled"), diffResampled},
            {QStringLiteral("alpha_difference_only"), diffAlphaOnly},
        });
    report.insert(QStringLiteral("cancel_probe"),
                  QJsonObject{
                      {QStringLiteral("closed"), cancelClosed},
                      {QStringLiteral("reopened"), cancelReopened},
                      {QStringLiteral("reopen_generation"), cancelReopenGeneration},
                  });
    addNumber(QStringLiteral("ui_loop_gap_p50_ms"), gaps.p50 < 0 ? -1 : gaps.p50 / 1000);
    addNumber(QStringLiteral("ui_loop_gap_p95_ms"), gaps.p95 < 0 ? -1 : gaps.p95 / 1000);
    addNumber(QStringLiteral("ui_loop_gap_p99_ms"), gaps.p99 < 0 ? -1 : gaps.p99 / 1000);
    addNumber(QStringLiteral("ui_loop_gap_max_ms"), gaps.maximum < 0 ? -1 : gaps.maximum / 1000);
    addNumber(QStringLiteral("ui_loop_gap_count"),
              static_cast<double>(uiLoopGapMicroseconds.size()));
    addNumber(QStringLiteral("peak_working_set_bytes"), peakWorkingSetBytes);
    addNumber(QStringLiteral("baseline_threads"), baselineThreads);
    addNumber(QStringLiteral("peak_threads"), peakThreads);
    addNumber(QStringLiteral("shutdown_ms"), shutdownMilliseconds);
    const auto encodedReport = QJsonDocument{report}.toJson(QJsonDocument::Compact);
    writeStandardError("DVS_IMAGE_RESULT " + encodedReport.toStdString() + '\n');
    // A GUI-subsystem process started from a script has no readable stderr, so the console line
    // above reaches nobody and this harness used to leave no artifact at all - a run looked like a
    // silent no-op. Mirror the report into the evidence directory when one is given, the same way
    // the video harness writes its files there.
    const QString imageEvidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!imageEvidenceDirectory.isEmpty() && QDir().mkpath(imageEvidenceDirectory)) {
        QSaveFile reportFile{
            QDir{imageEvidenceDirectory}.filePath(QStringLiteral("image-folder-report.json"))};
        if (reportFile.open(QIODevice::WriteOnly)) {
            static_cast<void>(reportFile.write(encodedReport));
            static_cast<void>(reportFile.commit());
        }
    }
    if (!shutdownCompleted) {
        writeStandardError("DVS_RUNTIME_SHUTDOWN_TIMEOUT\n");
        std::_Exit(EXIT_FAILURE);
    }
    return result;
}

} // namespace dvs::app::evidence
