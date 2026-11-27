#include "MainQmlContractHarness.h"

namespace dvs::ui {

TEST(MainQmlContractTests, VideoFolderEntryOpensModalPickerWithoutChangingWorkspace) {
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.root->setProperty("workspaceMode", 1);
    harness.settle();
    const auto before = harness.submitted.size();
    auto* const entry =
        harness.root->findChild<QObject*>(QStringLiteral("openVideoFolderMenuItem"));
    ASSERT_NE(entry, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(entry, "triggered"));
    harness.settle();
    auto* const picker = harness.root->findChild<QObject*>(QStringLiteral("videoFolderDialog"));
    ASSERT_NE(picker, nullptr);
    EXPECT_TRUE(picker->property("visible").toBool());
    EXPECT_EQ(harness.root->property("inputContext").toInt(), 3);
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 1);
    ASSERT_TRUE(QMetaObject::invokeMethod(picker, "reject"));
    harness.settle();
    EXPECT_EQ(harness.submitted.size(), before);
    EXPECT_NE(harness.root->findChild<QObject*>(QStringLiteral("emptyOpenFolderButton")), nullptr);
}

TEST(MainQmlContractTests, VideoFolderRowOpensOneSourceThenPlaysOnlyAfterSuccess) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    for (const auto* name : {"clip1.mp4", "clip2.mp4", "clip10.mp4"}) {
        QFile file{directory.filePath(QString::fromLatin1(name))};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(file.write("fake"), 4);
    }
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.root->setProperty("workspaceMode", 1);
    harness.root->setProperty("videoFolderSidebarVisible", true);
    harness.window->show();
    ASSERT_TRUE(harness.videoFolder.loadFolder(QUrl::fromLocalFile(directory.path())));
    ASSERT_TRUE(harness.waitUntil([&] { return !harness.videoFolder.scanning(); }));
    harness.settle();
    auto* const fileList = harness.root->findChild<QObject*>(QStringLiteral("videoFolderFileList"));
    ASSERT_NE(fileList, nullptr);
    QQuickItem* row = nullptr;
    ASSERT_TRUE(harness.waitUntil([&] {
        QMetaObject::invokeMethod(
            fileList, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, row), Q_ARG(int, 1));
        return row != nullptr;
    }));
    EXPECT_EQ(row->objectName(), "videoFolderRow-1");
    harness.submitted.clear();
    ASSERT_TRUE(QMetaObject::invokeMethod(row, "clicked"));
    ASSERT_EQ(harness.submitted.size(), 1U);
    const auto* const open = std::get_if<application::OpenComparisonCommand>(&harness.submitted[0]);
    ASSERT_NE(open, nullptr);
    ASSERT_EQ(open->sources.size(), 1U);
    const auto path = std::filesystem::path{directory.filePath("clip2.mp4").toStdWString()};
    EXPECT_EQ(open->sources.front().path, path);
    EXPECT_FALSE(open->preserveDisplayedTime);
    EXPECT_EQ(open->intent, application::OpenReviewIntent::NewReview);
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 1);
    const auto context = open->context;
    auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, {path}, rate.value(), 100, 3'333'333));
    const auto sourceViews = harness.snapshot->validatedComparison->sources();
    std::vector<domain::ComparisonSource> sources{sourceViews.begin(), sourceViews.end()};
    QFile opened{QString::fromStdWString(path.wstring())};
    ASSERT_TRUE(opened.open(QIODevice::ReadOnly));
    sources.front().descriptor.sourceIdentity->fingerprintSha256 =
        QCryptographicHash::hash(opened.readAll(), QCryptographicHash::Sha256)
            .toHex()
            .toStdString();
    auto validated = domain::ComparisonValidator::validate(std::move(sources));
    ASSERT_TRUE(validated.hasValue());
    harness.snapshot->validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(validated).value().set);
    harness.snapshot->sessionId = context.sessionId;
    harness.snapshot->sessionEpoch = context.sessionEpoch;
    harness.snapshot->displayedFrame = domain::FrameId{0};
    harness.terminals.push_back(
        {.context = context, .outcome = application::CommandOutcome::Succeeded});
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              1);
    EXPECT_EQ(harness.videoFolder.currentRow(), 1);
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);
    auto* const list = harness.root->findChild<QQuickItem*>(QStringLiteral("videoFolderSidebar"));
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(list, nullptr);
    ASSERT_NE(viewport, nullptr);
    EXPECT_LE(list->mapToScene({list->width(), 0}).x(), viewport->mapToScene({0, 0}).x());
    const QString evidence = qEnvironmentVariable("DVS_VIDEO_FOLDER_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        harness.settleAnimations();
        ASSERT_TRUE(QDir{}.mkpath(evidence));
        const auto image = harness.window->grabWindow();
        ASSERT_FALSE(image.isNull());
        ASSERT_TRUE(image.save(QDir{evidence}.filePath(QStringLiteral("folder-sidebar.png"))));
    }
    harness.shell->setChromeVisible(false);
    harness.settle();
    EXPECT_FALSE(harness.root->property("videoFolderListVisible").toBool());
}

