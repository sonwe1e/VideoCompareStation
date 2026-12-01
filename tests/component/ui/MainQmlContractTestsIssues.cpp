#include "MainQmlContractHarness.h"

namespace dvs::ui {

// M freezes the observation at the keypress: the record exists before the dialog is touched,
// so playback advancing while the note is typed cannot shift what was recorded. Enter attaches
// the typed note to that frozen record; Escape attaches an empty one - the note is optional,
// never a gate.
// FLOW1 end-to-end through the real main window: capture a non-default observation (mode,
// zoom/pan, channel view, background, diff gain, alpha filter, resampling), change all of it,
// then restore the record and prove the staged machine reopened the same files and replayed the
// recorded state. This is the main-window wiring test, not just a controller payload test.
TEST(MainQmlContractTests, ImageIssueRestoreReplaysTheRecordedObservation) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("issue-left.png"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("issue-right.png"));
    ASSERT_TRUE(writeTestPng(pathA));
    ASSERT_TRUE(writeTestPng(pathB));

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant activated;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateWorkspace",
                                          Q_RETURN_ARG(QVariant, activated),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(activated.toBool());
    harness.settle();

    auto* const imageWorkspace = qvariant_cast<QObject*>(harness.root->property("imageWorkspace"));
    ASSERT_NE(imageWorkspace, nullptr);
    // The reopened files decode to 1×1; keep the injected pair the same size so the retained
    // difference mode is not rejected by the geometry guard during the restore.
    QImage left(1, 1, QImage::Format_ARGB32);
    left.fill(QColor(10, 20, 30));
    QImage right(1, 1, QImage::Format_ARGB32);
    right.fill(QColor(40, 50, 60));
    ASSERT_TRUE(harness.imageReview.openPairImages(
        std::move(left), pathA, std::move(right), pathB, /*pairId=*/6));
    harness.imageReview.setCompareMode(ImageReviewController::SignedDifference);
    harness.imageReview.restoreObservationPosition(2.5, 0.2, 0.8);
    harness.imageReview.setViewMode(ImageReviewController::RgbOpaqueView);
    harness.imageReview.setDiffGain(11);
    harness.imageReview.setAlphaFilterEnabled(true);
    harness.imageReview.setAlphaThreshold(222);
    harness.imageReview.setResampleAllowed(true);
    imageWorkspace->setProperty("backgroundMode", 3);
    harness.settle();

    QVariant captured;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "captureIssueLog", Q_RETURN_ARG(QVariant, captured)));
    ASSERT_TRUE(captured.toBool());
    harness.settle();
    ASSERT_EQ(harness.issueLog.count(), 1);
    auto* const noteDialog = harness.root->findChild<QObject*>(QStringLiteral("issueNoteDialog"));
    ASSERT_NE(noteDialog, nullptr);
    if (noteDialog->property("visible").toBool()) {
        auto* const noteField = noteDialog->findChild<QObject*>(QStringLiteral("issueNoteField"));
        ASSERT_NE(noteField, nullptr);
        sendKeyToFocus(noteField, QEvent::KeyPress, Qt::Key_Escape);
        sendKeyToFocus(noteField, QEvent::KeyRelease, Qt::Key_Escape);
        harness.settle();
    }

    // Move every recorded setting away from what was captured.
    harness.imageReview.setCompareMode(ImageReviewController::SideBySide);
    harness.imageReview.restoreObservationPosition(1.0, 0.5, 0.5);
    harness.imageReview.setViewMode(ImageReviewController::RgbaView);
    harness.imageReview.setDiffGain(4);
    harness.imageReview.setAlphaFilterEnabled(false);
    harness.imageReview.setAlphaThreshold(0);
    harness.imageReview.setResampleAllowed(false);
    imageWorkspace->setProperty("backgroundMode", 1);
    harness.settle();

    const QVariantMap payload = harness.issueLog.restoreIssue(0);
    ASSERT_EQ(payload.value(QStringLiteral("decision")).toString(), QStringLiteral("ready"))
        << payload.value(QStringLiteral("message")).toString().toStdString();
    const bool restored = harness.waitUntil([&harness, imageWorkspace] {
        return harness.imageReview.hasPair() &&
               harness.imageReview.compareMode() == ImageReviewController::SignedDifference &&
               harness.imageReview.viewMode() == ImageReviewController::RgbOpaqueView &&
               harness.imageReview.diffGain() == 11 && harness.imageReview.alphaFilterEnabled() &&
               harness.imageReview.alphaThreshold() == 222 &&
               harness.imageReview.resampleAllowed() &&
               imageWorkspace->property("backgroundMode").toInt() == 3;
    });
    ASSERT_TRUE(restored) << harness.imageReview.errorText().toStdString()
                          << " primary=" << harness.imageReview.primaryPath().toStdString()
                          << " secondary=" << harness.imageReview.secondaryPath().toStdString();
    const auto samePath = [](const QString& left, const QString& right) {
        return QDir::cleanPath(left).compare(QDir::cleanPath(right), Qt::CaseInsensitive) == 0;
    };
    EXPECT_TRUE(samePath(harness.imageReview.primaryPath(), pathA));
    EXPECT_TRUE(samePath(harness.imageReview.secondaryPath(), pathB));
    EXPECT_DOUBLE_EQ(harness.imageReview.zoom(), 2.5);
    EXPECT_DOUBLE_EQ(harness.imageReview.panX(), 0.2);
    EXPECT_DOUBLE_EQ(harness.imageReview.panY(), 0.8);
    harness.window->close();
}

// FLOW1 folder-row restore: the record was captured on a non-first row. Restore must reopen the
// folder session, return to that row (not row 0), and replay the observation only after that
// pair commits.
TEST(MainQmlContractTests, ImageFolderIssueRestoreReturnsToTheRecordedRow) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString leftDir = QDir(temporaryDirectory.path()).filePath(QStringLiteral("row_left"));
    const QString rightDir = QDir(temporaryDirectory.path()).filePath(QStringLiteral("row_right"));
    ASSERT_TRUE(QDir{}.mkpath(leftDir));
    ASSERT_TRUE(QDir{}.mkpath(rightDir));
    for (const QString& folder : {leftDir, rightDir}) {
        for (const char* name : {"frame001.png", "frame002.png"}) {
            ASSERT_TRUE(writeTestPng(QDir(folder).filePath(QString::fromLatin1(name))));
        }
    }

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant activated;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateWorkspace",
                                          Q_RETURN_ARG(QVariant, activated),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(activated.toBool());
    harness.root->setProperty("imageFolderLeftUrl", QUrl::fromLocalFile(leftDir));
    harness.root->setProperty("imageFolderRightUrl", QUrl::fromLocalFile(rightDir));
    QVariant loaded;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "loadFolderComparison", Q_RETURN_ARG(QVariant, loaded)));
    ASSERT_TRUE(loaded.toBool());
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.folderPairs.currentPair() == 0 && harness.imageReview.hasPair();
    }));

    // Move to the second row, which is the observation the record will capture.
    ASSERT_TRUE(harness.folderPairs.openPairAt(1));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.folderPairs.currentPair() == 1 && harness.imageReview.hasPair() &&
               harness.imageReview.secondaryPath().endsWith(QStringLiteral("frame002.png"));
    }));
    harness.imageReview.setCompareMode(ImageReviewController::Highlight);
    harness.imageReview.restoreObservationPosition(3.0, 0.3, 0.7);
    harness.imageReview.setViewMode(ImageReviewController::AlphaGrayView);
    harness.imageReview.setDiffGain(7);
    harness.settle();

    QVariant captured;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "captureIssueLog", Q_RETURN_ARG(QVariant, captured)));
    ASSERT_TRUE(captured.toBool());
    harness.settle();
    ASSERT_EQ(harness.issueLog.count(), 1);
    auto* const noteDialog = harness.root->findChild<QObject*>(QStringLiteral("issueNoteDialog"));
    ASSERT_NE(noteDialog, nullptr);
    if (noteDialog->property("visible").toBool()) {
        auto* const noteField = noteDialog->findChild<QObject*>(QStringLiteral("issueNoteField"));
        ASSERT_NE(noteField, nullptr);
        sendKeyToFocus(noteField, QEvent::KeyPress, Qt::Key_Escape);
        sendKeyToFocus(noteField, QEvent::KeyRelease, Qt::Key_Escape);
        harness.settle();
    }

    // Go back to row 0 and reset the view; restore must return to row 1 and replay the mode.
    ASSERT_TRUE(harness.folderPairs.openPairAt(0));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.folderPairs.currentPair() == 0 && harness.imageReview.hasPair() &&
               harness.imageReview.secondaryPath().endsWith(QStringLiteral("frame001.png"));
    }));
    harness.imageReview.setCompareMode(ImageReviewController::SideBySide);
    harness.imageReview.restoreObservationPosition(1.0, 0.5, 0.5);
    harness.imageReview.setViewMode(ImageReviewController::RgbaView);
    harness.imageReview.setDiffGain(4);
    harness.settle();

    const QVariantMap payload = harness.issueLog.restoreIssue(0);
    ASSERT_EQ(payload.value(QStringLiteral("decision")).toString(), QStringLiteral("ready"));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.folderPairs.currentPair() == 1 && harness.imageReview.hasPair() &&
               harness.imageReview.compareMode() == ImageReviewController::Highlight &&
               harness.imageReview.viewMode() == ImageReviewController::AlphaGrayView &&
               harness.imageReview.diffGain() == 7 &&
               qFuzzyCompare(harness.imageReview.zoom(), 3.0);
    })) << "row="
        << harness.folderPairs.currentPair()
        << " primary=" << harness.imageReview.primaryPath().toStdString();
    EXPECT_TRUE(harness.imageReview.secondaryPath().endsWith(QStringLiteral("frame002.png")));
    EXPECT_DOUBLE_EQ(harness.imageReview.panX(), 0.3);
    EXPECT_DOUBLE_EQ(harness.imageReview.panY(), 0.7);
    harness.window->close();
}

