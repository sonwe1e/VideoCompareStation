#include "MainQmlContractHarness.h"

namespace dvs::ui {

TEST(MainQmlContractTests, DesignTokensGovernKeyControlMetrics) {
    WorkspaceHarness harness;
    harness.shell->setInspectorVisible(true);
    ASSERT_TRUE(harness.create()) << harness.error;

    const auto contentFontPixelSize = [](QQuickItem* item) -> qreal {
        const QVariant content = item->property("contentItem");
        const auto* const text = qobject_cast<const QQuickItem*>(content.value<QObject*>());
        if (text == nullptr) {
            return -1.0;
        }
        return QQmlProperty(const_cast<QQuickItem*>(text), QStringLiteral("font.pixelSize"))
            .read()
            .toReal();
    };

    // Chrome rows share one 36-40 px band: the identity rail (task tabs + source chips, UX-14)
    // is the min bar row, the command bar under it the full bar row.
    auto* const sourceBar =
        harness.root->findChild<QQuickItem*>(QStringLiteral("activeSourceStrip"));
    auto* const compareBar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(sourceBar, nullptr);
    ASSERT_NE(compareBar, nullptr);
    EXPECT_EQ(sourceBar->height(), 36.0);
    EXPECT_EQ(compareBar->height(), 40.0);

    // Common controls sit on the 32 px hit-area token with 14 px body labels.
    auto* const sideModeButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("sideModeButton"));
    auto* const diffModeButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("diffModeButton"));
    auto* const focusButton = findItemByName(compareBar, QStringLiteral("canvasFocusAButton"));
    ASSERT_NE(sideModeButton, nullptr);
    ASSERT_NE(diffModeButton, nullptr);
    ASSERT_NE(focusButton, nullptr);
    EXPECT_EQ(sideModeButton->height(), 32.0);
    EXPECT_EQ(diffModeButton->height(), 32.0);
    EXPECT_EQ(focusButton->height(), 32.0);
    EXPECT_EQ(contentFontPixelSize(sideModeButton), 14.0);
    EXPECT_EQ(contentFontPixelSize(diffModeButton), 14.0);

    auto* const overflowButton =
        findItemByName(sourceBar, QStringLiteral("sourceOverflowButton-0"));
    EXPECT_EQ(overflowButton, nullptr) << "source operations use the filename context menu";

    // The source chip body is itself the direct-look hit area, so it keeps the full 32 px band.
    auto* const sourceChip = findItemByName(sourceBar, QStringLiteral("sourceChip-0"));
    ASSERT_NE(sourceChip, nullptr);
    EXPECT_EQ(sourceChip->height(), 32.0);

    // The transport: the main play button sits in its own 40-44 band, the range chips on the
    // common 32 px hit area.
    auto* const playbackButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("playbackButton"));
    ASSERT_NE(playbackButton, nullptr);
    EXPECT_GE(playbackButton->height(), 40.0);
    EXPECT_LE(playbackButton->height(), 44.0);
    auto* const markInChip =
        harness.root->findChild<QQuickItem*>(QStringLiteral("transportMarkInButton"));
    ASSERT_NE(markInChip, nullptr);
    EXPECT_EQ(markInChip->height(), 32.0);

    // Status surfaces: the diagnostic rail and the stage overlay carry readable conclusions,
    // so neither may drop to the decorative 10 px token.
    auto* const statusText =
        harness.root->findChild<QQuickItem*>(QStringLiteral("playbackStatusText"));
    ASSERT_NE(statusText, nullptr);
    EXPECT_EQ(QQmlProperty(statusText, QStringLiteral("font.pixelSize")).read().toReal(), 12.0);
    auto* const statusHint =
        harness.root->findChild<QQuickItem*>(QStringLiteral("playbackStatusHint"));
    ASSERT_NE(statusHint, nullptr);
    EXPECT_EQ(QQmlProperty(statusHint, QStringLiteral("font.pixelSize")).read().toReal(), 12.0);
}