TEST(MainQmlContractTests, VideoFolderFailureKeepsWorkspaceAndSourcesWithoutPlaying) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    QFile file{directory.filePath("broken.mp4")};
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.root->setProperty("workspaceMode", 1);
    ASSERT_TRUE(harness.videoFolder.loadFolder(QUrl::fromLocalFile(directory.path())));
    ASSERT_TRUE(harness.waitUntil([&] { return !harness.videoFolder.scanning(); }));
    const auto original = harness.shell->activeSources();
    harness.submitted.clear();
    QVariant accepted;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openFolderVideo",
                                          Q_RETURN_ARG(QVariant, accepted),
                                          Q_ARG(QVariant, QVariant{0})));
    ASSERT_TRUE(accepted.toBool());
    ASSERT_EQ(harness.submitted.size(), 1U);
    const auto context = application::commandContext(harness.submitted.front());
    harness.terminals.push_back(
        {.context = context,
         .outcome = application::CommandOutcome::Failed,
         .error = domain::makeMediaError(domain::MediaErrorCode::kMediaOpenFailed,
                                         domain::MediaOperation::kMediaProbe,
                                         std::nullopt,
                                         true)});
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(harness.shell->activeSources(), original);
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 1);
    EXPECT_EQ(harness.videoFolder.currentRow(), -1);
    EXPECT_FALSE(harness.videoFolder.openPending());
    EXPECT_EQ(harness.videoFolder.errorText(), "media-open-failed");
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              0);
}

TEST(MainQmlContractTests, NewerNonBrowserIntentSuppressesOldFolderAutoplay) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    QFile file{directory.filePath("clip1.mp4")};
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    ASSERT_TRUE(harness.videoFolder.loadFolder(QUrl::fromLocalFile(directory.path())));
    ASSERT_TRUE(harness.waitUntil([&] { return !harness.videoFolder.scanning(); }));
    harness.submitted.clear();
    ASSERT_TRUE(harness.videoFolder.openAt(0));
    const auto context = application::commandContext(harness.submitted.front());
    ASSERT_NE(harness.shell->openVideo(QUrl::fromLocalFile(directory.filePath("clip2.mp4"))), 0U);
    EXPECT_FALSE(harness.videoFolder.openPending());
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    const auto path = std::filesystem::path{file.fileName().toStdWString()};
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, {path}, rate.value(), 100, 3'333'333));
    harness.snapshot->sessionId = context.sessionId;
    harness.snapshot->sessionEpoch = context.sessionEpoch;
    harness.terminals.push_back(
        {.context = context, .outcome = application::CommandOutcome::Succeeded});
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              0);
}

TEST(MainQmlContractTests, OrdinarySingleVideoOpenShowsItsFolderAndRecordsOnlySuccessfulHistory) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto path = directory.filePath(QString::fromUtf8("片段2.mp4"));
    for (const auto& name : {path, directory.filePath(QString::fromUtf8("片段10.mp4"))}) {
        QFile file{name};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(file.write("fake"), 4);
    }
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.submitted.clear();
    const QUrl url = QUrl::fromLocalFile(path);
    ASSERT_NE(harness.shell->openVideo(url), 0U);
    ASSERT_EQ(harness.submitted.size(), 1U);
    const auto context = application::commandContext(harness.submitted.front());
    EXPECT_FALSE(harness.root->property("videoFolderSidebarVisible").toBool());
    EXPECT_TRUE(harness.videoFolder.recentFiles().isEmpty());
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{path.toStdWString()}},
                                         rate.value(),
                                         100,
                                         3'333'333));
    harness.snapshot->sessionId = context.sessionId;
    harness.snapshot->sessionEpoch = context.sessionEpoch;
    harness.terminals.push_back(
        {.context = context, .outcome = application::CommandOutcome::Succeeded});
    harness.controller->refreshProjection();
    ASSERT_TRUE(harness.waitUntil([&] { return !harness.videoFolder.scanning(); }));
    harness.settle();
    EXPECT_TRUE(harness.root->property("videoFolderSidebarVisible").toBool());
    EXPECT_EQ(harness.videoFolder.folderUrl(), QUrl::fromLocalFile(directory.path()));
    EXPECT_EQ(harness.videoFolder.fileCount(), 2);
    EXPECT_EQ(harness.videoFolder.currentRow(), 0);
    ASSERT_EQ(harness.videoFolder.recentFiles().size(), 1);
    EXPECT_EQ(QUrl{harness.preferences.recentMediaFiles().front()}, url);
    // Successful opens reapply pair, continuity and range preferences. None may start playback
    // or submit a second open.
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::OpenComparisonCommand>(
                                    command);
                            }),
              1);
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              0);

    auto* const tab = harness.root->findChild<QObject*>(QStringLiteral("videoRecentTab"));
    ASSERT_NE(tab, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(tab, "clicked"));
    harness.settle();
    auto* const list = harness.root->findChild<QObject*>(QStringLiteral("videoRecentFileList"));
    ASSERT_NE(list, nullptr);
    QQuickItem* row = nullptr;
    ASSERT_TRUE(QMetaObject::invokeMethod(list, "forceLayout"));
    ASSERT_TRUE(harness.waitUntil([&] {
        QMetaObject::invokeMethod(
            list, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, row), Q_ARG(int, 0));
        return row != nullptr;
    }));
    EXPECT_TRUE(row->property("highlighted").toBool());
    const auto history = harness.videoFolder.recentFiles();
    harness.submitted.clear();
    ASSERT_TRUE(QMetaObject::invokeMethod(row, "clicked"));
    ASSERT_EQ(harness.submitted.size(), 1U);
    const auto* const reopened =
        std::get_if<application::OpenComparisonCommand>(&harness.submitted.front());
    ASSERT_NE(reopened, nullptr);
    EXPECT_EQ(reopened->sources.size(), 1U);
    EXPECT_EQ(reopened->intent, application::OpenReviewIntent::NewReview);
    const auto failedContext = reopened->context;
    harness.terminals.push_back(
        {.context = failedContext,
         .outcome = application::CommandOutcome::Failed,
         .error = domain::makeMediaError(domain::MediaErrorCode::kMediaOpenFailed,
                                         domain::MediaOperation::kMediaProbe,
                                         std::nullopt,
                                         true)});
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(harness.videoFolder.recentFiles(), history);
    EXPECT_EQ(harness.videoFolder.currentUrl(), url);
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);
    EXPECT_EQ(harness.submitted.size(), 1U);
}