// The recorded row index is a hint, not an identity: a file added earlier in the folder shifts
// every row, and restoring must still reach the recorded pair instead of abandoning (or, worse,
// replaying the observation on a different pair).
TEST(MainQmlContractTests, ImageFolderIssueRestoreFindsThePairWhenRowsShift) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString leftDir = QDir(temporaryDirectory.path()).filePath(QStringLiteral("shift_left"));
    const QString rightDir =
        QDir(temporaryDirectory.path()).filePath(QStringLiteral("shift_right"));
    ASSERT_TRUE(QDir{}.mkpath(leftDir));
    ASSERT_TRUE(QDir{}.mkpath(rightDir));
    for (const QString& folder : {leftDir, rightDir}) {
        for (const char* name : {"frame_2.png", "frame_10.png"}) {
            ASSERT_TRUE(writeTestPng(QDir(folder).filePath(QString::fromLatin1(name))));
        }
    }

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QVariant activated;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "activateWorkspace",
                                          Q_RETURN_ARG(QVariant, activated),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(activated.toBool());
    harness.root->setProperty("imageFolderLeftUrl", QUrl::fromLocalFile(leftDir));
    harness.root->setProperty("imageFolderRightUrl", QUrl::fromLocalFile(rightDir));
    QVariant loaded;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "loadFolderComparison", Q_RETURN_ARG(QVariant, loaded)));
    ASSERT_TRUE(loaded.toBool());
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.folderPairs.currentPair() == 0 && harness.imageReview.hasPair();
    }));

    // Record the second row: frame_10 follows frame_2 in natural order.
    ASSERT_TRUE(harness.folderPairs.openPairAt(1));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.folderPairs.currentPair() == 1 && harness.imageReview.hasPair() &&
               harness.imageReview.secondaryPath().endsWith(QStringLiteral("frame_10.png"));
    }));

    QVariant captured;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "captureIssueLog", Q_RETURN_ARG(QVariant, captured)));
    ASSERT_TRUE(captured.toBool());
    harness.settle();
    ASSERT_EQ(harness.issueLog.count(), 1);
    auto* const noteDialog = harness.root->findChild<QObject*>(QStringLiteral("issueNoteDialog"));
    ASSERT_NE(noteDialog, nullptr);
    if (noteDialog->property("visible").toBool()) {
        auto* const noteField = noteDialog->findChild<QObject*>(QStringLiteral("issueNoteField"));
        ASSERT_NE(noteField, nullptr);
        sendKeyToFocus(noteField, QEvent::KeyPress, Qt::Key_Escape);
        sendKeyToFocus(noteField, QEvent::KeyRelease, Qt::Key_Escape);
        harness.settle();
    }

    // A file that sorts before the recorded pair shifts every row after it: the recorded index 1
    // now points at frame_2, not frame_10.
    for (const QString& folder : {leftDir, rightDir}) {
        ASSERT_TRUE(writeTestPng(QDir(folder).filePath(QStringLiteral("frame_1.png"))));
    }
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "loadFolderComparison", Q_RETURN_ARG(QVariant, loaded)));
    ASSERT_TRUE(loaded.toBool());
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.folderPairs.pairCount() == 3 && harness.folderPairs.currentPair() == 0 &&
               harness.imageReview.hasPair() &&
               harness.imageReview.secondaryPath().endsWith(QStringLiteral("frame_1.png"));
    })) << "rows="
        << harness.folderPairs.pairCount() << " current=" << harness.folderPairs.currentPair();

    const QVariantMap payload = harness.issueLog.restoreIssue(0);
    ASSERT_EQ(payload.value(QStringLiteral("decision")).toString(), QStringLiteral("ready"))
        << payload.value(QStringLiteral("message")).toString().toStdString();
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageReview.hasPair() &&
               harness.imageReview.secondaryPath().endsWith(QStringLiteral("frame_10.png"));
    })) << "row="
        << harness.folderPairs.currentPair()
        << " secondary=" << harness.imageReview.secondaryPath().toStdString();
    EXPECT_EQ(harness.folderPairs.currentPair(), 2);
    harness.window->close();
}

// FLOW2: the shared comparison capture is the display result, and its annotation contract says
// so on every image. A receiver must not read the PNG as source code values or as a
// colour-managed export.
TEST(MainQmlContractTests, ComparisonCaptionStatesTheDisplayResultContract) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    QVariant captionValue;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "comparisonCaptionLines", Q_RETURN_ARG(QVariant, captionValue)));
    const QVariantList lines = captionValue.toList();
    bool displayContract = false;
    bool appStamp = false;
    for (const QVariant& line : lines) {
        const QString text = line.toString();
        if (text.contains(QStringLiteral("显示结果")) &&
            text.contains(QStringLiteral("未色彩管理"))) {
            displayContract = true;
        }
        if (text.startsWith(QStringLiteral("CompareStation"))) {
            appStamp = true;
        }
    }
    EXPECT_TRUE(displayContract);
    EXPECT_TRUE(appStamp);
    harness.window->close();
}

TEST(MainQmlContractTests, MarkKeyCapturesIssueThroughNoteDialog) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString sourcePath = temporaryDirectory.filePath(QStringLiteral("issue-mark.mp4"));
    QFile source{sourcePath};
    ASSERT_TRUE(source.open(QIODevice::WriteOnly));
    ASSERT_EQ(source.write("mark-source", 11), 11);
    source.close();

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{sourcePath.toStdWString()}},
                                         rate.value(),
                                         12,
                                         400'000));
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    // The projection refresh pulls sourceUrls out of the validated comparison.
    harness.controller->refreshProjection();
    harness.settle();

    auto* const noteDialog = harness.root->findChild<QObject*>(QStringLiteral("issueNoteDialog"));
    ASSERT_NE(noteDialog, nullptr);
    EXPECT_FALSE(noteDialog->property("visible").toBool());
    EXPECT_EQ(harness.issueLog.count(), 0);

    // The panel/menu entry point captures immediately and opens the dialog for the note: the
    // record already exists (frozen) while the dialog is up.
    QVariant opened;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "captureIssueLog", Q_RETURN_ARG(QVariant, opened)));
    EXPECT_TRUE(opened.toBool());
    harness.settle();
    EXPECT_TRUE(noteDialog->property("visible").toBool());
    ASSERT_EQ(harness.issueLog.count(), 1);
    EXPECT_TRUE(harness.issueLog.issueAt(0).value(QStringLiteral("note")).toString().isEmpty());

    auto* const noteField = noteDialog->findChild<QObject*>(QStringLiteral("issueNoteField"));
    ASSERT_NE(noteField, nullptr);
    noteField->setProperty("text", QStringLiteral("块状伪影"));
    ASSERT_TRUE(QMetaObject::invokeMethod(noteDialog, "save"));
    harness.settle();
    EXPECT_FALSE(noteDialog->property("visible").toBool());
    ASSERT_EQ(harness.issueLog.count(), 1);
    const QVariantMap recorded = harness.issueLog.issueAt(0);
    EXPECT_EQ(recorded.value(QStringLiteral("note")).toString(), QStringLiteral("块状伪影"));
    EXPECT_TRUE(harness.root->property("issueLogPanelVisible").toBool());

    // Escape attaches an empty note rather than cancelling the frozen capture. Send a real
    // key event so the field's Keys.onEscapePressed handler is the code under test.
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "captureIssueLog"));
    harness.settle();
    EXPECT_TRUE(noteDialog->property("visible").toBool());
    // The second record is frozen the moment M runs again, before Escape is even sent.
    ASSERT_EQ(harness.issueLog.count(), 2);
    sendKeyToFocus(noteField, QEvent::KeyPress, Qt::Key_Escape);
    sendKeyToFocus(noteField, QEvent::KeyRelease, Qt::Key_Escape);
    harness.settle();
    EXPECT_FALSE(noteDialog->property("visible").toBool());
    ASSERT_EQ(harness.issueLog.count(), 2);
    const QVariantMap emptyNote = harness.issueLog.issueAt(1);
    EXPECT_TRUE(emptyNote.value(QStringLiteral("note")).toString().isEmpty());
    harness.window->close();
}

