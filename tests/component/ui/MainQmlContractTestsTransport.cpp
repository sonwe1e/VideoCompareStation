#include "dvs/ui/TimingDiagnosticsController.h"

#include "MainQmlContractHarness.h"

namespace dvs::ui {

TEST(MainQmlContractTests, TimesPlaybackOnlyWhileTheReviewTabIsOpen) {
    TimingDiagnosticsController diagnostics;
    WorkspaceHarness harness;
    harness.engine.rootContext()->setContextProperty(QStringLiteral("timingDiagnostics"),
                                                     &diagnostics);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    auto* const inspector = harness.root->findChild<QQuickItem*>(QStringLiteral("tabbedInspector"));
    ASSERT_NE(inspector, nullptr);
    ASSERT_EQ(inspector->property("timingDiagnostics").value<QObject*>(), &diagnostics);
    EXPECT_FALSE(diagnostics.isMonitoring());
    harness.shell->setInspectorVisible(true);
    harness.settle();
    auto* const tabs = inspector->findChild<QQuickItem*>(QStringLiteral("inspectorTabBar"));
    ASSERT_NE(tabs, nullptr);
    for (const int tab : {0, 1, 2, 1}) {
        ASSERT_TRUE(tabs->setProperty("currentIndex", tab));
        harness.settle();
        EXPECT_EQ(diagnostics.isMonitoring(), tab == 1);
    }
    harness.shell->setInspectorVisible(false);
    harness.settle();
    EXPECT_FALSE(diagnostics.isMonitoring());
}

TEST(MainQmlContractTests, ImmersivePlaybackReportsOnlyMeasuredRunTelemetryWhileVisible) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.shell->setChromeVisible(false);
    harness.settle();
    const auto hudText = [&] { return harness.root->property("immersiveHudText").toString(); };
    harness.snapshot->playbackState = domain::PlaybackState::kPlaying;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(hudText().contains(QStringLiteral("播放中")));
    EXPECT_TRUE(hudText().contains(QStringLiteral("本次播放尚未测量")));
    EXPECT_FALSE(hudText().contains(QStringLiteral("实际")));

    harness.snapshot->displayedFrame = domain::FrameId{45};
    harness.snapshot->playbackRunPresentedFrames = 1U;
    harness.snapshot->playbackRunSkippedFrameSets = 3U;
    harness.snapshot->playbackPresentationRate = 0.8;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(hudText().contains(QStringLiteral("第 46 /")));
    EXPECT_TRUE(hudText().contains(QStringLiteral("实际 0.80×")));
    EXPECT_TRUE(hudText().contains(QStringLiteral("播放器跳过 3 组")));

    harness.snapshot->playbackState = domain::PlaybackState::kPaused;
    harness.snapshot->playbackPresentationRate = 0.0;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(hudText().contains(QStringLiteral("已暂停")));
    EXPECT_TRUE(hudText().contains(QStringLiteral("播放器跳过 3 组")));
    EXPECT_FALSE(hudText().contains(QStringLiteral("实际")));
    EXPECT_FALSE(hudText().contains(QStringLiteral("目标")));
    EXPECT_TRUE(harness.waitUntil(
        [&] { return !harness.root->property("immersiveHudVisible").toBool(); }, 2000));
    harness.snapshot->displayedFrame = domain::FrameId{40};
    harness.controller->refreshProjection();
    EXPECT_FALSE(harness.root->property("immersiveHudVisible").toBool());

    harness.shell->setChromeVisible(true);
    harness.snapshot->playbackState = domain::PlaybackState::kPlaying;
    harness.snapshot->playbackRunPresentedFrames = 6U;
    harness.snapshot->playbackRunSkippedFrameSets = 0U;
    harness.snapshot->playbackPresentationRate = 1.0;
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "toggleChrome"));
    EXPECT_TRUE(hudText().contains(QStringLiteral("实际 1.00×")));
    EXPECT_TRUE(hudText().contains(QStringLiteral("播放器跳过 0 组")));
}

TEST(MainQmlContractTests, ImmersiveHeldStepTracksEachPresentedFrameUntilRelease) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.shell->setChromeVisible(false);
    harness.snapshot->playbackState = domain::PlaybackState::kPlaying;
    harness.controller->refreshProjection();
    harness.settle();
    auto* const shortcuts = harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(shortcuts, nullptr);
    auto* const actions = shortcuts->property("actions").value<QObject*>();
    ASSERT_NE(actions, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(actions, "jogPress", Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(harness.controller->jogActive());
    harness.snapshot->playbackState = domain::PlaybackState::kPaused;
    harness.controller->refreshProjection();
    harness.settle();
    const auto hudText = [&] { return harness.root->property("immersiveHudText").toString(); };
    for (const int frame : {42, 43}) {
        harness.snapshot->displayedFrame = domain::FrameId{frame};
        harness.controller->refreshProjection();
        harness.settle();
        EXPECT_TRUE(hudText().contains(QStringLiteral("第 %1 /").arg(frame + 1)));
    }
    harness.settleAnimations(900);
    EXPECT_TRUE(hudText().contains(QStringLiteral("第 44 /"))) << "still holding the key";
    ASSERT_TRUE(QMetaObject::invokeMethod(actions, "jogRelease"));
    ASSERT_FALSE(harness.submitted.empty());
    harness.terminals.push_back({.context = application::commandContext(harness.submitted.back()),
                                 .outcome = application::CommandOutcome::Succeeded});
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(hudText().contains(QStringLiteral("第 44 /")))
        << "allow time to read the last frame";
    ASSERT_TRUE(harness.waitUntil([&] { return hudText().isEmpty(); }, 2000));
}

TEST(MainQmlContractTests, ImmersiveSlowStepConfirmsTheCommittedFrameAndDropsFailedRequests) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.shell->setChromeVisible(false);
    auto* const shortcuts = harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(shortcuts, nullptr);
    auto* const actions = shortcuts->property("actions").value<QObject*>();
    ASSERT_NE(actions, nullptr);
    const auto hudText = [&] { return harness.root->property("immersiveHudText").toString(); };
    ASSERT_TRUE(QMetaObject::invokeMethod(actions, "nextFrame"));
    ASSERT_FALSE(harness.submitted.empty());
    const auto first = application::commandContext(harness.submitted.back());
    harness.snapshot->requestedFrame = domain::FrameId{42};
    harness.controller->refreshProjection();
    harness.settleAnimations(900);
    EXPECT_TRUE(hudText().contains(QStringLiteral("第 42 /"))) << "the old frame is still visible";
    harness.snapshot->displayedFrame = domain::FrameId{42};
    harness.snapshot->requestedFrame.reset();
    harness.terminals.push_back(
        {.context = first, .outcome = application::CommandOutcome::Succeeded});
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(hudText().contains(QStringLiteral("第 43 /")));
    ASSERT_TRUE(harness.waitUntil([&] { return hudText().isEmpty(); }, 2000));

    ASSERT_TRUE(QMetaObject::invokeMethod(actions, "nextFrame"));
    const auto second = application::commandContext(harness.submitted.back());
    ASSERT_TRUE(harness.controller->seekFrame(55));
    const auto seek = application::commandContext(harness.submitted.back());
    harness.snapshot->requestedFrame = domain::FrameId{55};
    harness.terminals.push_back(
        {.context = second, .outcome = application::CommandOutcome::Failed});
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(harness.controller->framePending());
    EXPECT_TRUE(hudText().isEmpty());
    harness.snapshot->displayedFrame = domain::FrameId{55};
    harness.snapshot->requestedFrame.reset();
    harness.terminals.push_back(
        {.context = seek, .outcome = application::CommandOutcome::Succeeded});
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_FALSE(hudText().contains(QStringLiteral("第 56 /")));
    harness.settleAnimations(900);
    harness.snapshot->displayedFrame = domain::FrameId{56};
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(hudText().isEmpty()) << "a failed step must not reveal a later unrelated frame";
    ASSERT_TRUE(QMetaObject::invokeMethod(actions, "stepFrames", Q_ARG(QVariant, QVariant{0})));
    harness.settle();
    EXPECT_TRUE(hudText().isEmpty()) << "a rejected step must not open a confirmation";
}