// The recent list is shared across workspaces: a still image opened through the sidebar path
// records into the same history the video browser shows (marked by kind), the model's staged
// pending row finishes on the image commit terminal, and the image workspace becomes the
// active task - no video intent is ever submitted.
TEST(MainQmlContractTests, ImageSidebarOpenRecordsSharedRecentHistoryWithoutVideoIntents) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    QImage primary(64, 48, QImage::Format_ARGB32);
    primary.fill(QColor(120, 140, 160));
    const QString path = directory.filePath(QStringLiteral("shot.png"));
    ASSERT_TRUE(primary.save(path, "PNG"));
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    harness.submitted.clear();
    const QUrl url = QUrl::fromLocalFile(path);

    QVariant accepted;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openSidebarImage",
                                          Q_RETURN_ARG(QVariant, accepted),
                                          Q_ARG(QVariant, url)));
    ASSERT_TRUE(accepted.toBool());
    EXPECT_TRUE(harness.videoFolder.openPending());
    ASSERT_TRUE(harness.waitUntil([&] { return harness.imageReview.hasPrimary(); }));
    harness.settle();

    ASSERT_EQ(harness.preferences.recentMediaFiles().size(), 1);
    EXPECT_EQ(QUrl{harness.preferences.recentMediaFiles().front()}, url);
    ASSERT_EQ(harness.videoFolder.recentFiles().size(), 1);
    EXPECT_TRUE(harness.videoFolder.recentFiles()
                    .front()
                    .toMap()
                    .value(QStringLiteral("isImage"))
                    .toBool());
    EXPECT_FALSE(harness.videoFolder.openPending());
    EXPECT_TRUE(harness.videoFolder.errorText().isEmpty());
    EXPECT_TRUE(harness.root->property("imageWorkspaceActive").toBool());
    EXPECT_TRUE(harness.submitted.empty());
}

TEST(MainQmlContractTests, SidebarMenuBlocksShortcutsBeforeAnyRowHasFocus) {
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.root->setProperty("videoFolderSidebarVisible", true);
    harness.window->show();
    harness.window->requestActivate();
    harness.settleAnimations();
    auto* const menu = harness.root->findChild<QObject*>(QStringLiteral("videoFileContextMenu"));
    ASSERT_NE(menu, nullptr);
    harness.submitted.clear();
    ASSERT_TRUE(QMetaObject::invokeMethod(menu, "open"));
    ASSERT_TRUE(harness.waitUntil([&] { return menu->property("opened").toBool(); }));
    ASSERT_EQ(menu->property("currentIndex").toInt(), -1);
    EXPECT_EQ(harness.root->property("inputContext").toInt(), 2);
    EXPECT_FALSE(harness.root->property("globalMediaShortcutsEnabled").toBool());
    EXPECT_FALSE(harness.root->property("presentationShortcutsEnabled").toBool());
    sendKey(*harness.window, Qt::Key_Space);
    sendKey(*harness.window, Qt::Key_Left);
    sendKey(*harness.window, Qt::Key_O, Qt::ControlModifier);
    harness.settle();
    EXPECT_TRUE(harness.submitted.empty());
    EXPECT_EQ(harness.root->property("inputContext").toInt(), 2);
    ASSERT_TRUE(QMetaObject::invokeMethod(menu, "close"));
    ASSERT_TRUE(harness.waitUntil([&] { return !menu->property("visible").toBool(); }));
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(viewport, nullptr);
    viewport->forceActiveFocus();
    harness.settle();
    ASSERT_EQ(harness.root->property("inputContext").toInt(), 0);
    ASSERT_TRUE(harness.root->property("globalMediaShortcutsEnabled").toBool());
    sendKey(*harness.window, Qt::Key_Space);
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              1);
}

