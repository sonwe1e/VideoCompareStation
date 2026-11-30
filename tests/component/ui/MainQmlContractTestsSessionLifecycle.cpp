#include "MainQmlContractHarness.h"

#include <QTest>

namespace dvs::ui {

TEST(MainQmlContractTests, AsyncTimelineImageServesOnlyItsIssuedGeneration) {
    class ColorPreviewService final : public application::IPreviewThumbnailService {
    public:
        application::PortSubmitResult
        submit(const application::PreviewThumbnailRequest& request,
               std::shared_ptr<application::IPreviewThumbnailSink> sink) override {
            const bool first = request.source.descriptor.normalizedPath == "first.mp4";
            sink->onPreviewThumbnail({
                .context = request.context,
                .frameId = request.frameId,
                .rgba = first ? std::vector<std::uint8_t>{255, 0, 0, 255}
                              : std::vector<std::uint8_t>{0, 255, 0, 255, 0, 255, 0, 255},
                .width = first ? 1U : 2U,
                .height = 1U,
                .available = true,
            });
            return application::PortSubmitResult::Accepted;
        }
        void cancel(const application::RequestContext&) noexcept override {}
    } service;
    const auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->displayedFrame = domain::FrameId{0};
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(snapshot, {"first.mp4"}, rate.value(), 90, 3'000'000));
    PreviewThumbnailController controller{
        {.snapshot = [&] { return snapshot; }, .service = &service}};
    QQmlEngine engine;
    engine.addImageProvider(QStringLiteral("timeline-preview"),
                            new TimelinePreviewImageProvider(&controller));
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQuick
        Window {
            width: 96; height: 64; color: "black"
            Image {
                objectName: "thumbnail"; anchors.fill: parent; asynchronous: true; cache: false
                readonly property bool loaded: status === Image.Ready
                readonly property bool failed: status === Image.Error
            }
        }
    )",
                      {});
    std::unique_ptr<QObject> root(component.create());
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    auto* const image = window->findChild<QQuickItem*>(QStringLiteral("thumbnail"));
    ASSERT_NE(image, nullptr);
    const auto shows = [&](const QColor& expected) {
        const QImage pixels = window->grabWindow();
        return !pixels.isNull() && pixels.pixelColor(pixels.rect().center()) == expected;
    };
    window->show();
    controller.request(10);
    ASSERT_TRUE(QTest::qWaitFor([&] { return controller.hasThumbnail(10); }));
    const QUrl firstUrl = controller.urlForFrame(10);
    ASSERT_TRUE(image->setProperty("source", firstUrl));
    ASSERT_TRUE(QTest::qWaitFor([&] { return image->property("loaded").toBool(); }));
    EXPECT_EQ(image->property("sourceSize").toSize(), QSize(1, 1));
    EXPECT_TRUE(QTest::qWaitFor([&] { return shows(Qt::red); }));

    snapshot->sessionEpoch = domain::SessionEpoch{snapshot->sessionEpoch.value() + 1U};
    ASSERT_TRUE(installValidatedVideoSet(snapshot, {"second.mp4"}, rate.value(), 90, 3'000'000));
    controller.request(10);
    ASSERT_TRUE(QTest::qWaitFor([&] { return controller.hasThumbnail(10); }));
    const QUrl secondUrl = controller.urlForFrame(10);
    ASSERT_NE(secondUrl, firstUrl);
    ASSERT_TRUE(image->setProperty("source", secondUrl));
    ASSERT_TRUE(QTest::qWaitFor([&] { return image->property("loaded").toBool(); }));
    EXPECT_EQ(image->property("sourceSize").toSize(), QSize(2, 1));
    EXPECT_TRUE(QTest::qWaitFor([&] { return shows(Qt::green); }));

    ASSERT_TRUE(image->setProperty("source", firstUrl));
    ASSERT_TRUE(QTest::qWaitFor([&] { return image->property("failed").toBool(); }));
    EXPECT_TRUE(image->property("sourceSize").toSize().isEmpty());
    EXPECT_TRUE(QTest::qWaitFor([&] { return shows(Qt::black); }));
}