// E04 walk-rate completion (plan §4): the long-press step walk defaults to real time with the
// optional 0.5x/2x steps. The 连帧 combo mirrors the controller projection and its selection
// reaches the same controller the jog keys drive — without submitting a single playback
// command, because changing the walk pace is input pacing, not a media request.
TEST(MainQmlContractTests, JogRateSelectorMirrorsAndReachesTheController) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const transportBar = harness.root->findChild<QQuickItem*>(QStringLiteral("transportBar"));
    auto* const jogRateCombo = harness.root->findChild<QQuickItem*>(QStringLiteral("jogRateCombo"));
    ASSERT_NE(transportBar, nullptr);
    ASSERT_NE(jogRateCombo, nullptr);

    // Default projection: real time, and the combo elects the middle ladder slot.
    EXPECT_DOUBLE_EQ(harness.controller->jogRate(), 1.0);
    EXPECT_DOUBLE_EQ(transportBar->property("jogRate").toDouble(), 1.0);
    EXPECT_EQ(jogRateCombo->property("currentIndex").toInt(), 1);
    harness.submitted.clear();

    // 2x: activation lands on the controller and comes back as the mirrored projection — the
    // notify path, not just a local combo index change.
    ASSERT_TRUE(QMetaObject::invokeMethod(jogRateCombo, "activated", Q_ARG(int, 2)));
    harness.settle();
    EXPECT_DOUBLE_EQ(harness.controller->jogRate(), 2.0);
    EXPECT_DOUBLE_EQ(transportBar->property("jogRate").toDouble(), 2.0);
    EXPECT_EQ(jogRateCombo->property("currentIndex").toInt(), 2);

    // 0.5x: the low option selects and mirrors through the same path.
    ASSERT_TRUE(QMetaObject::invokeMethod(jogRateCombo, "activated", Q_ARG(int, 0)));
    harness.settle();
    EXPECT_DOUBLE_EQ(harness.controller->jogRate(), 0.5);
    EXPECT_DOUBLE_EQ(transportBar->property("jogRate").toDouble(), 0.5);
    EXPECT_EQ(jogRateCombo->property("currentIndex").toInt(), 0);

    // Walk pace is an input-layer dial: no command may be submitted by changing it.
    EXPECT_TRUE(harness.submitted.empty());
}

// U02: GT, the current comparison pair and the direct look must never be colour-only. Each
// role keeps a text label next to its hue: the chip prints 参考 / 直看 tags, the focus button
// prints 看 X plus a GT badge on the reference slot, and the pair combo names both files.
// Dropping any label would leave a hue-only state this test rejects.
TEST(MainQmlContractTests, RoleStatesCarryLabelsNotColourAlone) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    auto* const sourceBar =
        harness.root->findChild<QQuickItem*>(QStringLiteral("activeSourceStrip"));
    auto* const compareBar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(sourceBar, nullptr);
    ASSERT_NE(compareBar, nullptr);

    // No reference identified yet: no 参考 tag, no GT badge.
    auto* const referenceTag = findItemByName(sourceBar, QStringLiteral("sourceReferenceTag-0"));
    auto* const focusA = findItemByName(compareBar, QStringLiteral("canvasFocusAButton"));
    ASSERT_NE(referenceTag, nullptr);
    ASSERT_NE(focusA, nullptr);
    EXPECT_FALSE(referenceTag->isVisible());
    EXPECT_FALSE(focusA->property("referenceBadge").toBool());

    // Identifying the GT on slot 0 raises the text label on the chip and the GT badge on the
    // focus button - the colour never has to carry the role alone.
    identifyReferenceSlot(harness.snapshot, 0);
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(referenceTag->isVisible())
        << "the reference chip must carry the 参考 text tag, not just its hue";
    EXPECT_EQ(referenceTag->property("text").toString(), QStringLiteral("参考"));
    EXPECT_TRUE(focusA->property("referenceBadge").toBool());
    EXPECT_GT(focusA->width(),
              findItemByName(compareBar, QStringLiteral("canvasFocusBButton"))->width())
        << "the GT badge widens the focus button so the label cannot be clipped away";

    // Direct look raises the 直看 tag on the focused chip, beside its accent colour.
    const QStringList identities = harness.shell->activeSourceIdentities();
    ASSERT_EQ(identities.size(), 2);
    ASSERT_TRUE(harness.shell->requestCanvasFocus(
        static_cast<int>(ReviewShellController::CanvasFocusSourceSlot), 1));
    harness.settle();
    auto* const directLookTag = findItemByName(sourceBar, QStringLiteral("sourceDirectLookTag-1"));
    ASSERT_NE(directLookTag, nullptr);
    EXPECT_TRUE(directLookTag->isVisible())
        << "the focused chip must carry the 直看 text tag, not just its hue";
    EXPECT_EQ(directLookTag->property("text").toString(), QStringLiteral("直看"));

    // The current comparison pair is named by the two real files, never by hue or the
    // slot letters alone: the two-source single pair button stays lit and carries the
    // real pairLabel on its accessible name (V02).
    auto* const pairEdge0 = findItemByName(compareBar, QStringLiteral("pairEdgeButton-0"));
    ASSERT_NE(pairEdge0, nullptr);
    EXPECT_TRUE(pairEdge0->isVisible());
    EXPECT_TRUE(pairEdge0->property("checked").toBool());
    const QVariantList edgeList = harness.root->property("differenceEdges").toList();
    ASSERT_FALSE(edgeList.isEmpty());
    const QString firstPairLabel =
        edgeList.first().toMap().value(QStringLiteral("pairLabel")).toString();
    EXPECT_FALSE(firstPairLabel.isEmpty())
        << "the pair selector must name the two compared files as text";
    EXPECT_EQ(QQmlProperty(pairEdge0, QStringLiteral("Accessible.name"), qmlContext(pairEdge0))
                  .read()
                  .toString(),
              firstPairLabel);
}