TEST(MainQmlContractTests, SidebarComparisonEscapeAndAcceptPreserveCurrentReference) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::vector<std::filesystem::path> paths;
    for (const auto* name : {"prediction.mp4", "gt.mp4", "candidate.mp4"}) {
        QFile file{directory.filePath(QString::fromLatin1(name))};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(file.write("fake"), 4);
        paths.emplace_back(file.fileName().toStdWString());
    }
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot, {paths[0], paths[1]}, rate.value(), 100, 3'333'333));
    const auto views = harness.snapshot->validatedComparison->sources();
    std::vector<domain::ComparisonSource> sources{views.begin(), views.end()};
    sources[0].role = domain::ComparisonRole::kPrediction;
    sources[1].role = domain::ComparisonRole::kReference;
    auto validated = domain::ComparisonValidator::validate(std::move(sources));
    ASSERT_TRUE(validated.hasValue());
    harness.snapshot->validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(validated).value().set);
    harness.snapshot->sources[0].role = domain::ComparisonRole::kPrediction;
    harness.snapshot->sources[1].role = domain::ComparisonRole::kReference;
    harness.controller->refreshProjection();
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.root->setProperty("videoFolderSidebarVisible", true);
    harness.window->show();
    harness.window->requestActivate();
    harness.settleAnimations();
    harness.submitted.clear();
    auto* sidebar = harness.root->findChild<QObject*>(QStringLiteral("videoFolderSidebar"));
    ASSERT_NE(sidebar, nullptr);
    const auto original = harness.shell->activeSources();
    const QUrl candidate = QUrl::fromLocalFile(QString::fromStdWString(paths[2].wstring()));
    ASSERT_TRUE(QMetaObject::invokeMethod(sidebar, "compareRequested", Q_ARG(QUrl, candidate)));
    harness.settleAnimations();
    auto* dialog = harness.root->findChild<QObject*>(QStringLiteral("dropReviewDialog"));
    ASSERT_NE(dialog, nullptr);
    ASSERT_TRUE(dialog->property("visible").toBool());
    EXPECT_TRUE(harness.shell->sidebarAppendStaged());
    EXPECT_EQ(dialog->property("referenceIndex").toInt(), 1);
    EXPECT_TRUE(harness.submitted.empty());
    sendKey(*harness.window, Qt::Key_Escape);
    ASSERT_TRUE(harness.waitUntil([&] { return !dialog->property("visible").toBool(); }));
    EXPECT_FALSE(harness.root->property("pendingSidebarComparison").toBool());
    EXPECT_FALSE(harness.shell->sidebarAppendStaged());
    EXPECT_TRUE(harness.submitted.empty());
    EXPECT_EQ(harness.shell->activeSources(), original);
    EXPECT_EQ(harness.shell->referenceSourceIndex(), 1);

    ASSERT_TRUE(QMetaObject::invokeMethod(sidebar, "compareRequested", Q_ARG(QUrl, candidate)));
    harness.settleAnimations();
    ASSERT_TRUE(dialog->property("visible").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(dialog, "accept"));
    harness.settle();
    EXPECT_FALSE(harness.root->property("pendingSidebarComparison").toBool());
    ASSERT_EQ(harness.submitted.size(), 1U);
    const auto* open = std::get_if<application::OpenComparisonCommand>(&harness.submitted[0]);
    ASSERT_NE(open, nullptr);
    ASSERT_EQ(open->sources.size(), 3U);
    EXPECT_EQ(open->sources[1].path, paths[1]);
    EXPECT_EQ(open->sources[1].role, domain::ComparisonRole::kReference);
    EXPECT_EQ(open->sources[2].path, paths[2]);
    EXPECT_TRUE(open->preserveDisplayedTime);
    EXPECT_EQ(open->intent, application::OpenReviewIntent::ReplaceSources);
}

TEST(MainQmlContractTests, OpeningComparisonDoesNotAutoBrowseOrRecordASingleVideo) {
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::vector<std::filesystem::path> paths;
    for (const auto* name : {"gt.mp4", "pred.mp4"}) {
        QFile file{directory.filePath(QString::fromLatin1(name))};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(file.write("fake"), 4);
        paths.emplace_back(file.fileName().toStdWString());
    }
    ASSERT_TRUE(harness.shell->stageSources(
        {QUrl::fromLocalFile(QString::fromStdWString(paths[0].wstring())),
         QUrl::fromLocalFile(QString::fromStdWString(paths[1].wstring()))},
        1));
    harness.submitted.clear();
    ASSERT_TRUE(harness.shell->openStagedSources(false));
    ASSERT_EQ(harness.submitted.size(), 1U);
    const auto context = application::commandContext(harness.submitted.front());
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, paths, rate.value(), 100, 3'333'333));
    const auto views = harness.snapshot->validatedComparison->sources();
    std::vector<domain::ComparisonSource> sources{views.begin(), views.end()};
    sources[0].role = domain::ComparisonRole::kPrediction;
    sources[1].role = domain::ComparisonRole::kReference;
    auto validated = domain::ComparisonValidator::validate(std::move(sources));
    ASSERT_TRUE(validated.hasValue());
    harness.snapshot->validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(validated).value().set);
    harness.snapshot->sources[0].role = domain::ComparisonRole::kPrediction;
    harness.snapshot->sources[1].role = domain::ComparisonRole::kReference;
    harness.snapshot->sessionId = context.sessionId;
    harness.snapshot->sessionEpoch = context.sessionEpoch;
    harness.terminals.push_back(
        {.context = context, .outcome = application::CommandOutcome::Succeeded});
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(harness.shell->activeSources().size(), 2);
    EXPECT_EQ(harness.shell->referenceSourceIndex(), 1);
    EXPECT_TRUE(harness.videoFolder.recentFiles().isEmpty());
    EXPECT_TRUE(harness.videoFolder.folderUrl().isEmpty());
    EXPECT_FALSE(harness.videoFolder.scanning());
    EXPECT_FALSE(harness.root->property("videoFolderSidebarVisible").toBool());
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::OpenComparisonCommand>(
                                    command);
                            }),
              1);
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              0);
}

