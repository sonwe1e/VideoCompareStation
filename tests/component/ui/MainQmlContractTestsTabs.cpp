#include "MainQmlContractHarness.h"

namespace dvs::ui {

TEST(MainQmlContractTests, ImageTabsOpenSwitchAndCloseBackToTheNeighbour) {
    WorkspaceHarness harness;
    harness.withImageTasks = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QTemporaryDir folder;
    ASSERT_TRUE(folder.isValid());
    const QString firstPath = folder.filePath(QStringLiteral("tab-a.png"));
    const QString secondPath = folder.filePath(QStringLiteral("tab-b.png"));
    ASSERT_TRUE(writeTestPng(firstPath));
    ASSERT_TRUE(writeTestPng(secondPath));
    const QUrl first = QUrl::fromLocalFile(firstPath);
    const QUrl second = QUrl::fromLocalFile(secondPath);

    const auto openTab = [&harness](const QUrl& url) {
        QVariant accepted;
        return QMetaObject::invokeMethod(harness.root.get(),
                                         "openImageInNewTab",
                                         Q_RETURN_ARG(QVariant, accepted),
                                         Q_ARG(QVariant, QVariant::fromValue(QVariantList{url}))) &&
               accepted.toBool();
    };

    ASSERT_TRUE(openTab(first));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageTasks != nullptr && harness.imageTasks->count() == 1 &&
               harness.imageTasks->activeIndex() == 0 && harness.imageReview.hasPrimary();
    })) << "the first image must commit into the initial tab";
    ImageReviewController* const firstController = harness.imageTasks->activeController();
    ASSERT_EQ(firstController, &harness.imageReview);

    ASSERT_TRUE(openTab(second));
    ASSERT_TRUE(harness.waitUntil([&harness, firstController] {
        return harness.imageTasks->count() == 2 && harness.imageTasks->activeIndex() == 1 &&
               harness.imageTasks->activeController() != nullptr &&
               harness.imageTasks->activeController() != firstController &&
               harness.imageTasks->activeController()->hasPrimary();
    })) << "the second open must add a tab and activate it";
    EXPECT_TRUE(firstController->hasPrimary()) << "the first tab must stay alive behind the second";

    auto* const strip = harness.root->findChild<QObject*>(QStringLiteral("imageTaskTabs"));
    ASSERT_NE(strip, nullptr);
    EXPECT_TRUE(strip->property("visible").toBool());
    auto* const tabList = strip->findChild<QObject*>(QStringLiteral("imageTaskTabList"));
    ASSERT_NE(tabList, nullptr);
    EXPECT_EQ(tabList->property("count").toInt(), 2);
    auto* const workspace = qvariant_cast<QObject*>(harness.root->property("imageWorkspace"));
    ASSERT_NE(workspace, nullptr);
    EXPECT_EQ(workspace->property("controller").value<QObject*>(),
              static_cast<QObject*>(harness.imageTasks->activeController()));

    QVariant switched;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateImageTab",
                                          Q_RETURN_ARG(QVariant, switched),
                                          Q_ARG(QVariant, QVariant{0})));
    EXPECT_TRUE(switched.toBool());
    harness.settle();
    EXPECT_EQ(harness.imageTasks->activeIndex(), 0);
    EXPECT_EQ(QFileInfo{harness.imageReview.primaryPath()}.fileName(), QStringLiteral("tab-a.png"));
    EXPECT_EQ(harness.root->property("activeImageController").value<QObject*>(),
              static_cast<QObject*>(firstController));
    EXPECT_EQ(workspace->property("controller").value<QObject*>(),
              static_cast<QObject*>(firstController))
        << "the image workspace must rebind to the activated task";

    QVariant closed;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "closeCurrentTask", Q_RETURN_ARG(QVariant, closed)));
    EXPECT_TRUE(closed.toBool());
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageTasks->count() == 1 && harness.imageTasks->activeIndex() == 0 &&
               harness.imageTasks->activeController() != nullptr &&
               harness.imageTasks->activeController()->hasPrimary();
    })) << "closing the active tab must select the surviving neighbour";
    EXPECT_EQ(QFileInfo{harness.imageTasks->activeController()->primaryPath()}.fileName(),
              QStringLiteral("tab-b.png"));

    // Closing the last tab must hand the stage back to the retained video task and must not
    // leave the resident image workspace pointing at a destroyed controller.
    QVariant closedLast;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "closeCurrentTask", Q_RETURN_ARG(QVariant, closedLast)));
    EXPECT_TRUE(closedLast.toBool());
    ASSERT_TRUE(harness.waitUntil([&harness] { return harness.imageTasks->count() == 0; }));
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);
    EXPECT_EQ(workspace->property("controller").value<QObject*>(),
              static_cast<QObject*>(&harness.imageReview));
}

TEST(MainQmlContractTests, ImageEditComparisonIncludesAnnotationsAndReturnsToThePreservedSession) {
    WorkspaceHarness harness;
    harness.withImageTasks = true;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    auto* const original = harness.imageTasks->ensureActiveController();
    ASSERT_NE(original, nullptr);
    QImage image(160, 120, QImage::Format_ARGB32);
    image.fill(QColor(32, 80, 120));
    ASSERT_TRUE(original->openPrimaryImage(image, QStringLiteral("snapshot-original.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();
    auto* const workspace = qvariant_cast<QObject*>(harness.root->property("imageWorkspace"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "beginImageEdit"));
    ASSERT_TRUE(harness.imageEdit.fillImageRect(20, 20, 40, 30, Qt::green));
    ASSERT_TRUE(harness.imageEdit.addArrow(10, 90, 110, 40, Qt::red, 4));
    const QImage edited = harness.imageEdit.editedImage().copy();
    QVariant compared;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "compareEditedImage", Q_RETURN_ARG(QVariant, compared)));
    ASSERT_TRUE(compared.toBool());
    harness.settle();
    ASSERT_EQ(harness.imageTasks->count(), 2);
    EXPECT_EQ(harness.imageTasks->activeIndex(), 1);
    EXPECT_TRUE(harness.root->property("imageEditComparisonTask").toBool());
    EXPECT_TRUE(harness.imageEdit.active());
    EXPECT_TRUE(harness.imageEdit.dirty());
    EXPECT_FALSE(harness.imageEdit.editingVisible());
    EXPECT_FALSE(workspace->property("editModeActive").toBool());
    auto* const snapshot = harness.imageTasks->activeController();
    EXPECT_EQ(snapshot->rawImageForSlot(ImageReviewController::PrimarySlot), image);
    EXPECT_EQ(snapshot->rawImageForSlot(ImageReviewController::SecondarySlot), edited);

    const QString evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidence));
        harness.settleAnimations();
        ASSERT_TRUE(
            harness.window->grabWindow().save(QDir(evidence).filePath("edit-comparison.png")));
    }
    QVariant resumed;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "resumeOriginalImageEdit", Q_RETURN_ARG(QVariant, resumed)));
    EXPECT_TRUE(resumed.toBool());
    harness.settle();
    EXPECT_EQ(harness.imageTasks->activeIndex(), 0);
    EXPECT_TRUE(harness.imageEdit.editingVisible());
    EXPECT_EQ(harness.imageEdit.editedImage(), edited);
    ASSERT_TRUE(harness.imageEdit.undo());
    EXPECT_EQ(harness.imageEdit.annotationCount(), 0);
    EXPECT_EQ(snapshot->rawImageForSlot(ImageReviewController::SecondarySlot), edited);
    EXPECT_EQ(original->rawImageForSlot(ImageReviewController::PrimarySlot), image);
}

TEST(MainQmlContractTests, ImageUnsavedWorkingCopyBlocksWindowCloseUntilExplicitDiscard) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    QImage image(64, 48, QImage::Format_ARGB32);
    image.fill(Qt::blue);
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(image, QStringLiteral("unsaved.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    ASSERT_TRUE(harness.imageEdit.beginSession(2, QStringLiteral("unsaved.png"), {}));
    ASSERT_TRUE(harness.imageEdit.fillImageRect(2, 2, 8, 8, Qt::red));
    harness.imageEdit.setEditingVisible(false);
    harness.settle();
    EXPECT_FALSE(harness.window->close());
    harness.settle();
    EXPECT_TRUE(harness.window->isVisible());
    auto* const dialog =
        harness.root->findChild<QObject*>(QStringLiteral("unsavedImageEditDialog"));
    ASSERT_NE(dialog, nullptr);
    EXPECT_TRUE(dialog->property("visible").toBool());
    EXPECT_TRUE(dialog->property("exiting").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(dialog, "reject"));
    EXPECT_TRUE(harness.imageEdit.dirty());
    EXPECT_TRUE(harness.window->isVisible());
    // Alt+F4 may arrive before mouse release; a live stroke must enter history before
    // the dirty-state guard, otherwise a previously clean session would be lost.
    ASSERT_TRUE(harness.imageEdit.undo());
    ASSERT_FALSE(harness.imageEdit.dirty());
    harness.imageEdit.setEditingVisible(true);
    ASSERT_TRUE(harness.imageEdit.beginStroke(Qt::red, 3, 1.0));
    ASSERT_TRUE(harness.imageEdit.strokeTo(10, 10));
    EXPECT_FALSE(harness.window->close());
    EXPECT_TRUE(harness.imageEdit.dirty());
    EXPECT_FALSE(harness.imageEdit.strokeActive());
    auto* const discard =
        harness.root->findChild<QObject*>(QStringLiteral("unsavedImageEditDiscardButton"));
    ASSERT_NE(discard, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(discard, "clicked"));
    harness.settle();
    EXPECT_FALSE(harness.imageEdit.active());
    EXPECT_FALSE(harness.window->isVisible());
    EXPECT_EQ(harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot), image);
}