// The video issue restore is staged and identity-correct: openSources() receives the recorded
// reference (GT) slot - not the timeline's canonical source - and a same-session restore
// replays mode and viewport only through the staged machine, with a session whose sources no
// longer match cancelling instead of touching the viewport.
TEST(MainQmlContractTests, IssueRestoreUsesReferenceIdentityAndStagesViewport) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("restore-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("restore-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("restore-source", 15), 0);
    }

    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    const int initialMode = harness.preferences.viewModeCode();
    ASSERT_NE(initialMode, ComparisonSurface::Difference);

    QVariantMap payload{
        {QStringLiteral("decision"), QStringLiteral("ready")},
        {QStringLiteral("kind"), QStringLiteral("video")},
        {QStringLiteral("urls"),
         QVariantList{QUrl::fromLocalFile(pathA), QUrl::fromLocalFile(pathB)}},
        {QStringLiteral("referenceSourceIndex"), 1},
        {QStringLiteral("canonicalSourceIndex"), 0},
        {QStringLiteral("viewMode"), ComparisonSurface::Difference},
        {QStringLiteral("differenceEdge"), 0},
        {QStringLiteral("frame"), QVariant::fromValue<qint64>(41)},
        {QStringLiteral("roiEnabled"), false},
        {QStringLiteral("roiLeft"), 0.0},
        {QStringLiteral("roiTop"), 0.0},
        {QStringLiteral("roiRight"), 1.0},
        {QStringLiteral("roiBottom"), 1.0},
        {QStringLiteral("centerX"), 0.35},
        {QStringLiteral("centerY"), 0.62},
        {QStringLiteral("zoom"), 2.5},
    };

    QVariant returned;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "applyIssueRestore",
                                          Q_RETURN_ARG(QVariant, returned),
                                          Q_ARG(QVariant, QVariant::fromValue(payload))));
    EXPECT_TRUE(returned.toBool());
    harness.settle();

    // The open command must carry the recorded reference identity on slot 1, not the
    // canonical index.
    ASSERT_FALSE(harness.submitted.empty());
    const auto* const open =
        std::get_if<application::OpenComparisonCommand>(&harness.submitted.back());
    ASSERT_NE(open, nullptr);
    ASSERT_EQ(open->sources.size(), 2U);
    EXPECT_EQ(open->sources[0].role, domain::ComparisonRole::kPrediction);
    EXPECT_EQ(open->sources[1].role, domain::ComparisonRole::kReference);

    // The staged open never completes against a session whose sources are not the recorded
    // ones: after the open command settles, the machine cancels without touching the viewport.
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(harness.submitted.back()),
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_FALSE(harness.root->property("busy").toBool());
    EXPECT_FALSE(harness.root->property("imageWorkspaceActive").toBool());
    EXPECT_GT(harness.root->property("sourceCount").toInt(), 0);
    EXPECT_EQ(harness.root->property("pendingIssueRestoreStage").toInt(), 0);
    EXPECT_DOUBLE_EQ(surface->property("viewScale").toDouble(), 1.0);

    // Same-session restore (no urls to reopen): the staged machine applies the mode and the
    // saved zoom/pan without a seek when the recorded frame is already presented.
    QVariantMap sameSession = payload;
    sameSession.remove(QStringLiteral("urls"));
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "applyIssueRestore",
                                          Q_RETURN_ARG(QVariant, returned),
                                          Q_ARG(QVariant, QVariant::fromValue(sameSession))));
    EXPECT_TRUE(returned.toBool());
    harness.settle();
    EXPECT_EQ(harness.root->property("pendingIssueRestoreStage").toInt(), 0);
    EXPECT_EQ(harness.preferences.viewModeCode(), ComparisonSurface::Difference);
    EXPECT_DOUBLE_EQ(surface->property("viewScale").toDouble(), 2.5);
    EXPECT_DOUBLE_EQ(surface->property("viewCenterX").toDouble(), 0.35);
    EXPECT_DOUBLE_EQ(surface->property("viewCenterY").toDouble(), 0.62);
    harness.window->close();
}

// One click on an issue row must run the restore exactly once. The row's click handler calls
// IssueLogController::restoreIssue(), which emits restoreRequested, and the Connections block is
// the single entry that applies it; the handler applying the returned payload as well opened the
// recorded sources twice from one click. Driven through the same call the handler makes.
TEST(MainQmlContractTests, IssueRowClickRestoresOnceThroughTheSignalEntry) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    QString pathA = temporaryDirectory.filePath(QStringLiteral("restore-once-a.mp4"));
    QString pathB = temporaryDirectory.filePath(QStringLiteral("restore-once-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("restore-source", 15), 0);
    }

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        12,
        400'000));
    // The harness's default displayed frame is beyond this 12-frame set, which would make the
    // snapshot inconsistent and close the projection.
    harness.snapshot->displayedFrame = domain::FrameId{0};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    // The projection refresh pulls sourceUrls out of the validated comparison.
    harness.controller->refreshProjection();
    harness.settle();
    harness.issueLog.setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(harness.issueLog.captureCurrentIssue(QString{}));
    ASSERT_EQ(harness.issueLog.count(), 1);
    // The row exists in the panel the click opens, so the click path is reachable and its handler
    // has a live delegate to act on.
    harness.root->setProperty("issueLogPanelVisible", true);
    harness.settle();
    auto* const list = harness.root->findChild<QQuickItem*>(QStringLiteral("issueLogList"));
    ASSERT_NE(list, nullptr);
    QQuickItem* row = nullptr;
    ASSERT_TRUE(harness.waitUntil([&] {
        QMetaObject::invokeMethod(
            list, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, row), Q_ARG(int, 0));
        return row != nullptr;
    }));
    bool rowClickable = false;
    for (QObject* const child : row->findChildren<QObject*>()) {
        if (child->inherits("QQuickMouseArea")) {
            rowClickable = qobject_cast<QQuickItem*>(child)->isEnabled();
        }
    }
    EXPECT_TRUE(rowClickable) << "issue row has no enabled click target";

    // The row's handler calls restoreIssue(), which emits restoreRequested; the Connections block
    // is the single entry that applies it. Applying the returned payload as well - which the
    // handler used to do - ran the whole restore twice from one click, so one restore must produce
    // exactly one open of the recorded sources.
    const QPointF rowCenter = row->mapToScene(QPointF{row->width() / 2, row->height() / 2});
    sendMousePress(*harness.window, rowCenter);
    sendMouseRelease(*harness.window, rowCenter);
    harness.settle();

    int opens = 0;
    for (const application::PlaybackCommand& command : harness.submitted) {
        if (std::holds_alternative<application::OpenComparisonCommand>(command)) {
            ++opens;
        }
    }
    EXPECT_EQ(opens, 1) << "one restore must open the recorded sources exactly once";
    EXPECT_EQ(harness.root->property("pendingIssueRestoreStage").toInt(), 1);

    // The staged machine waits for that open to complete; once it does, the restore finishes
    // instead of hanging pending.
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(harness.submitted.back()),
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    harness.settle();
    if (std::holds_alternative<application::SetActiveComparisonPairCommand>(
            harness.submitted.back())) {
        harness.terminals.push_back(application::CommandTerminal{
            .context = application::commandContext(harness.submitted.back()),
            .outcome = application::CommandOutcome::Succeeded,
        });
        harness.controller->refreshProjection();
        harness.settle();
    }
    EXPECT_EQ(harness.root->property("pendingIssueRestoreStage").toInt(), 0);
    harness.window->close();
}