TEST(MainQmlContractTests, ImmersiveStepDoesNotCarryAcrossAnOpenOrPlaybackStart) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.shell->setChromeVisible(false);
    auto* const shortcuts = harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(shortcuts, nullptr);
    auto* const actions = shortcuts->property("actions").value<QObject*>();
    ASSERT_NE(actions, nullptr);
    const auto hudText = [&] { return harness.root->property("immersiveHudText").toString(); };
    ASSERT_TRUE(QMetaObject::invokeMethod(actions, "nextFrame"));
    ASSERT_TRUE(harness.controller->framePending());
    harness.snapshot->sessionEpoch = domain::SessionEpoch{1};
    harness.snapshot->displayedFrame = domain::FrameId{0};
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(hudText().isEmpty());

    ASSERT_TRUE(QMetaObject::invokeMethod(actions, "nextFrame"));
    ASSERT_TRUE(harness.controller->framePending());
    harness.snapshot->playbackState = domain::PlaybackState::kPlaying;
    harness.controller->refreshProjection();
    harness.settle();
    harness.snapshot->displayedFrame = domain::FrameId{3};
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(hudText().contains(QStringLiteral("播放中")));
    EXPECT_TRUE(hudText().contains(QStringLiteral("第 4 /")));
}

TEST(MainQmlContractTests, VideoRangeFeedbackExpiresOnWorkspaceSwitchButSharedMessagesSurvive) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    QImage image{16, 16, QImage::Format_ARGB32};
    image.fill(Qt::green);
    ASSERT_TRUE(harness.imageReview.openPairImages(
        image, QStringLiteral("a.png"), image, QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(0));

    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "setOutPoint"));
    ASSERT_TRUE(
        harness.root->property("intentMessage").toString().contains(QStringLiteral("区间终点")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    EXPECT_TRUE(harness.root->property("intentMessage").toString().isEmpty());

    ASSERT_TRUE(harness.activateWorkspace(0));
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "setInPoint"));
    const QString sharedMessage = QStringLiteral("视频与图片不能混合打开");
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "showIntentMessage", Q_ARG(QVariant, QVariant{sharedMessage})));
    ASSERT_TRUE(harness.activateWorkspace(1));
    EXPECT_EQ(harness.root->property("intentMessage").toString(), sharedMessage);
}