// U01: the docked/drawer reflow reads the canvas width left after the panels that actually
// consume stage width, not the raw window width. The 600 px guard is the protection line: an
// inspector that would push the canvas under it goes to the drawer, and a drag of either
// panel can never leave its token band.
TEST(MainQmlContractTests, CanvasGuardDrivesInspectorDockingAndPanelClamps) {
    WorkspaceHarness harness;
    harness.shell->setInspectorVisible(true);
    ASSERT_TRUE(harness.create()) << harness.error;
    // Stay hidden: a shown window clamps to the 960 px minimum width and the sub-960
    // reflow cases below could never run (the same reason DrawerScrim hides while resizing).
    harness.settle();

    auto* const inspector = harness.root->findChild<QQuickItem*>(QStringLiteral("tabbedInspector"));
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(inspector, nullptr);
    ASSERT_NE(viewport, nullptr);
    QQuickItem* const layoutRoot = inspector->parentItem();
    ASSERT_NE(layoutRoot, nullptr);

    const auto processLayout = [&harness, layoutRoot] {
        for (int iteration = 0; iteration < 8; ++iteration) {
            QCoreApplication::processEvents();
        }
        layoutRoot->setSize(QSizeF{static_cast<qreal>(harness.window->width()),
                                   static_cast<qreal>(harness.window->height())});
    };

    // 1280 window: 1252 canvas after margins, docking 288 keeps 964 >= 600.
    EXPECT_TRUE(harness.root->property("inspectorDocked").toBool());
    EXPECT_FALSE(harness.root->property("drawerMode").toBool());
    EXPECT_DOUBLE_EQ(inspector->width(), 288.0);
    EXPECT_GE(viewport->width(), 600.0) << "a docked inspector must leave the canvas its guard";

    // Over/under drags clamp to the panel band edges, and the live width follows.
    harness.root->setProperty("inspectorPanelWidth", 999.0);
    processLayout();
    EXPECT_DOUBLE_EQ(inspector->width(), 320.0);
    harness.root->setProperty("inspectorPanelWidth", 100.0);
    processLayout();
    EXPECT_DOUBLE_EQ(inspector->width(), 260.0);
    harness.root->setProperty("inspectorPanelWidth", 288.0);
    processLayout();
    EXPECT_DOUBLE_EQ(inspector->width(), 288.0);

    // 960 window still docks: 932 - 288 = 644 >= 600. (The retired <1120 window-width rule
    // would have gone to the drawer here even though the canvas keeps its guard.)
    harness.window->resize(960, 640);
    processLayout();
    EXPECT_TRUE(harness.root->property("inspectorDocked").toBool())
        << "960 px with no sidebar leaves 644 px of canvas; docking is correct";
    EXPECT_FALSE(harness.root->property("drawerMode").toBool())
        << "the drawer decision must read the guard, not the raw window width";
    EXPECT_GE(viewport->width(), 600.0);

    // 900 window: 872 - 288 = 584 < 600, so the inspector reflows to the drawer and the
    // canvas spans the full stage width again.
    harness.window->resize(900, 640);
    processLayout();
    EXPECT_FALSE(harness.root->property("inspectorDocked").toBool());
    EXPECT_TRUE(harness.root->property("drawerMode").toBool());
    EXPECT_GE(viewport->width(), 600.0) << "the drawer must not squeeze the canvas";

    // Widening restores the docked arrangement without any preference changing hands.
    harness.window->resize(1280, 800);
    processLayout();
    EXPECT_TRUE(harness.root->property("inspectorDocked").toBool());
    EXPECT_DOUBLE_EQ(inspector->width(), 288.0);
}