TEST(MainQmlContractTests, NearbyFramesCardOpensFromIssueLogAndExposesDiagnosticFilmstrip) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("card-test-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("card-test-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("card-source", 11), 0);
    }

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        60,
        2'000'000));
    harness.snapshot->displayedFrame = domain::FrameId{20};
    harness.snapshot->playbackRangeIn = domain::FrameId{10};
    harness.snapshot->playbackRangeOut = domain::FrameId{24}; // 20 + 4 == 24 -> loopSeamAtOut
    harness.snapshot->playbackRangeLoopActive = true;
    harness.snapshot->sessionEpoch = domain::SessionEpoch{2U};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    harness.controller->refreshProjection();
    harness.settle();

    harness.issueLog.setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(harness.issueLog.captureCurrentIssue(QStringLiteral("card-artifact-note")));
    ASSERT_EQ(harness.issueLog.count(), 1);

    const QVariantMap issue = harness.issueLog.issueAt(0);
    EXPECT_TRUE(issue.value(QStringLiteral("hasInterval")).toBool());
    EXPECT_EQ(issue.value(QStringLiteral("intervalAnchorFrame")).toLongLong(), 20);
    EXPECT_EQ(issue.value(QStringLiteral("intervalInFrame")).toLongLong(), 16);
    EXPECT_EQ(issue.value(QStringLiteral("intervalOutFrame")).toLongLong(), 24);
    EXPECT_TRUE(issue.value(QStringLiteral("intervalLoopSeamAtOut")).toBool());

    harness.root->setProperty("issueLogPanelVisible", true);
    harness.settle();

    auto* const list = harness.root->findChild<QQuickItem*>(QStringLiteral("issueLogList"));
    ASSERT_NE(list, nullptr);
    QQuickItem* row = nullptr;
    ASSERT_TRUE(harness.waitUntil([&] {
        QMetaObject::invokeMethod(
            list, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, row), Q_ARG(int, 0));
        return row != nullptr;
    }));

    auto* const diagButton =
        row->findChild<QQuickItem*>(QStringLiteral("issueLogDiagnosticButton"));
    ASSERT_NE(diagButton, nullptr);
    EXPECT_TRUE(diagButton->property("visible").toBool());

    auto* const card = harness.root->findChild<QQuickItem*>(QStringLiteral("nearbyFramesCard"));
    ASSERT_NE(card, nullptr);
    EXPECT_FALSE(card->property("visible").toBool());

    // Click diagnostic button to open card
    QMetaObject::invokeMethod(diagButton, "clicked");
    harness.settle();

    EXPECT_TRUE(card->property("visible").toBool());
    EXPECT_EQ(card->property("anchorFrame").toLongLong(), 20);
    EXPECT_EQ(card->property("inFrame").toLongLong(), 16);
    EXPECT_EQ(card->property("outFrame").toLongLong(), 24);
    EXPECT_TRUE(card->property("loopSeamAtOut").toBool());

    auto* const filmstrip = card->findChild<QQuickItem*>(QStringLiteral("nearbyFramesFilmstrip"));
    ASSERT_NE(filmstrip, nullptr);

    // Verify cell items inside filmstrip (index 4 is frame 20 anchor, index 8 is frame 24 seam)
    QQuickItem* anchorCell = nullptr;
    ASSERT_TRUE(harness.waitUntil([&] {
        QMetaObject::invokeMethod(
            filmstrip, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, anchorCell), Q_ARG(int, 4));
        return anchorCell != nullptr;
    }));
    EXPECT_EQ(anchorCell->objectName(), QStringLiteral("nearbyFrameCell_20"));

    QQuickItem* seamCell = nullptr;
    ASSERT_TRUE(harness.waitUntil([&] {
        QMetaObject::invokeMethod(
            filmstrip, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, seamCell), Q_ARG(int, 8));
        return seamCell != nullptr;
    }));
    EXPECT_EQ(seamCell->objectName(), QStringLiteral("nearbyFrameCell_24"));
    auto* const seamTag = seamCell->findChild<QQuickItem*>(QStringLiteral("loopSeamTag"));
    ASSERT_NE(seamTag, nullptr);
    EXPECT_TRUE(seamTag->property("visible").toBool());

    // U11: no header child may reach past the card's right edge, whatever the badge state. The
    // recorded interval carries epoch 2 and the controller still runs on it, so the two agree and
    // the cross-session badge is hidden.
    auto* const stripToggle =
        card->findChild<QQuickItem*>(QStringLiteral("nearbyFramesStripToggle"));
    ASSERT_NE(stripToggle, nullptr);
    auto* const headerRow = stripToggle->parentItem();
    ASSERT_NE(headerRow, nullptr);
    // Returns the visible child count, so a state that silently hides every child (and so
    // checks nothing) cannot pass as a fit.
    const auto visibleHeaderChildren = [&]() {
        int visible = 0;
        for (QQuickItem* child : headerRow->childItems()) {
            if (!child->property("visible").toBool())
                continue; // an invisible child takes no space in the header layout
            ++visible;
            EXPECT_LE(child->x() + child->width(), card->width())
                << "a header child overflows the card while the cross-session badge is "
                << (card->property("epochMatches").toBool() ? "hidden" : "shown");
        }
        return visible;
    };
    EXPECT_TRUE(card->property("epochMatches").toBool());
    const int childrenWithBadgeHidden = visibleHeaderChildren();
    // Title, anchor readout, strip toggle, fold and close are always present; the thumbnail
    // source label joins them when the harness provides a thumbnail controller. The header is a
    // layout with no spacer child, so this floor is the visible-content guard.
    EXPECT_GE(childrenWithBadgeHidden, 5);

    // A controller on a different epoch makes the same header carry the cross-session badge.
    harness.snapshot->sessionEpoch = domain::SessionEpoch{3U};
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_FALSE(card->property("epochMatches").toBool());
    EXPECT_EQ(visibleHeaderChildren(), childrenWithBadgeHidden + 1);

    // Clicking "收起" hides the card
    auto* const closeBtn = card->findChild<QQuickItem*>(QStringLiteral("nearbyFramesCloseButton"));
    ASSERT_NE(closeBtn, nullptr);
    QMetaObject::invokeMethod(closeBtn, "clicked");
    harness.settle();
    EXPECT_FALSE(card->property("visible").toBool());

    harness.window->close();
}