TEST(MainQmlContractTests, ImageTabEditSessionStaysBoundToItsOwnTab) {
    WorkspaceHarness harness;
    harness.withImageTasks = true;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QTemporaryDir folder;
    ASSERT_TRUE(folder.isValid());
    const QString firstPath = folder.filePath(QStringLiteral("edit-tab-a.png"));
    const QString secondPath = folder.filePath(QStringLiteral("edit-tab-b.png"));
    ASSERT_TRUE(writeTestPng(firstPath));
    ASSERT_TRUE(writeTestPng(secondPath));
    const QUrl first = QUrl::fromLocalFile(firstPath);
    const QUrl second = QUrl::fromLocalFile(secondPath);

    const auto openTab = [&harness](const QUrl& url) {
        QVariant accepted;
        return QMetaObject::invokeMethod(harness.root.get(),
                                         "openImageInNewTab",
                                         Q_RETURN_ARG(QVariant, accepted),
                                         Q_ARG(QVariant, QVariant::fromValue(QVariantList{url}))) &&
               accepted.toBool();
    };
    ASSERT_TRUE(openTab(first));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageTasks != nullptr && harness.imageTasks->count() == 1 &&
               harness.imageTasks->activeController() != nullptr &&
               harness.imageTasks->activeController()->hasPrimary();
    }));
    ASSERT_TRUE(openTab(second));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageTasks != nullptr && harness.imageTasks->count() == 2 &&
               harness.imageTasks->activeIndex() == 1 &&
               harness.imageTasks->activeController() != nullptr &&
               harness.imageTasks->activeController()->hasPrimary();
    }));

    QVariant switched;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateImageTab",
                                          Q_RETURN_ARG(QVariant, switched),
                                          Q_ARG(QVariant, QVariant{0})));
    ASSERT_TRUE(switched.toBool());
    harness.settle();
    ASSERT_EQ(harness.imageTasks->activeIndex(), 0);

    ASSERT_TRUE(harness.imageEdit.beginSession(0, firstPath, first));
    ASSERT_TRUE(harness.imageEdit.rotateImage(1));
    harness.settle();
    EXPECT_TRUE(harness.imageEdit.dirty());
    EXPECT_EQ(harness.root->property("imageTabDirtyIndex").toInt(), 0);

    auto* const workspace = qvariant_cast<QObject*>(harness.root->property("imageWorkspace"));
    ASSERT_NE(workspace, nullptr);
    EXPECT_TRUE(workspace->property("editModeActive").toBool());

    // The unsaved session may sit behind another tab, but it stays owned by tab 0.
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateImageTab",
                                          Q_RETURN_ARG(QVariant, switched),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(switched.toBool());
    harness.settle();
    EXPECT_TRUE(harness.imageEdit.active());
    EXPECT_EQ(harness.root->property("imageTabDirtyIndex").toInt(), 0);
    EXPECT_FALSE(workspace->property("editModeActive").toBool());

    QVariant closedDirty;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "closeImageTab",
                                          Q_RETURN_ARG(QVariant, closedDirty),
                                          Q_ARG(QVariant, QVariant{0})));
    EXPECT_FALSE(closedDirty.toBool()) << "a dirty tab must not close behind another tab";
    EXPECT_EQ(harness.imageTasks->count(), 2);
    auto* const unsaved =
        harness.root->findChild<QObject*>(QStringLiteral("unsavedImageEditDialog"));
    ASSERT_NE(unsaved, nullptr);
    EXPECT_TRUE(unsaved->property("visible").toBool());
    EXPECT_TRUE(
        unsaved->property("taskTitle").toString().contains(QStringLiteral("edit-tab-a.png")));
    EXPECT_EQ(unsaved->property("sourceLabel").toString(), firstPath);
    const QString evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidence));
        harness.settleAnimations();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidence).filePath("unsaved-background-tab.png")));
    }
    ASSERT_TRUE(QMetaObject::invokeMethod(unsaved, "reject"));
    QVariant startedElsewhere;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        workspace, "beginImageEdit", Q_RETURN_ARG(QVariant, startedElsewhere)));
    EXPECT_FALSE(startedElsewhere.toBool())
        << "a second edit session must not start while the first tab is dirty";
    EXPECT_EQ(harness.imageEdit.sourceLabel(), firstPath);
    // The prompt's save action returns to the dirty owner and opens its save dialog.
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "closeImageTab",
                                          Q_RETURN_ARG(QVariant, closedDirty),
                                          Q_ARG(QVariant, QVariant{0})));
    auto* const save =
        harness.root->findChild<QObject*>(QStringLiteral("unsavedImageEditSaveButton"));
    auto* const saveDialog =
        harness.root->findChild<QObject*>(QStringLiteral("imageEditSaveDialog"));
    ASSERT_NE(save, nullptr);
    ASSERT_NE(saveDialog, nullptr);
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
    ASSERT_TRUE(QMetaObject::invokeMethod(save, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageTasks->activeIndex(), 0);
    EXPECT_TRUE(saveDialog->property("visible").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(saveDialog, "close"));
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
    EXPECT_TRUE(harness.imageEdit.dirty());
    EXPECT_EQ(harness.imageEdit.sourceLabel(), firstPath);
    EXPECT_TRUE(workspace->property("editModeActive").toBool());
    // Explicit discard completes the original close request without another click.
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "closeImageTab",
                                          Q_RETURN_ARG(QVariant, closedDirty),
                                          Q_ARG(QVariant, QVariant{0})));
    EXPECT_FALSE(closedDirty.toBool());
    auto* const discard =
        harness.root->findChild<QObject*>(QStringLiteral("unsavedImageEditDiscardButton"));
    ASSERT_NE(discard, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(discard, "clicked"));
    EXPECT_FALSE(harness.imageEdit.active());
    EXPECT_EQ(harness.imageTasks->count(), 1);
}

// --- Video task tabs (docs/plans/video-task-tabs-design.md, slice 2) ----------------------
//
// C1: the merged 打开文件 entry with one video opens a new task tab that activates on the
// open terminal, and the strip renders above the viewport.
TEST(MainQmlContractTests, VideoTabsMenuSingleVideoOpensANewActiveTab) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("video_c1.mp4"));
    ASSERT_TRUE(writeTestPng(path));

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant accepted;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "openMediaFilesSelection",
        Q_RETURN_ARG(QVariant, accepted),
        Q_ARG(QVariant, QVariant::fromValue(QVariantList{QUrl::fromLocalFile(path)}))));
    // openMediaFilesSelection forwards reviewUrls' verdict to its callers; the drop result
    // of the merged open entry was historically lost (openNewReviewUrls returned nothing),
    // which this slice's host routing now relies on.
    EXPECT_TRUE(accepted.toBool());
    // The loading record exists before the media terminal arrives (design §2.2 step 3).
    EXPECT_EQ(harness.videoTasks->count(), 1);
    EXPECT_EQ(harness.videoTasks->activeIndex(), -1);

    ASSERT_TRUE(succeedPendingVideoOpen(harness, {std::filesystem::path{path.toStdWString()}}));
    EXPECT_EQ(harness.videoTasks->count(), 1);
    EXPECT_EQ(harness.videoTasks->activeIndex(), 0);
    const QVariantMap tab = harness.videoTasks->tabs().first().toMap();
    EXPECT_EQ(tab.value(QStringLiteral("title")).toString(), QStringLiteral("video_c1.mp4"));
    EXPECT_FALSE(tab.value(QStringLiteral("comparison")).toBool());
    EXPECT_FALSE(tab.value(QStringLiteral("loading")).toBool());
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);

    auto* const strip = harness.root->findChild<QObject*>(QStringLiteral("videoTaskTabs"));
    ASSERT_NE(strip, nullptr);
    EXPECT_TRUE(strip->property("visible").toBool());
    auto* const tabList = strip->findChild<QObject*>(QStringLiteral("videoTaskTabList"));
    ASSERT_NE(tabList, nullptr);
    EXPECT_EQ(tabList->property("count").toInt(), 1);
}