// The file sidebar keeps its fixed width and yields to the canvas guard on small screens.
TEST(MainQmlContractTests, FileSidebarKeepsFixedWidthAndYieldsToTheCanvasGuard) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::vector<std::filesystem::path> sources;
    for (const auto* name : {"take-01.mp4", "take-02.mp4"}) {
        QFile file{directory.filePath(QString::fromLatin1(name))};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(file.write("frame"), 5);
        sources.emplace_back(file.fileName().toStdWString());
    }
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, sources, rate.value(), 120, 400'000));
    harness.snapshot->displayedFrame = domain::FrameId{0};
    ASSERT_TRUE(harness.create()) << harness.error;
    const auto evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        ASSERT_TRUE(QDir{}.mkpath(evidence));
    }
    harness.window->setFlag(Qt::FramelessWindowHint, true);
    harness.window->setMinimumSize({0, 0});
    harness.window->show();
    ASSERT_TRUE(harness.videoFolder.loadFolder(QUrl::fromLocalFile(directory.path())));
    ASSERT_TRUE(harness.waitUntil([&] { return !harness.videoFolder.scanning(); }));
    ASSERT_EQ(harness.videoFolder.rowCount(), 2);
    harness.settle();

    auto* const loader =
        harness.root->findChild<QQuickItem*>(QStringLiteral("videoFolderSidebarLoader"));
    ASSERT_NE(loader, nullptr);
    // QQuickLoader has no public C++ header in this Qt, so the loaded panel is read through
    // the object property system instead.
    const auto sidebarWidth = [loader]() -> qreal {
        const auto* const panel =
            qobject_cast<const QQuickItem*>(loader->property("item").value<QObject*>());
        return panel != nullptr ? panel->width() : -1.0;
    };

    const auto processLayout = [&harness] {
        for (int iteration = 0; iteration < 8; ++iteration) {
            QCoreApplication::processEvents();
        }
    };

    harness.root->setProperty("videoFolderSidebarVisible", true);
    processLayout();
    ASSERT_TRUE(loader->property("active").toBool());
    ASSERT_NE(loader->property("item").value<QObject*>(), nullptr);
    EXPECT_DOUBLE_EQ(sidebarWidth(), 232.0) << "default sidebar width is the 232 token";

    // Width is fixed, including when a previous client attempts to set the old preference.
    EXPECT_FALSE(harness.root->setProperty("videoFolderSidebarWidth", 999.0));
    processLayout();
    EXPECT_DOUBLE_EQ(sidebarWidth(), 232.0);
    EXPECT_EQ(harness.root->findChild<QQuickItem*>(QStringLiteral("videoFolderSidebarSplitter")),
              nullptr);
    auto* const folder = harness.root->findChild<QQuickItem*>(QStringLiteral("videoFolderTab"));
    auto* const recent = harness.root->findChild<QQuickItem*>(QStringLiteral("videoRecentTab"));
    auto* const choose =
        harness.root->findChild<QQuickItem*>(QStringLiteral("videoFolderChooseButton"));
    auto* const refresh =
        harness.root->findChild<QQuickItem*>(QStringLiteral("videoFolderRefreshButton"));
    ASSERT_NE(folder, nullptr);
    ASSERT_NE(recent, nullptr);
    ASSERT_NE(choose, nullptr);
    ASSERT_NE(refresh, nullptr);
    EXPECT_DOUBLE_EQ(folder->width(), recent->width());
    EXPECT_DOUBLE_EQ(choose->width(), refresh->width());
    EXPECT_DOUBLE_EQ(folder->y(), recent->y());
    EXPECT_DOUBLE_EQ(choose->y(), refresh->y());
    EXPECT_GT(choose->y(), folder->y());

    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(viewport, nullptr);
    const auto resize = [&](const QSize size) {
        harness.window->resize(size);
        // ApplicationWindow positions its content below the menu. Setting the content item
        // to the full window height would push its bottom row past the client area.
        ASSERT_TRUE(harness.waitUntil([&] {
            return harness.window->size() == size && loader->parentItem()->width() == size.width();
        }));
        processLayout();
    };
    const auto capture = [&](const QString& name) {
        if (!evidence.isEmpty()) {
            harness.settleAnimations();
            ASSERT_TRUE(harness.window->grabWindow().save(QDir{evidence}.filePath(name)));
        }
    };
    resize({800, 480});
    capture(QStringLiteral("video-file-sidebar-800.png"));
    auto* const range = harness.root->findChild<QQuickItem*>(QStringLiteral("transportRangeRow"));
    ASSERT_NE(range, nullptr);
    EXPECT_LE(range->mapToScene({0, range->height()}).y(), harness.window->height());
    EXPECT_GE(viewport->width(), 600.0) << "docking a file panel must preserve the canvas guard";
    EXPECT_FALSE(loader->property("active").toBool());
    EXPECT_TRUE(harness.root->property("videoFolderSidebarVisible").toBool());

    resize({620, 480});
    EXPECT_FALSE(loader->property("active").toBool())
        << "the sidebar must yield when it would push the canvas under the guard";
    EXPECT_TRUE(harness.root->property("videoFolderSidebarVisible").toBool())
        << "suppression is temporary; the user's visible flag is untouched";

    // 28 px canvas margins + 254 px dock + 600 px canvas makes 882 the first dockable width.
    for (const int width : {881, 882, 883}) {
        resize({width, 640});
        EXPECT_EQ(loader->property("active").toBool(), width >= 882) << width;
        EXPECT_GE(viewport->width(), 600.0) << width;
    }
    // Widening past the guard brings the sidebar back by itself.
    resize({960, 640});
    capture(QStringLiteral("video-file-sidebar-960.png"));
    EXPECT_TRUE(loader->property("active").toBool());
    EXPECT_DOUBLE_EQ(sidebarWidth(), 232.0);
    EXPECT_GE(viewport->width(), 600.0);

    // Opening the file list from View at the small-screen floor gives its rows the whole
    // stage height without squeezing either compared frame. The two drawers yield to each
    // other. A committed file selection returns directly to the canvas.
    resize({800, 480});
    auto* const toggle =
        harness.root->findChild<QObject*>(QStringLiteral("toggleVideoFolderMenuItem"));
    ASSERT_NE(toggle, nullptr);
    harness.shell->setInspectorVisible(true);
    processLayout();
    ASSERT_TRUE(harness.root->property("drawerMode").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(toggle, "triggered"));
    processLayout();
    ASSERT_TRUE(loader->property("active").toBool());
    EXPECT_FALSE(harness.shell->inspectorVisible());
    EXPECT_DOUBLE_EQ(viewport->width(), 772.0);
    auto* const panel = qobject_cast<QQuickItem*>(loader->property("item").value<QObject*>());
    ASSERT_NE(panel, nullptr);
    auto* const list = panel->findChild<QQuickItem*>(QStringLiteral("videoFolderFileList"));
    ASSERT_NE(list, nullptr);
    ASSERT_TRUE(harness.waitUntil([&] { return list->isVisible() && list->height() >= 84.0; }))
        << "both 42 px rows must fit in the active drawer, actual height " << list->height();
    capture(QStringLiteral("video-file-drawer-800.png"));
    harness.shell->setInspectorVisible(true);
    processLayout();
    EXPECT_FALSE(loader->property("active").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(toggle, "triggered"));
    processLayout();
    auto* const forward = harness.root->findChild<QQuickItem*>(QStringLiteral("nextSecondButton"));
    ASSERT_NE(forward, nullptr);
    ASSERT_TRUE(forward->isVisible());
    ASSERT_TRUE(forward->isEnabled());
    const auto forwardPoint = forward->mapToScene(forward->boundingRect().center());
    ASSERT_GT(forwardPoint.x(), loader->mapToScene({loader->width(), 0}).x());
    harness.submitted.clear();
    sendMousePress(*harness.window, forwardPoint);
    sendMouseRelease(*harness.window, forwardPoint);
    EXPECT_FALSE(loader->property("active").toBool());
    EXPECT_TRUE(harness.submitted.empty()) << "the scrim must consume the transport click";

    ASSERT_TRUE(QMetaObject::invokeMethod(toggle, "triggered"));
    auto* const sidebar = qobject_cast<QQuickItem*>(loader->property("item").value<QObject*>());
    ASSERT_NE(sidebar, nullptr);
    auto* const next = sidebar->findChild<QQuickItem*>(QStringLiteral("videoFolderNext"));
    ASSERT_NE(next, nullptr);
    ASSERT_TRUE(next->isEnabled());
    ASSERT_TRUE(harness.waitUntil([&] {
        return next->isVisible() && next->mapToScene(next->boundingRect().center()).y() >
                                        forward->mapToScene({0, 0}).y();
    }));
    const auto nextPoint = next->mapToScene(next->boundingRect().center());
    sendMousePress(*harness.window, nextPoint);
    sendMouseRelease(*harness.window, nextPoint);
    ASSERT_FALSE(harness.submitted.empty());
    const auto* const open = std::get_if<application::OpenComparisonCommand>(&harness.submitted[0]);
    ASSERT_NE(open, nullptr);
    ASSERT_EQ(open->sources.size(), 1U);
    ASSERT_EQ(open->sources.front().path, sources.front());
    harness.snapshot->sessionId = open->context.sessionId;
    harness.snapshot->sessionEpoch = open->context.sessionEpoch;
    ASSERT_TRUE(succeedPendingVideoOpen(harness, {sources.front()}));
    EXPECT_EQ(harness.videoFolder.currentRow(), 0);
    EXPECT_FALSE(loader->property("active").toBool());
    EXPECT_DOUBLE_EQ(viewport->width(), 772.0);
}