// V04: without a loaded interpolation protocol the card has no provenance evidence for any
// frame, so every cell reports the honest "未知" - a definite "超界" (outside the interval)
// claim would invent knowledge. A wide recorded interval also keeps a 9-cell locating window
// centred on the anchor instead of flooding the strip.
TEST(MainQmlContractTests, NearbyFramesWithoutProtocolShowUnknownNotOutsideAndKeepALocatingWindow) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("card-unknown-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("card-unknown-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("card-unknown", 12), 0);
    }

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        60,
        2'000'000));
    harness.snapshot->displayedFrame = domain::FrameId{20};
    harness.snapshot->sessionEpoch = domain::SessionEpoch{2U};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    harness.controller->refreshProjection();
    harness.settle();

    harness.issueLog.setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(harness.issueLog.captureCurrentIssue(QStringLiteral("card-unknown-note")));

    harness.root->setProperty("issueLogPanelVisible", true);
    harness.settle();
    auto* const list = harness.root->findChild<QQuickItem*>(QStringLiteral("issueLogList"));
    ASSERT_NE(list, nullptr);
    QQuickItem* row = nullptr;
    ASSERT_TRUE(harness.waitUntil([&] {
        QMetaObject::invokeMethod(
            list, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, row), Q_ARG(int, 0));
        return row != nullptr;
    }));
    auto* const diagButton =
        row->findChild<QQuickItem*>(QStringLiteral("issueLogDiagnosticButton"));
    ASSERT_NE(diagButton, nullptr);
    QMetaObject::invokeMethod(diagButton, "clicked");
    harness.settle();

    auto* const card = harness.root->findChild<QQuickItem*>(QStringLiteral("nearbyFramesCard"));
    ASSERT_NE(card, nullptr);
    EXPECT_TRUE(card->property("visible").toBool());

    // The captured interval 16..24 with no protocol: every badge says 未知, none says 超界.
    // ListView delegates are reached through itemAtIndex (they are not QObject-children of
    // the window, so findChild-by-name cannot see them).
    auto* const filmstrip = card->findChild<QQuickItem*>(QStringLiteral("nearbyFramesFilmstrip"));
    ASSERT_NE(filmstrip, nullptr);
    const auto cellAt = [&harness, &filmstrip](const int index) {
        QQuickItem* cell = nullptr;
        QMetaObject::invokeMethod(
            filmstrip, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, cell), Q_ARG(int, index));
        harness.settle(1);
        return cell;
    };
    ASSERT_TRUE(harness.waitUntil([&cellAt] { return cellAt(0) != nullptr; }));
    ASSERT_EQ(filmstrip->property("count").toInt(), 9);
    for (int index = 0; index < 9; ++index) {
        auto* const cell = cellAt(index);
        ASSERT_NE(cell, nullptr) << index;
        EXPECT_EQ(cell->objectName(), QStringLiteral("nearbyFrameCell_%1").arg(16 + index))
            << index;
        auto* const badge = cell->findChild<QObject*>(QStringLiteral("nearbyFrameKindBadge"));
        ASSERT_NE(badge, nullptr) << index;
        EXPECT_EQ(badge->property("text").toString(), QStringLiteral("未知")) << index;
    }

    // A wide persisted interval keeps a 9-cell window centred on the anchor: with the anchor
    // at 20 inside [2, 45] the strip shows 16..24 (a left-aligned window would show 2..10) -
    // the interval itself never floods the card.
    QVariantMap wideInterval;
    wideInterval.insert(QStringLiteral("anchorFrame"), QVariant{qlonglong{20}});
    wideInterval.insert(QStringLiteral("inFrame"), QVariant{qlonglong{2}});
    wideInterval.insert(QStringLiteral("outFrame"), QVariant{qlonglong{45}});
    wideInterval.insert(QStringLiteral("loopSeamAtOut"), false);
    wideInterval.insert(QStringLiteral("sessionEpoch"),
                        QVariant::fromValue(harness.snapshot->sessionEpoch.value()));
    ASSERT_TRUE(card->setProperty("intervalData", wideInterval));
    ASSERT_TRUE(harness.waitUntil([&cellAt] {
        return cellAt(0) != nullptr &&
               cellAt(0)->objectName() == QStringLiteral("nearbyFrameCell_16");
    }));
    ASSERT_EQ(filmstrip->property("count").toInt(), 9);
    for (int index = 0; index < 9; ++index) {
        auto* const cell = cellAt(index);
        ASSERT_NE(cell, nullptr) << index;
        EXPECT_EQ(cell->objectName(), QStringLiteral("nearbyFrameCell_%1").arg(16 + index))
            << index;
    }

    harness.window->close();
}

// V04: selecting a cell sends the real frame to the main canvas through the existing precise
// jump chain (a coordinator SeekFrameCommand), not a re-decode or an approximate step.
TEST(MainQmlContractTests, NearbyFramesCellClickSeeksTheExactFrameThroughTheCoordinator) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("card-seek-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("card-seek-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("card-seek", 9), 0);
    }

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        60,
        2'000'000));
    harness.snapshot->displayedFrame = domain::FrameId{20};
    harness.snapshot->sessionEpoch = domain::SessionEpoch{2U};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    harness.controller->refreshProjection();
    harness.settle();

    harness.issueLog.setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(harness.issueLog.captureCurrentIssue(QStringLiteral("card-seek-note")));

    QVariant openedResult;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openNearbyFramesCard",
                                          Q_RETURN_ARG(QVariant, openedResult),
                                          Q_ARG(QVariant, QVariant{0})));
    ASSERT_TRUE(openedResult.toBool());
    harness.settle();

    auto* const seekCard = harness.root->findChild<QQuickItem*>(QStringLiteral("nearbyFramesCard"));
    ASSERT_NE(seekCard, nullptr);
    auto* const seekFilmstrip =
        harness.root->findChild<QQuickItem*>(QStringLiteral("nearbyFramesFilmstrip"));
    ASSERT_NE(seekFilmstrip, nullptr);
    const auto seekCellAt = [&harness, &seekFilmstrip](const int index) {
        QQuickItem* cell = nullptr;
        QMetaObject::invokeMethod(
            seekFilmstrip, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, cell), Q_ARG(int, index));
        harness.settle(1);
        return cell;
    };
    // Frame 18 is index 2 of the captured window 16..24; delegates are reached through
    // itemAtIndex (ListView delegates are not QObject-children of the window).
    QQuickItem* seekCell = nullptr;
    ASSERT_TRUE(harness.waitUntil([&] {
        seekCell = seekCellAt(2);
        return seekCell != nullptr &&
               seekCell->objectName() == QStringLiteral("nearbyFrameCell_18");
    }));

    // Clear whatever the staged restore left pending (this harness never delivers coordinator
    // terminals by itself), so the precise-jump chain is not busy-gated.
    for (const application::PlaybackCommand& command : harness.submitted) {
        harness.terminals.push_back(application::CommandTerminal{
            .context = application::commandContext(command),
            .outcome = application::CommandOutcome::Succeeded,
        });
    }
    harness.controller->refreshProjection();
    harness.settle();

    const std::size_t submittedBefore = harness.submitted.size();
    // Drive the card's seekRequested handler exactly as the cell's MouseArea does; Main.qml
    // forwards it to the coordinator's precise jump chain.
    ASSERT_TRUE(QMetaObject::invokeMethod(seekCard, "seekRequested", Q_ARG(int, 18)));
    harness.settle();
    ASSERT_GT(harness.submitted.size(), submittedBefore);
    const auto* const seek = std::get_if<application::SeekFrameCommand>(&harness.submitted.back());
    ASSERT_NE(seek, nullptr);
    EXPECT_EQ(seek->frameId, domain::FrameId{18});
    EXPECT_EQ(seek->context.sessionId, harness.snapshot->sessionId);

    harness.window->close();
}