// C2: two videos opened as one comparison task keep the reference dialog's choice as the
// task key's reference slot.
TEST(MainQmlContractTests, VideoTabsComparisonOpenRecordsTheReferenceSlot) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::vector<std::filesystem::path> paths;
    QVariantList urls;
    for (const auto* const name : {"video_c2_a.mp4", "video_c2_b.mp4"}) {
        const QString path = directory.filePath(QString::fromLatin1(name));
        ASSERT_TRUE(writeTestPng(path));
        paths.emplace_back(path.toStdWString());
        urls.push_back(QUrl::fromLocalFile(path));
    }

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    // The staged multi-video flow: performVideoReview stages and opens the reference
    // dialog; accepting B (index 1) as the reference routes through the task host.
    QVariant reviewed;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "performVideoReview",
                                          Q_RETURN_ARG(QVariant, reviewed),
                                          Q_ARG(QVariant, QVariant::fromValue(urls))));
    EXPECT_TRUE(reviewed.toBool());
    harness.settle();
    EXPECT_EQ(harness.shell->stagedSources().size(), 2);

    QVariant opened;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openDroppedComparison",
                                          Q_RETURN_ARG(QVariant, opened),
                                          Q_ARG(QVariant, QVariant{1})));
    EXPECT_TRUE(opened.toBool());
    EXPECT_EQ(harness.videoTasks->count(), 1);
    EXPECT_EQ(harness.videoTasks->activeIndex(), -1);

    ASSERT_TRUE(succeedPendingVideoOpen(harness, paths, 1U));
    EXPECT_EQ(harness.videoTasks->count(), 1);
    const QVariantMap tab = harness.videoTasks->tabs().first().toMap();
    EXPECT_TRUE(tab.value(QStringLiteral("comparison")).toBool());
    EXPECT_EQ(tab.value(QStringLiteral("sourceCount")).toInt(), 2);
    EXPECT_EQ(tab.value(QStringLiteral("referenceIndex")).toInt(), 1);

    // The submitted open command carried slot 1 as the reference (GT) role - the recorded
    // key and the real open agree on the reference identity.
    const auto openCommand =
        std::find_if(harness.submitted.cbegin(),
                     harness.submitted.cend(),
                     [](const application::PlaybackCommand& command) {
                         return std::holds_alternative<application::OpenComparisonCommand>(command);
                     });
    ASSERT_NE(openCommand, harness.submitted.cend());
    const auto& sources = std::get<application::OpenComparisonCommand>(*openCommand).sources;
    ASSERT_EQ(sources.size(), 2U);
    EXPECT_EQ(sources.at(1U).role, domain::ComparisonRole::kReference);
}

// C4: reopening the same task focuses its tab - no second record, no rebuild, and the
// progress the user reached survives untouched.
TEST(MainQmlContractTests, VideoTabsReopeningTheSameTaskFocusesTheTabAndKeepsProgress) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("video_c4.mp4"));
    ASSERT_TRUE(writeTestPng(path));
    const QUrl url = QUrl::fromLocalFile(path);
    const std::filesystem::path nativePath = path.toStdWString();

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant first;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openMediaFilesSelection",
                                          Q_RETURN_ARG(QVariant, first),
                                          Q_ARG(QVariant, QVariant::fromValue(QVariantList{url}))));
    ASSERT_TRUE(first.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {nativePath}));

    // Move the live position to frame 40.
    harness.snapshot->displayedFrame = domain::FrameId{40};
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_EQ(harness.root->property("currentFrame").toLongLong(), 40);

    const qulonglong epochBefore = harness.controller->sessionEpoch();
    const auto openCountBefore = std::count_if(
        harness.submitted.cbegin(),
        harness.submitted.cend(),
        [](const application::PlaybackCommand& command) {
            return std::holds_alternative<application::OpenComparisonCommand>(command);
        });

    QVariant second;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openMediaFilesSelection",
                                          Q_RETURN_ARG(QVariant, second),
                                          Q_ARG(QVariant, QVariant::fromValue(QVariantList{url}))));
    EXPECT_TRUE(second.toBool());
    harness.settle();

    EXPECT_EQ(harness.videoTasks->count(), 1) << "the same task must not open a second tab";
    EXPECT_EQ(harness.videoTasks->activeIndex(), 0);
    EXPECT_EQ(harness.controller->sessionEpoch(), epochBefore)
        << "focusing the current task must not rebuild the session";
    EXPECT_EQ(harness.root->property("currentFrame").toLongLong(), 40)
        << "the reached position is the task's progress and stays";
    const auto openCountAfter = std::count_if(
        harness.submitted.cbegin(),
        harness.submitted.cend(),
        [](const application::PlaybackCommand& command) {
            return std::holds_alternative<application::OpenComparisonCommand>(command);
        });
    EXPECT_EQ(openCountAfter, openCountBefore) << "no second open command may be submitted";

    // Redundant activation of the already-active tab is a no-op on the same group.
    QVariant activated;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateVideoTab",
                                          Q_RETURN_ARG(QVariant, activated),
                                          Q_ARG(QVariant, QVariant{0})));
    EXPECT_TRUE(activated.toBool());
    harness.settle();
    EXPECT_EQ(harness.controller->sessionEpoch(), epochBefore);
    EXPECT_EQ(harness.root->property("currentFrame").toLongLong(), 40);
}

// C9: startup opens (double-clicked single video, Explorer compare verb) adopt into task
// records at their terminal; the autoplay semantics stay the shell's own.
TEST(MainQmlContractTests, VideoTabsStartupOpensAdoptIntoTasks) {
    for (const int kind : {1, 2}) {
        SCOPED_TRACE(kind);
        QTemporaryDir directory;
        ASSERT_TRUE(directory.isValid());
        std::vector<std::filesystem::path> paths;
        QVariantList urls;
        const int fileCount = kind == 1 ? 1 : 2;
        for (int index = 0; index < fileCount; ++index) {
            const QString path = directory.filePath(QStringLiteral("video_c9_%1.mp4").arg(index));
            ASSERT_TRUE(writeTestPng(path));
            paths.emplace_back(path.toStdWString());
            urls.push_back(QUrl::fromLocalFile(path));
        }

        WorkspaceHarness harness;
        harness.withVideoTasks = true;
        ASSERT_TRUE(harness.create()) << harness.error;
        harness.window->show();
        harness.settle();
        harness.submitted.clear();

        ASSERT_TRUE(harness.shell->enqueueStartupRequest(kind, urls));
        EXPECT_EQ(harness.videoTasks->count(), 0)
            << "the record is adopted only at the successful terminal";
        ASSERT_TRUE(succeedPendingVideoOpen(harness, paths));

        ASSERT_EQ(harness.videoTasks->count(), 1)
            << "one startup open is one task; startupIds="
            << harness.root->property("videoStartupOpenIntentIds").toList().count()
            << " pendingOpenNull=" << harness.root->property("pendingVideoTaskOpen").isNull()
            << " activeSources=" << harness.shell->activeSources().size()
            << " sourceUrls=" << harness.controller->sourceUrls().size()
            << " dropError=" << harness.root->property("dropError").toString().toStdString()
            << " intentMessage="
            << harness.root->property("intentMessage").toString().toStdString();
        const QVariantMap tab = harness.videoTasks->tabs().first().toMap();
        EXPECT_EQ(harness.videoTasks->activeIndex(), 0);
        EXPECT_EQ(tab.value(QStringLiteral("sourceCount")).toInt(), fileCount);
        EXPECT_EQ(tab.value(QStringLiteral("comparison")).toBool(), kind == 2);

        const int playCommands = static_cast<int>(
            std::count_if(harness.submitted.cbegin(),
                          harness.submitted.cend(),
                          [](const application::PlaybackCommand& command) {
                              return std::holds_alternative<application::PlayCommand>(command);
                          }));
        EXPECT_EQ(playCommands, kind == 1 ? 1 : 0)
            << "only the playback-purpose single-video open autoplays";
    }
}

// The slice-2 switch skeleton: leaving a task snapshots it; switching back rebuilds the
// session for the target with ReplaceSources semantics but WITHOUT the displayed-time
// mapping, then lands exactly on the snapshot frame, paused.
TEST(MainQmlContractTests, VideoTabsSwitchAwayAndBackRestoresTheSnapshotFramePaused) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString pathA = directory.filePath(QStringLiteral("video_sw_a.mp4"));
    const QString pathB = directory.filePath(QStringLiteral("video_sw_b.mp4"));
    ASSERT_TRUE(writeTestPng(pathA));
    ASSERT_TRUE(writeTestPng(pathB));
    const QUrl urlA = QUrl::fromLocalFile(pathA);
    const QUrl urlB = QUrl::fromLocalFile(pathB);
    const std::filesystem::path nativeA = pathA.toStdWString();
    const std::filesystem::path nativeB = pathB.toStdWString();

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    const auto openVideo = [&harness](const QUrl& url) {
        QVariant accepted;
        return QMetaObject::invokeMethod(harness.root.get(),
                                         "openMediaFilesSelection",
                                         Q_RETURN_ARG(QVariant, accepted),
                                         Q_ARG(QVariant, QVariant::fromValue(QVariantList{url}))) &&
               accepted.toBool();
    };

    ASSERT_TRUE(openVideo(urlA));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {nativeA}));

    harness.snapshot->displayedFrame = domain::FrameId{40};
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_EQ(harness.root->property("currentFrame").toLongLong(), 40);

    ASSERT_TRUE(openVideo(urlB));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {nativeB}));
    ASSERT_EQ(harness.videoTasks->count(), 2);
    ASSERT_EQ(harness.videoTasks->activeIndex(), 1);
    // Leaving A snapshotted its position (design §4.2).
    EXPECT_EQ(harness.videoTasks->taskState(0).value(QStringLiteral("frame")).toInt(), 40);
    EXPECT_EQ(harness.root->property("currentFrame").toLongLong(), 0);

    // Switch back to tab 0: the restore rebuilds the session for A.
    QVariant activated;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateVideoTab",
                                          Q_RETURN_ARG(QVariant, activated),
                                          Q_ARG(QVariant, QVariant{0})));
    EXPECT_TRUE(activated.toBool());
    EXPECT_TRUE(
        harness.videoTasks->tabs().first().toMap().value(QStringLiteral("restoring")).toBool())
        << "the tab shows the restoring state while the session rebuilds";

    // The rebuild is a ReplaceSources open that does NOT preserve the displayed time -
    // the mapped MediaTime belongs to the task being left (design §4.3). Identified by
    // variant identity: the preference replays submit their own commands after the open.
    const auto reopenCommand =
        std::find_if(harness.submitted.rbegin(),
                     harness.submitted.rend(),
                     [](const application::PlaybackCommand& command) {
                         return std::holds_alternative<application::OpenComparisonCommand>(command);
                     });
    ASSERT_NE(reopenCommand, harness.submitted.rend());
    const auto& reopen = std::get<application::OpenComparisonCommand>(*reopenCommand);
    EXPECT_EQ(reopen.intent, application::OpenReviewIntent::ReplaceSources);
    EXPECT_FALSE(reopen.preserveDisplayedTime);

    // The epoch bump itself is real-runtime coordinator behaviour; the fake snapshot never
    // advances sessionEpoch, so the rebuild is proven here by the ReplaceSources-without-
    // mapping command above plus the restored position below, not by the epoch counter.
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {nativeA}));

    // The machine now seeks the snapshot frame; land its terminal (by identity - the
    // preference replays submit their own commands around it).
    ASSERT_TRUE(harness.waitUntil([&harness] {
        for (const application::PlaybackCommand& command : harness.submitted) {
            if (std::holds_alternative<application::SeekFrameCommand>(command)) {
                return true;
            }
        }
        return false;
    })) << "the restore must submit the snapshot seek";
    const auto seekCommand =
        std::find_if(harness.submitted.rbegin(),
                     harness.submitted.rend(),
                     [](const application::PlaybackCommand& command) {
                         return std::holds_alternative<application::SeekFrameCommand>(command);
                     });
    ASSERT_NE(seekCommand, harness.submitted.rend());
    harness.snapshot->displayedFrame = domain::FrameId{40};
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(*seekCommand),
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();

    ASSERT_TRUE(harness.waitUntil([&harness] {
        return !harness.videoTasks->tabs()
                    .first()
                    .toMap()
                    .value(QStringLiteral("restoring"))
                    .toBool();
    })) << "the restoring flag must clear when the restore completes";
    harness.settle();

    EXPECT_EQ(harness.videoTasks->activeIndex(), 0);
    EXPECT_FALSE(harness.root->property("playing").toBool()) << "a restore never plays";
    EXPECT_EQ(harness.root->property("currentFrame").toLongLong(), 40)
        << "the playhead lands on the snapshot frame";

    // The delta path: activating the tab the session already shows must not rebuild.
    const qulonglong epochAfterRestore = harness.controller->sessionEpoch();
    QVariant redundant;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateVideoTab",
                                          Q_RETURN_ARG(QVariant, redundant),
                                          Q_ARG(QVariant, QVariant{0})));
    EXPECT_TRUE(redundant.toBool());
    harness.settle();
    EXPECT_EQ(harness.controller->sessionEpoch(), epochAfterRestore);
}

