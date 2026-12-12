#include "dvs/application/MediaPaths.h"
#include "dvs/domain/ComparisonValidator.h"
#include "dvs/domain/FrameTimeline.h"
#include "dvs/persistence/IssueRecordRepository.h"
#include "dvs/ui/ImageFolderPairModel.h"
#include "dvs/ui/ImageReviewController.h"
#include "dvs/ui/IssueLogController.h"
#include "dvs/ui/ReviewController.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTemporaryDir>
#include <QUrl>

#include <filesystem>
#include <gtest/gtest.h>
#include <memory>
#include <utility>
#include <vector>

namespace dvs::ui {
namespace {

void ensureCoreApplication() {
    if (QCoreApplication::instance() != nullptr) {
        return;
    }
    static int argumentCount = 1;
    static char applicationName[] = "IssueLogControllerTests";
    static char* arguments[] = {applicationName, nullptr};
    static QCoreApplication application{argumentCount, arguments};
    static_cast<void>(application);
}

[[nodiscard]] application::SessionSnapshot makeReadySnapshot(const std::vector<QString>& paths,
                                                             const std::size_t referenceIndex) {
    application::SessionSnapshot snapshot;
    snapshot.sessionId = domain::SessionId{17U};
    snapshot.sessionEpoch = domain::SessionEpoch{3U};
    snapshot.playbackGeneration = domain::PlaybackGeneration{5U};
    snapshot.deviceGeneration = domain::DeviceGeneration{2U};
    snapshot.graphicsReady = true;
    snapshot.sessionState = domain::SessionState::kReady;
    snapshot.playbackState = domain::PlaybackState::kPaused;

    const auto rate = domain::RationalRate::create(30, 1);
    EXPECT_TRUE(rate);

    std::vector<domain::ComparisonSource> sources;
    sources.reserve(paths.size());
    for (std::size_t index = 0U; index < paths.size(); ++index) {
        const QFileInfo info{paths[index]};
        sources.push_back(domain::ComparisonSource{
            .id = static_cast<domain::SourceId>(index),
            .role = index == referenceIndex ? domain::ComparisonRole::kReference
                                            : domain::ComparisonRole::kPrediction,
            .descriptor =
                domain::MediaDescriptor{
                    .normalizedPath = std::filesystem::path{paths[index].toStdWString()},
                    .extent = domain::MediaExtent{.width = 1'920U, .height = 1'080U},
                    .frameRate = rate.value(),
                    .frameCount =
                        domain::FrameCountInfo{
                            .value = 12U,
                            .origin = domain::FrameCountOrigin::kReported,
                        },
                    .duration = domain::MediaTime{400'000},
                    .codecId = "h264",
                    .pixelFormatId = "nv12",
                    .bitDepth = 8U,
                    .decodeCapabilities =
                        domain::DecodeCapabilities{
                            .softwareDecode = true,
                            .d3d11VaDecode = true,
                        },
                    .timingConfidence = domain::TimingConfidence::kVerifiedCfr,
                    .sourceIdentity =
                        domain::SourceFileIdentity{
                            .byteSize = static_cast<std::uint64_t>(info.size()),
                            .modifiedUtcMilliseconds = info.lastModified().toMSecsSinceEpoch(),
                            .fingerprintSha256 = std::string(64U, '0'),
                        },
                },
            .displayName = std::string{"Source "} + static_cast<char>('A' + index),
        });
    }
    auto validated = domain::ComparisonValidator::validate(std::move(sources));
    EXPECT_TRUE(validated);
    snapshot.validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(validated).value().set);
    for (const auto& source : snapshot.validatedComparison->sources()) {
        snapshot.sources.push_back(application::SessionSourceView{
            .sourceId = source.id,
            .role = source.role,
            .displayName = source.displayName,
        });
    }
    snapshot.canonicalFrameCount =
        static_cast<std::uint64_t>(snapshot.validatedComparison->canonicalFrameCount());
    return snapshot;
}

[[nodiscard]] bool writeFile(const QString& path) {
    QFile file{path};
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    return file.write("fixture") == 7;
}

class FakeBackend final {
public:
    application::SessionSnapshot currentSnapshot;
};

[[nodiscard]] ReviewController::Dependencies
dependenciesFor(const std::shared_ptr<FakeBackend>& backend) {
    return ReviewController::Dependencies{
        .submit =
            [](application::PlaybackCommand) { return application::PortSubmitResult::Accepted; },
        .snapshot = [backend]() -> std::shared_ptr<const application::SessionSnapshot> {
            return std::make_shared<const application::SessionSnapshot>(backend->currentSnapshot);
        },
        .takeCompletedCommands = [] { return std::vector<application::CommandTerminal>{}; },
        .decoderBackendStates = [] { return std::vector<ReviewController::DecoderBackendState>{}; },
        .eventDriven = true,
    };
}

class IssueLogControllerTests : public ::testing::Test {
protected:
    void SetUp() override {
        ASSERT_TRUE(tempDir_.isValid());
        repository_ = std::make_unique<persistence::IssueRecordRepository>(
            (tempDir_.path() + QStringLiteral("/issues.json")).toStdString());
        controller_ = std::make_unique<IssueLogController>(repository_.get());
    }