// V04: the strip can switch to a same-ROI consecutive view - cells are the anchor-centred
// consecutive frames, each thumbnail cropped to the shared ROI, the whole window is fetched
// through one replaceable low-priority batch, and closing the card cancels that batch.
TEST(MainQmlContractTests, NearbyFramesConsecutiveStripCropsToTheSharedRoiAndCancelsItsBatch) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("card-roi-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("card-roi-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("card-roi", 7), 0);
    }

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    harness.withPreviewThumbnails = true;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        60,
        2'000'000));
    harness.snapshot->displayedFrame = domain::FrameId{20};
    harness.snapshot->sessionEpoch = domain::SessionEpoch{2U};
    ASSERT_TRUE(harness.create()) << harness.error;
    ASSERT_NE(harness.previewThumbnailsStub, nullptr);
    harness.window->show();
    harness.settle();
    harness.controller->refreshProjection();
    harness.settle();

    harness.issueLog.setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(harness.issueLog.captureCurrentIssue(QStringLiteral("card-roi-note")));

    QVariant openedResult;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openNearbyFramesCard",
                                          Q_RETURN_ARG(QVariant, openedResult),
                                          Q_ARG(QVariant, QVariant{0})));
    ASSERT_TRUE(openedResult.toBool());
    harness.settle();

    auto* const card = harness.root->findChild<QQuickItem*>(QStringLiteral("nearbyFramesCard"));
    ASSERT_NE(card, nullptr);
    // The thumbnail source is named: the strip decodes the canonical (timeline master) file,
    // never an anonymous frame.
    auto* const sourceLabel =
        card->findChild<QObject*>(QStringLiteral("nearbyFramesThumbnailSourceLabel"));
    ASSERT_NE(sourceLabel, nullptr);
    EXPECT_TRUE(sourceLabel->property("visible").toBool());
    EXPECT_TRUE(sourceLabel->property("text").toString().contains(QStringLiteral("card-roi-a.mp4")))
        << sourceLabel->property("text").toString().toStdString();

    // Opening the card fetched exactly its 9-cell window through one batch call.
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return !harness.previewThumbnailsStub->property("batchCalls").toList().isEmpty();
    }));
    const QVariantList batchCalls = harness.previewThumbnailsStub->property("batchCalls").toList();
    QVariantList lastCall = batchCalls.back().toList();
    ASSERT_EQ(lastCall.size(), 9);
    EXPECT_EQ(lastCall.front().toLongLong(), qlonglong{16});
    EXPECT_EQ(lastCall.back().toLongLong(), qlonglong{24});

    // Switch to the consecutive strip: the same anchor-centred frames, no provenance claim
    // (the interval view keeps those badges), and the batch is re-issued for the new window.
    const int batchCallsBefore = batchCalls.size();
    auto* const stripToggle =
        card->findChild<QQuickItem*>(QStringLiteral("nearbyFramesStripToggle"));
    ASSERT_NE(stripToggle, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(stripToggle, "clicked"));
    harness.settle();
    EXPECT_TRUE(card->property("consecutiveStripMode").toBool());
    const QVariantList batchCallsAfter =
        harness.previewThumbnailsStub->property("batchCalls").toList();
    ASSERT_GT(batchCallsAfter.size(), qsizetype{batchCallsBefore});
    lastCall = batchCallsAfter.back().toList();
    ASSERT_EQ(lastCall.size(), 9);
    EXPECT_EQ(lastCall.front().toLongLong(), qlonglong{16});
    EXPECT_EQ(lastCall.back().toLongLong(), qlonglong{24});
    auto* const stripFilmstrip =
        harness.root->findChild<QQuickItem*>(QStringLiteral("nearbyFramesFilmstrip"));
    ASSERT_NE(stripFilmstrip, nullptr);
    const auto stripCellAt = [&harness, &stripFilmstrip](const int index) {
        QQuickItem* cell = nullptr;
        QMetaObject::invokeMethod(
            stripFilmstrip, "itemAtIndex", Q_RETURN_ARG(QQuickItem*, cell), Q_ARG(int, index));
        harness.settle(1);
        return cell;
    };
    QQuickItem* consecutiveCell = nullptr;
    ASSERT_TRUE(harness.waitUntil([&] {
        consecutiveCell = stripCellAt(2);
        return consecutiveCell != nullptr &&
               consecutiveCell->objectName() == QStringLiteral("nearbyFrameCell_18");
    }));
    auto* const cell18Badge =
        consecutiveCell->findChild<QObject*>(QStringLiteral("nearbyFrameKindBadge"));
    ASSERT_NE(cell18Badge, nullptr);
    EXPECT_EQ(cell18Badge->property("text").toString(), QStringLiteral("—"));
    // Without a ROI the toggle says so; whole frames are shown, no crop.
    EXPECT_TRUE(stripToggle->property("text").toString().contains(QStringLiteral("未启用 ROI")));

    // Enable the shared ROI on the main canvas surface and mark the frames decoded: every
    // strip cell crops its thumbnail to the same normalized rect (100x50 provider image ->
    // crop 20,5 60x40) and stretches that region into the cell.
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(surface,
                                          "setRoiNormalized",
                                          Q_ARG(qreal, 0.2),
                                          Q_ARG(qreal, 0.1),
                                          Q_ARG(qreal, 0.8),
                                          Q_ARG(qreal, 0.9)));
    QVariantList ready;
    for (int frame = 16; frame <= 24; ++frame) {
        ready.append(QVariant{qlonglong{frame}});
    }
    ASSERT_TRUE(harness.previewThumbnailsStub->setProperty("framesReady", ready));
    harness.settle(12);
    EXPECT_TRUE(stripToggle->property("text").toString().contains(QStringLiteral("同 ROI 连续帧")));
    QQuickItem* cropCell = nullptr;
    ASSERT_TRUE(harness.waitUntil([&] {
        cropCell = stripCellAt(2);
        return cropCell != nullptr &&
               cropCell->objectName() == QStringLiteral("nearbyFrameCell_18");
    }));
    auto* const thumbnail =
        cropCell->findChild<QQuickItem*>(QStringLiteral("nearbyFrameThumbnailImage"));
    ASSERT_NE(thumbnail, nullptr);
    // Image.Ready == 1: the provider image is loaded before reading the crop rect.
    ASSERT_TRUE(
        harness.waitUntil([&thumbnail] { return thumbnail->property("status").toInt() == 1; }));
    const QRectF crop = thumbnail->property("sourceClipRect").toRectF();
    EXPECT_NEAR(crop.x(), 20.0, 0.5);
    EXPECT_NEAR(crop.y(), 5.0, 0.5);
    EXPECT_NEAR(crop.width(), 60.0, 0.5);
    EXPECT_NEAR(crop.height(), 40.0, 0.5);

    // Closing the card cancels its outstanding batch - stale frame decodes stop.
    const int cancelsBefore = harness.previewThumbnailsStub->property("cancelCount").toInt();
    auto* const closeBtn = card->findChild<QQuickItem*>(QStringLiteral("nearbyFramesCloseButton"));
    ASSERT_NE(closeBtn, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(closeBtn, "clicked"));
    harness.settle();
    EXPECT_FALSE(card->property("visible").toBool());
    EXPECT_GT(harness.previewThumbnailsStub->property("cancelCount").toInt(), cancelsBefore);

    harness.window->close();
}

// U01: the nearby-frames card folds to its header row and expands into the 144-184 height
// band. The expanded card sits at the band ceiling with the filmstrip and footer intact, so
// folding is one click and re-expanding loses nothing.
TEST(MainQmlContractTests, NearbyFramesCardFoldsIntoItsHeightBand) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("card-fold-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("card-fold-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("card-fold", 9), 0);
    }

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        60,
        2'000'000));
    harness.snapshot->displayedFrame = domain::FrameId{20};
    harness.snapshot->playbackRangeIn = domain::FrameId{10};
    harness.snapshot->playbackRangeOut = domain::FrameId{24};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    harness.controller->refreshProjection();
    harness.settle();

    harness.issueLog.setWorkspaceMode(QStringLiteral("video"));
    ASSERT_TRUE(harness.issueLog.captureCurrentIssue(QString{}));
    harness.root->setProperty("nearbyFramesCardVisible", true);
    harness.root->setProperty("activeDiagnosticIssueIndex", 0);
    harness.settle();

    auto* const card = harness.root->findChild<QQuickItem*>(QStringLiteral("nearbyFramesCard"));
    ASSERT_NE(card, nullptr);
    ASSERT_TRUE(card->property("visible").toBool());
    EXPECT_FALSE(card->property("collapsed").toBool());
    EXPECT_DOUBLE_EQ(card->height(), 184.0)
        << "the expanded card sits at the top of its 144-184 band";

    auto* const filmstrip = card->findChild<QQuickItem*>(QStringLiteral("nearbyFramesFilmstrip"));
    ASSERT_NE(filmstrip, nullptr);
    EXPECT_TRUE(filmstrip->property("visible").toBool());
    EXPECT_GT(filmstrip->height(), 0.0);

    auto* const foldButton = card->findChild<QQuickItem*>(QStringLiteral("nearbyFramesFoldButton"));
    ASSERT_NE(foldButton, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(foldButton, "clicked"));
    harness.settle();

    EXPECT_TRUE(card->property("collapsed").toBool());
    EXPECT_LT(card->height(), 80.0) << "folded, the card keeps only its header row";
    EXPECT_FALSE(filmstrip->property("visible").toBool());

    ASSERT_TRUE(QMetaObject::invokeMethod(foldButton, "clicked"));
    harness.settle();
    EXPECT_FALSE(card->property("collapsed").toBool());
    EXPECT_DOUBLE_EQ(card->height(), 184.0);
    EXPECT_TRUE(filmstrip->property("visible").toBool());

    harness.window->close();
}