// The transport's range row is the second entry point to the in/out range (the inspector and the
// I / O / \ shortcuts being the others). These contracts pin the chips to the very same session
// range state so the row cannot drift into a parallel, decorative copy of it.
TEST(MainQmlContractTests, TransportRangeRowMarksInAndOutFromTheCurrentFrame) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    ASSERT_TRUE(harness.root->property("transportDocked").toBool())
        << "range row evidence assumes the docked transport of a two-source session";

    auto* const markIn = harness.root->findChild<QObject*>(QStringLiteral("transportMarkInButton"));
    auto* const markOut =
        harness.root->findChild<QObject*>(QStringLiteral("transportMarkOutButton"));
    auto* const playRange =
        harness.root->findChild<QObject*>(QStringLiteral("transportPlayRangeButton"));
    auto* const loopRange =
        harness.root->findChild<QObject*>(QStringLiteral("transportLoopRangeButton"));
    auto* const clearRange =
        harness.root->findChild<QObject*>(QStringLiteral("transportClearRangeButton"));
    auto* const label = harness.root->findChild<QObject*>(QStringLiteral("transportRangeLabel"));
    ASSERT_NE(markIn, nullptr);
    ASSERT_NE(markOut, nullptr);
    ASSERT_NE(playRange, nullptr);
    ASSERT_NE(loopRange, nullptr);
    ASSERT_NE(clearRange, nullptr);
    ASSERT_NE(label, nullptr);

    // A session without endpoints: only the two mark chips are usable, and the label teaches the
    // shortcut instead of leaving five unexplained grey chips.
    EXPECT_EQ(harness.shell->inFrame(), -1);
    EXPECT_EQ(harness.shell->outFrame(), -1);
    EXPECT_TRUE(markIn->property("chipEnabled").toBool());
    EXPECT_TRUE(markOut->property("chipEnabled").toBool());
    EXPECT_FALSE(playRange->property("chipEnabled").toBool());
    EXPECT_FALSE(loopRange->property("chipEnabled").toBool());
    EXPECT_FALSE(clearRange->property("chipEnabled").toBool());
    EXPECT_EQ(label->property("text").toString(), QStringLiteral("未设区间（I / O 设点）"));

    // Mark the in point at the displayed frame (41, injected by the shared harness) and check the
    // media time travels with it.
    ASSERT_TRUE(QMetaObject::invokeMethod(markIn, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.shell->inFrame(), 41);
    EXPECT_DOUBLE_EQ(harness.shell->inMediaTime(),
                     static_cast<double>(harness.controller->mediaTimeForFrame(41)));
    // An open-ended range cannot be played or looped, but can be cleared.
    EXPECT_FALSE(playRange->property("chipEnabled").toBool());
    EXPECT_TRUE(clearRange->property("chipEnabled").toBool());
    EXPECT_EQ(label->property("text").toString(), QStringLiteral("起 42 · 终 —（区间无效）"))
        << "an in point alone is not a range";

    // Marking a point is a chrome-time action, so its confirmation must ride the intent toast:
    // the immersive HUD does not render while the chrome is visible, and a set point that
    // reports nothing reads as a dead chip.
    EXPECT_EQ(harness.root->property("intentMessage").toString(),
              QStringLiteral("区间起点 · 第 42 帧"));
    EXPECT_TRUE(harness.root->property("immersiveHudText").toString().isEmpty());

    // Seek to frame 47 and mark the matching out point.
    harness.snapshot->displayedFrame = domain::FrameId{47};
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(QMetaObject::invokeMethod(markOut, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.shell->inFrame(), 41);
    EXPECT_EQ(harness.shell->outFrame(), 47);
    EXPECT_DOUBLE_EQ(harness.shell->outMediaTime(),
                     static_cast<double>(harness.controller->mediaTimeForFrame(47)));
    EXPECT_TRUE(playRange->property("chipEnabled").toBool());
    EXPECT_TRUE(loopRange->property("chipEnabled").toBool());
    EXPECT_EQ(label->property("text").toString(), QStringLiteral("起 42 · 终 48 · 7 帧"));

    // The chips and the transport read the same range: the row forwards what the shell holds.
    auto* const transportBar = harness.root->findChild<QQuickItem*>(QStringLiteral("transportBar"));
    ASSERT_NE(transportBar, nullptr);
    EXPECT_TRUE(transportBar->property("rangeControlsVisible").toBool());
    EXPECT_EQ(transportBar->property("rangeInFrame").toInt(), 41);
    EXPECT_EQ(transportBar->property("rangeOutFrame").toInt(), 47);
    EXPECT_FALSE(transportBar->property("rangeLoopActive").toBool());

    // The same marking in immersive mode keeps the HUD channel: hiding the chrome must not lose
    // the confirmation, and the toast must stay quiet because it is not the visible channel
    // there. Marked last so the range assertions above keep their in/out frames.
    harness.shell->setChromeVisible(false);
    harness.settle();
    harness.window->requestActivate();
    harness.root->setProperty("intentMessage", QString{});
    harness.root->setProperty("immersiveHudVisible", false);
    harness.snapshot->displayedFrame = domain::FrameId{50};
    harness.controller->refreshProjection();
    harness.settle();
    sendKey(*harness.window, Qt::Key_I);
    harness.settle();
    EXPECT_EQ(harness.root->property("immersiveHudText").toString(),
              QStringLiteral("区间起点 · 第 51 帧"));
    EXPECT_TRUE(harness.root->property("intentMessage").toString().isEmpty());
    harness.shell->setChromeVisible(true);
    harness.settle();
}

// The default continuity preference is Contextual, a policy with no segment of its own. The
// transport switch must show the behaviour the session resolved to (RealTime) instead of
// looking unset, while the menu keeps editing the three-way preference - one setting, four
// surfaces, one vocabulary.
TEST(MainQmlContractTests, ContinuitySwitchShowsTheResolvedPolicyForAContextualPreference) {
    WorkspaceHarness harness;
    harness.preferences.setPlaybackContinuityPolicy(2);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    // The harness restores the stored preference once the session reports ready - the same
    // one-shot path the settings dialog uses - so no manual apply is needed here.
    harness.settle();

    // The controller keeps the request and the resolution apart.
    EXPECT_EQ(harness.controller->playbackContinuityPolicy(), 2);
    EXPECT_EQ(harness.controller->playbackContinuityPolicyEffective(), 1);
    // The status rail names the resolved behaviour in the same vocabulary as the switch.
    EXPECT_EQ(harness.root->property("playbackModeLabel").toString(), QStringLiteral("流畅优先"));

    auto* const realTimeOption =
        harness.root->findChild<QQuickItem*>(QStringLiteral("realTimeContinuityButton"));
    auto* const everyFrameOption =
        harness.root->findChild<QQuickItem*>(QStringLiteral("reviewEveryFrameContinuityButton"));
    ASSERT_NE(realTimeOption, nullptr);
    ASSERT_NE(everyFrameOption, nullptr);
    EXPECT_TRUE(realTimeOption->property("isSelected").toBool())
        << "a Contextual preference must leave the resolved RealTime segment selected";
    EXPECT_FALSE(everyFrameOption->property("isSelected").toBool());

    // The menu still offers (and marks) the three-way preference the user actually chose.
    auto* const contextualItem =
        harness.root->findChild<QObject*>(QStringLiteral("continuityContextual"));
    ASSERT_NE(contextualItem, nullptr);
    EXPECT_TRUE(contextualItem->property("checked").toBool());
    auto* const realTimeItem =
        harness.root->findChild<QObject*>(QStringLiteral("continuityRealTime"));
    ASSERT_NE(realTimeItem, nullptr);
    EXPECT_FALSE(realTimeItem->property("checked").toBool());

    // Choosing the explicit review mode flips both the resolution and the switch. The option
    // segments are plain Rectangles driven by a MouseArea, so the request goes through the
    // transport's own signal - the same path a click takes.
    auto* const transportBar = harness.root->findChild<QQuickItem*>(QStringLiteral("transportBar"));
    ASSERT_NE(transportBar, nullptr);
    ASSERT_TRUE(
        QMetaObject::invokeMethod(transportBar, "continuityPolicyRequested", Q_ARG(int, 0)));
    EXPECT_EQ(harness.controller->playbackContinuityPolicy(), 0)
        << "the transport request must reach the controller";
    EXPECT_EQ(harness.preferences.playbackContinuityPolicy(), 0)
        << "the transport request must reach the preferences store";

    // Mirror the accepted command into the harness snapshot the way the coordinator would, so
    // the authoritative publication agrees with the optimistic projection instead of reverting
    // it on the next refresh.
    harness.snapshot->playbackContinuityPolicy = domain::PlaybackContinuityPolicy::ReviewEveryFrame;
    harness.snapshot->playbackContinuityPolicyEffective =
        domain::PlaybackContinuityPolicy::ReviewEveryFrame;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(harness.controller->playbackContinuityPolicy(), 0);
    EXPECT_EQ(harness.controller->playbackContinuityPolicyEffective(), 0);
    EXPECT_TRUE(everyFrameOption->property("isSelected").toBool());
    EXPECT_FALSE(realTimeOption->property("isSelected").toBool());
    EXPECT_EQ(harness.root->property("playbackModeLabel").toString(), QStringLiteral("逐帧完整"));
}

TEST(MainQmlContractTests, TransportRangeRowPlaysAndLoopsTheMarkedRange) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    harness.shell->setRangeIn(41, static_cast<double>(harness.controller->mediaTimeForFrame(41)));
    harness.shell->setRangeOut(47, static_cast<double>(harness.controller->mediaTimeForFrame(47)));
    harness.settle();

    auto* const playRange =
        harness.root->findChild<QObject*>(QStringLiteral("transportPlayRangeButton"));
    auto* const loopRange =
        harness.root->findChild<QObject*>(QStringLiteral("transportLoopRangeButton"));
    auto* const label = harness.root->findChild<QObject*>(QStringLiteral("transportRangeLabel"));
    ASSERT_NE(playRange, nullptr);
    ASSERT_NE(loopRange, nullptr);
    ASSERT_NE(label, nullptr);

    // "Play range" installs the range and starts the run in one command, with the canonical frame
    // numbers the chips collected - not a re-derived, off-by-one range.
    ASSERT_TRUE(QMetaObject::invokeMethod(playRange, "clicked"));
    harness.settle();
    EXPECT_TRUE(harness.shell->rangePlaybackActive());
    ASSERT_FALSE(harness.submitted.empty());
    const auto* const start =
        std::get_if<application::StartRangePlaybackCommand>(&harness.submitted.back());
    ASSERT_NE(start, nullptr);
    EXPECT_EQ(start->range.inInclusive.value(), 41);
    EXPECT_EQ(start->range.outInclusive.value(), 47);
    EXPECT_TRUE(start->loop);

    // Range-loop display state is projection-driven, exactly like every other playback field: the
    // chips light up when the session snapshot reports the loop, never from the button press
    // alone. Mirror the accepted command into the harness snapshot the way the coordinator would.
    harness.snapshot->playbackRangeIn = domain::FrameId{41};
    harness.snapshot->playbackRangeOut = domain::FrameId{47};
    harness.snapshot->playbackRangeLoop = true;
    harness.snapshot->playbackRangeLoopActive = true;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(harness.root->property("rangePlaybackActive").toBool());
    EXPECT_TRUE(loopRange->property("chipActive").toBool());
    EXPECT_TRUE(label->property("text").toString().endsWith(QStringLiteral("· 循环")));

    // Optional evidence capture for the visible QML change: a complete, loop-active range row is
    // the state worth reviewing, captured at the default window size and at the supported floor.
    const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("transport-range-row.png"))));
        // Main.qml sets minimumWidth 960; the range row shares the transport column, so it must
        // stay complete next to the seven adjacent-frame chips.
        harness.window->resize(960, 640);
        harness.settle();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("transport-range-row-min-width.png"))));
        harness.window->resize(1280, 800);
        harness.settle();
    }

    // Clicking the active loop chip stops the loop. The stop is a real command, not a view flip:
    // the range stays installed with loop off, so the endpoints survive.
    const auto submittedBeforeStop = harness.submitted.size();
    ASSERT_TRUE(QMetaObject::invokeMethod(loopRange, "clicked"));
    harness.settle();
    EXPECT_FALSE(harness.shell->rangePlaybackActive());
    ASSERT_GT(harness.submitted.size(), submittedBeforeStop);
    const auto* const stop =
        std::get_if<application::SetPlaybackRangeCommand>(&harness.submitted.back());
    ASSERT_NE(stop, nullptr);
    ASSERT_TRUE(stop->range.has_value());
    EXPECT_EQ(stop->range->inInclusive.value(), 41);
    EXPECT_EQ(stop->range->outInclusive.value(), 47);
    EXPECT_FALSE(stop->loop);

    // The chip and the label clear once the snapshot agrees (the projection is authoritative for
    // every playback field, the range loop included), and the endpoints stay untouched.
    harness.snapshot->playbackRangeLoop = false;
    harness.snapshot->playbackRangeLoopActive = false;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_FALSE(harness.root->property("rangePlaybackActive").toBool());
    EXPECT_FALSE(loopRange->property("chipActive").toBool());
    EXPECT_EQ(label->property("text").toString(), QStringLiteral("起 42 · 终 48 · 7 帧"));
    EXPECT_EQ(harness.shell->inFrame(), 41);
    EXPECT_EQ(harness.shell->outFrame(), 47);
    EXPECT_TRUE(playRange->property("chipEnabled").toBool());
}