    QTemporaryDir tempDir_;
    std::unique_ptr<persistence::IssueRecordRepository> repository_;
    std::unique_ptr<IssueLogController> controller_;
};

TEST_F(IssueLogControllerTests, SavesAndReloadsManualIssueLog) {
    ImageReviewController image;
    controller_->setImageController(&image);
    controller_->setWorkspaceMode(QStringLiteral("image"));
    ASSERT_TRUE(controller_->captureCurrentIssue(QStringLiteral("note-a")));
    ASSERT_TRUE(controller_->saveIssues(
        QUrl::fromLocalFile(tempDir_.path() + QStringLiteral("/issues.json"))));
    controller_->clearIssues();
    EXPECT_EQ(controller_->count(), 0);
    ASSERT_TRUE(controller_->loadIssues(
        QUrl::fromLocalFile(tempDir_.path() + QStringLiteral("/issues.json"))));
    EXPECT_EQ(controller_->count(), 1);
    const QVariantMap issue = controller_->issueAt(0);
    EXPECT_EQ(issue.value(QStringLiteral("note")).toString(), QStringLiteral("note-a"));
    EXPECT_FALSE(issue.value(QStringLiteral("hasValidPresentation")).toBool());
}

// The log is JSON: pointing the save dialog at footage would replace the video or picture with
// text, so the controller refuses media extensions regardless of which sources are open.
TEST_F(IssueLogControllerTests, RefusesToSaveTheLogOverAMediaFile) {
    ImageReviewController image;
    controller_->setImageController(&image);
    controller_->setWorkspaceMode(QStringLiteral("image"));
    ASSERT_TRUE(controller_->captureCurrentIssue(QStringLiteral("note-media")));

    QStringList extensions{".mp4", ".mkv", ".mov", ".avi", ".m4v"};
    for (const auto extension : application::stillImageExtensions()) {
        extensions.push_back(
            QString::fromWCharArray(extension.data(), static_cast<qsizetype>(extension.size())));
    }
    for (const auto& suffix : std::as_const(extensions)) {
        for (const auto& spelling : {suffix, suffix.toUpper()}) {
            const auto path = tempDir_.filePath(QStringLiteral("reviewed") + spelling);
            SCOPED_TRACE(path.toStdString());
            ASSERT_TRUE(writeFile(path));
            EXPECT_FALSE(controller_->saveIssues(QUrl::fromLocalFile(path)));
            EXPECT_TRUE(controller_->statusText().contains(QStringLiteral("媒体文件")));
            QFile file{path};
            ASSERT_TRUE(file.open(QIODevice::ReadOnly));
            EXPECT_EQ(file.readAll(), QByteArrayLiteral("fixture"));
        }
    }

    // A JSON target still saves, so the guard is not refusing every destination.
    ASSERT_TRUE(controller_->saveIssues(
        QUrl::fromLocalFile(tempDir_.path() + QStringLiteral("/issues.json"))));
    EXPECT_TRUE(controller_->statusText().contains(QStringLiteral("已保存")));
}

TEST_F(IssueLogControllerTests, CapturesPerSideFramePtsAndMappingFromCommittedSnapshot) {
    ensureCoreApplication();
    const QString pathA = tempDir_.path() + QStringLiteral("/a.mp4");
    const QString pathB = tempDir_.path() + QStringLiteral("/b.mp4");
    ASSERT_TRUE(writeFile(pathA));
    ASSERT_TRUE(writeFile(pathB));

    auto backend = std::make_shared<FakeBackend>();
    backend->currentSnapshot = makeReadySnapshot({pathA, pathB}, 0U);
    backend->currentSnapshot.displayedFrame = domain::FrameId{7};
    backend->currentSnapshot.presentedSources = {
        application::PresentedSourceState{
            .sourceId = 0U,
            .sourceFrameId = domain::FrameId{7},
            .matchKind = application::FrameMatchKind::ExactIndex,
            .alignmentConfidence = 1.0F,
            .presentationTime = domain::MediaTime{233'000},
        },
        application::PresentedSourceState{
            .sourceId = 1U,
            .sourceFrameId = domain::FrameId{9},
            .matchKind = application::FrameMatchKind::AutoAligned,
            .alignmentConfidence = 0.95F,
            .presentationTime = domain::MediaTime{301'000},
        },
    };
    backend->currentSnapshot.alignmentRevision = 5U;
    ReviewController review{dependenciesFor(backend)};
    controller_->setReviewController(&review);
    controller_->setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(controller_->captureCurrentIssue(QStringLiteral("offset-note")));

    const std::string path = (tempDir_.path() + QStringLiteral("/issues.json")).toStdString();
    ASSERT_TRUE(controller_->saveIssues(QUrl::fromLocalFile(QString::fromStdString(path))));
    const application::IssueRecordIoResult loaded = repository_->load(path);
    ASSERT_TRUE(loaded.ok) << loaded.error;
    ASSERT_EQ(loaded.records.size(), 1U);
    const application::IssueRecord& record = loaded.records.front();
    EXPECT_TRUE(record.hasValidPresentation);
    EXPECT_EQ(record.alignmentRevision, 5U);
    ASSERT_EQ(record.sources.size(), 2U);

    const application::IssueSourceRef& sourceA = record.sources[0];
    EXPECT_TRUE(sourceA.hasPresentation);
    EXPECT_EQ(sourceA.displayIndex, 7);
    EXPECT_EQ(sourceA.presentationTimestampTicks, 233'000);
    EXPECT_EQ(sourceA.timeBaseNumerator, 1);
    EXPECT_EQ(sourceA.timeBaseDenominator, 1'000'000);
    EXPECT_EQ(sourceA.presentationMatchKind, 0); // ExactIndex

    const application::IssueSourceRef& sourceB = record.sources[1];
    EXPECT_TRUE(sourceB.hasPresentation);
    EXPECT_EQ(sourceB.displayIndex, 9);
    EXPECT_EQ(sourceB.presentationTimestampTicks, 301'000);
    EXPECT_EQ(sourceB.presentationMatchKind, 2); // AutoAligned

    // Restore targets the canonical source's actual frame, never an arbitrary side.
    controller_->clearIssues();
    ASSERT_TRUE(controller_->loadIssues(QUrl::fromLocalFile(QString::fromStdString(path))));
    const QVariantMap restore = controller_->restoreIssue(0);
    EXPECT_EQ(restore.value(QStringLiteral("decision")).toString(), QStringLiteral("ready"));
    EXPECT_EQ(restore.value(QStringLiteral("frame")).toLongLong(), 7);
}

// A video capture must persist the surface's real zoom and the reference (GT) identity. The
// zoom default of 1.0 used to collapse restoreViewport's valid centre range to exactly 0.5,
// silently rejecting the whole viewport restore for any panned state, and the reference slot
// was never recorded at all even though openSources() needs it to rebuild the comparison.
TEST_F(IssueLogControllerTests, CapturesVideoZoomAndReferenceIdentity) {
    ensureCoreApplication();
    const QString pathA = tempDir_.path() + QStringLiteral("/a.mp4");
    const QString pathB = tempDir_.path() + QStringLiteral("/b.mp4");
    ASSERT_TRUE(writeFile(pathA));
    ASSERT_TRUE(writeFile(pathB));

    auto backend = std::make_shared<FakeBackend>();
    backend->currentSnapshot = makeReadySnapshot({pathA, pathB}, 1U);
    backend->currentSnapshot.displayedFrame = domain::FrameId{7};
    backend->currentSnapshot.presentedSources = {
        application::PresentedSourceState{
            .sourceId = 0U,
            .sourceFrameId = domain::FrameId{7},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
        application::PresentedSourceState{
            .sourceId = 1U,
            .sourceFrameId = domain::FrameId{7},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
    };
    ReviewController review{dependenciesFor(backend)};
    controller_->setReviewController(&review);
    controller_->setWorkspaceMode(QStringLiteral("video"));

    QObject surface;
    surface.setProperty("viewScale", 2.5);
    surface.setProperty("viewCenterX", 0.35);
    surface.setProperty("viewCenterY", 0.62);
    surface.setProperty("roiEnabled", false);
    controller_->setVideoSurface(&surface);
    ASSERT_TRUE(controller_->captureCurrentIssue(QStringLiteral("panned")));

    const QVariantMap restore = controller_->restoreIssue(0);
    EXPECT_EQ(restore.value(QStringLiteral("decision")).toString(), QStringLiteral("ready"));
    EXPECT_DOUBLE_EQ(restore.value(QStringLiteral("zoom")).toDouble(), 2.5);
    EXPECT_DOUBLE_EQ(restore.value(QStringLiteral("centerX")).toDouble(), 0.35);
    // Reference and canonical are distinct identities; the payload must carry both.
    EXPECT_EQ(restore.value(QStringLiteral("referenceSourceIndex")).toInt(), 1);

    const QString file = tempDir_.path() + QStringLiteral("/zoom-issues.json");
    ASSERT_TRUE(controller_->saveIssues(QUrl::fromLocalFile(file)));
    controller_->clearIssues();
    ASSERT_TRUE(controller_->loadIssues(QUrl::fromLocalFile(file)));
    const QVariantMap reloaded = controller_->restoreIssue(0);
    EXPECT_DOUBLE_EQ(reloaded.value(QStringLiteral("zoom")).toDouble(), 2.5);
    EXPECT_EQ(reloaded.value(QStringLiteral("referenceSourceIndex")).toInt(), 1);
}

// The observation freezes at capture time: a note attached later must not re-read the live
// snapshot. Playback advancing between the capture and the note (the reviewer typing while
// the video runs) must not shift the recorded frame.
TEST_F(IssueLogControllerTests, AttachNoteDoesNotShiftTheFrozenObservation) {
    ensureCoreApplication();
    const QString pathA = tempDir_.path() + QStringLiteral("/a.mp4");
    const QString pathB = tempDir_.path() + QStringLiteral("/b.mp4");
    ASSERT_TRUE(writeFile(pathA));
    ASSERT_TRUE(writeFile(pathB));

    auto backend = std::make_shared<FakeBackend>();
    backend->currentSnapshot = makeReadySnapshot({pathA, pathB}, 0U);
    const auto presentFrame = [&backend](const int frame) {
        backend->currentSnapshot.displayedFrame = domain::FrameId{frame};
        backend->currentSnapshot.presentedSources = {
            application::PresentedSourceState{
                .sourceId = 0U,
                .sourceFrameId = domain::FrameId{frame},
                .matchKind = application::FrameMatchKind::ExactIndex,
            },
            application::PresentedSourceState{
                .sourceId = 1U,
                .sourceFrameId = domain::FrameId{frame},
                .matchKind = application::FrameMatchKind::ExactIndex,
            },
        };
    };
    presentFrame(7);
    ReviewController review{dependenciesFor(backend)};
    controller_->setReviewController(&review);
    controller_->setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(controller_->captureCurrentIssue(QStringLiteral("")));

    // Playback moves on while the user types the note.
    presentFrame(19);
    ASSERT_TRUE(controller_->attachNote(0, QStringLiteral("typed-later")));

    const QVariantMap issue = controller_->issueAt(0);
    EXPECT_EQ(issue.value(QStringLiteral("note")).toString(), QStringLiteral("typed-later"));
    const QString file = tempDir_.path() + QStringLiteral("/frozen-issues.json");
    ASSERT_TRUE(controller_->saveIssues(QUrl::fromLocalFile(file)));
    const application::IssueRecordIoResult loaded = repository_->load(file.toStdString());
    ASSERT_TRUE(loaded.ok) << loaded.error;
    ASSERT_EQ(loaded.records.size(), 1U);
    ASSERT_EQ(loaded.records.front().sources.size(), 2U);
    EXPECT_EQ(loaded.records.front().sources[0].displayIndex, 7);
    EXPECT_EQ(loaded.records.front().sources[1].displayIndex, 7);
    EXPECT_EQ(loaded.records.front().note, "typed-later");
}

TEST_F(IssueLogControllerTests, CapturesMissingSideWithoutClaimingAFrame) {
    ensureCoreApplication();
    const QString pathA = tempDir_.path() + QStringLiteral("/a.mp4");
    const QString pathB = tempDir_.path() + QStringLiteral("/b.mp4");
    const QString pathC = tempDir_.path() + QStringLiteral("/c.mp4");
    ASSERT_TRUE(writeFile(pathA));
    ASSERT_TRUE(writeFile(pathB));
    ASSERT_TRUE(writeFile(pathC));

    auto backend = std::make_shared<FakeBackend>();
    backend->currentSnapshot = makeReadySnapshot({pathA, pathB, pathC}, 0U);
    backend->currentSnapshot.displayedFrame = domain::FrameId{7};
    backend->currentSnapshot.presentedSources = {
        application::PresentedSourceState{
            .sourceId = 0U,
            .sourceFrameId = domain::FrameId{7},
            .matchKind = application::FrameMatchKind::ExactIndex,
            .alignmentConfidence = 1.0F,
            .presentationTime = domain::MediaTime{270'000},
        },
        application::PresentedSourceState{
            .sourceId = 1U,
            .sourceFrameId = std::nullopt,
            .matchKind = application::FrameMatchKind::Missing,
            .alignmentConfidence = 0.0F,
            .missingReason = application::MissingReason::AlignmentGap,
        },
        application::PresentedSourceState{
            .sourceId = 2U,
            .sourceFrameId = domain::FrameId{8},
            .matchKind = application::FrameMatchKind::GlobalOffset,
            .alignmentConfidence = 0.9F,
        },
    };
    backend->currentSnapshot.alignmentRevision = 9U;

    ReviewController review{dependenciesFor(backend)};
    controller_->setReviewController(&review);
    controller_->setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(controller_->captureCurrentIssue(QStringLiteral("missing-note")));

    const std::string path = (tempDir_.path() + QStringLiteral("/issues.json")).toStdString();
    ASSERT_TRUE(controller_->saveIssues(QUrl::fromLocalFile(QString::fromStdString(path))));
    const application::IssueRecordIoResult loaded = repository_->load(path);
    ASSERT_TRUE(loaded.ok) << loaded.error;
    ASSERT_EQ(loaded.records.size(), 1U);
    const application::IssueRecord& record = loaded.records.front();
    EXPECT_TRUE(record.hasValidPresentation);
    EXPECT_EQ(record.alignmentRevision, 9U);
    ASSERT_EQ(record.sources.size(), 3U);

    EXPECT_TRUE(record.sources[0].hasPresentation);
    EXPECT_EQ(record.sources[0].displayIndex, 7);

    const application::IssueSourceRef& missing = record.sources[1];
    EXPECT_FALSE(missing.hasPresentation);
    EXPECT_EQ(missing.displayIndex, -1);
    EXPECT_EQ(missing.presentationTimestampTicks, -1);
    EXPECT_EQ(missing.presentationMatchKind, 4);     // Missing
    EXPECT_EQ(missing.presentationMissingReason, 1); // AlignmentGap

    EXPECT_TRUE(record.sources[2].hasPresentation);
    EXPECT_EQ(record.sources[2].displayIndex, 8);
    EXPECT_EQ(record.sources[2].presentationMatchKind, 1); // GlobalOffset
}

TEST_F(IssueLogControllerTests, RestoreRequiresRelocationWhenSourceMoved) {
    const QString sourcePath = tempDir_.path() + QStringLiteral("/clip.bin");
    {
        QFile file{sourcePath};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write("aaaa");
    }

    application::IssueRecord record;
    record.schemaVersion = application::kIssueRecordSchemaVersion;
    record.kind = application::IssueRecordKind::Video;
    record.hasValidPresentation = true;
    application::IssueSourceRef source;
    source.path = sourcePath.toStdString();
    {
        QFile file{sourcePath};
        ASSERT_TRUE(file.open(QIODevice::ReadOnly));
        source.byteSize = file.size();
        source.modifiedUtcMilliseconds = QFileInfo{sourcePath}.lastModified().toMSecsSinceEpoch();
    }
    source.hasPresentation = true;
    source.displayIndex = 7;
    record.sources.push_back(source);

    const std::string path = (tempDir_.path() + QStringLiteral("/moved.json")).toStdString();
    std::string error;
    ASSERT_TRUE(repository_->save(path, {record}, &error)) << error;
    ASSERT_TRUE(controller_->loadIssues(QUrl::fromLocalFile(QString::fromStdString(path))));
    ASSERT_EQ(controller_->count(), 1);

    QVariantMap ready = controller_->restoreIssue(0);
    EXPECT_EQ(ready.value(QStringLiteral("decision")).toString(), QStringLiteral("ready"));
    EXPECT_TRUE(ready.value(QStringLiteral("ok")).toBool());

    {
        QFile file{sourcePath};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write("bbbbbbbb");
    }
    QVariantMap relocated = controller_->restoreIssue(0);
    EXPECT_EQ(relocated.value(QStringLiteral("decision")).toString(),
              QStringLiteral("relocation-required"));
    EXPECT_FALSE(relocated.value(QStringLiteral("ok")).toBool());
}

TEST_F(IssueLogControllerTests, OldSchemaLoadFailsWithExplanation) {
    const QString path = tempDir_.path() + QStringLiteral("/old.json");
    {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write(R"({"schemaVersion":0,"kind":"comparestation-issue-log","records":[]})");
    }
    EXPECT_FALSE(controller_->loadIssues(QUrl::fromLocalFile(path)));
    EXPECT_NE(
        controller_->lastError().indexOf(QStringLiteral("unsupported issue-record schemaVersion")),
        -1);
}

TEST_F(IssueLogControllerTests, CapturesDiagnosticIntervalAndLoopSeamFromCommittedSnapshot) {
    ensureCoreApplication();
    const QString pathA = tempDir_.path() + QStringLiteral("/a.mp4");
    const QString pathB = tempDir_.path() + QStringLiteral("/b.mp4");
    ASSERT_TRUE(writeFile(pathA));
    ASSERT_TRUE(writeFile(pathB));

    auto backend = std::make_shared<FakeBackend>();
    backend->currentSnapshot = makeReadySnapshot({pathA, pathB}, 0U);
    backend->currentSnapshot.displayedFrame = domain::FrameId{7};
    backend->currentSnapshot.sessionEpoch = domain::SessionEpoch{3U};
    backend->currentSnapshot.playbackGeneration = domain::PlaybackGeneration{8U};
    backend->currentSnapshot.playbackRangeIn = domain::FrameId{0};
    backend->currentSnapshot.playbackRangeOut = domain::FrameId{11}; // 7 + 4 == 11 -> loopSeamAtOut
    backend->currentSnapshot.playbackRangeLoopActive = true;
    backend->currentSnapshot.presentedSources = {
        application::PresentedSourceState{
            .sourceId = 0U,
            .sourceFrameId = domain::FrameId{7},
            .matchKind = application::FrameMatchKind::ExactIndex,
            .alignmentConfidence = 1.0F,
            .presentationTime = domain::MediaTime{233'000},
        },
        application::PresentedSourceState{
            .sourceId = 1U,
            .sourceFrameId = domain::FrameId{7},
            .matchKind = application::FrameMatchKind::ExactIndex,
            .alignmentConfidence = 1.0F,
            .presentationTime = domain::MediaTime{233'000},
        },
    };
    ReviewController review{dependenciesFor(backend)};
    controller_->setReviewController(&review);
    controller_->setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(controller_->captureCurrentIssue(QStringLiteral("interval-test")));
    ASSERT_EQ(controller_->count(), 1);

    const QVariantMap issue = controller_->issueAt(0);
    EXPECT_TRUE(issue.value(QStringLiteral("hasInterval")).toBool());
    EXPECT_EQ(issue.value(QStringLiteral("intervalAnchorFrame")).toLongLong(), 7);
    EXPECT_EQ(issue.value(QStringLiteral("intervalInFrame")).toLongLong(), 3);
    EXPECT_EQ(issue.value(QStringLiteral("intervalOutFrame")).toLongLong(), 11);
    EXPECT_EQ(issue.value(QStringLiteral("intervalSessionEpoch")).toULongLong(), 3ULL);
    EXPECT_EQ(issue.value(QStringLiteral("intervalPlaybackGeneration")).toULongLong(), 8ULL);
    EXPECT_TRUE(issue.value(QStringLiteral("intervalLoopSeamAtOut")).toBool());

    const QVariantMap interval = controller_->intervalAt(0);
    EXPECT_TRUE(interval.value(QStringLiteral("hasInterval")).toBool());
    EXPECT_EQ(interval.value(QStringLiteral("anchorFrame")).toLongLong(), 7);
    EXPECT_EQ(interval.value(QStringLiteral("inFrame")).toLongLong(), 3);
    EXPECT_EQ(interval.value(QStringLiteral("outFrame")).toLongLong(), 11);
    EXPECT_EQ(interval.value(QStringLiteral("sessionEpoch")).toULongLong(), 3ULL);
    EXPECT_EQ(interval.value(QStringLiteral("playbackGeneration")).toULongLong(), 8ULL);
    EXPECT_TRUE(interval.value(QStringLiteral("loopSeamAtOut")).toBool());

    const QVariantMap restored = controller_->restoreIssue(0);
    EXPECT_EQ(restored.value(QStringLiteral("decision")).toString(), QStringLiteral("ready"));
    EXPECT_EQ(restored.value(QStringLiteral("intervalAnchorFrame")).toLongLong(), 7);
    EXPECT_EQ(restored.value(QStringLiteral("intervalInFrame")).toLongLong(), 3);
    EXPECT_EQ(restored.value(QStringLiteral("intervalOutFrame")).toLongLong(), 11);
    EXPECT_TRUE(restored.value(QStringLiteral("intervalLoopSeamAtOut")).toBool());

    // Out of range index returns empty map.
    EXPECT_TRUE(controller_->intervalAt(-1).isEmpty());
    EXPECT_TRUE(controller_->intervalAt(5).isEmpty());
}

// FLOW1: an image capture must freeze the observation settings and hand them back on restore.
// The restored pair is selected first (Main.qml stages the open); this test pins the captured
// payload and its persistence so a restore can replay exactly what was recorded.
TEST_F(IssueLogControllerTests, CapturesAndRestoresImageObservationSettings) {
    ensureCoreApplication();
    const QString pathA = tempDir_.path() + QStringLiteral("/left.png");
    const QString pathB = tempDir_.path() + QStringLiteral("/right.png");
    ASSERT_TRUE(writeFile(pathA));
    ASSERT_TRUE(writeFile(pathB));

    ImageReviewController image;
    controller_->setImageController(&image);
    controller_->setWorkspaceMode(QStringLiteral("image"));
    QImage left(4, 4, QImage::Format_ARGB32);
    left.fill(QColor(10, 20, 30));
    QImage right(4, 4, QImage::Format_ARGB32);
    right.fill(QColor(40, 50, 60));
    ASSERT_TRUE(
        image.openPairImages(std::move(left), pathA, std::move(right), pathB, /*pairId=*/4));
    image.setCompareMode(ImageReviewController::SignedDifference);
    image.restoreObservationPosition(2.5, 0.2, 0.8);
    image.setViewMode(ImageReviewController::RgbOpaqueView);
    image.setResampleAllowed(true);
    image.setDiffGain(11);
    image.setAlphaFilterEnabled(true);
    image.setAlphaThreshold(222);
    controller_->setImageBackgroundMode(3);
    ASSERT_TRUE(controller_->captureCurrentIssue(QStringLiteral("image-observation")));

    QVariantMap restore = controller_->restoreIssue(0);
    EXPECT_EQ(restore.value(QStringLiteral("decision")).toString(), QStringLiteral("ready"));
    EXPECT_EQ(restore.value(QStringLiteral("compareMode")).toInt(),
              ImageReviewController::SignedDifference);
    EXPECT_DOUBLE_EQ(restore.value(QStringLiteral("zoom")).toDouble(), 2.5);
    EXPECT_DOUBLE_EQ(restore.value(QStringLiteral("panX")).toDouble(), 0.2);
    EXPECT_DOUBLE_EQ(restore.value(QStringLiteral("panY")).toDouble(), 0.8);
    EXPECT_EQ(restore.value(QStringLiteral("imageViewMode")).toInt(),
              ImageReviewController::RgbOpaqueView);
    EXPECT_EQ(restore.value(QStringLiteral("imageBackgroundMode")).toInt(), 3);
    EXPECT_EQ(restore.value(QStringLiteral("imageDiffGain")).toInt(), 11);
    EXPECT_EQ(restore.value(QStringLiteral("imageAlphaFilterEnabled")).toInt(), 1);
    EXPECT_EQ(restore.value(QStringLiteral("imageAlphaThreshold")).toInt(), 222);
    EXPECT_TRUE(restore.value(QStringLiteral("resampleAllowed")).toBool());

    // Save → reload → restore keeps the observation identity and settings.
    const QString file = tempDir_.path() + QStringLiteral("/image-observation.json");
    ASSERT_TRUE(controller_->saveIssues(QUrl::fromLocalFile(file)));
    controller_->clearIssues();
    ASSERT_TRUE(controller_->loadIssues(QUrl::fromLocalFile(file)));
    restore = controller_->restoreIssue(0);
    EXPECT_EQ(restore.value(QStringLiteral("decision")).toString(), QStringLiteral("ready"));
    EXPECT_EQ(restore.value(QStringLiteral("imageViewMode")).toInt(),
              ImageReviewController::RgbOpaqueView);
    EXPECT_EQ(restore.value(QStringLiteral("imageDiffGain")).toInt(), 11);
    EXPECT_EQ(restore.value(QStringLiteral("imageAlphaThreshold")).toInt(), 222);
}

// A capture outside the image workspace must not claim settings it never saw: the sentinels
// stay -1 and the restore reports them as missing instead of replaying defaults.
TEST_F(IssueLogControllerTests, ImageSettingsStayNotCapturedWhenTheWorkspaceDidNotProvideThem) {
    ensureCoreApplication();
    const QString pathA = tempDir_.path() + QStringLiteral("/left.png");
    const QString pathB = tempDir_.path() + QStringLiteral("/right.png");
    ASSERT_TRUE(writeFile(pathA));
    ASSERT_TRUE(writeFile(pathB));
    ImageReviewController image;
    controller_->setImageController(&image);
    controller_->setWorkspaceMode(QStringLiteral("image"));
    QImage left(4, 4, QImage::Format_ARGB32);
    QImage right(4, 4, QImage::Format_ARGB32);
    ASSERT_TRUE(
        image.openPairImages(std::move(left), pathA, std::move(right), pathB, /*pairId=*/5));
    // No background mode was supplied by the QML caller.
    controller_->setImageBackgroundMode(-1);
    ASSERT_TRUE(controller_->captureCurrentIssue(QString()));
    const QVariantMap restore = controller_->restoreIssue(0);
    EXPECT_EQ(restore.value(QStringLiteral("imageBackgroundMode")).toInt(), -1);
}

} // namespace
} // namespace dvs::ui