// V04: the dual-difference HUD legend describes the two panes the layout renders (both
// candidates against the reference under one shared threshold/gain/colour scale), and the
// missing-frame overlay names the panes' slots - including the reference, which the active
// pair selector never mentions. A pane going missing also flips the combined exactness.
TEST(MainQmlContractTests, DualDifferenceLegendAndMissingOverlayDescribeTheRenderedPanes) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const dualItem =
        harness.root->findChild<QObject*>(QStringLiteral("dualDifferenceMenuItem"));
    ASSERT_NE(dualItem, nullptr);
    auto* const diffMenu = harness.root->findChild<QObject*>(QStringLiteral("diffFlavorMenu"));
    ASSERT_NE(diffMenu, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(diffMenu, "open"));
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    ASSERT_TRUE(QMetaObject::invokeMethod(dualItem, "triggered"));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    ASSERT_EQ(harness.root->property("effectiveViewMode").toInt(), 9);

    auto* const statusText =
        harness.root->findChild<QObject*>(QStringLiteral("analysisStatusText"));
    ASSERT_NE(statusText, nullptr);
    const QString legend = statusText->property("text").toString();
    EXPECT_TRUE(legend.contains(QStringLiteral("双差异"))) << legend.toStdString();
    EXPECT_TRUE(legend.contains(QStringLiteral("A↔GT · B↔GT"))) << legend.toStdString();
    EXPECT_TRUE(legend.contains(QStringLiteral("两窗共用阈值/增益/色阶"))) << legend.toStdString();
    // The legend may honestly report unavailable semantics, but it never claims exact
    // correspondence it cannot see (no "原码值" wording unless both panes are pixel-exact).
    if (!harness.root->property("dualDifferenceLegendExact").toBool()) {
        EXPECT_TRUE(legend.contains(QStringLiteral("不可用")) ||
                    legend.contains(QStringLiteral("不同")))
            << legend.toStdString();
    }

    // One pane pair loses its frame: the combined legend must drop out of the exact state
    // (aggregating only one pane would keep claiming exactness) and the missing candidate is
    // named by the unavailable overlay.
    harness.snapshot->presentedSources[1].matchKind = application::FrameMatchKind::Missing;
    harness.snapshot->presentedSources[1].sourceFrameId = std::nullopt;
    harness.snapshot->presentedSources[1].missingReason = application::MissingReason::AlignmentGap;
    ASSERT_TRUE(harness.snapshot->isConsistent());
    harness.controller->refreshProjection();
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_FALSE(harness.root->property("dualDifferenceLegendExact").toBool());
    const QString legendAfterMissingPane =
        harness.root->property("dualDifferenceLegendText").toString();
    EXPECT_TRUE(legendAfterMissingPane.contains(QStringLiteral("不可用")) ||
                legendAfterMissingPane.contains(QStringLiteral("不同")))
        << legendAfterMissingPane.toStdString();
    const QString detail = harness.root->property("differenceUnavailableDetail").toString();
    EXPECT_TRUE(detail.contains(QStringLiteral("源 B"))) << detail.toStdString();
    // The legend still names both panes; the pane loss is a missing-frame problem, not a
    // caliber change.
    EXPECT_TRUE(harness.root->property("dualDifferenceLegendText")
                    .toString()
                    .contains(QStringLiteral("B↔GT")));

    harness.window->close();
}

// V04 (companion): with the reference source missing, both dual-difference panes are black
// and the overlay names the reference - the active pair selector (both candidates present)
// would stay silent about exactly the source the layout needs.
TEST(MainQmlContractTests, DualDifferenceMissingReferenceIsNamedByTheUnavailableOverlay) {
    ThreeSourceFocusHarness harness;
    harness.snapshot->presentedSources[2].matchKind = application::FrameMatchKind::Missing;
    harness.snapshot->presentedSources[2].sourceFrameId = std::nullopt;
    harness.snapshot->presentedSources[2].missingReason = application::MissingReason::AlignmentGap;
    ASSERT_TRUE(harness.snapshot->isConsistent());
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const dualItem =
        harness.root->findChild<QObject*>(QStringLiteral("dualDifferenceMenuItem"));
    ASSERT_NE(dualItem, nullptr);
    auto* const diffMenu = harness.root->findChild<QObject*>(QStringLiteral("diffFlavorMenu"));
    ASSERT_NE(diffMenu, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(diffMenu, "open"));
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    ASSERT_TRUE(QMetaObject::invokeMethod(dualItem, "triggered"));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    ASSERT_EQ(harness.root->property("effectiveViewMode").toInt(), 9);

    EXPECT_TRUE(harness.controller->sourceCMissing());
    const QString detail = harness.root->property("differenceUnavailableDetail").toString();
    EXPECT_TRUE(detail.contains(QStringLiteral("参考"))) << detail.toStdString();
    EXPECT_TRUE(detail.contains(QStringLiteral("源 C"))) << detail.toStdString();
    EXPECT_FALSE(detail.contains(QStringLiteral("源 A"))) << detail.toStdString();
    // The panes are still described: the reference loss is a missing-frame problem, not a
    // caliber change.
    EXPECT_TRUE(harness.root->property("dualDifferenceLegendText")
                    .toString()
                    .contains(QStringLiteral("A↔GT · B↔GT")));

    harness.window->close();
}

// A staged restore that is waiting for its recorded frame must not replay that view onto a
// different session: opening something else cancels the restore and says so, instead of seeking
// and re-zooming whatever is open now.
TEST(MainQmlContractTests, IssueRestoreCancelsWhenTheSessionChangesWhileWaiting) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    QString pathA = temporaryDirectory.filePath(QStringLiteral("restore-swap-a.mp4"));
    QString pathB = temporaryDirectory.filePath(QStringLiteral("restore-swap-b.mp4"));
    QString pathC = temporaryDirectory.filePath(QStringLiteral("restore-swap-c.mp4"));
    for (const QString& path : {pathA, pathB, pathC}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("restore-source", 15), 0);
    }

    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    // A/B is the open session, and the restore is for those same sources targeting a frame the
    // fake transport never presents - so the machine parks in stage 2 waiting for that frame.
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        12,
        400'000));
    harness.snapshot->displayedFrame = domain::FrameId{0};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    harness.controller->refreshProjection();
    harness.settle();
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    ASSERT_TRUE(surface->setProperty("sourceDisplayInfo",
                                     QVariantList{QVariantMap{
                                         {QStringLiteral("width"), 1920},
                                         {QStringLiteral("height"), 1080},
                                     }}));
    harness.settle();

    const QVariantMap payload{
        {QStringLiteral("decision"), QStringLiteral("ready")},
        {QStringLiteral("kind"), QStringLiteral("video")},
        {QStringLiteral("urls"),
         QVariantList{QUrl::fromLocalFile(pathA), QUrl::fromLocalFile(pathB)}},
        {QStringLiteral("referenceSourceIndex"), 0},
        {QStringLiteral("canonicalSourceIndex"), 0},
        {QStringLiteral("viewMode"), ComparisonSurface::Difference},
        {QStringLiteral("frame"), QVariant::fromValue<qint64>(5)},
        {QStringLiteral("roiEnabled"), true},
        {QStringLiteral("roiLeft"), 0.25},
        {QStringLiteral("roiTop"), 0.25},
        {QStringLiteral("roiRight"), 0.75},
        {QStringLiteral("roiBottom"), 0.75},
        {QStringLiteral("centerX"), 0.35},
        {QStringLiteral("centerY"), 0.62},
        {QStringLiteral("zoom"), 2.5},
    };
    QVariant returned;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "applyIssueRestore",
                                          Q_RETURN_ARG(QVariant, returned),
                                          Q_ARG(QVariant, QVariant::fromValue(payload))));
    EXPECT_TRUE(returned.toBool());
    harness.settle();
    // Complete the restore's own open so the machine advances to the frame wait.
    ASSERT_FALSE(harness.submitted.empty());
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(harness.submitted.back()),
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(harness.root->property("pendingIssueRestoreStage").toInt(), 2);
    EXPECT_FALSE(surface->property("roiEnabled").toBool());

    // The user opens something else while the restore waits for its frame: the recorded view must
    // not land on the new session, and the machine must not stay pending forever.
    harness.submitted.clear();
    harness.terminals.clear();
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{pathC.toStdWString()}},
                                         rate.value(),
                                         12,
                                         400'000));
    harness.controller->refreshProjection();
    harness.settle();

    EXPECT_EQ(harness.root->property("pendingIssueRestoreStage").toInt(), 0);
    EXPECT_FALSE(surface->property("roiEnabled").toBool());
    EXPECT_NEAR(surface->property("viewScale").toDouble(), 1.0, 0.000001);
    EXPECT_FALSE(harness.root->property("intentMessage").toString().isEmpty());
    harness.window->close();
}