// U03: the five stage states are mutually exclusive and each drives exactly its own surface.
// The scenarios run through the real controller over a validated comparison (submitting
// commands, delivering terminals, mutating the snapshot) so the derived stageStateId and the
// on-screen surfaces are checked against each other, not against a mock of themselves.
TEST(MainQmlContractTests, StageStatesAreMutuallyExclusiveAndDriveTheRightSurface) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("stage-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("stage-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("stage-source", 12), 0);
    }

    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        100,
        400'000));
    // The helper clears and rebuilds sources/presentedSources with exact matches.
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const overlay = harness.root->findChild<QQuickItem*>(QStringLiteral("statusOverlay"));
    auto* const banner = harness.root->findChild<QQuickItem*>(QStringLiteral("frameErrorBanner"));
    ASSERT_NE(overlay, nullptr);
    ASSERT_NE(banner, nullptr);

    const auto stateIs = [&harness](const char* expected) {
        return harness.root->property("stageStateId").toString() == QLatin1String(expected);
    };

    // ready: frame presented, nothing pending, nothing failed.
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(harness.root->property("stageStateId").toString(), QStringLiteral("ready"));

    // empty: no sources at all - the drop-hint overlay owns the stage. The whole snapshot
    // moves to a consistent kEmpty (frame count, timeline, frame id all cleared), exactly
    // how the composition root publishes a closed session - an inconsistent snapshot would
    // fail the controller closed and read as a graphics failure instead.
    const std::vector<application::SessionSourceView> savedSources = harness.snapshot->sources;
    const std::vector<application::PresentedSourceState> savedPresented =
        harness.snapshot->presentedSources;
    const auto savedComparison = harness.snapshot->validatedComparison;
    const auto savedTimeline = harness.snapshot->canonicalTimeline;
    const auto savedFrameCount = harness.snapshot->canonicalFrameCount;
    harness.snapshot->sources.clear();
    harness.snapshot->presentedSources.clear();
    harness.snapshot->validatedComparison.reset();
    harness.snapshot->canonicalTimeline.reset();
    harness.snapshot->canonicalFrameCount = 0U;
    harness.snapshot->sessionState = domain::SessionState::kEmpty;
    harness.snapshot->displayedFrame.reset();
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(harness.root->property("stageStateId").toString(), QStringLiteral("empty"));
    auto* const emptyView = harness.root->findChild<QQuickItem*>(QStringLiteral("emptyReviewView"));
    ASSERT_NE(emptyView, nullptr);
    EXPECT_TRUE(emptyView->isVisible()) << "first blank shows the drop-card entry points";
    EXPECT_FALSE(overlay->isVisible()) << "nothing has failed and nothing is loading";
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(viewport, nullptr);
    EXPECT_FALSE(viewport->property("chromeVisible").toBool());

    // waitingFrame: the old picture stays while the next frame is on its way. A pending
    // navigation raises framePending; after the short debounce the waiting state shows
    // while the old frame remains unmasked.
    harness.snapshot->displayedFrame = domain::FrameId{41};
    harness.snapshot->sources = savedSources;
    harness.snapshot->presentedSources = savedPresented;
    harness.snapshot->validatedComparison = savedComparison;
    harness.snapshot->canonicalTimeline = savedTimeline;
    harness.snapshot->canonicalFrameCount = savedFrameCount;
    harness.snapshot->sessionState = domain::SessionState::kReady;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(harness.controller->seekFrame(42));
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.root->property("stageStateId").toString() == QLatin1String("waitingFrame");
    })) << "a pending navigation over a kept frame must read as waitingFrame, not be masked";
    EXPECT_FALSE(overlay->isVisible()) << "a kept picture must not be masked by a full overlay";
    EXPECT_FALSE(emptyView->isVisible());

    // opening: a new task is opening and there is no old picture - the open command holds
    // busy while the coordinator publishes a kLoading snapshot (no frame, no presentation).
    const QUrl openUrlA = QUrl::fromLocalFile(pathA);
    const QUrl openUrlB = QUrl::fromLocalFile(pathB);
    EXPECT_TRUE(harness.controller->openSources(
        {QVariant::fromValue(openUrlA), QVariant::fromValue(openUrlB)}, 0));
    harness.snapshot->sessionState = domain::SessionState::kLoading;
    harness.snapshot->displayedFrame.reset();
    harness.snapshot->presentedSources.clear();
    harness.snapshot->validatedComparison.reset();
    harness.snapshot->canonicalTimeline.reset();
    harness.snapshot->canonicalFrameCount = 0U;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(harness.controller->busy());
    EXPECT_TRUE(stateIs("opening")) << "busy with no old picture is the opening state";
    EXPECT_TRUE(overlay->isVisible()) << "opening shows the busy overlay";
    EXPECT_FALSE(emptyView->isVisible());

    // openFailed: restore the presented session, deliver the terminal (clear busy), then
    // fail with the old frame kept - the banner explains the failure while the old session
    // survives behind it.
    harness.snapshot->sessionState = domain::SessionState::kReady;
    harness.snapshot->displayedFrame = domain::FrameId{41};
    harness.snapshot->presentedSources = savedPresented;
    harness.snapshot->validatedComparison = savedComparison;
    harness.snapshot->canonicalTimeline = savedTimeline;
    harness.snapshot->canonicalFrameCount = savedFrameCount;
    // Retire every outstanding command (the navigation and the open) so the failure state
    // is not masked by a lingering wait.
    for (const application::PlaybackCommand& command : harness.submitted) {
        harness.terminals.push_back(application::CommandTerminal{
            .context = application::commandContext(command),
            .outcome = application::CommandOutcome::Succeeded,
        });
    }
    harness.snapshot->lastError = domain::MediaError{
        .source = domain::SourceId{0U},
        .userMessageKey = "media-open-failed",
        .technicalDetail = "u03-stage-test",
    };
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(stateIs("openFailed")) << "an error over a kept frame is still openFailed";
    EXPECT_TRUE(banner->isVisible()) << "the failure keeps the old session and explains itself";
    EXPECT_FALSE(overlay->isVisible());
    EXPECT_FALSE(emptyView->isVisible());

    // missingFrame: error cleared, one source's frame missing for the shown frame.
    harness.snapshot->lastError.reset();
    harness.snapshot->presentedSources.front().matchKind = application::FrameMatchKind::Missing;
    harness.snapshot->presentedSources.front().sourceFrameId.reset();
    harness.snapshot->presentedSources.front().missingReason =
        application::MissingReason::AlignmentGap;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(stateIs("missingFrame"));
    EXPECT_FALSE(banner->isVisible());
    EXPECT_FALSE(overlay->isVisible())
        << "missingFrame speaks through the pair-dependent unavailable banner only";
}