// Design §4.6 first failure tier: a target whose file disappeared fails the restore, falls
// back to the tab the session still shows, keeps both records and the live position, and
// names the file that refused to reopen.
TEST(MainQmlContractTests, VideoTabsRestoreFailureFallsBackToTheSessionTab) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString pathA = directory.filePath(QStringLiteral("video_fail_a.mp4"));
    const QString pathB = directory.filePath(QStringLiteral("video_fail_b.mp4"));
    ASSERT_TRUE(writeTestPng(pathA));
    ASSERT_TRUE(writeTestPng(pathB));
    const QUrl urlA = QUrl::fromLocalFile(pathA);
    const QUrl urlB = QUrl::fromLocalFile(pathB);
    const std::filesystem::path nativeA = pathA.toStdWString();
    const std::filesystem::path nativeB = pathB.toStdWString();

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    const auto openVideo = [&harness](const QUrl& url) {
        QVariant accepted;
        return QMetaObject::invokeMethod(harness.root.get(),
                                         "openMediaFilesSelection",
                                         Q_RETURN_ARG(QVariant, accepted),
                                         Q_ARG(QVariant, QVariant::fromValue(QVariantList{url}))) &&
               accepted.toBool();
    };
    ASSERT_TRUE(openVideo(urlA));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {nativeA}));
    harness.snapshot->displayedFrame = domain::FrameId{25};
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(openVideo(urlB));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {nativeB}));
    ASSERT_EQ(harness.videoTasks->activeIndex(), 1);

    // A's file disappears while it sits in the background.
    ASSERT_TRUE(QFile::remove(pathA));

    QVariant activated;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateVideoTab",
                                          Q_RETURN_ARG(QVariant, activated),
                                          Q_ARG(QVariant, QVariant{0})));
    EXPECT_TRUE(activated.toBool())
        << "the tab activates; the restore fails afterwards and falls back";

    EXPECT_EQ(harness.videoTasks->count(), 2) << "the failed task keeps its record";
    EXPECT_FALSE(
        harness.videoTasks->tabs().first().toMap().value(QStringLiteral("restoring")).toBool());
    EXPECT_EQ(harness.videoTasks->activeIndex(), 1) << "the session's own tab stays active";
    ASSERT_EQ(harness.controller->sourceUrls().size(), 1);
    EXPECT_EQ(harness.controller->sourceUrls().front().toString(), urlB.toString())
        << "the previous session is untouched (ReplaceSources contract)";
    EXPECT_TRUE(harness.root->property("intentMessage")
                    .toString()
                    .contains(QStringLiteral("video_fail_a.mp4")))
        << "the failure names the file that refused to reopen";

    // §9 R2 completion: the retained task's picture position does not move either. Move
    // the live playhead, retry the same broken restore, and prove nothing seeks.
    harness.snapshot->displayedFrame = domain::FrameId{25};
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_EQ(harness.root->property("currentFrame").toLongLong(), 25);
    QVariant retryBroken;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateVideoTab",
                                          Q_RETURN_ARG(QVariant, retryBroken),
                                          Q_ARG(QVariant, QVariant{0})));
    EXPECT_TRUE(retryBroken.toBool());
    harness.settle();
    EXPECT_EQ(harness.root->property("currentFrame").toLongLong(), 25)
        << "a failed restore leaves the session's position untouched";
}

// Ctrl+W (design §8): with several tabs it closes the current video tab and the neighbour
// is restored; the last tab keeps the legacy whole-session close.
TEST(MainQmlContractTests, VideoTabsCtrlWClosesTheActiveTabThenTheSession) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString pathA = directory.filePath(QStringLiteral("video_w_a.mp4"));
    const QString pathB = directory.filePath(QStringLiteral("video_w_b.mp4"));
    ASSERT_TRUE(writeTestPng(pathA));
    ASSERT_TRUE(writeTestPng(pathB));
    const QUrl urlA = QUrl::fromLocalFile(pathA);
    const QUrl urlB = QUrl::fromLocalFile(pathB);
    const std::filesystem::path nativeA = pathA.toStdWString();
    const std::filesystem::path nativeB = pathB.toStdWString();

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    const auto openVideo = [&harness](const QUrl& url) {
        QVariant accepted;
        return QMetaObject::invokeMethod(harness.root.get(),
                                         "openMediaFilesSelection",
                                         Q_RETURN_ARG(QVariant, accepted),
                                         Q_ARG(QVariant, QVariant::fromValue(QVariantList{url}))) &&
               accepted.toBool();
    };
    ASSERT_TRUE(openVideo(urlA));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {nativeA}));
    ASSERT_TRUE(openVideo(urlB));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {nativeB}));
    ASSERT_EQ(harness.videoTasks->activeIndex(), 1);

    QVariant closed;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "closeCurrentTask", Q_RETURN_ARG(QVariant, closed)));
    EXPECT_TRUE(closed.toBool());
    EXPECT_EQ(harness.videoTasks->count(), 1);
    // The neighbour's restore rebuilds the session for A; drive it home.
    ASSERT_TRUE(
        harness.videoTasks->tabs().first().toMap().value(QStringLiteral("restoring")).toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {nativeA}));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return !harness.videoTasks->tabs()
                    .first()
                    .toMap()
                    .value(QStringLiteral("restoring"))
                    .toBool();
    })) << "restore stuck; switch="
        << harness.root->property("pendingVideoTaskSwitch").toString().toStdString()
        << " openCommandId="
        << harness.root->property("pendingVideoTaskSwitchOpenCommandId").toLongLong()
        << " outcome=" << harness.root->property("pendingVideoTaskSwitchOpenOutcome").toInt()
        << " submittedBack=" << harness.submitted.back().index();
    EXPECT_EQ(harness.videoTasks->activeIndex(), 0);
    EXPECT_EQ(harness.controller->sourceUrls().size(), 1);

    // The last tab keeps the legacy close: session close intent plus its feedback.
    QVariant closedLast;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "closeCurrentTask", Q_RETURN_ARG(QVariant, closedLast)));
    EXPECT_TRUE(closedLast.toBool());
    EXPECT_EQ(harness.videoTasks->count(), 0);
    EXPECT_TRUE(std::any_of(harness.submitted.cbegin(),
                            harness.submitted.cend(),
                            [](const application::PlaybackCommand& command) {
                                return std::holds_alternative<application::CloseSessionCommand>(
                                    command);
                            }))
        << "the last tab closes the shared session";
    EXPECT_EQ(harness.root->property("intentMessage").toString(), QStringLiteral("正在关闭视频…"));
}