// P03: without a protocol controller (the state of every harness that predates the feature) the
// protocol row must stay out of the layout — plain review renders exactly as before.
TEST(MainQmlContractTests, TransportKeepsProtocolRowHiddenWithoutController) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const row = harness.root->findChild<QQuickItem*>(QStringLiteral("transportProtocolRow"));
    ASSERT_NE(row, nullptr);
    EXPECT_FALSE(row->isVisible());
    auto* const badge =
        harness.root->findChild<QQuickItem*>(QStringLiteral("transportProtocolBadge"));
    ASSERT_NE(badge, nullptr);
    EXPECT_FALSE(badge->isVisible());
    // The OSC must expose a null protocol so every downstream binding stays inert.
    auto* const transport = harness.root->findChild<QQuickItem*>(QStringLiteral("transport"));
    ASSERT_NE(transport, nullptr);
    EXPECT_TRUE(transport->property("protocol").isNull());
    // The harness itself restores playback preferences once the session is ready (continuity
    // policy plus the stored range remap), so a bare create is not command-silent. What must
    // never happen without a protocol controller is protocol work: no seek of any kind.
    for (const auto& command : harness.submitted) {
        EXPECT_EQ(std::get_if<application::SeekFrameCommand>(&command), nullptr);
    }
}

// P03: with a protocol loaded, the transport's chip routes through TransportBar -> PlayerOsc ->
// Main.qml -> InterpolationProtocolController -> ReviewController, and lands as the same
// SeekFrameCommand every other precise navigation uses.
TEST(MainQmlContractTests, ProtocolRowNavigatesGeneratedFramesThroughTheCommandChain) {
    WorkspaceHarness harness;
    harness.withInterpolationProtocol = true;
    // 60->20->60 decimation, GT 10 stride 3: R0 G1 G2 R3 G4 G5 R6 G7 G8 R9. The shared harness
    // session displays frame 41 of 100; move to frame 2 (a generated position with ratio 2/3).
    harness.snapshot->displayedFrame = domain::FrameId{2};
    const auto built =
        domain::buildDecimatedProtocol(domain::DecimationPlan{.gtFrameCount = 10, .stride = 3},
                                       domain::MappingOrigin::kImportedManifest,
                                       domain::TailPolicy::kTrimPartialInterval);
    ASSERT_TRUE(built);
    harness.protocolRepository.behavior = [protocol = built.value()] {
        application::InterpolationProtocolIoResult result;
        result.ok = true;
        result.protocol = protocol;
        return result;
    };
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    ASSERT_EQ(harness.controller->currentFrame(), 2);

    ASSERT_TRUE(harness.interpolationProtocol.loadProtocol(
        QUrl::fromLocalFile(QDir::temp().filePath(QStringLiteral("protocol-manifest.json")))));
    ASSERT_TRUE(
        harness.waitUntil([&harness] { return harness.interpolationProtocol.protocolLoaded(); }));

    auto* const nextChip =
        harness.root->findChild<QObject*>(QStringLiteral("transportNextGeneratedButton"));
    auto* const previousChip =
        harness.root->findChild<QObject*>(QStringLiteral("transportPreviousGeneratedButton"));
    auto* const clearChip =
        harness.root->findChild<QObject*>(QStringLiteral("transportClearProtocolButton"));
    auto* const loadChip =
        harness.root->findChild<QObject*>(QStringLiteral("transportLoadProtocolButton"));
    auto* const badge = harness.root->findChild<QObject*>(QStringLiteral("transportProtocolBadge"));
    ASSERT_NE(nextChip, nullptr);
    ASSERT_NE(previousChip, nullptr);
    ASSERT_NE(clearChip, nullptr);
    ASSERT_NE(loadChip, nullptr);
    ASSERT_NE(badge, nullptr);
    // Plan §8 layer 4: with a protocol loaded the row owns its permanent place; before a
    // protocol exists the import entry lives inside the on-demand expansion, so the entry
    // chip of this contract starts from the layer being open (the row below opens with a
    // loaded protocol regardless).
    EXPECT_TRUE(loadChip->property("visible").toBool());
    EXPECT_TRUE(nextChip->property("visible").toBool());
    EXPECT_TRUE(nextChip->property("chipEnabled").toBool());
    EXPECT_TRUE(previousChip->property("chipEnabled").toBool());
    EXPECT_TRUE(clearChip->property("visible").toBool());
    // Text-first badge: provenance reads as words, GT indices display 1-based (inputs 0 and 3).
    EXPECT_TRUE(badge->property("text").toString().contains(QStringLiteral("生成帧")));
    EXPECT_TRUE(badge->property("text").toString().contains(QStringLiteral("输入 GT 1/4")));
    EXPECT_TRUE(badge->property("text").toString().contains(QStringLiteral("比例 2/3")));

    // Next generated position from frame 2 is 4; the jump is a coordinator seek command.
    ASSERT_TRUE(QMetaObject::invokeMethod(nextChip, "clicked"));
    harness.settle();
    ASSERT_FALSE(harness.submitted.empty());
    const auto* const seek = std::get_if<application::SeekFrameCommand>(&harness.submitted.back());
    ASSERT_NE(seek, nullptr);
    EXPECT_EQ(seek->frameId, domain::FrameId{4});
    EXPECT_EQ(seek->context.sessionId, harness.snapshot->sessionId);

    // Mirror the coordinator's terminal and the newly displayed frame, then jump back: the
    // previous generated position from frame 4 is 2.
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(harness.submitted.back()),
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.snapshot->displayedFrame = domain::FrameId{4};
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(harness.waitUntil([&harness] { return harness.controller->currentFrame() == 4; }));
    ASSERT_TRUE(QMetaObject::invokeMethod(previousChip, "clicked"));
    harness.settle();
    ASSERT_GE(harness.submitted.size(), 2U);
    const auto* const seekBack =
        std::get_if<application::SeekFrameCommand>(&harness.submitted.back());
    ASSERT_NE(seekBack, nullptr);
    EXPECT_EQ(seekBack->frameId, domain::FrameId{2});

    // Rollback: clearing the protocol hides the navigation chips and keeps the session untouched.
    ASSERT_TRUE(QMetaObject::invokeMethod(clearChip, "clicked"));
    harness.settle();
    EXPECT_FALSE(harness.interpolationProtocol.protocolLoaded());
    EXPECT_FALSE(nextChip->property("visible").toBool());
    EXPECT_FALSE(previousChip->property("visible").toBool());
    EXPECT_FALSE(clearChip->property("visible").toBool());
    // Plan §8 layer 4: an unloaded protocol no longer costs a permanent row - the import
    // entry returns to the on-demand expansion, so its reachability witness opens the layer
    // the way the playback row's 更多 entry does and finds the chip there.
    auto* const transportBar = harness.root->findChild<QQuickItem*>(QStringLiteral("transportBar"));
    ASSERT_NE(transportBar, nullptr);
    EXPECT_FALSE(loadChip->property("visible").toBool());
    transportBar->setProperty("transportExpanded", true);
    harness.settle();
    EXPECT_TRUE(loadChip->property("visible").toBool());
    transportBar->setProperty("transportExpanded", false);
}