// V01 "panorama + three same-ROI locals" preset: entering the mode keeps the panorama on the
// ThreeUp renderer path (the surface itself never renders RoiTriplet; three columns keep all
// three sources presented so every local window can sample), the three local windows exist,
// and the whole round trip submits no playback command - the preset must not seek, pause or
// change the review target.
namespace {

[[nodiscard]] std::unique_ptr<QObject>
createThreeSourceRoiTripletRoot(QQmlEngine& engine,
                                ReviewController& controller,
                                ReviewPreferencesController& preferences,
                                ReviewShellController& shell,
                                ReviewSessionFacade& facade,
                                const std::shared_ptr<application::SessionSnapshot>& snapshot,
                                std::string* error) {
    QTemporaryDir temporaryDirectory;
    if (!temporaryDirectory.isValid()) {
        *error = "temp dir";
        return nullptr;
    }
    std::vector<std::filesystem::path> paths;
    for (const char name : {'a', 'b', 'c'}) {
        paths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"roi-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(paths.back().wstring())};
        if (!file.open(QIODevice::WriteOnly)) {
            *error = "write source";
            return nullptr;
        }
        file.write("roi-triplet-bytes");
    }
    const auto rate = domain::RationalRate::create(30, 1);
    if (!rate) {
        *error = "rate";
        return nullptr;
    }
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{0};
    if (!installValidatedVideoSet(snapshot, paths, rate.value(), 12, 400'000)) {
        *error = "validated set";
        return nullptr;
    }
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    if (component.status() != QQmlComponent::Ready) {
        *error = componentErrors(component);
        return nullptr;
    }
    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(defaultPilotWindowProperties())};
    if (!root) {
        *error = componentErrors(component);
        return nullptr;
    }
    return root;
}

} // namespace

TEST(MainQmlContractTests, RoiTripletPresetEntersFromPreferencesWithoutPlaybackCommands) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    std::vector<application::PlaybackCommand> submitted;
    ReviewController controller{
        ReviewController::Dependencies{
            .submit =
                [&submitted](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [snapshot] { return snapshot; },
            .takeCompletedCommands = [] { return std::vector<application::CommandTerminal>{}; },
        },
    };
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};

    QQmlEngine engine;
    std::string error;
    std::unique_ptr<QObject> root = createThreeSourceRoiTripletRoot(
        engine, controller, preferences, shell, facade, snapshot, &error);
    ASSERT_NE(root, nullptr) << error;
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1440, 900);
    window->show();
    for (int iteration = 0; iteration < 16; ++iteration) {
        QCoreApplication::processEvents();
    }
    ASSERT_EQ(controller.sourceCount(), 3);

    // The entry exists and is enabled with three sources. V03: 局部联动 is a top-level task
    // button now (the old "全景+局部" overflow item moved up, same mode enum and path).
    auto* const menuItem = root->findChild<QObject*>(QStringLiteral("roiTripletTaskButton"));
    ASSERT_NE(menuItem, nullptr);
    EXPECT_TRUE(menuItem->property("enabled").toBool());
    EXPECT_FALSE(menuItem->property("checked").toBool());

    auto* const surface = root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    EXPECT_EQ(surface->property("viewMode").toInt(),
              static_cast<int>(dvs::ui::ComparisonSurface::SideBySide));

    const int submittedBefore = static_cast<int>(submitted.size());
    preferences.setViewMode(static_cast<ReviewPreferencesController::ViewMode>(8));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }

    // The mode reached the window and the strip, while the surface moved to the three-column
    // panorama - the renderer has no panel layout for RoiTriplet and must never see it, and
    // ThreeUp keeps all three sources presented for the local windows to re-sample.
    EXPECT_EQ(root->property("effectiveViewMode").toInt(), 8);
    EXPECT_EQ(surface->property("viewMode").toInt(),
              static_cast<int>(dvs::ui::ComparisonSurface::ThreeUp));
    auto* const strip = root->findChild<QQuickItem*>(QStringLiteral("roiTripletStrip"));
    ASSERT_NE(strip, nullptr);
    EXPECT_TRUE(strip->property("visible").toBool());
    EXPECT_GT(strip->height(), 0.0);
    auto* const windowRepeater =
        root->findChild<QObject*>(QStringLiteral("roiTripletWindowRepeater"));
    ASSERT_NE(windowRepeater, nullptr);
    EXPECT_EQ(windowRepeater->property("count").toInt(), 3);
    EXPECT_TRUE(menuItem->property("checked").toBool());

    // Entering the preset is a pure view change: no seek, no step, no play/pause.
    EXPECT_EQ(submitted.size(), static_cast<std::size_t>(submittedBefore));

    // Leaving it again restores the plain panorama with the strip hidden.
    preferences.setViewMode(ReviewPreferencesController::ViewMode::SideBySide);
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_FALSE(strip->property("visible").toBool());
    EXPECT_EQ(surface->property("viewMode").toInt(),
              static_cast<int>(dvs::ui::ComparisonSurface::SideBySide));
    EXPECT_EQ(submitted.size(), static_cast<std::size_t>(submittedBefore));
}