// Ctrl+Tab / Ctrl+Shift+Tab (design §8): the sequences belong to whichever task strip is on
// screen; the two bindings are mutually exclusive on the active workspace.
TEST(MainQmlContractTests, VideoTabsCycleShortcutsStayWorkspaceExclusive) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString videoPath = directory.filePath(QStringLiteral("video_cycle.mp4"));
    const QString firstImage = directory.filePath(QStringLiteral("image_cycle_a.png"));
    const QString secondImage = directory.filePath(QStringLiteral("image_cycle_b.png"));
    ASSERT_TRUE(writeTestPng(videoPath));
    ASSERT_TRUE(writeTestPng(firstImage));
    ASSERT_TRUE(writeTestPng(secondImage));

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    harness.withImageTasks = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    // Two video tabs...
    const auto openVideo = [&harness](const QString& path) {
        QVariant accepted;
        return QMetaObject::invokeMethod(
                   harness.root.get(),
                   "openMediaFilesSelection",
                   Q_RETURN_ARG(QVariant, accepted),
                   Q_ARG(QVariant, QVariant::fromValue(QVariantList{QUrl::fromLocalFile(path)}))) &&
               accepted.toBool();
    };
    ASSERT_TRUE(openVideo(videoPath));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {videoPath.toStdWString()}));
    // A second, different single video makes a second task so cycling has two video tabs.
    const QString videoCopy = directory.filePath(QStringLiteral("video_cycle_2.mp4"));
    ASSERT_TRUE(QFile::copy(videoPath, videoCopy));
    ASSERT_TRUE(openVideo(videoCopy));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {videoCopy.toStdWString()}));
    ASSERT_EQ(harness.videoTasks->count(), 2);

    // ...and two image tabs.
    const auto openImage = [&harness](const QString& path) {
        QVariant accepted;
        return QMetaObject::invokeMethod(
                   harness.root.get(),
                   "openImageInNewTab",
                   Q_RETURN_ARG(QVariant, accepted),
                   Q_ARG(QVariant, QVariant::fromValue(QVariantList{QUrl::fromLocalFile(path)}))) &&
               accepted.toBool();
    };
    ASSERT_TRUE(openImage(firstImage));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageTasks->count() == 1 &&
               harness.imageTasks->activeController() != nullptr &&
               harness.imageTasks->activeController()->hasPrimary();
    }));
    ASSERT_TRUE(openImage(secondImage));
    // Wait for the decode COMMIT, not just the record: the commit is what switches the
    // workspace, and a commit landing after activateWorkspace(0) below would flip it back.
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageTasks->count() == 2 && harness.imageTasks->activeIndex() == 1 &&
               harness.imageTasks->activeController() != nullptr &&
               harness.imageTasks->activeController()->hasPrimary();
    }));
    // The image opens committed the image workspace; go back to video for the first half.
    ASSERT_TRUE(harness.activateWorkspace(0));
    harness.settle();

    // The two Ctrl+Tab bindings: in the video workspace only the video one is enabled.
    const auto shortcutsFor = [&harness](const QString& sequence) {
        QList<QObject*> found;
        const QList<QObject*> all = harness.root->findChildren<QObject*>();
        for (QObject* const object : all) {
            if (object->property("sequence").toString() == sequence) {
                found.push_back(object);
            }
        }
        return found;
    };
    const QList<QObject*> nextTabShortcuts = shortcutsFor(QStringLiteral("Ctrl+Tab"));
    ASSERT_EQ(nextTabShortcuts.size(), 2);
    const auto enabledCount = [&nextTabShortcuts] {
        return static_cast<int>(std::count_if(
            nextTabShortcuts.cbegin(), nextTabShortcuts.cend(), [](QObject* const object) {
                return object->property("enabled").toBool();
            }));
    };
    ASSERT_EQ(harness.root->property("workspaceMode").toInt(), 0);
    EXPECT_EQ(enabledCount(), 1) << "exactly one Ctrl+Tab owner per workspace";
    QObject* videoCycle = nullptr;
    for (QObject* const object : nextTabShortcuts) {
        if (object->property("enabled").toBool()) {
            videoCycle = object;
        }
    }
    ASSERT_NE(videoCycle, nullptr);

    const int imageActiveBefore = harness.imageTasks->activeIndex();
    ASSERT_TRUE(QMetaObject::invokeMethod(videoCycle, "activated"));
    ASSERT_TRUE(
        harness.waitUntil([&harness] { return harness.videoTasks->activeIndex() == 0; }, 8000));
    harness.settle();
    EXPECT_EQ(harness.imageTasks->activeIndex(), imageActiveBefore)
        << "the video cycle must not touch the image tabs";

    // In the image workspace the ownership flips.
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();
    ASSERT_EQ(enabledCount(), 1);
    QObject* imageCycle = nullptr;
    for (QObject* const object : nextTabShortcuts) {
        if (object->property("enabled").toBool()) {
            imageCycle = object;
        }
    }
    ASSERT_NE(imageCycle, nullptr);
    ASSERT_NE(imageCycle, videoCycle);

    const int videoActiveBefore = harness.videoTasks->activeIndex();
    ASSERT_TRUE(QMetaObject::invokeMethod(imageCycle, "activated"));
    ASSERT_TRUE(harness.waitUntil([&harness] { return harness.imageTasks->activeIndex() == 0; }));
    harness.settle();
    EXPECT_EQ(harness.videoTasks->activeIndex(), videoActiveBefore)
        << "the image cycle must not touch the video tabs";
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 1);
}

// Shared driver for the staged-restore tests: two single-video tasks, a non-default
// observation state pinned on the first, then the switch away and back is driven to
// completion. Returns false when any driving step failed.
struct VideoTabsRestoreFixture {
    QTemporaryDir directory;
    QString pathA;
    QString pathB;
    QUrl urlA;
    QUrl urlB;
    std::filesystem::path nativeA;
    std::filesystem::path nativeB;

    [[nodiscard]] bool prepare() {
        pathA = directory.filePath(QStringLiteral("video_rs_a.mp4"));
        pathB = directory.filePath(QStringLiteral("video_rs_b.mp4"));
        if (!writeTestPng(pathA) || !writeTestPng(pathB)) {
            return false;
        }
        urlA = QUrl::fromLocalFile(pathA);
        urlB = QUrl::fromLocalFile(pathB);
        nativeA = pathA.toStdWString();
        nativeB = pathB.toStdWString();
        return true;
    }

    // The C1 resume machinery (attemptResume/recordResumePosition) reacts to identity
    // changes on a 1.5 s debounce, which races the staged restore in these tests and
    // can inject an unrelated seek. The automation sentinel disables it - the same
    // contract the performance gates use for deterministic playheads. It must be set
    // BEFORE the QML loads: a context property that first appears after component
    // creation never re-evaluates the binding that captured "undefined".
    static void pinDeterministicPlayback(WorkspaceHarness& harness) {
        harness.engine.rootContext()->setContextProperty(QStringLiteral("dvsPerformanceAutomation"),
                                                         true);
    }

    [[nodiscard]] bool openVideo(WorkspaceHarness& harness, const QUrl& url) {
        QVariant accepted;
        return QMetaObject::invokeMethod(harness.root.get(),
                                         "openMediaFilesSelection",
                                         Q_RETURN_ARG(QVariant, accepted),
                                         Q_ARG(QVariant, QVariant::fromValue(QVariantList{url}))) &&
               accepted.toBool();
    }

    [[nodiscard]] bool activateTab(WorkspaceHarness& harness, const int index) {
        QVariant activated;
        return QMetaObject::invokeMethod(harness.root.get(),
                                         "activateVideoTab",
                                         Q_RETURN_ARG(QVariant, activated),
                                         Q_ARG(QVariant, QVariant{index})) &&
               activated.toBool();
    }
};