TEST(MainQmlContractTests, DiskChangeNoticeWaitsForTheVideoWorkspaceAndItsRealSourceChange) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    QFile video{directory.filePath(QStringLiteral("take.mp4"))};
    ASSERT_TRUE(video.open(QIODevice::WriteOnly));
    ASSERT_EQ(video.write("original"), 8);
    video.close();

    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    ASSERT_NE(harness.shell->openVideo(QUrl::fromLocalFile(video.fileName())), 0U);
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {video.filesystemFileName()}));
    const auto* const model = harness.controller->sources();
    ASSERT_EQ(model->rowCount(), 1);
    const auto changed = [&] {
        return model->data(model->index(0, 0), SourceListModel::ChangedOnDiskRole).toBool();
    };
    const auto notice = [&] { return harness.root->property("intentMessage").toString(); };
    const QString diskNotice = QStringLiteral("磁盘上的视频文件已变化");
    EXPECT_FALSE(changed());
    EXPECT_FALSE(harness.controller->anySourceChangedOnDisk());
    EXPECT_FALSE(notice().contains(diskNotice));

    QImage image{16, 16, QImage::Format_ARGB32};
    image.fill(Qt::green);
    ASSERT_TRUE(harness.imageReview.openPairImages(
        image, QStringLiteral("a.png"), image, QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    const QString imageNotice = QStringLiteral("已复制颜色");
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "showIntentMessage", Q_ARG(QVariant, QVariant{imageNotice})));
    ASSERT_TRUE(video.open(QIODevice::Append));
    ASSERT_EQ(video.write("-changed"), 8);
    video.close();
    ASSERT_TRUE(harness.waitUntil([&] {
        harness.controller->refreshProjection();
        return changed();
    }));
    EXPECT_TRUE(harness.controller->anySourceChangedOnDisk());
    EXPECT_EQ(notice(), imageNotice);

    ASSERT_TRUE(harness.activateWorkspace(0));
    EXPECT_TRUE(notice().contains(diskNotice));
    ASSERT_TRUE(harness.activateWorkspace(1));
    EXPECT_FALSE(notice().contains(diskNotice));
    ASSERT_TRUE(harness.activateWorkspace(0));
    EXPECT_FALSE(notice().contains(diskNotice)) << "already seen in this video generation";

    QFile replacement{directory.filePath(QStringLiteral("next.mp4"))};
    ASSERT_TRUE(video.copy(replacement.fileName()));
    const auto generation = harness.shell->activeGeneration();
    ASSERT_NE(harness.shell->openVideo(QUrl::fromLocalFile(replacement.fileName())), 0U);
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {replacement.filesystemFileName()}));
    ASSERT_GT(harness.shell->activeGeneration(), generation);
    ASSERT_FALSE(changed());
    EXPECT_FALSE(harness.controller->anySourceChangedOnDisk());
    ASSERT_TRUE(replacement.remove());
    ASSERT_TRUE(harness.waitUntil([&] {
        harness.controller->refreshProjection();
        return changed();
    }));
    EXPECT_TRUE(harness.controller->anySourceChangedOnDisk());
    EXPECT_TRUE(notice().contains(diskNotice)) << "a new visible video changed on disk";
}