// U01: the local strip's drag splitter moves the strip's share of the workspace height, and
// the clamp keeps the share inside the 28-40 % band no matter where the drag ends. Entering
// or leaving the preset resets nothing - the share is presentation state only.
TEST(MainQmlContractTests, LocalStripShareDragKeepsTheBand) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    std::vector<application::PlaybackCommand> submitted;
    ReviewController controller{
        ReviewController::Dependencies{
            .submit =
                [&submitted](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [snapshot] { return snapshot; },
            .takeCompletedCommands = [] { return std::vector<application::CommandTerminal>{}; },
        },
    };
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};

    QQmlEngine engine;
    std::string error;
    std::unique_ptr<QObject> root = createThreeSourceRoiTripletRoot(
        engine, controller, preferences, shell, facade, snapshot, &error);
    ASSERT_NE(root, nullptr) << error;
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1440, 900);
    window->show();
    const auto processLayout = [] {
        for (int iteration = 0; iteration < 12; ++iteration) {
            QCoreApplication::processEvents();
        }
    };
    processLayout();

    preferences.setViewMode(static_cast<ReviewPreferencesController::ViewMode>(8));
    processLayout();
    // The review settles with a few of its own commands; the drag's innocence is measured
    // against this baseline, as the preset-entry test does.
    const std::size_t submittedBeforeDrag = submitted.size();
    auto* const strip = root->findChild<QQuickItem*>(QStringLiteral("roiTripletStrip"));
    auto* const splitter = root->findChild<QQuickItem*>(QStringLiteral("roiTripletStripSplitter"));
    auto* const viewport = root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(strip, nullptr);
    ASSERT_NE(splitter, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_TRUE(strip->isVisible());
    EXPECT_NEAR(strip->height() / viewport->height(), 0.34, 0.02)
        << "the default share is 34 % of the workspace";

    // Drag the splitter far past both band edges; the share must clamp, not escape.
    const QPointF splitterCenter =
        splitter->mapToScene(QPointF{splitter->width() / 2, splitter->height() / 2});
    const auto dragTo = [&](const QPointF& windowPos) {
        const QPointF globalPos = window->mapToGlobal(windowPos.toPoint());
        QMouseEvent move{
            QEvent::MouseMove, windowPos, globalPos, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QCoreApplication::sendEvent(window, &move);
    };
    sendMousePress(*window, splitterCenter);
    dragTo(splitterCenter + QPointF{0.0, -2000.0});
    processLayout();
    EXPECT_NEAR(strip->height() / viewport->height(), 0.40, 0.02)
        << "an upward over-drag clamps at the 40 % ceiling";

    dragTo(splitterCenter + QPointF{0.0, 2000.0});
    processLayout();
    EXPECT_NEAR(strip->height() / viewport->height(), 0.28, 0.02)
        << "a downward over-drag clamps at the 28 % floor";
    sendMouseRelease(*window, splitterCenter + QPointF{0.0, 2000.0});
    processLayout();

    // The share is presentation state: no playback command left the drag.
    EXPECT_EQ(submitted.size(), submittedBeforeDrag);
}

TEST(MainQmlContractTests, RoiTripletPresetKeepsSharedRoiAcrossModeRoundTrip) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    std::vector<application::PlaybackCommand> submitted;
    ReviewController controller{
        ReviewController::Dependencies{
            .submit =
                [&submitted](application::PlaybackCommand command) {
                    submitted.push_back(std::move(command));
                    return application::PortSubmitResult::Accepted;
                },
            .snapshot = [snapshot] { return snapshot; },
            .takeCompletedCommands = [] { return std::vector<application::CommandTerminal>{}; },
        },
    };
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};

    QQmlEngine engine;
    std::string error;
    std::unique_ptr<QObject> root = createThreeSourceRoiTripletRoot(
        engine, controller, preferences, shell, facade, snapshot, &error);
    ASSERT_NE(root, nullptr) << error;
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1440, 900);
    window->show();
    for (int iteration = 0; iteration < 16; ++iteration) {
        QCoreApplication::processEvents();
    }

    auto* const surface = root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    auto* const strip = root->findChild<QQuickItem*>(QStringLiteral("roiTripletStrip"));
    ASSERT_NE(strip, nullptr);

    preferences.setViewMode(static_cast<ReviewPreferencesController::ViewMode>(8));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    ASSERT_TRUE(strip->property("visible").toBool());
    // Session bootstrap (continuity policy + default pair policy from
    // applyPlaybackPreferencesFromSettings) legitimately submits commands once the
    // harness session reports ready; the round trip below must not add to that.
    const std::size_t submittedBeforeRoundTrip = submitted.size();

    // One manual ROI marquee, applied to the shared surface state.
    ASSERT_TRUE(QMetaObject::invokeMethod(surface,
                                          "setRoiNormalized",
                                          Q_ARG(qreal, 0.2),
                                          Q_ARG(qreal, 0.2),
                                          Q_ARG(qreal, 0.8),
                                          Q_ARG(qreal, 0.7)));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_TRUE(surface->property("roiEnabled").toBool());
    EXPECT_NEAR(surface->property("roiLeft").toDouble(), 0.2, 0.000001);
    EXPECT_NEAR(surface->property("roiBottom").toDouble(), 0.7, 0.000001);

    // The three windows all stage a content rect for the renderer's extra draws, and the
    // surface publishes a resolvable footage extent for each of them out of that one ROI.
    const auto stagedList = [&surface]() {
        return surface->property("roiTripletWindows").toList();
    };
    const auto footageList = [&surface]() {
        return surface->property("roiTripletWindowRects").toList();
    };
    EXPECT_EQ(stagedList().size(), 3);
    EXPECT_EQ(footageList().size(), 3);
    for (int slot = 0; slot < 3; ++slot) {
        const QVariantMap staged = stagedList()[static_cast<qsizetype>(slot)].toMap();
        EXPECT_EQ(staged.value(QStringLiteral("slot")).toInt(), slot) << slot;
        EXPECT_GT(staged.value(QStringLiteral("width")).toDouble(), 0.0) << slot;
        EXPECT_GT(staged.value(QStringLiteral("height")).toDouble(), 0.0) << slot;
        const QVariantMap footage = footageList()[static_cast<qsizetype>(slot)].toMap();
        EXPECT_EQ(footage.value(QStringLiteral("slot")).toInt(), slot) << slot;
        EXPECT_TRUE(footage.value(QStringLiteral("valid")).toBool()) << slot;
        EXPECT_GT(footage.value(QStringLiteral("width")).toDouble(), 0.0) << slot;
        EXPECT_GT(footage.value(QStringLiteral("height")).toDouble(), 0.0) << slot;
    }

    // Switch away: the strip hides, the panorama follows the new mode, and the ROI stays.
    preferences.setViewMode(ReviewPreferencesController::ViewMode::Wipe);
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_FALSE(strip->property("visible").toBool());
    EXPECT_EQ(surface->property("viewMode").toInt(),
              static_cast<int>(dvs::ui::ComparisonSurface::Wipe));
    EXPECT_TRUE(surface->property("roiEnabled").toBool());
    EXPECT_NEAR(surface->property("roiLeft").toDouble(), 0.2, 0.000001);

    // Back into the preset: the ROI survived and the windows re-stage for the renderer.
    preferences.setViewMode(static_cast<ReviewPreferencesController::ViewMode>(8));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    ASSERT_TRUE(strip->property("visible").toBool());
    EXPECT_TRUE(surface->property("roiEnabled").toBool());
    EXPECT_NEAR(surface->property("roiLeft").toDouble(), 0.2, 0.000001);
    const QVariantList restaged = stagedList();
    EXPECT_EQ(restaged.size(), 3);
    const QVariantMap after = restaged.isEmpty() ? QVariantMap{} : restaged.front().toMap();
    EXPECT_GT(after.value(QStringLiteral("width")).toDouble(), 0.0);
    // The panorama marks the ROI while the preset is active.
    auto* const outlineRepeater =
        root->findChild<QObject*>(QStringLiteral("roiTripletOutlineRepeater"));
    ASSERT_NE(outlineRepeater, nullptr);
    EXPECT_EQ(outlineRepeater->property("count").toInt(), 3);

    // The whole round trip - including the ROI change - submitted no playback command
    // beyond the session bootstrap captured before it.
    EXPECT_EQ(submitted.size(), submittedBeforeRoundTrip);
}