// The full slice-3 state set (design §3): every recorded family - position, mode, wipe,
// threshold family, gain, viewport, range mirrors - comes back exactly after the task
// left the runtime and was rebuilt.
TEST(MainQmlContractTests, VideoTabsRestoreReplaysTheFullObservationState) {
    VideoTabsRestoreFixture fixture;
    ASSERT_TRUE(fixture.prepare());

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    VideoTabsRestoreFixture::pinDeterministicPlayback(harness);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    ASSERT_TRUE(fixture.openVideo(harness, fixture.urlA));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.nativeA}));

    // Pin a non-default observation state on task A.
    harness.snapshot->displayedFrame = domain::FrameId{40};
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(harness.root->setProperty("wipePosition", 0.7));
    harness.root->setProperty("differenceThresholdEnabled", true);
    harness.root->setProperty("differenceThresholdCode", 42);
    harness.root->setProperty("differenceThresholdPolicy", 2);
    harness.preferences.setDifferenceGainCode(4);
    harness.preferences.setViewModeCode(ComparisonSurface::Difference);
    auto* const surface =
        harness.root->findChild<ComparisonSurface*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(surface,
                                          "restoreViewport",
                                          Q_ARG(qreal, 0.4),
                                          Q_ARG(qreal, 0.6),
                                          Q_ARG(qreal, 2.0),
                                          Q_ARG(bool, true),
                                          Q_ARG(qreal, 0.1),
                                          Q_ARG(qreal, 0.2),
                                          Q_ARG(qreal, 0.3),
                                          Q_ARG(qreal, 0.4)));
    harness.shell->setRangeIn(10, 333'333.0);
    harness.shell->setRangeOut(50, 1'666'667.0);
    harness.shell->setRangePlaybackState(true, false);
    harness.snapshot->playbackRangeIn = domain::FrameId{10};
    harness.snapshot->playbackRangeOut = domain::FrameId{50};
    harness.snapshot->playbackRangeLoop = true;
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_EQ(harness.root->property("currentFrame").toLongLong(), 40);
    ASSERT_EQ(harness.shell->inFrame(), 10);
    ASSERT_TRUE(harness.root->property("rangePlaybackActive").toBool());

    // Leave A for B; B's open resets the visual state, proving the restore re-applies it.
    ASSERT_TRUE(fixture.openVideo(harness, fixture.urlB));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.nativeB}));
    ASSERT_EQ(harness.videoTasks->activeIndex(), 1);
    EXPECT_FALSE(harness.root->property("differenceThresholdEnabled").toBool());
    EXPECT_NEAR(harness.root->property("wipePosition").toDouble(), 0.5, 1e-9);

    // Back to A: the reopen rebuilds, the seek lands the frame, the family replays.
    ASSERT_TRUE(fixture.activateTab(harness, 0));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.nativeA}));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        for (const application::PlaybackCommand& command : harness.submitted) {
            if (std::holds_alternative<application::SeekFrameCommand>(command)) {
                return true;
            }
        }
        return false;
    })) << "the restore must submit the snapshot seek";
    const auto seekCommand =
        std::find_if(harness.submitted.rbegin(),
                     harness.submitted.rend(),
                     [](const application::PlaybackCommand& command) {
                         return std::holds_alternative<application::SeekFrameCommand>(command);
                     });
    ASSERT_NE(seekCommand, harness.submitted.rend());
    harness.snapshot->displayedFrame = domain::FrameId{40};
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(*seekCommand),
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return !harness.videoTasks->tabs()
                    .first()
                    .toMap()
                    .value(QStringLiteral("restoring"))
                    .toBool();
    })) << "the restore must complete";
    harness.settle();

    EXPECT_FALSE(harness.root->property("playing").toBool());
    EXPECT_EQ(harness.root->property("currentFrame").toLongLong(), 40);
    // Mode, wipe, threshold family, gain.
    EXPECT_EQ(harness.preferences.viewModeCode(), static_cast<int>(ComparisonSurface::Difference));
    EXPECT_NEAR(harness.root->property("wipePosition").toDouble(), 0.7, 1e-9);
    EXPECT_TRUE(harness.root->property("differenceThresholdEnabled").toBool());
    EXPECT_EQ(harness.root->property("differenceThresholdCode").toInt(), 42);
    EXPECT_EQ(harness.root->property("differenceThresholdPolicy").toInt(), 2);
    EXPECT_EQ(harness.preferences.differenceGainCode(), 4);
    // Viewport zoom/pan/ROI.
    EXPECT_NEAR(surface->viewCenterX(), 0.4, 1e-6);
    EXPECT_NEAR(surface->viewCenterY(), 0.6, 1e-6);
    EXPECT_NEAR(surface->viewScale(), 2.0, 1e-6);
    EXPECT_TRUE(surface->roiEnabled());
    EXPECT_NEAR(surface->roiLeft(), 0.1, 1e-6);
    EXPECT_NEAR(surface->roiBottom(), 0.4, 1e-6);
    // Range mirrors (shell first, command second).
    EXPECT_EQ(harness.shell->inFrame(), 10);
    EXPECT_EQ(harness.shell->outFrame(), 50);
    EXPECT_TRUE(harness.shell->rangePlaybackActive());
    // A complete restore is reported, not a partial one.
    EXPECT_TRUE(harness.root->property("intentMessage")
                    .toString()
                    .contains(QStringLiteral("已恢复视频标签")))
        << harness.root->property("intentMessage").toString().toStdString();
}

// The recorded comparison pair replays as a pure submission (never the full-group
// fallback), its terminal is awaited, and a verified pair is not reported partial.
TEST(MainQmlContractTests, VideoTabsRestoreSubmitsAndVerifiesTheRecordedPair) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::vector<std::filesystem::path> paths;
    QVariantList urls;
    for (const auto* const name : {"video_pair_a.mp4", "video_pair_b.mp4"}) {
        const QString path = directory.filePath(QString::fromLatin1(name));
        ASSERT_TRUE(writeTestPng(path));
        paths.emplace_back(path.toStdWString());
        urls.push_back(QUrl::fromLocalFile(path));
    }
    const QString singlePath = directory.filePath(QStringLiteral("video_pair_single.mp4"));
    ASSERT_TRUE(writeTestPng(singlePath));

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    // Same determinism pin as the fixture tests, set before the QML loads: the resume
    // machinery must not race the staged restore here either.
    harness.engine.rootContext()->setContextProperty(QStringLiteral("dvsPerformanceAutomation"),
                                                     true);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant reviewed;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "performVideoReview",
                                          Q_RETURN_ARG(QVariant, reviewed),
                                          Q_ARG(QVariant, QVariant::fromValue(urls))));
    ASSERT_TRUE(reviewed.toBool());
    QVariant opened;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openDroppedComparison",
                                          Q_RETURN_ARG(QVariant, opened),
                                          Q_ARG(QVariant, QVariant{0})));
    ASSERT_TRUE(opened.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, paths, 0U));
    ASSERT_EQ(harness.videoTasks->count(), 1);

    harness.snapshot->displayedFrame = domain::FrameId{30};
    harness.controller->refreshProjection();
    harness.settle();
    harness.preferences.setViewModeCode(ComparisonSurface::Difference);

    // Leave the comparison for a single-video task; the pair (edge 0 for two sources)
    // and the difference mode are recorded in the leaving snapshot.
    QVariant single;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "openMediaFilesSelection",
        Q_RETURN_ARG(QVariant, single),
        Q_ARG(QVariant, QVariant::fromValue(QVariantList{QUrl::fromLocalFile(singlePath)}))));
    ASSERT_TRUE(single.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {singlePath.toStdWString()}));
    ASSERT_EQ(harness.videoTasks->count(), 2);
    ASSERT_EQ(harness.videoTasks->activeIndex(), 1);
    harness.submitted.clear();

    const auto pairCommandCount = [&harness] {
        return static_cast<std::size_t>(std::count_if(
            harness.submitted.cbegin(),
            harness.submitted.cend(),
            [](const application::PlaybackCommand& command) {
                return std::holds_alternative<application::SetActiveComparisonPairCommand>(command);
            }));
    };
    // Baseline before any restore command: the preference replays around every publish
    // also submit pair commands, so the count growing only proves new submissions.
    const std::size_t pairCountBaseline = pairCommandCount();

    QVariant activated;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateVideoTab",
                                          Q_RETURN_ARG(QVariant, activated),
                                          Q_ARG(QVariant, QVariant{0})));
    ASSERT_TRUE(activated.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, paths, 0U));

    // Stage 2 submitted the recorded pair after the reopen terminal (the preference
    // replays also submit pair commands around every publish, so the machine's own is
    // simply the last one). Drive a terminal for every pair command: the accept gate
    // ignores the ones it does not own, so this is order-independent.
    ASSERT_TRUE(harness.waitUntil([&pairCommandCount, pairCountBaseline] {
        return pairCommandCount() > pairCountBaseline;
    })) << "the restore must submit the recorded pair";
    EXPECT_GE(pairCommandCount(), 2U) << "the machine's pair plus at least one preference replay";
    for (std::size_t index = 0U; index < harness.submitted.size(); ++index) {
        if (!std::holds_alternative<application::SetActiveComparisonPairCommand>(
                harness.submitted.at(index))) {
            continue;
        }
        harness.terminals.push_back(application::CommandTerminal{
            .context = application::commandContext(harness.submitted.at(index)),
            .outcome = application::CommandOutcome::Succeeded,
        });
    }
    harness.controller->refreshProjection();

    // Then the seek; land it and let the family replay.
    ASSERT_TRUE(harness.waitUntil([&harness] {
        for (const application::PlaybackCommand& command : harness.submitted) {
            if (std::holds_alternative<application::SeekFrameCommand>(command)) {
                return true;
            }
        }
        return false;
    }));
    const auto seekCommand =
        std::find_if(harness.submitted.rbegin(),
                     harness.submitted.rend(),
                     [](const application::PlaybackCommand& command) {
                         return std::holds_alternative<application::SeekFrameCommand>(command);
                     });
    ASSERT_NE(seekCommand, harness.submitted.rend());
    harness.snapshot->displayedFrame = domain::FrameId{30};
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(*seekCommand),
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return !harness.videoTasks->tabs()
                    .first()
                    .toMap()
                    .value(QStringLiteral("restoring"))
                    .toBool();
    }));
    harness.settle();

    EXPECT_EQ(harness.videoTasks->activeIndex(), 0);
    EXPECT_EQ(harness.root->property("currentFrame").toLongLong(), 30);
    EXPECT_EQ(harness.preferences.viewModeCode(), static_cast<int>(ComparisonSurface::Difference));
    EXPECT_FALSE(
        harness.root->property("intentMessage").toString().contains(QStringLiteral("部分恢复")))
        << "a verified pair restore is complete, not partial";
}