// U03 information layering and user-action terminology: a single ordinary video hides the
// comparison pair and the GT role entirely; a comparison session shows them. The transport
// speaks "原速播放", the pending pill distinguishes reverse-walk preparation, and the
// presentation status is translated with the raw value kept one hover away.
TEST(MainQmlContractTests, TerminologySpeaksUserActionsAndLayeringFollowsTheTask) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    // Two sources: the compare bar, the pair selector and the strip are part of the task.
    auto* const compareBar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    auto* const sourceBar =
        harness.root->findChild<QQuickItem*>(QStringLiteral("activeSourceStrip"));
    ASSERT_NE(compareBar, nullptr);
    ASSERT_NE(sourceBar, nullptr);
    EXPECT_TRUE(compareBar->isVisible());
    EXPECT_TRUE(sourceBar->isVisible());
    // Two sources name their one pair: the single resident button stays lit and its
    // accessible name is the two real files (the pairLabel role), never the bare slot
    // letters (V02).
    auto* const pairEdge0 = findItemByName(compareBar, QStringLiteral("pairEdgeButton-0"));
    ASSERT_NE(pairEdge0, nullptr);
    EXPECT_TRUE(pairEdge0->isVisible()) << visibleChainText(pairEdge0);
    const QVariantList edgeList = harness.root->property("differenceEdges").toList();
    ASSERT_FALSE(edgeList.isEmpty());
    EXPECT_EQ(QQmlProperty(pairEdge0, QStringLiteral("Accessible.name"), qmlContext(pairEdge0))
                  .read()
                  .toString(),
              edgeList.first().toMap().value(QStringLiteral("pairLabel")).toString());

    // A single ordinary video: the comparison pair and the GT role chrome disappear.
    auto single = domain::ComparisonValidator::validate(std::vector<domain::ComparisonSource>{
        domain::ComparisonSource{
            .id = domain::SourceId{0U},
            .role = domain::ComparisonRole::kReference,
            .descriptor =
                domain::MediaDescriptor{
                    .normalizedPath = std::filesystem::path{L"u03-single.mp4"},
                    .extent = domain::MediaExtent{.width = 1'920U, .height = 1'080U},
                    .frameRate = domain::RationalRate::create(30, 1).value(),
                    .frameCount = domain::FrameCountInfo{.value = 12},
                    .duration = domain::MediaTime{400'000},
                    .codecId = "h264",
                    .pixelFormatId = "nv12",
                    .bitDepth = 8U,
                    .timingConfidence = domain::TimingConfidence::kVerifiedCfr,
                },
            .displayName = "Single",
        },
    });
    ASSERT_TRUE(single);
    harness.snapshot->validatedComparison =
        std::make_shared<const domain::ValidatedComparisonSet>(std::move(single).value().set);
    harness.snapshot->sources.resize(1);
    harness.snapshot->presentedSources.resize(1);
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_EQ(harness.controller->sourceCount(), 1);
    EXPECT_TRUE(compareBar->isVisible())
        << "a single video keeps the comparison tasks on screen, disabled, so the product's "
           "purpose is visible before a second file exists";
    EXPECT_TRUE(sourceBar->isVisible());
    // The pair selector retires with the second source: no edges, no buttons.
    EXPECT_EQ(findItemByName(compareBar, QStringLiteral("pairEdgeButton-0")), nullptr)
        << "a single video has no comparison pair to select";

    // The transport names the user action, not the continuity policy enum.
    EXPECT_EQ(harness.root->property("playbackModeLabel").toString(), QStringLiteral("流畅优先"));

    // The presentation-status translation maps every unconfirmed calibre to the same
    // user-facing sentence while other calibres keep their meaning; the waiting pill names
    // reverse-walk preparation and defaults to the plain fetch.
    auto* const catalog = harness.root->findChild<QObject*>(QStringLiteral("reviewMessageCatalog"));
    ASSERT_NE(catalog, nullptr);
    const auto presentationText = [&catalog](const QString& raw) {
        QVariant result;
        QMetaObject::invokeMethod(catalog,
                                  "presentationStatusText",
                                  Q_RETURN_ARG(QVariant, result),
                                  Q_ARG(QVariant, QVariant{raw}));
        return result.toString();
    };
    EXPECT_EQ(harness.root->property("framePendingLabel").toString(),
              QStringLiteral("正在获取最新帧…"));
    const auto framePendingText = [&catalog](const QVariant& active, const QVariant& direction) {
        QVariant result;
        QMetaObject::invokeMethod(catalog,
                                  "framePendingText",
                                  Q_RETURN_ARG(QVariant, result),
                                  Q_ARG(QVariant, active),
                                  Q_ARG(QVariant, direction));
        return result.toString();
    };
    EXPECT_EQ(framePendingText(QVariant{true}, QVariant{-1}), QStringLiteral("正在准备反向帧…"));
    EXPECT_EQ(framePendingText(QVariant{true}, QVariant{1}), QStringLiteral("正在获取最新帧…"));
    EXPECT_EQ(framePendingText(QVariant{false}, QVariant{-1}), QStringLiteral("正在获取最新帧…"));
    EXPECT_EQ(presentationText(QStringLiteral("未确认 (未探测)")),
              QStringLiteral("尚未确认系统呈现"));
    EXPECT_EQ(presentationText(QStringLiteral("未知 (未确认)")),
              QStringLiteral("尚未确认系统呈现"));
    EXPECT_EQ(presentationText(QStringLiteral("可用 (Flip Model)")),
              QStringLiteral("已确认系统呈现"));
    EXPECT_EQ(presentationText(QStringLiteral("不支持 (需 Flip 模型)")),
              QStringLiteral("系统呈现不可用"));
    EXPECT_EQ(presentationText(QStringLiteral("")), QStringLiteral("—"));
}

} // namespace dvs::ui