// Two sources are the preset minimum: the entry is enabled, the panorama falls back to the
// two-column SideBySide layout (both sources stay presented), and the strip stages two local
// windows for the renderer's extra draws.
TEST(MainQmlContractTests, RoiTripletPresetSupportsTwoSources) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    EXPECT_EQ(harness.controller->sourceCount(), 2);
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    auto* const menuItem =
        harness.root->findChild<QObject*>(QStringLiteral("roiTripletTaskButton"));
    ASSERT_NE(menuItem, nullptr);
    EXPECT_TRUE(menuItem->property("enabled").toBool());
    // V03: the dual difference needs three sources; the two-source difference task only
    // offers the pair flavors (row visibility is readable once the popup materializes).
    auto* const diffMenu = harness.root->findChild<QObject*>(QStringLiteral("diffFlavorMenu"));
    ASSERT_NE(diffMenu, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(diffMenu, "open"));
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    auto* const dualItem =
        harness.root->findChild<QObject*>(QStringLiteral("dualDifferenceMenuItem"));
    ASSERT_NE(dualItem, nullptr);
    EXPECT_FALSE(dualItem->property("visible").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(diffMenu, "close"));
    auto* const strip = harness.root->findChild<QQuickItem*>(QStringLiteral("roiTripletStrip"));
    ASSERT_NE(strip, nullptr);
    EXPECT_FALSE(strip->property("visible").toBool());

    harness.preferences.setViewMode(static_cast<ReviewPreferencesController::ViewMode>(8));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_TRUE(menuItem->property("checked").toBool());
    EXPECT_TRUE(strip->property("visible").toBool());
    // Two columns: every source stays presented and its local window can sample the frame set.
    EXPECT_EQ(surface->property("viewMode").toInt(),
              static_cast<int>(dvs::ui::ComparisonSurface::SideBySide));
    auto* const windowRepeater =
        harness.root->findChild<QObject*>(QStringLiteral("roiTripletWindowRepeater"));
    ASSERT_NE(windowRepeater, nullptr);
    EXPECT_EQ(windowRepeater->property("count").toInt(), 2);
    const QVariantList staged = surface->property("roiTripletWindows").toList();
    ASSERT_EQ(staged.size(), 2);
    EXPECT_EQ(staged.front().toMap().value(QStringLiteral("slot")).toInt(), 0);
    EXPECT_EQ(staged.at(1).toMap().value(QStringLiteral("slot")).toInt(), 1);

    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::SideBySide);
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_FALSE(strip->property("visible").toBool());
    EXPECT_TRUE(surface->property("roiTripletWindows").toList().empty());
}