// R1, command-identity path: terminals and command-finished deliveries that do not name
// the restore's own command ids must not complete, advance or corrupt the restore.
TEST(MainQmlContractTests, VideoTabsRestoreIgnoresTerminalsForOtherCommands) {
    VideoTabsRestoreFixture fixture;
    ASSERT_TRUE(fixture.prepare());

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    VideoTabsRestoreFixture::pinDeterministicPlayback(harness);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    ASSERT_TRUE(fixture.openVideo(harness, fixture.urlA));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.nativeA}));
    ASSERT_TRUE(fixture.openVideo(harness, fixture.urlB));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.nativeB}));
    ASSERT_EQ(harness.videoTasks->count(), 2);

    ASSERT_TRUE(fixture.activateTab(harness, 0));
    EXPECT_TRUE(
        harness.videoTasks->tabs().first().toMap().value(QStringLiteral("restoring")).toBool());
    const std::size_t reopenIndex = harness.submitted.size() - 1U;
    const application::CommandContext reopenContext =
        application::commandContext(harness.submitted.at(reopenIndex));
    const qulonglong staleCommandId = reopenContext.commandId.value() + 1U;

    // A late terminal for another command id, plus a direct mismatched delivery into the
    // machine's own accept entry - both must be dropped without side effects.
    harness.terminals.push_back(application::CommandTerminal{
        .context =
            application::CommandContext{
                .sessionId = reopenContext.sessionId,
                .sessionEpoch = reopenContext.sessionEpoch,
                .commandId = domain::CommandId{staleCommandId},
            },
        .outcome = application::CommandOutcome::Succeeded,
    });
    QVariant ignored;
    ASSERT_TRUE(
        QMetaObject::invokeMethod(harness.root.get(),
                                  "acceptVideoTaskSwitchCommand",
                                  Q_RETURN_ARG(QVariant, ignored),
                                  Q_ARG(QVariant, QVariant::fromValue(staleCommandId)),
                                  Q_ARG(QVariant, QVariant::fromValue(reopenContext.sessionEpoch)),
                                  Q_ARG(QVariant, QVariant{0})));
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(
        harness.videoTasks->tabs().first().toMap().value(QStringLiteral("restoring")).toBool())
        << "a terminal for another command must not complete the restore";

    // The real reopen terminal still drives the restore home. Task A was recorded at
    // frame 0 (never moved), so the machine lands without a seek - this test proves the
    // command gate, not the position restore the skeleton tests already pin.
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.nativeA}));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return !harness.videoTasks->tabs()
                    .first()
                    .toMap()
                    .value(QStringLiteral("restoring"))
                    .toBool();
    })) << "the correct terminal must complete the restore";
    harness.settle();
    EXPECT_EQ(harness.videoTasks->activeIndex(), 0);
    EXPECT_FALSE(harness.root->property("playing").toBool());
    EXPECT_FALSE(
        harness.root->property("intentMessage").toString().contains(QStringLiteral("部分恢复")));
}

// R1, URL-identity path: when the rebuilt session turns out to show different sources
// than the task being restored, the restore cancels instead of replaying onto them.
TEST(MainQmlContractTests, VideoTabsRestoreCancelsWhenTheSessionShowsOtherUrls) {
    VideoTabsRestoreFixture fixture;
    ASSERT_TRUE(fixture.prepare());
    const QString otherPath = fixture.directory.filePath(QStringLiteral("video_rs_other.mp4"));
    ASSERT_TRUE(writeTestPng(otherPath));

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    VideoTabsRestoreFixture::pinDeterministicPlayback(harness);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    ASSERT_TRUE(fixture.openVideo(harness, fixture.urlA));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.nativeA}));
    harness.snapshot->displayedFrame = domain::FrameId{40};
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(fixture.openVideo(harness, fixture.urlB));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.nativeB}));

    ASSERT_TRUE(fixture.activateTab(harness, 0));
    // The terminal succeeds, but the session the backend built shows a DIFFERENT file
    // than the task's recorded group: the URL gate must refuse to replay onto it.
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {otherPath.toStdWString()}));
    EXPECT_FALSE(
        harness.videoTasks->tabs().first().toMap().value(QStringLiteral("restoring")).toBool())
        << "the mismatch cancels the restore immediately";
    EXPECT_EQ(harness.root->property("intentMessage").toString(),
              QStringLiteral("恢复已取消：打开的素材与标签不一致"));
    // Nothing replayed: the seek for the recorded frame was never submitted.
    EXPECT_FALSE(std::any_of(harness.submitted.cbegin(),
                             harness.submitted.cend(),
                             [](const application::PlaybackCommand& command) {
                                 return std::holds_alternative<application::SeekFrameCommand>(
                                     command);
                             }))
        << "no observation state may be replayed onto a foreign session";
}

namespace {

// Sidebar-routing fixture (design §5 rows 5-8): a loaded folder with three files plus
// the task host and the automation pin.
struct VideoSidebarFixture {
    QTemporaryDir directory;
    QString pathA;
    QString pathB;
    QString pathC;
    QUrl urlA;
    QUrl urlB;
    QUrl urlC;
    std::vector<std::filesystem::path> allPaths() const {
        return {pathA.toStdWString(), pathB.toStdWString(), pathC.toStdWString()};
    }
    // The comparison task's exact group (A+B) - session facts must match the record.
    std::vector<std::filesystem::path> comparisonPaths() const {
        return {pathA.toStdWString(), pathB.toStdWString()};
    }

    [[nodiscard]] bool prepare() {
        pathA = directory.filePath(QStringLiteral("sb_a.mp4"));
        pathB = directory.filePath(QStringLiteral("sb_b.mp4"));
        pathC = directory.filePath(QStringLiteral("sb_c.mp4"));
        for (const QString& name : {pathA, pathB, pathC}) {
            if (!writeTestPng(name)) {
                return false;
            }
        }
        urlA = QUrl::fromLocalFile(pathA);
        urlB = QUrl::fromLocalFile(pathB);
        urlC = QUrl::fromLocalFile(pathC);
        return true;
    }

    [[nodiscard]] bool
    invokeRoot(WorkspaceHarness& harness, const QString& method, const QUrl& argument) {
        QVariant returned;
        return QMetaObject::invokeMethod(harness.root.get(),
                                         method.toUtf8().constData(),
                                         Q_RETURN_ARG(QVariant, returned),
                                         Q_ARG(QVariant, QVariant::fromValue(argument))) &&
               returned.toBool();
    }

    [[nodiscard]] int playCommandCount(const WorkspaceHarness& harness) const {
        return static_cast<int>(
            std::count_if(harness.submitted.cbegin(),
                          harness.submitted.cend(),
                          [](const application::PlaybackCommand& command) {
                              return std::holds_alternative<application::PlayCommand>(command);
                          }));
    }
};

} // namespace

// C5 + C8: with a single-video task active, sidebar clicks and folder stepping switch
// the disc IN PLACE - same tab, record group replaced, state reset, and the folder
// model's autoplay chain still runs (design §5 rows 5/8, §4.7).
TEST(MainQmlContractTests, VideoTabsSidebarSwitchesTheSingleVideoTabInPlace) {
    VideoSidebarFixture fixture;
    ASSERT_TRUE(fixture.prepare());

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    harness.withVideoFolder = true;
    VideoTabsRestoreFixture::pinDeterministicPlayback(harness);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    ASSERT_TRUE(harness.videoFolder.loadFolder(QUrl::fromLocalFile(fixture.directory.path())));
    ASSERT_TRUE(harness.waitUntil([&harness] { return !harness.videoFolder.scanning(); }));
    harness.settle();

    QVariant opened;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "openMediaFilesSelection",
        Q_RETURN_ARG(QVariant, opened),
        Q_ARG(QVariant, QVariant::fromValue(QVariantList{fixture.urlA}))));
    ASSERT_TRUE(opened.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.pathA.toStdWString()}));
    ASSERT_EQ(harness.videoTasks->count(), 1);
    harness.videoTasks->updateTaskState(0, QVariantMap{{QStringLiteral("frame"), 77}});

    // Sidebar click on B: in-place switch.
    ASSERT_TRUE(fixture.invokeRoot(harness, "openSidebarVideo", fixture.urlB));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.pathB.toStdWString()}));
    ASSERT_EQ(harness.videoTasks->count(), 1) << "the disc switch must not add a tab";
    QVariantMap switched = harness.videoTasks->tabs().first().toMap();
    EXPECT_EQ(switched.value(QStringLiteral("urls")).toStringList(),
              QStringList{fixture.urlB.toString()});
    EXPECT_EQ(switched.value(QStringLiteral("title")).toString(), QStringLiteral("sb_b.mp4"));
    EXPECT_FALSE(switched.value(QStringLiteral("comparison")).toBool());
    EXPECT_TRUE(harness.videoTasks->taskState(0).isEmpty())
        << "switched material has no positions to restore";
    EXPECT_GE(fixture.playCommandCount(harness), 1) << "the folder autoplay chain still runs";
    {
        // The fake backend never delivers the autoplay Play terminal, and the controller
        // keeps its single foreground slot occupied - free it so the next open is not
        // queued behind a play that already happened.
        const auto playCommand =
            std::find_if(harness.submitted.rbegin(),
                         harness.submitted.rend(),
                         [](const application::PlaybackCommand& command) {
                             return std::holds_alternative<application::PlayCommand>(command);
                         });
        ASSERT_NE(playCommand, harness.submitted.rend());
        harness.terminals.push_back(application::CommandTerminal{
            .context = application::commandContext(*playCommand),
            .outcome = application::CommandOutcome::Succeeded,
        });
        harness.controller->refreshProjection();
        harness.settle();
    }

    // C8: 上一项/下一项 goes through the same in-place route (B -> C via stepping).
    const int playsBeforeStep = fixture.playCommandCount(harness);
    QVariant stepped;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "stepFolderVideo",
                                          Q_RETURN_ARG(QVariant, stepped),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(stepped.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.pathC.toStdWString()}));
    ASSERT_EQ(harness.videoTasks->count(), 1);
    switched = harness.videoTasks->tabs().first().toMap();
    EXPECT_EQ(switched.value(QStringLiteral("urls")).toStringList(),
              QStringList{fixture.urlC.toString()});
    EXPECT_GT(fixture.playCommandCount(harness), playsBeforeStep)
        << "stepping keeps the browser autoplay";
}