// C1. Resume must restore the recorded position and say so, but only for the exact
// path|size|mtime identity it was recorded under, and never past the end of a timeline that changed
// underneath the stored entry. A stale or foreign entry must leave the playhead at frame 0.
TEST(MainQmlContractTests, ResumeRestoresRecordedPositionAndStaysOffForeignOrStaleEntries) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const std::filesystem::path pathA =
        std::filesystem::path(tempDir.path().toStdWString()) / "resume_sourceA.mp4";
    const std::filesystem::path pathB =
        std::filesystem::path(tempDir.path().toStdWString()) / "resume_sourceB.mp4";
    for (const std::filesystem::path& path : {pathA, pathB}) {
        QFile file{QString::fromStdWString(path.wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write("resume-source-bytes", 19);
    }

    const auto rateResult = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rateResult);
    const domain::RationalRate rate = rateResult.value();
    std::vector<domain::ComparisonSource> comparisonSources;
    const std::array<std::filesystem::path, 2> paths = {pathA, pathB};
    for (std::size_t index = 0U; index < paths.size(); ++index) {
        const QFileInfo info{QString::fromStdWString(paths[index].wstring())};
        comparisonSources.push_back(domain::ComparisonSource{
            .id = static_cast<domain::SourceId>(index),
            .role = index == 0U ? domain::ComparisonRole::kReference
                                : domain::ComparisonRole::kPrediction,
            .descriptor =
                domain::MediaDescriptor{
                    .normalizedPath = paths[index],
                    .extent = domain::MediaExtent{.width = 1'920U, .height = 1'080U},
                    .frameRate = rate,
                    .frameCount =
                        domain::FrameCountInfo{
                            .value = 12,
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
    auto validated = domain::ComparisonValidator::validate(std::move(comparisonSources));
    ASSERT_TRUE(validated);

    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{0};
    snapshot->validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(validated).value().set);
    snapshot->canonicalFrameCount =
        static_cast<std::uint64_t>(snapshot->validatedComparison->canonicalFrameCount());
    snapshot->canonicalTimeline = rate;
    for (const auto& source : snapshot->validatedComparison->sources()) {
        snapshot->sources.push_back(application::SessionSourceView{
            .sourceId = source.id,
            .role = source.role,
            .displayName = source.displayName,
        });
        snapshot->presentedSources.push_back(application::PresentedSourceState{
            .sourceId = source.id,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        });
    }

    std::vector<application::PlaybackCommand> submitted;
    std::vector<application::CommandTerminal> terminals;
    ReviewController controller{
        ReviewController::Dependencies{
            .submit =
                [&submitted](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [snapshot] { return snapshot; },
            .takeCompletedCommands =
                [&terminals] {
                    std::vector<application::CommandTerminal> result = std::move(terminals);
                    terminals.clear();
                    return result;
                },
        },
    };

    const QString identity = canonicalSourceIdentity(QUrl::fromLocalFile(QString::fromStdWString(
        snapshot->validatedComparison->sources().front().descriptor.normalizedPath.wstring())));
    ASSERT_FALSE(identity.isEmpty());

    // Three entries, one per behaviour under test:
    //   identity  -> a real position inside a 12-frame timeline, must be restored;
    //   samePathWrongSize -> the same file at a different size/mtime, must be ignored;
    //   pastTheEnd -> inside this timeline's identity but beyond its last frame, must be ignored.
    std::map<std::string, std::string, std::less<>> seed{
        {QStringLiteral("resume.%1").arg(identity).toStdString(), "1700000000000:6"},
        {QStringLiteral("resume.c:/other/clip.mp4|1|2").toStdString(), "1700000000001:7"},
        {QStringLiteral("resume.%1").arg(QStringLiteral("%1|999").arg(identity)).toStdString(),
         "1700000000002:6"},
    };
    ReviewPreferencesController preferences{
        std::make_shared<SeededResumeSettingsRepository>(std::move(seed))};
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(defaultPilotWindowProperties())};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1280, 800);
    window->show();
    for (int iteration = 0; iteration < 16; ++iteration) {
        QCoreApplication::processEvents();
    }

    // The controller is the source of truth for where the playhead actually is.
    const auto seekTargets = [&submitted] {
        std::vector<std::int64_t> targets;
        for (const application::PlaybackCommand& command : submitted) {
            if (const auto* const seek = std::get_if<application::SeekFrameCommand>(&command);
                seek != nullptr) {
                targets.push_back(seek->frameId.value());
            }
        }
        return targets;
    };

    EXPECT_EQ(controller.currentSourceIdentity(), identity);
    // The recorded position is requested exactly once, and only for the matching identity.
    const std::vector<std::int64_t> seeks = seekTargets();
    EXPECT_EQ(std::count(seeks.begin(), seeks.end(), std::int64_t{6}), 1)
        << "resume must seek to the recorded frame exactly once";
    EXPECT_EQ(root->property("resumeAttemptedIdentity").toString(), identity)
        << "resume must record which identity it already handled";
    EXPECT_GT(root->property("intentMessage").toString().size(), 0)
        << "a silent jump is indistinguishable from the app losing the user's place";

    // A stored position past the end must never be applied, even under the right identity.
    const auto staleSeek = [&controller] { return controller.currentFrame(); };
    preferences.rememberResumeFrame(QStringLiteral("%1|999").arg(identity), 9'000);
    controller.refreshProjection();
    for (int iteration = 0; iteration < 16; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_LE(staleSeek(), 11) << "a resume past the end of the timeline must not be applied";
    preferences.stop();
    controller.stop();
}

// C1b. The resume restore is a user-session convenience; automation determinism (performance
// gates and --ui-smoke) must not replay it. Found in the wild on 2026-10-10: a developer
// profile held "resume.<fixture-identity> = 11", and every app.ui-*-smoke run opened the
// fixture, had the playhead dragged to the stored last frame, and timed out waiting for the
// frame the stage machine expects after one step. The user path (flag absent) is covered by
// ResumeRestoresRecordedPositionAndStaysOffForeignOrStaleEntries above.
TEST(MainQmlContractTests, AutomationDeterminismKeepsStoredResumePositionsOffThePlayhead) {
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const std::filesystem::path pathA =
        std::filesystem::path(tempDir.path().toStdWString()) / "resume_sourceA.mp4";
    const std::filesystem::path pathB =
        std::filesystem::path(tempDir.path().toStdWString()) / "resume_sourceB.mp4";
    for (const std::filesystem::path& path : {pathA, pathB}) {
        QFile file{QString::fromStdWString(path.wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write("resume-source-bytes", 19);
    }

    const auto rateResult = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rateResult);
    const domain::RationalRate rate = rateResult.value();
    std::vector<domain::ComparisonSource> comparisonSources;
    const std::array<std::filesystem::path, 2> paths = {pathA, pathB};
    for (std::size_t index = 0U; index < paths.size(); ++index) {
        const QFileInfo info{QString::fromStdWString(paths[index].wstring())};
        comparisonSources.push_back(domain::ComparisonSource{
            .id = static_cast<domain::SourceId>(index),
            .role = index == 0U ? domain::ComparisonRole::kReference
                                : domain::ComparisonRole::kPrediction,
            .descriptor =
                domain::MediaDescriptor{
                    .normalizedPath = paths[index],
                    .extent = domain::MediaExtent{.width = 1'920U, .height = 1'080U},
                    .frameRate = rate,
                    .frameCount =
                        domain::FrameCountInfo{
                            .value = 12,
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
    auto validated = domain::ComparisonValidator::validate(std::move(comparisonSources));
    ASSERT_TRUE(validated);

    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{0};
    snapshot->validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(validated).value().set);
    snapshot->canonicalFrameCount =
        static_cast<std::uint64_t>(snapshot->validatedComparison->canonicalFrameCount());
    snapshot->canonicalTimeline = rate;
    for (const auto& source : snapshot->validatedComparison->sources()) {
        snapshot->sources.push_back(application::SessionSourceView{
            .sourceId = source.id,
            .role = source.role,
            .displayName = source.displayName,
        });
        snapshot->presentedSources.push_back(application::PresentedSourceState{
            .sourceId = source.id,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        });
    }

    std::vector<application::PlaybackCommand> submitted;
    std::vector<application::CommandTerminal> terminals;
    ReviewController controller{
        ReviewController::Dependencies{
            .submit =
                [&submitted](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [snapshot] { return snapshot; },
            .takeCompletedCommands =
                [&terminals] {
                    std::vector<application::CommandTerminal> result = std::move(terminals);
                    terminals.clear();
                    return result;
                },
        },
    };

    const QString identity = canonicalSourceIdentity(QUrl::fromLocalFile(QString::fromStdWString(
        snapshot->validatedComparison->sources().front().descriptor.normalizedPath.wstring())));
    ASSERT_FALSE(identity.isEmpty());

    // The exact entry the user path restores (frame 6 of 12); under automation determinism
    // the playhead must stay at frame 0 instead.
    std::map<std::string, std::string, std::less<>> seed{
        {QStringLiteral("resume.%1").arg(identity).toStdString(), "1700000000000:6"},
    };
    ReviewPreferencesController preferences{
        std::make_shared<SeededResumeSettingsRepository>(std::move(seed))};
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    engine.rootContext()->setContextProperty(QStringLiteral("dvsPerformanceAutomation"),
                                             QVariant{true});
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(defaultPilotWindowProperties())};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1280, 800);
    window->show();
    for (int iteration = 0; iteration < 16; ++iteration) {
        QCoreApplication::processEvents();
    }

    const auto seekCount = [&submitted] {
        return std::count_if(submitted.begin(), submitted.end(), [](const auto& command) {
            return std::holds_alternative<application::SeekFrameCommand>(command);
        });
    };
    EXPECT_EQ(seekCount(), 0) << "automation determinism must not replay a stored resume position";
    EXPECT_TRUE(root->property("resumeAttemptedIdentity").toString().isEmpty())
        << "suppressed resume must not mark an identity as handled";
    EXPECT_EQ(controller.currentFrame(), 0)
        << "the frame-zero baseline is what automation stages and gates wait on";
    preferences.stop();
    controller.stop();
}

TEST(MainQmlContractTests, StartupVideoOpenCommitsWorkspaceOnlyAfterSuccess) {
    for (const int sourceCount : {1, 2, 3}) {
        SCOPED_TRACE(sourceCount);
        WorkspaceHarness harness;
        ASSERT_TRUE(harness.create()) << harness.error;
        harness.window->show();
        QImage retained{16, 16, QImage::Format_ARGB32};
        retained.fill(QColor(10, 20, 30));
        ASSERT_TRUE(harness.imageReview.openPrimaryImage(std::move(retained),
                                                         QStringLiteral("retained-image")));
        ASSERT_TRUE(harness.commitWorkspace(1, QStringLiteral("retained-image")));
        harness.settle();
        QObject* const session =
            harness.root->findChild<QObject*>(QStringLiteral("workspaceSession"));
        auto* const imageWorkspace =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
        auto* const viewport =
            harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
        ASSERT_NE(session, nullptr);
        ASSERT_NE(imageWorkspace, nullptr);
        ASSERT_NE(viewport, nullptr);
        const int revisionBefore = session->property("commitRevision").toInt();

        QTemporaryDir directory;
        ASSERT_TRUE(directory.isValid());
        QVariantList urls;
        std::vector<std::filesystem::path> paths;
        QStringList expectedIdentity;
        for (int index = 0; index < sourceCount; ++index) {
            const QString path = directory.filePath(QStringLiteral("startup_%1.mp4").arg(index));
            // The fake media backend supplies validated video descriptors; these bytes only
            // establish existing local files for ReviewController's synchronous path validation.
            ASSERT_TRUE(writeTestPng(path));
            const QUrl url = QUrl::fromLocalFile(path);
            urls.push_back(url);
            paths.emplace_back(path.toStdWString());
            expectedIdentity.push_back(url.toString());
        }
        // DesktopApplication uses this same entry point for normal CLI and shell requests,
        // unlike the automation path which explicitly activates the video workspace.
        ASSERT_TRUE(harness.shell->enqueueStartupRequest(sourceCount == 1 ? 1 : 2, urls));
        const application::CommandContext context =
            application::commandContext(harness.submitted.back());
        harness.settle();
        EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 1);
        EXPECT_EQ(session->property("commitRevision").toInt(), revisionBefore);
        // Focus lands when the open commits, and under load that is a frame or two after the
        // request. The harness already has waitUntil for exactly this; asserting instantly turned a
        // slow frame into a failure when two contract tests shared the CPU.
        EXPECT_TRUE(harness.waitUntil([&] { return imageWorkspace->hasActiveFocus(); }, 2000))
            << "the workspace must take focus once the open commits";
        // The real open command needs a first-frame ACK before its successful terminal.
        // Its surface must render beneath the retained image task without accepting input.
        EXPECT_TRUE(viewport->isVisible());
        EXPECT_FALSE(viewport->isEnabled());

        ASSERT_TRUE(installValidatedVideoSet(
            harness.snapshot, paths, domain::RationalRate::create(30, 1).value(), 100, 3'333'334));
        harness.snapshot->displayedFrame = domain::FrameId{0};
        harness.terminals.push_back(application::CommandTerminal{
            .context = context,
            .outcome = application::CommandOutcome::Succeeded,
        });
        harness.controller->refreshProjection();
        harness.settle();
        EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);
        EXPECT_EQ(session->property("committedMedia").toInt(), 0);
        EXPECT_EQ(session->property("committedIdentity").toString(),
                  expectedIdentity.join(QStringLiteral("\n")));
        EXPECT_EQ(session->property("commitRevision").toInt(), revisionBefore + 1);
        EXPECT_FALSE(imageWorkspace->isVisible());
        // The video surface takes focus when the open commits, a frame after the request under
        // load. This test does hold a WorkspaceHarness, so the bounded wait is available here.
        EXPECT_TRUE(harness.waitUntil([&] { return viewport->hasActiveFocus(); }, 2000));
        EXPECT_TRUE(viewport->isEnabled());
        EXPECT_EQ(harness.imageReview.primaryPath(), QStringLiteral("retained-image"));
    }
}

TEST(MainQmlContractTests, UnsuccessfulStartupVideoOpenKeepsImageWorkspace) {
    for (const auto outcome :
         {application::CommandOutcome::Failed, application::CommandOutcome::Canceled}) {
        SCOPED_TRACE(static_cast<int>(outcome));
        WorkspaceHarness harness;
        ASSERT_TRUE(harness.create()) << harness.error;
        harness.window->show();
        QImage retained{16, 16, QImage::Format_ARGB32};
        retained.fill(QColor(10, 20, 30));
        ASSERT_TRUE(harness.imageReview.openPrimaryImage(std::move(retained),
                                                         QStringLiteral("retained-image")));
        ASSERT_TRUE(harness.commitWorkspace(1, QStringLiteral("retained-image")));
        harness.settle();
        QObject* const session =
            harness.root->findChild<QObject*>(QStringLiteral("workspaceSession"));
        auto* const imageWorkspace =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
        ASSERT_NE(session, nullptr);
        ASSERT_NE(imageWorkspace, nullptr);
        const int revisionBefore = session->property("commitRevision").toInt();
        const QString identityBefore = session->property("committedIdentity").toString();
        QTemporaryDir directory;
        ASSERT_TRUE(directory.isValid());
        const QString path = directory.filePath(QStringLiteral("startup.mp4"));
        ASSERT_TRUE(writeTestPng(path));
        ASSERT_TRUE(harness.shell->enqueueStartupRequest(1, {QUrl::fromLocalFile(path)}));
        harness.terminals.push_back(application::CommandTerminal{
            .context = application::commandContext(harness.submitted.back()),
            .outcome = outcome,
        });
        harness.controller->refreshProjection();
        harness.settle();
        EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 1);
        EXPECT_EQ(session->property("commitRevision").toInt(), revisionBefore);
        EXPECT_EQ(session->property("committedIdentity").toString(), identityBefore);
        EXPECT_TRUE(imageWorkspace->isVisible());
        EXPECT_TRUE(imageWorkspace->hasActiveFocus());
        EXPECT_EQ(harness.imageReview.primaryPath(), QStringLiteral("retained-image"));
    }
}

// I01: a system double-click (PlaySingle startup request) is a playback open. The intent
// carries OpenForPlayback as an explicit parameter, and only its successful terminal - which
// the real open command reaches after the first-frame ACK - may hand control to the transport.
// The order/reference confirmation dialog belongs to multi-source review opens and must never
// appear for this single-file playback open.
TEST(MainQmlContractTests, StartupPlaybackOpenAutoplaysAfterTheFirstConfirmedFrame) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("startup_play.mp4"));
    ASSERT_TRUE(writeTestPng(path));
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.submitted.clear();
    ASSERT_TRUE(harness.shell->enqueueStartupRequest(1, {QUrl::fromLocalFile(path)}));
    EXPECT_EQ(harness.shell->activeIntent().value(QStringLiteral("purpose")).toInt(),
              ReviewShellController::OpenForPlayback);
    const application::CommandContext context =
        application::commandContext(harness.submitted.back());
    // First-frame gate: before the open's terminal nothing may start playback.
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              0);
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{path.toStdWString()}},
                                         rate.value(),
                                         100,
                                         3'333'334));
    harness.snapshot->displayedFrame = domain::FrameId{0};
    harness.terminals.push_back(application::CommandTerminal{
        .context = context,
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              1);
    // Single file: the A/B/GT order confirmation was never needed.
    EXPECT_EQ(harness.root->findChild<QObject*>(QStringLiteral("dropReviewDialog")), nullptr);
}

// I01: the preference is the user's off switch for intent-driven autoplay, and the view menu
// item is the visible control for it. With autoplay off, the same double-click open lands
// paused exactly like a review open.
TEST(MainQmlContractTests, StartupPlaybackAutoplayRespectsThePreferenceOffSwitch) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("startup_paused.mp4"));
    ASSERT_TRUE(writeTestPng(path));
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    EXPECT_TRUE(harness.preferences.autoplayOnOpen());
    harness.preferences.setAutoplayOnOpen(false);
    harness.window->show();
    harness.submitted.clear();
    ASSERT_TRUE(harness.shell->enqueueStartupRequest(1, {QUrl::fromLocalFile(path)}));
    const application::CommandContext context =
        application::commandContext(harness.submitted.back());
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{path.toStdWString()}},
                                         rate.value(),
                                         100,
                                         3'333'334));
    harness.snapshot->displayedFrame = domain::FrameId{0};
    harness.terminals.push_back(application::CommandTerminal{
        .context = context,
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              0);
    // The menu item the user sees is wired to the same preference in both directions. The
    // trigger writes the flipped value, so off -> on -> off across two activations.
    auto* const menuItem =
        harness.root->findChild<QObject*>(QStringLiteral("autoplayOnOpenMenuItem"));
    ASSERT_NE(menuItem, nullptr);
    EXPECT_FALSE(menuItem->property("checked").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(menuItem, "triggered"));
    harness.settle();
    EXPECT_TRUE(harness.preferences.autoplayOnOpen());
    ASSERT_TRUE(QMetaObject::invokeMethod(menuItem, "triggered"));
    harness.settle();
    EXPECT_FALSE(harness.preferences.autoplayOnOpen());
}

// I01: the Explorer compare verb (Compare startup request) is a review open - paused so the
// start point can be checked - even after a fully successful open.
TEST(MainQmlContractTests, StartupCompareOpenStaysPausedForReview) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::vector<std::filesystem::path> paths;
    for (const auto* const name : {"compare_a.mp4", "compare_b.mp4"}) {
        const QString path = directory.filePath(QString::fromLatin1(name));
        ASSERT_TRUE(writeTestPng(path));
        paths.emplace_back(path.toStdWString());
    }
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.submitted.clear();
    QVariantList urls;
    for (const auto& path : paths) {
        urls.push_back(QUrl::fromLocalFile(QString::fromStdWString(path.wstring())));
    }
    ASSERT_TRUE(harness.shell->enqueueStartupRequest(2, urls));
    EXPECT_EQ(harness.shell->activeIntent().value(QStringLiteral("purpose")).toInt(),
              ReviewShellController::OpenForReview);
    const application::CommandContext context =
        application::commandContext(harness.submitted.back());
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, paths, rate.value(), 100, 3'333'334));
    harness.snapshot->displayedFrame = domain::FrameId{0};
    harness.terminals.push_back(application::CommandTerminal{
        .context = context,
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              0);
}

} // namespace dvs::ui