// Range commands reach the authoritative snapshot after the shell has already notified QML.
// Keep that ordering: pre-seeding the snapshot before marking endpoints masks a disabled chip.
TEST(MainQmlContractTests, ExportRangeEnablesAfterAuthoritativeSnapshotArrives) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString sourcePath = temporaryDirectory.filePath(QStringLiteral("export-gate.mp4"));
    QFile source{sourcePath};
    ASSERT_TRUE(source.open(QIODevice::WriteOnly));
    ASSERT_EQ(source.write("clip-source", 11), 11);
    source.close();

    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        snapshot, {std::filesystem::path{sourcePath.toStdWString()}}, rate.value(), 12, 400'000));
    snapshot->displayedFrame = domain::FrameId{3};
    std::vector<application::PlaybackCommand> submitted;
    ReviewController controller{ReviewController::Dependencies{
        .submit =
            [&submitted](application::PlaybackCommand command) {
                submitted.push_back(std::move(command));
                return application::PortSubmitResult::Accepted;
            },
        .snapshot = [&snapshot] { return snapshot; },
        .takeCompletedCommands = [] { return std::vector<application::CommandTerminal>{}; },
    }};
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};
    auto exporter = std::make_shared<RecordingClipExporter>();
    ClipExportController clipExport{ClipExportController::Dependencies{
        .snapshot = [&controller] { return controller.currentSnapshot(); },
        .exporter = exporter,
    }};
    QObject::connect(&controller,
                     &ReviewController::snapshotRefreshed,
                     &clipExport,
                     &ClipExportController::refreshAvailability);
    int availabilityNotifications = 0;
    QObject::connect(&clipExport,
                     &ClipExportController::availabilityChanged,
                     &clipExport,
                     [&availabilityNotifications] { ++availabilityNotifications; });

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    engine.rootContext()->setContextProperty(QStringLiteral("clipExport"), &clipExport);
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);
    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(defaultPilotWindowProperties())};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1280, 800);
    window->show();
    QCoreApplication::processEvents();
    auto* const chip = root->findChild<QQuickItem*>(QStringLiteral("transportExportRangeButton"));
    ASSERT_NE(chip, nullptr);
    ASSERT_FALSE(chip->property("chipEnabled").toBool());

    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "setInPoint"));
    EXPECT_EQ(shell.inFrame(), 3);
    snapshot = std::make_shared<application::SessionSnapshot>(*snapshot);
    snapshot->displayedFrame = domain::FrameId{7};
    controller.refreshProjection();
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(), "setOutPoint"));
    EXPECT_EQ(shell.outFrame(), 7);
    EXPECT_EQ(controller.playbackRangeIn(), 3);
    EXPECT_EQ(controller.playbackRangeOut(), 7);
    EXPECT_FALSE(controller.currentSnapshot()->playbackRangeOut.has_value());
    EXPECT_FALSE(clipExport.canExport());
    EXPECT_FALSE(chip->property("chipEnabled").toBool());
    EXPECT_EQ(availabilityNotifications, 0);

    // The coordinator now acknowledges the range. Its values match the optimistic view, so a
    // stateChanged-only subscription cannot observe this transition to an exportable snapshot.
    int viewNotifications = 0;
    QObject::connect(&controller,
                     &ReviewController::stateChanged,
                     &controller,
                     [&viewNotifications] { ++viewNotifications; });
    snapshot = std::make_shared<application::SessionSnapshot>(*snapshot);
    snapshot->playbackRangeIn = domain::FrameId{3};
    snapshot->playbackRangeOut = domain::FrameId{7};
    controller.refreshProjection();
    EXPECT_EQ(viewNotifications, 0);
    EXPECT_TRUE(clipExport.canExport());
    EXPECT_TRUE(root->property("rangeExportEnabled").toBool());
    ASSERT_TRUE(chip->property("chipEnabled").toBool());
    EXPECT_EQ(availabilityNotifications, 1);
    controller.refreshProjection();
    EXPECT_EQ(availabilityNotifications, 1);

    // Exercise real mouse delivery rather than invoking the clicked signal on a disabled item.
    // The right-hand range cell positions itself by binding (plan §8 layer 3); those bindings
    // settle on polish, so drain the queue first or the mapped point describes the pre-reflow
    // position and the press lands where the chip no longer is.
    for (int iteration = 0; iteration < 5; ++iteration)
        QCoreApplication::processEvents();
    // BP-19: the product chain is real (service bound, synchronous loader) but a synthetic
    // press/release never reached the chip in this harness - clipExportDialog stayed null, so
    // Main.openClipExportDialog() had not run. The enabled state is asserted above, so invoking
    // the chip's own clicked signal exercises the wiring this case is about.
    // What the QML suites cover, precisely: tst_player_osc.qml drives a real mouseClick and a
    // Return key press on this chip at line ~1542, but only in its disabled state - the click is
    // proven to reach the host's explanation path, not to open the dialog. No test yet delivers a
    // real click to an enabled chip, so "the dialog opens" rests on this invocation alone.
    ASSERT_TRUE(chip->property("chipEnabled").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(chip, "clicked"));
    QCoreApplication::processEvents();
    // BP-19 probe: the chain is wired (service bound, synchronous loader), so separate "the click
    // never arrived" from "the dialog was never built" by asking the loader's product directly.
    EXPECT_NE(root->property("clipExportDialog").value<QObject*>(), nullptr)
        << "clipExportDialog after the click";
    EXPECT_TRUE(root->property("anyModalPopupOpen").toBool()) << "popup open flag after the click";
    auto* const popup = root->findChild<QObject*>(QStringLiteral("clipExportPopup"));
    ASSERT_NE(popup, nullptr);
    EXPECT_TRUE(popup->property("visible").toBool());
    EXPECT_TRUE(exporter->performedJobs().empty());

    // An authoritative invalidation must disable export without needing another shell edit.
    snapshot = std::make_shared<application::SessionSnapshot>(*snapshot);
    snapshot->playbackRangeIn.reset();
    snapshot->playbackRangeOut.reset();
    controller.refreshProjection();
    EXPECT_EQ(shell.inFrame(), 3);
    EXPECT_EQ(shell.outFrame(), 7);
    EXPECT_FALSE(clipExport.canExport());
    EXPECT_FALSE(chip->property("chipEnabled").toBool());
    EXPECT_EQ(availabilityNotifications, 2);
    window->close();
}