// C6: with a comparison task active, a sidebar single-video open starts a NEW task tab
// and the comparison record stays alive behind it (design §5 row 6).
TEST(MainQmlContractTests, VideoTabsSidebarSingleVideoWhileComparisonActiveOpensANewTab) {
    VideoSidebarFixture fixture;
    ASSERT_TRUE(fixture.prepare());

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    harness.withVideoFolder = true;
    VideoTabsRestoreFixture::pinDeterministicPlayback(harness);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant reviewed;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "performVideoReview",
        Q_RETURN_ARG(QVariant, reviewed),
        Q_ARG(QVariant, QVariant::fromValue(QVariantList{fixture.urlA, fixture.urlB}))));
    ASSERT_TRUE(reviewed.toBool());
    QVariant accepted;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openDroppedComparison",
                                          Q_RETURN_ARG(QVariant, accepted),
                                          Q_ARG(QVariant, QVariant{0})));
    ASSERT_TRUE(accepted.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, fixture.comparisonPaths(), 0U));
    ASSERT_EQ(harness.videoTasks->count(), 1);
    // The comparison dialog was bypassed by driving openDroppedComparison directly; close
    // the still-open popup so the sidebar action state sees no modal.
    if (auto* const dropDialog =
            harness.root->findChild<QObject*>(QStringLiteral("dropReviewDialog"))) {
        QMetaObject::invokeMethod(dropDialog, "close");
        harness.settle();
    }

    ASSERT_TRUE(fixture.invokeRoot(harness, "openSidebarVideo", fixture.urlC));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.pathC.toStdWString()}));
    ASSERT_EQ(harness.videoTasks->count(), 2) << "a single video beside a comparison is a new task";
    ASSERT_EQ(harness.videoTasks->activeIndex(), 1);
    const QVariantMap comparison = harness.videoTasks->tabs().first().toMap();
    EXPECT_TRUE(comparison.value(QStringLiteral("comparison")).toBool());
    EXPECT_EQ(comparison.value(QStringLiteral("sourceCount")).toInt(), 2)
        << "the original comparison task stays alive behind the new tab";
    const QVariantMap single = harness.videoTasks->tabs().at(1).toMap();
    EXPECT_FALSE(single.value(QStringLiteral("comparison")).toBool());
    EXPECT_EQ(single.value(QStringLiteral("urls")).toStringList(),
              QStringList{fixture.urlC.toString()});
    EXPECT_GE(fixture.playCommandCount(harness), 1);
}

// C7: the context menu's 「打开为新单视频任务」 forces a new task even when the in-place
// disc-switch judgement would apply (design §5 row 7).
TEST(MainQmlContractTests, VideoTabsSidebarContextMenuForcesANewTask) {
    VideoSidebarFixture fixture;
    ASSERT_TRUE(fixture.prepare());

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    harness.withVideoFolder = true;
    VideoTabsRestoreFixture::pinDeterministicPlayback(harness);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant opened;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "openMediaFilesSelection",
        Q_RETURN_ARG(QVariant, opened),
        Q_ARG(QVariant, QVariant::fromValue(QVariantList{fixture.urlA}))));
    ASSERT_TRUE(opened.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.pathA.toStdWString()}));
    ASSERT_EQ(harness.videoTasks->count(), 1);

    ASSERT_TRUE(fixture.invokeRoot(harness, "openSidebarVideoInNewTab", fixture.urlB));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.pathB.toStdWString()}));
    ASSERT_EQ(harness.videoTasks->count(), 2)
        << "the explicit new-task entry must not switch in place";
    ASSERT_EQ(harness.videoTasks->activeIndex(), 1);
    EXPECT_EQ(
        harness.videoTasks->tabs().first().toMap().value(QStringLiteral("urls")).toStringList(),
        QStringList{fixture.urlA.toString()});
    EXPECT_EQ(harness.videoTasks->tabs().at(1).toMap().value(QStringLiteral("urls")).toStringList(),
              QStringList{fixture.urlB.toString()});
}

// §6/§11-f: removing one source evolves the ACTIVE record in place (2 -> 1 on the same
// tab) and keeps the recorded state snapshot; the title and badge follow the new shape.
TEST(MainQmlContractTests, VideoTabsRemovingOneSourceEvolvesTheActiveRecord) {
    VideoSidebarFixture fixture;
    ASSERT_TRUE(fixture.prepare());

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    harness.withVideoFolder = true;
    VideoTabsRestoreFixture::pinDeterministicPlayback(harness);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant reviewed;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "performVideoReview",
        Q_RETURN_ARG(QVariant, reviewed),
        Q_ARG(QVariant, QVariant::fromValue(QVariantList{fixture.urlA, fixture.urlB}))));
    ASSERT_TRUE(reviewed.toBool());
    QVariant accepted;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openDroppedComparison",
                                          Q_RETURN_ARG(QVariant, accepted),
                                          Q_ARG(QVariant, QVariant{0})));
    ASSERT_TRUE(accepted.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, fixture.comparisonPaths(), 0U));
    ASSERT_EQ(harness.videoTasks->count(), 1);
    harness.videoTasks->updateTaskState(0, QVariantMap{{QStringLiteral("frame"), 55}});
    EXPECT_TRUE(
        harness.videoTasks->tabs().first().toMap().value(QStringLiteral("comparison")).toBool());

    // Remove source B through the shell's identity API - the same chain the source chip
    // context menu uses - and drive the removal terminal to a single-source session.
    QVariant removed;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "removeSelectedSource",
        Q_RETURN_ARG(QVariant, removed),
        Q_ARG(QVariant, QVariant::fromValue(harness.shell->activeSourceIdentities().at(1)))));
    ASSERT_TRUE(removed.toBool());
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.pathA.toStdWString()}));
    harness.settle();

    ASSERT_EQ(harness.videoTasks->count(), 1) << "the removal evolves the tab, never splits it";
    const QVariantMap evolved = harness.videoTasks->tabs().first().toMap();
    EXPECT_FALSE(evolved.value(QStringLiteral("comparison")).toBool());
    EXPECT_EQ(evolved.value(QStringLiteral("sourceCount")).toInt(), 1);
    EXPECT_EQ(evolved.value(QStringLiteral("urls")).toStringList(),
              QStringList{fixture.urlA.toString()});
    EXPECT_EQ(evolved.value(QStringLiteral("title")).toString(), QStringLiteral("sb_a.mp4"));
    EXPECT_EQ(harness.videoTasks->taskState(0).value(QStringLiteral("frame")).toInt(), 55)
        << "a group evolution keeps the recorded observation state (decision f)";
}

// Slice-4 issue-restore adoption: the sync adopts the matching record in place (never a
// new tab) or rewrites the active record when no record matches the session.
TEST(MainQmlContractTests, VideoTabsIssueRestoreSyncAdoptsOrRewritesTheActiveRecord) {
    VideoSidebarFixture fixture;
    ASSERT_TRUE(fixture.prepare());

    WorkspaceHarness harness;
    harness.withVideoTasks = true;
    VideoTabsRestoreFixture::pinDeterministicPlayback(harness);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    for (const QUrl* const url : {&fixture.urlA, &fixture.urlB}) {
        QVariant opened;
        ASSERT_TRUE(
            QMetaObject::invokeMethod(harness.root.get(),
                                      "openMediaFilesSelection",
                                      Q_RETURN_ARG(QVariant, opened),
                                      Q_ARG(QVariant, QVariant::fromValue(QVariantList{*url}))));
        ASSERT_TRUE(opened.toBool());
        ASSERT_TRUE(succeedPendingVideoOpen(
            harness, {QFileInfo{url->toLocalFile()}.filePath().toStdWString()}));
    }
    ASSERT_EQ(harness.videoTasks->count(), 2);
    ASSERT_EQ(harness.videoTasks->activeIndex(), 1);

    // A restore that ends on task A's material adopts tab A: activated in place, no
    // third tab, facts refreshed.
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {fixture.pathA.toStdWString()}));
    QVariant synced;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "syncActiveVideoTaskWithSession", Q_RETURN_ARG(QVariant, synced)));
    ASSERT_TRUE(synced.toBool());
    EXPECT_EQ(harness.videoTasks->count(), 2) << "adoption never creates a tab";
    EXPECT_EQ(harness.videoTasks->activeIndex(), 0) << "the matching record is adopted";
    EXPECT_EQ(harness.videoTasks->tabs().first().toMap().value(QStringLiteral("active")).toBool(),
              true);

    // A restore whose material matches no record rewrites the ACTIVE record's group.
    const QString foreign = fixture.directory.filePath(QStringLiteral("sb_foreign.mp4"));
    ASSERT_TRUE(writeTestPng(foreign));
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {foreign.toStdWString()}));
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "syncActiveVideoTaskWithSession", Q_RETURN_ARG(QVariant, synced)));
    ASSERT_TRUE(synced.toBool());
    EXPECT_EQ(harness.videoTasks->count(), 2);
    EXPECT_EQ(harness.videoTasks->activeIndex(), 0);
    EXPECT_EQ(
        harness.videoTasks->tabs().first().toMap().value(QStringLiteral("urls")).toStringList(),
        QStringList{QUrl::fromLocalFile(foreign).toString()});
}

} // namespace dvs::ui