// I03: the settings menu's 「文件关联…」 entry must open the dialog, and every action in it
// must leave a visible trace. The dialog used to be declared inside the MenuBar, and a MenuBar
// never parents non-Menu children into a window, so the popup silently never opened - the
// "clicked, nothing happened" report this contract pins down. A success that only changes a
// read-back row would equally read as a dead button, so outcomes must be visible too.
TEST(MainQmlContractTests, FileAssociationDialogOpensAndReportsActionOutcomes) {
    WorkspaceHarness harness;
    harness.withFileAssociation = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    // The user's path: open the Settings menu first, then trigger its item, so the
    // contract also covers the menu-closing/dialog-opening interplay.
    auto* const settingsMenu = harness.root->findChild<QObject*>(QStringLiteral("settingsMenu"));
    ASSERT_NE(settingsMenu, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(settingsMenu, "open"));
    harness.settle();

    auto* const menuItem =
        harness.root->findChild<QObject*>(QStringLiteral("fileAssociationMenuItem"));
    ASSERT_NE(menuItem, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(menuItem, "triggered"));
    harness.settle();

    // QQuickPopup derives QObject, not QQuickItem, so the lookup must not be QQuickItem-typed.
    auto* const popup = harness.root->findChild<QObject*>(QStringLiteral("fileAssociationPopup"));
    ASSERT_NE(popup, nullptr);
    EXPECT_TRUE(popup->property("visible").toBool());

    auto* const resultText =
        harness.root->findChild<QQuickItem*>(QStringLiteral("fileAssociationResultText"));
    ASSERT_NE(resultText, nullptr);
    auto* const errorText =
        harness.root->findChild<QQuickItem*>(QStringLiteral("fileAssociationErrorText"));
    ASSERT_NE(errorText, nullptr);

    // A successful register states what it did and what the user still owes the system. The
    // dialog's own open() fires an async refresh, so wait for idle before clicking.
    auto* const registerButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("fileAssociationRegisterButton"));
    ASSERT_NE(registerButton, nullptr);
    EXPECT_TRUE(harness.waitUntil([&harness] { return !harness.fileAssociation->busy(); }));
    ASSERT_TRUE(QMetaObject::invokeMethod(registerButton, "clicked"));
    EXPECT_TRUE(harness.waitUntil([resultText] {
        return resultText->isVisible() &&
               resultText->property("text").toString().contains(QStringLiteral("已注册为可选应用"));
    }));
    EXPECT_FALSE(errorText->isVisible());
    EXPECT_EQ(harness.fileAssociationService->registerCalls, 1);

    // A failed action clears the success note and names the cause in Chinese, not raw English.
    harness.fileAssociationService->failNext = true;
    harness.fileAssociationService->nextError = "the registration needs CompareStation.exe";
    ASSERT_TRUE(QMetaObject::invokeMethod(registerButton, "clicked"));
    EXPECT_TRUE(harness.waitUntil([errorText] {
        return errorText->isVisible() &&
               errorText->property("text").toString().contains(QStringLiteral("无法注册"));
    }));
    EXPECT_FALSE(resultText->isVisible());
    EXPECT_EQ(harness.fileAssociationService->registerCalls, 2);
}

} // namespace dvs::ui