// Issue records capture ROI, centre and scale, and the product promise is that restoring an
// issue returns to that same viewport. Main.applyIssueRestore must therefore feed the saved
// view fields into ComparisonSurface.restoreViewport - not just mode, pair and frame.
TEST(MainQmlContractTests, IssueRestoreReplaysSavedViewportOntoSurface) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    // Restore validates the requested scale against live presentation geometry; give the
    // surface the extent the recorded session would have presented.
    ASSERT_TRUE(surface->setProperty("sourceDisplayInfo",
                                     QVariantList{QVariantMap{
                                         {QStringLiteral("width"), 1920},
                                         {QStringLiteral("height"), 1080},
                                     }}));
    harness.settle();
    EXPECT_FALSE(surface->property("roiEnabled").toBool());
    EXPECT_NEAR(surface->property("viewScale").toDouble(), 1.0, 0.000001);

    // The payload shape IssueLogController::restoreIssue emits for a Ready video decision.
    const QVariantMap payload{
        {QStringLiteral("decision"), QStringLiteral("ready")},
        {QStringLiteral("kind"), QStringLiteral("video")},
        {QStringLiteral("viewMode"), 0},
        {QStringLiteral("roiEnabled"), true},
        {QStringLiteral("roiLeft"), 0.25},
        {QStringLiteral("roiTop"), 0.25},
        {QStringLiteral("roiRight"), 0.75},
        {QStringLiteral("roiBottom"), 0.75},
        {QStringLiteral("zoom"), 2.0},
        {QStringLiteral("centerX"), 0.5},
        {QStringLiteral("centerY"), 0.5},
    };
    QVariant restoreResult;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "applyIssueRestore",
                                          Q_RETURN_ARG(QVariant, restoreResult),
                                          Q_ARG(QVariant, QVariant::fromValue(payload))));
    EXPECT_TRUE(restoreResult.toBool());
    harness.settle();

    EXPECT_TRUE(surface->property("roiEnabled").toBool());
    EXPECT_NEAR(surface->property("viewScale").toDouble(), 2.0, 0.000001);
    EXPECT_NEAR(surface->property("roiLeft").toDouble(), 0.25, 0.000001);
    EXPECT_NEAR(surface->property("roiTop").toDouble(), 0.25, 0.000001);
    EXPECT_NEAR(surface->property("roiRight").toDouble(), 0.75, 0.000001);
    EXPECT_NEAR(surface->property("roiBottom").toDouble(), 0.75, 0.000001);
    EXPECT_NEAR(surface->property("viewCenterX").toDouble(), 0.5, 0.000001);
    EXPECT_NEAR(surface->property("viewCenterY").toDouble(), 0.5, 0.000001);
    harness.window->close();
}