class IssueRestoreScenario final {
public:
    bool start() {
        for (const QString& name : {QStringLiteral("a.mp4"), QStringLiteral("b.mp4")}) {
            QFile file{temporary.filePath(name)};
            if (!file.open(QIODevice::WriteOnly) || file.write("source", 6) != 6) {
                return false;
            }
            urls.push_back(QUrl::fromLocalFile(file.fileName()));
        }
        const auto rate = domain::RationalRate::create(30, 1);
        if (!rate || !installValidatedVideoSet(
                         harness.snapshot,
                         {std::filesystem::path{temporary.filePath("a.mp4").toStdWString()},
                          std::filesystem::path{temporary.filePath("b.mp4").toStdWString()}},
                         rate.value(),
                         100,
                         3'333'333)) {
            return false;
        }
        if (!harness.create()) {
            return false;
        }
        harness.settle();
        return true;
    }

    bool restore(QVariantMap additions = {}) {
        QVariantMap payload{{QStringLiteral("decision"), QStringLiteral("ready")},
                            {QStringLiteral("kind"), QStringLiteral("video")},
                            {QStringLiteral("frame"), 41}};
        for (auto it = additions.cbegin(); it != additions.cend(); ++it) {
            payload.insert(it.key(), it.value());
        }
        QVariant result;
        return QMetaObject::invokeMethod(harness.root.get(),
                                         "applyIssueRestore",
                                         Q_RETURN_ARG(QVariant, result),
                                         Q_ARG(QVariant, payload)) &&
               result.toBool();
    }

    void finish(const application::PlaybackCommand& command, application::CommandOutcome outcome) {
        harness.terminals.push_back(application::CommandTerminal{
            .context = application::commandContext(command), .outcome = outcome});
        harness.controller->refreshProjection();
        harness.settle();
    }

    int stage() const {
        return harness.root->property("pendingIssueRestoreStage").toInt();
    }
    QTemporaryDir temporary;
    WorkspaceHarness harness;
    QVariantList urls;
};

TEST(MainQmlContractTests, IssueRestoreOpenFailureCannotRestoreThePreviousSameUrls) {
    IssueRestoreScenario scenario;
    ASSERT_TRUE(scenario.start());
    ASSERT_TRUE(scenario.restore({{QStringLiteral("urls"), scenario.urls}}));
    const auto open = scenario.harness.submitted.back();
    scenario.finish(open, application::CommandOutcome::Failed);
    EXPECT_EQ(scenario.stage(), 0);
    EXPECT_TRUE(scenario.harness.root->property("intentMessage")
                    .toString()
                    .contains(QStringLiteral("恢复失败")));
}

TEST(MainQmlContractTests, IssueRestorePairWaitsForOneMatchingTerminalAndReportsPartialFailure) {
    IssueRestoreScenario scenario;
    ASSERT_TRUE(scenario.start());
    ASSERT_TRUE(scenario.restore({{QStringLiteral("differenceEdge"), 0}}));
    ASSERT_FALSE(scenario.harness.submitted.empty());
    const auto pair = scenario.harness.submitted.back();
    ASSERT_TRUE(std::holds_alternative<application::SetActiveComparisonPairCommand>(pair));
    const auto count = scenario.harness.submitted.size();
    for (int index = 0; index < 3; ++index) {
        ASSERT_TRUE(QMetaObject::invokeMethod(scenario.harness.root.get(), "continueIssueRestore"));
    }
    EXPECT_EQ(scenario.harness.submitted.size(), count);
    EXPECT_EQ(scenario.stage(), 2);
    auto unrelated = application::commandContext(pair);
    unrelated.commandId = domain::CommandId{unrelated.commandId.value() + 100U};
    scenario.harness.terminals.push_back(application::CommandTerminal{
        .context = unrelated, .outcome = application::CommandOutcome::Succeeded});
    scenario.harness.controller->refreshProjection();
    EXPECT_EQ(scenario.stage(), 2);
    scenario.finish(pair, application::CommandOutcome::Failed);
    EXPECT_EQ(scenario.stage(), 0);
    EXPECT_TRUE(scenario.harness.root->property("intentMessage")
                    .toString()
                    .contains(QStringLiteral("部分恢复")));
}

TEST(MainQmlContractTests, IssueRestoreSeekFailureEndsPendingWithoutAnotherStateChange) {
    IssueRestoreScenario scenario;
    ASSERT_TRUE(scenario.start());
    ASSERT_TRUE(scenario.restore({{QStringLiteral("frame"), 42}}));
    const auto seek = scenario.harness.submitted.back();
    ASSERT_TRUE(std::holds_alternative<application::SeekFrameCommand>(seek));
    ASSERT_TRUE(QMetaObject::invokeMethod(scenario.harness.root.get(), "continueIssueRestore"));
    EXPECT_EQ(std::count_if(scenario.harness.submitted.begin(),
                            scenario.harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::SeekFrameCommand>(
                                    command);
                            }),
              1);
    scenario.finish(seek, application::CommandOutcome::Failed);
    EXPECT_EQ(scenario.stage(), 0);
}

TEST(MainQmlContractTests, IssueRestoreRejectsSameUrlsInANewerSessionAndTimesOutMissingTerminals) {
    IssueRestoreScenario scenario;
    ASSERT_TRUE(scenario.start());
    ASSERT_TRUE(scenario.restore({{QStringLiteral("frame"), 42}}));
    scenario.harness.snapshot->sessionEpoch =
        domain::SessionEpoch{scenario.harness.snapshot->sessionEpoch.value() + 1U};
    scenario.harness.controller->refreshProjection();
    scenario.harness.settle();
    EXPECT_EQ(scenario.stage(), 0);
    ASSERT_TRUE(scenario.restore({{QStringLiteral("frame"), 42}}));
    auto* timer =
        scenario.harness.root->findChild<QObject*>(QStringLiteral("issueRestoreDeadline"));
    ASSERT_NE(timer, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(timer, "triggered"));
    EXPECT_EQ(scenario.stage(), 0);
    EXPECT_TRUE(scenario.harness.root->property("intentMessage")
                    .toString()
                    .contains(QStringLiteral("超时")));
}

// The save dialog hands the picked file to the shell. The outcome must be visible (the issue panel
// may be closed or behind another tab), and the controller must refuse a media destination because
// the log is JSON - writing it over footage would replace the material under review with text.
TEST(MainQmlContractTests, IssueLogSaveReportsItsOutcomeAndRefusesMediaTargets) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString videoPath =
        QDir(temporaryDirectory.path()).filePath(QStringLiteral("reviewed.mp4"));
    ASSERT_TRUE(writeTestPng(videoPath));
    const qint64 videoBytes = QFileInfo{videoPath}.size();

    WorkspaceHarness harness;
    harness.withIssueLog = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    const QString logPath = QDir(temporaryDirectory.path()).filePath(QStringLiteral("issues.json"));
    QVariant saved;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "saveIssueLogTo",
        Q_RETURN_ARG(QVariant, saved),
        Q_ARG(QVariant, QVariant::fromValue(QUrl::fromLocalFile(logPath)))));
    EXPECT_TRUE(saved.toBool());
    const QString written = QDir::cleanPath(QDir::fromNativeSeparators(
        QString::fromStdWString(harness.issueRecordRepository.lastSavePath.wstring())));
    EXPECT_EQ(written, QDir::cleanPath(QDir::fromNativeSeparators(logPath)))
        << written.toStdString();
    EXPECT_TRUE(
        harness.root->property("intentMessage").toString().contains(QStringLiteral("已保存")))
        << harness.root->property("intentMessage").toString().toStdString();

    const int savesBeforeRefusal = harness.issueRecordRepository.saveCalls;
    QVariant refused;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(),
        "saveIssueLogTo",
        Q_RETURN_ARG(QVariant, refused),
        Q_ARG(QVariant, QVariant::fromValue(QUrl::fromLocalFile(videoPath)))));
    EXPECT_FALSE(refused.toBool());
    EXPECT_EQ(harness.issueRecordRepository.saveCalls, savesBeforeRefusal)
        << "a media target must be refused before persistence";
    EXPECT_EQ(QFileInfo{videoPath}.size(), videoBytes) << "the media file must be left untouched";
    EXPECT_TRUE(
        harness.root->property("intentMessage").toString().contains(QStringLiteral("媒体文件")))
        << harness.root->property("intentMessage").toString().toStdString();
    harness.window->close();
}

} // namespace dvs::ui