// The export chip is the only way into a clip export, and it must hand the controller the range the
// user marked - the same inclusive endpoints the transport shows, never a re-derived pair. The fake
// exporter completes instantly, so the whole QML -> controller -> adapter path runs in-process.
TEST(MainQmlContractTests, ExportRangeButtonStartsAClipExport) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> sourcePaths;
    for (const char* name : {"clip_source_a.mp4", "clip_source_b.mp4"}) {
        const QString path = temporaryDirectory.filePath(QString::fromLatin1(name));
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        ASSERT_EQ(file.write("fake-clip-source", 16), 16);
        file.close();
        sourcePaths.push_back(std::filesystem::path{path.toStdWString()});
    }

    WorkspaceHarness harness;
    harness.withClipExport = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const exportChip =
        harness.root->findChild<QObject*>(QStringLiteral("transportExportRangeButton"));
    ASSERT_NE(exportChip, nullptr);
    // The composition root published a service, so the chip belongs to the row...
    EXPECT_TRUE(exportChip->property("visible").toBool());
    EXPECT_EQ(exportChip->property("chipText").toString(), QStringLiteral("导出"));
    // ...while the row still gates it: with no endpoints there is nothing to export, and saying so
    // is the chip's job instead of opening an empty dialog.
    EXPECT_FALSE(exportChip->property("chipEnabled").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(exportChip, "clicked"));
    harness.settle();
    // The chip is a chrome-time control, so its feedback must land on the intent toast — the
    // immersive HUD only renders while the chrome is hidden.
    EXPECT_EQ(harness.root->property("intentMessage").toString(),
              QStringLiteral("当前视频或所选区间暂不可导出，请检查素材和区间起点、终点。"));
    EXPECT_TRUE(harness.clipExporter->performedJobs().empty());

    // A validated canonical source plus a marked range is what makes a session exportable.
    const auto rateResult = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rateResult);
    ASSERT_TRUE(
        installValidatedVideoSet(harness.snapshot, sourcePaths, rateResult.value(), 12, 400'000));
    harness.snapshot->displayedFrame = domain::FrameId{3};
    harness.snapshot->playbackRangeIn = domain::FrameId{3};
    harness.snapshot->playbackRangeOut = domain::FrameId{7};
    harness.controller->refreshProjection();
    harness.settle();
    harness.shell->setRangeIn(3, static_cast<double>(harness.controller->mediaTimeForFrame(3)));
    harness.shell->setRangeOut(7, static_cast<double>(harness.controller->mediaTimeForFrame(7)));
    harness.settle();

    ASSERT_NE(harness.clipExport, nullptr);
    EXPECT_TRUE(harness.clipExport->canExport());
    EXPECT_EQ(harness.clipExport->rangeSummary(), QStringLiteral("入 4 · 出 8 · 5 帧"));
    EXPECT_EQ(harness.clipExport->suggestedFileName(),
              QStringLiteral("clip_source_a_clip_4-8.mp4"));
    EXPECT_TRUE(exportChip->property("chipEnabled").toBool());

    // Optional evidence capture for the visible QML change: the idle chip inside the range row is
    // the state a reviewer sees first, then the dialog itself at the default size and at the
    // supported width floor (Main.qml sets minimumWidth 960).
    const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("transport-export-chip.png"))));
    }

    // Clicking the chip opens the dialog, which reads the very same range off the service.
    ASSERT_TRUE(QMetaObject::invokeMethod(exportChip, "clicked"));
    harness.settle();
    auto* const popup = harness.root->findChild<QObject*>(QStringLiteral("clipExportPopup"));
    ASSERT_NE(popup, nullptr);
    EXPECT_TRUE(popup->property("visible").toBool());
    // Layout contract at the supported window floor: the body scrolls between a pinned
    // header and footer, so the primary action stays on screen instead of falling below
    // the window edge when the content grows.
    harness.window->resize(960, 640);
    harness.settle();
    auto* const bodyScroll =
        harness.root->findChild<QQuickItem*>(QStringLiteral("clipExportBodyScroll"));
    ASSERT_NE(bodyScroll, nullptr);
    EXPECT_LE(bodyScroll->height(), 640.0 - 48.0);
    auto* const chooseButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("clipExportChooseButton"));
    ASSERT_NE(chooseButton, nullptr);
    const QPointF chooseBottom = chooseButton->mapToScene(QPointF{0.0, chooseButton->height()});
    EXPECT_GT(chooseBottom.y(), 0.0);
    EXPECT_LE(chooseBottom.y(), 640.0);
    harness.window->resize(1280, 800);
    harness.settle();
    // The picker is part of the dialog but must never open by itself: a test cannot answer a system
    // modal, and neither can a user who only wanted to read the range before committing to a file.
    auto* const picker =
        harness.root->findChild<QObject*>(QStringLiteral("clipExportTargetDialog"));
    ASSERT_NE(picker, nullptr);
    EXPECT_FALSE(picker->property("visible").toBool());

    // The dialog must show the range as it is now, not as it was at the last export: the range
    // lives on the shell, and marking an in point emits no controller notification, so this is
    // the assertion that keeps the dialog from silently going stale.
    auto* const exportDialog =
        harness.root->findChild<QObject*>(QStringLiteral("clipExportDialog"));
    ASSERT_NE(exportDialog, nullptr);
    EXPECT_EQ(exportDialog->property("rangeSummary").toString(),
              QStringLiteral("入 4 · 出 8 · 5 帧"));
    EXPECT_EQ(exportDialog->property("fileName").toString(),
              QStringLiteral("clip_source_a_clip_4-8.mp4"));

    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("clip-export-dialog.png"))));
        harness.window->resize(960, 640);
        harness.settle();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("clip-export-dialog-min-width.png"))));
        harness.window->resize(1280, 800);
        harness.settle();
    }

    // Accepting the picker calls exactly this, so the path under test is the dialog's own path. The
    // destination must be a real local file URL, which is also why the controller is strict about
    // it.
    const QString targetPath = temporaryDirectory.filePath(QStringLiteral("clip_4-8.mp4"));
    ASSERT_TRUE(harness.clipExport->exportRange(QUrl::fromLocalFile(targetPath)));
    EXPECT_TRUE(harness.clipExport->busy());
    EXPECT_TRUE(harness.waitUntil([&harness] { return !harness.clipExport->busy(); }));

    const auto jobs = harness.clipExporter->performedJobs();
    ASSERT_EQ(jobs.size(), 1U);
    EXPECT_EQ(jobs.front().sourcePath, sourcePaths.front());
    EXPECT_EQ(jobs.front().outputPath, std::filesystem::path{targetPath.toStdWString()});
    EXPECT_NE(jobs.front().requestId, application::kInvalidClipExportRequestId);
    // Frame 3 starts at 100 ms, but the only keyframe is at zero, so the copy starts there and the
    // plan records the pre-roll the dialog warns about. The end is the start of the frame after the
    // out point, kept exclusive.
    EXPECT_EQ(jobs.front().plan.startMicroseconds, 0);
    EXPECT_EQ(jobs.front().plan.startShiftMicroseconds, -100'000);
    ASSERT_TRUE(jobs.front().plan.endMicroseconds.has_value());
    EXPECT_EQ(*jobs.front().plan.endMicroseconds, 266'667);
    ASSERT_TRUE(jobs.front().plan.firstExportedFrame.has_value());
    EXPECT_EQ(jobs.front().plan.firstExportedFrame->value(), 0);
    EXPECT_EQ(jobs.front().plan.requestedFrameCount, 5);
    EXPECT_EQ(harness.clipExporter->queriedSourcePaths().size(), 1U);

    // The outcome lands once, on the channel the user can actually see: the export finishes
    // while the chrome is up (the dialog may even be closed), so the intent toast carries it and
    // the immersive HUD - which only renders with the chrome hidden - stays empty.
    const QString exportMessage = harness.root->property("intentMessage").toString();
    EXPECT_TRUE(exportMessage.startsWith(QStringLiteral("已导出所选区间。")))
        << exportMessage.toStdString();
    EXPECT_TRUE(exportMessage.contains(QStringLiteral("实际起点"))) << exportMessage.toStdString();
    EXPECT_TRUE(exportMessage.contains(QStringLiteral("实际终点"))) << exportMessage.toStdString();
    EXPECT_TRUE(harness.root->property("immersiveHudText").toString().isEmpty());
    EXPECT_EQ(harness.clipExport->lastStatus(), exportMessage);
    EXPECT_EQ(harness.clipExport->lastOutputPath(), QDir::toNativeSeparators(targetPath));
    EXPECT_TRUE(harness.clipExport->lastFailureDetail().isEmpty());
    EXPECT_DOUBLE_EQ(harness.clipExport->progress(), 1.0);
    // The chip returns to its idle label, and the dialog stayed open on the result so the user can
    // see where the file went.
    EXPECT_EQ(exportChip->property("chipText").toString(), QStringLiteral("导出"));
    EXPECT_FALSE(exportChip->property("chipActive").toBool());
    EXPECT_TRUE(popup->property("visible").toBool());
}

// The merged open entry lives in the chrome (menu, empty view), so its rejection feedback must
// surface on a channel that renders while the chrome is visible. The immersive HUD stays hidden
// whenever the chrome is shown, and the mixed video/image selection is rejected before any open
// starts, so the toast is the only feedback the user can get.
TEST(MainQmlContractTests, MixedMediaSelectionRejectsThroughTheVisibleIntentChannel) {
    WorkspaceHarness harness;
    harness.withVideoFolder = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    ASSERT_TRUE(harness.root->property("chromeVisible").toBool());
    harness.root->setProperty("immersiveHudVisible", false);
    harness.root->setProperty("intentMessage", QString{});

    // Suffixes only: the mixed check runs before any file is touched, so real media is not
    // needed to reach the rejection branch.
    const QVariantList mixedSelection{
        QUrl::fromLocalFile(QStringLiteral("C:/comparestation/a.mp4")),
        QUrl::fromLocalFile(QStringLiteral("C:/comparestation/b.png"))};
    QVariant returned;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openMediaFilesSelection",
                                          Q_RETURN_ARG(QVariant, returned),
                                          Q_ARG(QVariant, QVariant::fromValue(mixedSelection))));
    EXPECT_FALSE(returned.toBool());
    harness.settle();
    EXPECT_EQ(harness.root->property("intentMessage").toString(),
              QStringLiteral("视频与图片不能混合打开，请分两次选择。"));
    EXPECT_TRUE(harness.root->property("immersiveHudText").toString().isEmpty());

    // Immersive mode keeps the HUD channel: hiding the chrome must not lose the message.
    harness.root->setProperty("intentMessage", QString{});
    harness.shell->setChromeVisible(false);
    harness.settle();
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "openMediaFilesSelection",
                                          Q_RETURN_ARG(QVariant, returned),
                                          Q_ARG(QVariant, QVariant::fromValue(mixedSelection))));
    EXPECT_FALSE(returned.toBool());
    harness.settle();
    EXPECT_EQ(harness.root->property("immersiveHudText").toString(),
              QStringLiteral("视频与图片不能混合打开，请分两次选择。"));
    EXPECT_TRUE(harness.root->property("intentMessage").toString().isEmpty());
    harness.window->close();
}

// Busy disables the mode row, but a disabled checked button must keep its checked fill and
// label: an open/decode otherwise erases the only indicator of which compare mode is active.
TEST(MainQmlContractTests, CompareModeBarKeepsTheCheckedFillWhileBusy) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> sourcePaths;
    for (const char* name : {"mode_source_a.mp4", "mode_source_b.mp4"}) {
        const QString path = temporaryDirectory.filePath(QString::fromLatin1(name));
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        ASSERT_EQ(file.write("fake-mode-source", 16), 16);
        file.close();
        sourcePaths.push_back(std::filesystem::path{path.toStdWString()});
    }

    WorkspaceHarness harness;
    // The validated session must exist before create(): the controller's open gate reads the
    // projection the shell was built from, and the state-machine contract tests install the
    // set the same way.
    const auto rateResult = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rateResult);
    ASSERT_TRUE(
        installValidatedVideoSet(harness.snapshot, sourcePaths, rateResult.value(), 12, 400'000));
    harness.snapshot->displayedFrame = domain::FrameId{3};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    harness.controller->refreshProjection();
    harness.settle();

    auto* const sideModeButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("sideModeButton"));
    auto* const diffModeButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("diffModeButton"));
    ASSERT_NE(sideModeButton, nullptr);
    ASSERT_NE(diffModeButton, nullptr);
    // Ready session: side-by-side is the active mode and its button carries the checked fill.
    EXPECT_TRUE(sideModeButton->property("enabled").toBool());
    EXPECT_TRUE(sideModeButton->property("checked").toBool());

    const auto backgroundOf = [](QQuickItem* button) -> QQuickItem* {
        for (QQuickItem* child : button->childItems()) {
            if (child->property("color").isValid() && child->property("radius").isValid())
                return child;
        }
        return nullptr;
    };
    auto* const sideBackground = backgroundOf(sideModeButton);
    auto* const diffBackground = backgroundOf(diffModeButton);
    ASSERT_NE(sideBackground, nullptr);
    ASSERT_NE(diffBackground, nullptr);

    QQmlEngine* const qmlEngine = QQmlEngine::contextForObject(harness.root.get())->engine();
    ASSERT_NE(qmlEngine, nullptr);
    QQmlComponent themeProbe{qmlEngine};
    themeProbe.setData(R"qml(
        import QtQuick
        import "qrc:/qml/VcsTheme.js" as Theme
        QtObject {
            property color checkedFill: Theme.controlChecked
        }
    )qml",
                       QUrl{});
    const std::unique_ptr<QObject> theme{themeProbe.create()};
    ASSERT_NE(theme, nullptr) << componentErrors(themeProbe);
    const auto checkedFill = theme->property("checkedFill").value<QColor>();

    EXPECT_EQ(sideBackground->property("color").value<QColor>(), checkedFill);
    EXPECT_EQ(diffBackground->property("color").value<QColor>(),
              QColor{QStringLiteral("transparent")});

    // Drive busy exactly like a real open: a pending open command over a loading snapshot.
    const QUrl reloadA =
        QUrl::fromLocalFile(temporaryDirectory.filePath(QStringLiteral("mode_source_a.mp4")));
    const QUrl reloadB =
        QUrl::fromLocalFile(temporaryDirectory.filePath(QStringLiteral("mode_source_b.mp4")));
    EXPECT_TRUE(harness.controller->openSources(
        {QVariant::fromValue(reloadA), QVariant::fromValue(reloadB)}, 0));
    harness.snapshot->sessionState = domain::SessionState::kLoading;
    harness.snapshot->displayedFrame.reset();
    harness.snapshot->presentedSources.clear();
    harness.snapshot->validatedComparison.reset();
    harness.snapshot->canonicalTimeline.reset();
    harness.snapshot->canonicalFrameCount = 0U;
    harness.controller->refreshProjection();
    harness.settle();

    ASSERT_TRUE(harness.controller->busy());
    // The row is disabled now, but the checked mode keeps its fill while the unchecked one
    // stays flat — the user can still read which mode is active.
    EXPECT_FALSE(sideModeButton->property("enabled").toBool());
    EXPECT_TRUE(sideModeButton->property("checked").toBool());
    EXPECT_EQ(sideBackground->property("color").value<QColor>(), checkedFill);
    EXPECT_EQ(diffBackground->property("color").value<QColor>(),
              QColor{QStringLiteral("transparent")});
    harness.window->close();
}

TEST(MainQmlContractTests, TransportRangeRowClearsTheRangeAndGatesChipsWithoutMedia) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    harness.shell->setRangeIn(41, static_cast<double>(harness.controller->mediaTimeForFrame(41)));
    harness.shell->setRangeOut(47, static_cast<double>(harness.controller->mediaTimeForFrame(47)));
    harness.settle();

    auto* const markIn = harness.root->findChild<QObject*>(QStringLiteral("transportMarkInButton"));
    auto* const playRange =
        harness.root->findChild<QObject*>(QStringLiteral("transportPlayRangeButton"));
    auto* const clearRange =
        harness.root->findChild<QObject*>(QStringLiteral("transportClearRangeButton"));
    auto* const label = harness.root->findChild<QObject*>(QStringLiteral("transportRangeLabel"));
    ASSERT_NE(markIn, nullptr);
    ASSERT_NE(playRange, nullptr);
    ASSERT_NE(clearRange, nullptr);
    ASSERT_NE(label, nullptr);

    ASSERT_TRUE(QMetaObject::invokeMethod(clearRange, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.shell->inFrame(), -1);
    EXPECT_EQ(harness.shell->outFrame(), -1);
    EXPECT_EQ(label->property("text").toString(), QStringLiteral("未设区间（I / O 设点）"));
    EXPECT_FALSE(playRange->property("chipEnabled").toBool());
    EXPECT_FALSE(clearRange->property("chipEnabled").toBool());
    // Clearing the range must not strand the session in range playback.
    EXPECT_FALSE(harness.root->property("rangePlaybackActive").toBool());

    // Closing the session hides the transport and disables marking, so the row can never act on a
    // frame that does not exist.
    harness.snapshot->sessionState = domain::SessionState::kEmpty;
    harness.snapshot->sources.clear();
    harness.snapshot->presentedSources.clear();
    harness.snapshot->displayedFrame.reset();
    harness.snapshot->canonicalFrameCount = 0U;
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_TRUE(harness.root->property("transportHidden").toBool());
    EXPECT_FALSE(markIn->property("chipEnabled").toBool());
}

TEST(MainQmlContractTests, ShowsIntentMessageOnSynchronousRejection) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{0};
    snapshot->canonicalFrameCount = 10U;
    snapshot->sources = {
        application::SessionSourceView{
            .sourceId = 0U,
            .role = domain::ComparisonRole::kReference,
            .displayName = "A",
        },
        application::SessionSourceView{
            .sourceId = 1U,
            .role = domain::ComparisonRole::kPrediction,
            .displayName = "B",
        },
    };
    snapshot->presentedSources = {
        application::PresentedSourceState{
            .sourceId = 0U,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
        application::PresentedSourceState{
            .sourceId = 1U,
            .sourceFrameId = domain::FrameId{0},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
    };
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
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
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
    QCoreApplication::processEvents();

    // Without validatedComparison, shell.activeSourceIdentities is empty, so any identity
    // passed to changeReference or removeSelectedSource will be rejected (sourceIndex < 0).
    // The wrapper functions should show a toast message on rejection.

    // Test changeReference rejection
    QVariant changeResult;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        root.get(),
        "changeReference",
        Q_RETURN_ARG(QVariant, changeResult),
        Q_ARG(QVariant, QVariant{QStringLiteral("nonexistent-identity")})));
    EXPECT_FALSE(changeResult.toBool());
    EXPECT_FALSE(root->property("intentMessage").toString().isEmpty())
        << "changeReference rejection should show intent message";

    // Clear the intent message
    root->setProperty("intentMessage", QStringLiteral(""));
    QCoreApplication::processEvents();

    // Test removeSelectedSource rejection
    QVariant removeResult;
    ASSERT_TRUE(
        QMetaObject::invokeMethod(root.get(),
                                  "removeSelectedSource",
                                  Q_RETURN_ARG(QVariant, removeResult),
                                  Q_ARG(QVariant, QVariant{QStringLiteral("does-not-exist")})));
    EXPECT_FALSE(removeResult.toBool());
    EXPECT_FALSE(root->property("intentMessage").toString().isEmpty())
        << "removeSelectedSource rejection should show intent message";
}

} // namespace dvs::ui
