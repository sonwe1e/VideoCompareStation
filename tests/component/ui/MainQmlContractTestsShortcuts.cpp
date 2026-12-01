#include "MainQmlContractHarness.h"

namespace dvs::ui {

// The help table must describe what ReviewShortcuts actually binds. Left/Right step one frame in
// every preset (the player preset once claimed 5-second skips), Shift+arrows and Down/Up step five
// frames, and Home/End / Alt+arrows are listed instead of silently missing.
TEST(MainQmlContractTests, ShortcutHelpMatchesBoundShortcuts) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const shortcutHelp =
        harness.root->findChild<QObject*>(QStringLiteral("shortcutHelpOverlay"));
    ASSERT_NE(shortcutHelp, nullptr);

    const auto helpPairs = [&shortcutHelp](const bool playerPreset) {
        shortcutHelp->setProperty("playerPreset", playerPreset);
        shortcutHelp->setProperty("imagePreset", false);
        return shortcutHelp->property("shortcutModel").toList();
    };
    const auto descriptionFor = [](const QVariantList& model, const QString& keys) {
        for (const QVariant& entry : model) {
            const QVariantList pair = entry.toList();
            if (pair.size() == 2 && pair.front().toString() == keys) {
                return pair.back().toString();
            }
        }
        return QString{};
    };

    for (const bool playerPreset : {false, true}) {
        const QVariantList model = helpPairs(playerPreset);
        ASSERT_GE(model.size(), 10);
        EXPECT_EQ(descriptionFor(model, QStringLiteral("← / →")),
                  QStringLiteral("上一帧 / 下一帧（长按可连续逐帧）"));
        EXPECT_EQ(descriptionFor(model, QStringLiteral("↓ / ↑")),
                  QStringLiteral("后退 / 前进 5 帧"));
        EXPECT_EQ(descriptionFor(model, QStringLiteral("Shift+← / →")),
                  QStringLiteral("后退 / 前进 5 帧"));
        EXPECT_EQ(descriptionFor(model, QStringLiteral("Home / End")),
                  QStringLiteral("第一帧 / 最后一帧"));
        EXPECT_EQ(descriptionFor(model, QStringLiteral("Alt+← / →")),
                  QStringLiteral("垂直分割线左移 / 右移（仅左右切分）"));
        EXPECT_FALSE(descriptionFor(model, QStringLiteral("A / D")).isEmpty());
    }

    // The player preset alone documents the 30-second jumps and its comma/period stepping.
    const QVariantList playerModel = helpPairs(true);
    EXPECT_EQ(descriptionFor(playerModel, QStringLiteral("Ctrl+← / →")),
              QStringLiteral("快退 / 快进 30 秒"));
    EXPECT_FALSE(descriptionFor(playerModel, QStringLiteral(", / .")).isEmpty());
    // VP-K: the timeline wheel has three meanings by zoom state and used to be undocumented.
    // Pin the row so a later editing pass cannot drop it again.
    EXPECT_EQ(descriptionFor(playerModel, QStringLiteral("时间线滚轮")),
              QStringLiteral("Ctrl+滚轮 缩放时间轴；缩放后滚轮平移；未缩放时逐帧（Shift 五帧）"));
    // VP-H: the jump field is only discoverable if the table names it.
    EXPECT_EQ(descriptionFor(playerModel, QStringLiteral("Ctrl+G")),
              QStringLiteral("跳到指定帧或时间码（帧号 / HH:MM:SS:FF，回车跳转）"));
    const QVariantList frameModel = helpPairs(false);
    EXPECT_EQ(descriptionFor(frameModel, QStringLiteral("Ctrl+← / →")),
              QStringLiteral("后退 / 前进 1 秒"));
    // The frame-stepping preset shares the same jump row: it is appended to both models.
    EXPECT_EQ(descriptionFor(frameModel, QStringLiteral("Ctrl+G")),
              QStringLiteral("跳到指定帧或时间码（帧号 / HH:MM:SS:FF，回车跳转）"));
    EXPECT_TRUE(descriptionFor(frameModel, QStringLiteral(", / .")).isEmpty());
}

// The image help table must describe the entries that actually exist after the A/B
// consolidation: the renamed single-image A/B mode, the A/B chips as the direct-selection
// entry, their right-click close, the hold-to-peek, and the new probe colour copy, numeric
// format and Alpha filter. No entry may advertise the removed standalone "切至 A / 切至 B"
// button, which duplicated the chips, the shortcuts and the in-canvas indicator.
TEST(MainQmlContractTests, ImageShortcutHelpDescribesTheRealEntries) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    auto* const shortcutHelp =
        harness.root->findChild<QObject*>(QStringLiteral("shortcutHelpOverlay"));
    ASSERT_NE(shortcutHelp, nullptr);
    shortcutHelp->setProperty("imagePreset", true);
    shortcutHelp->setProperty("playerPreset", false);
    const QVariantList model = shortcutHelp->property("shortcutModel").toList();
    // Nothing from the video presets may leak in: the overlay switches lists wholesale, and a merge
    // would tell image users about a timeline and a frame jump they do not have.
    const auto hasKeys = [](const QVariantList& rows, const QString& keys) {
        for (const QVariant& entry : rows) {
            const QVariantList pair = entry.toList();
            if (pair.size() == 2 && pair.front().toString() == keys) {
                return true;
            }
        }
        return false;
    };
    EXPECT_FALSE(hasKeys(model, QStringLiteral("Ctrl+G")))
        << "the frame-jump shortcut belongs to the video presets";
    EXPECT_FALSE(hasKeys(model, QStringLiteral("时间线滚轮")))
        << "the timeline wheel shortcut belongs to the video presets";
    const auto descriptionFor = [](const QVariantList& rows, const QString& keys) {
        for (const QVariant& entry : rows) {
            const QVariantList pair = entry.toList();
            if (pair.size() == 2 && pair.front().toString() == keys) {
                return pair.back().toString();
            }
        }
        return QString{};
    };
    // The renamed mode, and the shortcut that drives it.
    EXPECT_EQ(descriptionFor(model, QStringLiteral("空格 / T")),
              QStringLiteral("单图 A/B 模式切换 A / B"));
    // The file chips are the primary entry for choosing a side, and their right click closes
    // exactly that side.
    EXPECT_EQ(descriptionFor(model, QStringLiteral("点击 A / B 标签")),
              QStringLiteral("直接选择该侧素材"));
    EXPECT_EQ(descriptionFor(model, QStringLiteral("右键 A / B 标签")),
              QStringLiteral("关闭此侧素材"));
    // Hold-to-peek survives the consolidation.
    EXPECT_TRUE(descriptionFor(model, QStringLiteral("`（按住）/ Shift+`"))
                    .contains(QStringLiteral("按住直看")));
    // The new probe readout entries.
    EXPECT_EQ(descriptionFor(model, QStringLiteral("复制颜色 ▾")),
              QStringLiteral("复制探针样本的 RGB / RGBA / Hex"));
    EXPECT_EQ(descriptionFor(model, QStringLiteral("数值：整数码值 / 归一化浮点")),
              QStringLiteral("只改显示与复制格式，不改像素与统计"));
    EXPECT_EQ(descriptionFor(model, QStringLiteral("Alpha 过滤")),
              QStringLiteral("仅显示 A > T；未通过区域显示中性棋盘格"));
    // IMG-01: the editor-first chord must be discoverable from the image help table, the
    // same surface that documents every other image key.
    EXPECT_EQ(descriptionFor(model, QStringLiteral("Ctrl+Z")), QStringLiteral("撤销"));
    EXPECT_EQ(descriptionFor(model, QStringLiteral("Ctrl+Shift+Z / Ctrl+Y")),
              QStringLiteral("重做"));
    // IMG-08: a magnified picture pans on the arrow keys and PageUp/PageDown keep the folder
    // walk reachable, so the help must describe both meanings instead of only the old one.
    EXPECT_TRUE(descriptionFor(model, QStringLiteral("方向键")).contains(QStringLiteral("平移")));
    EXPECT_TRUE(descriptionFor(model, QStringLiteral("PageUp / PageDown"))
                    .contains(QStringLiteral("放大")));
    // IMG-P2-c: image-only keys that exist in ImageWorkspace.qml must be discoverable here.
    // W and Alt+arrows drive the wipe split line (compare mode 5: W flips the axis,
    // Alt+arrows nudge it on that axis, Shift+Alt takes the larger step); Enter/Esc apply or
    // cancel the active edit selection. Pinning the exact text keeps a later row edit from
    // silently dropping them back out of the table.
    EXPECT_EQ(descriptionFor(model, QStringLiteral("W")),
              QStringLiteral("分割线模式：左右 / 上下 切换分割方向"));
    EXPECT_EQ(descriptionFor(model, QStringLiteral("Alt+方向键")),
              QStringLiteral("分割线模式：微调分割线位置（Shift+Alt 加大步长）"));
    EXPECT_EQ(descriptionFor(model, QStringLiteral("Enter / Esc")),
              QStringLiteral("编辑选区：Enter 应用，Esc 取消"));
    // The removed duplicate must not be documented as if it still existed.
    for (const QVariant& entry : model) {
        const QVariantList pair = entry.toList();
        if (pair.size() != 2) {
            continue;
        }
        EXPECT_NE(pair.front().toString(), QStringLiteral("切至 A / 切至 B"))
            << "the standalone A/B switch button is gone and must not be advertised";
    }
}

// D1/D2/D3 keyboard contract: H owns pure mode (Tab is free for focus navigation again), Z
// flips between fit-window and true 1:1 through the same toggle the canvas double-click
// uses, and T alternates the whole-canvas direct look between the two slots of the actual
// current comparison pair - paused only, so it never competes with playback semantics.
TEST(MainQmlContractTests, HTogglesChromeTabNavigatesAndTAlternatesTheActualPair) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("keys-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("keys-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("key-source", 10), 0);
    }
    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        120,
        400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const reviewShortcuts =
        harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(reviewShortcuts, nullptr);
    const auto shortcutBySequence = [&reviewShortcuts](const QString& wanted) {
        const QList<QObject*> declared =
            reviewShortcuts->findChildren<QObject*>(Qt::FindDirectChildrenOnly);
        for (QObject* const object : declared) {
            if (object->property("sequence").toString() == wanted) {
                return object;
            }
        }
        return static_cast<QObject*>(nullptr);
    };

    // Tab no longer toggles the chrome: it hands focus to the next tab-stop while the
    // interface stays exactly where it was.
    EXPECT_TRUE(harness.root->property("chromeVisible").toBool());
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(viewport, nullptr);
    viewport->forceActiveFocus();
    ASSERT_TRUE(viewport->hasActiveFocus());
    const QQuickItem* const focusedBeforeTab = harness.window->activeFocusItem();
    sendKey(*harness.window, Qt::Key_Tab);
    harness.settle();
    EXPECT_TRUE(harness.root->property("chromeVisible").toBool())
        << "Tab must not toggle the chrome";
    EXPECT_NE(harness.window->activeFocusItem(), focusedBeforeTab)
        << "Tab must move the keyboard focus, not hide the interface";

    // H is the pure-mode key now, in both directions.
    sendKey(*harness.window, Qt::Key_H);
    harness.settle();
    EXPECT_FALSE(harness.root->property("chromeVisible").toBool());
    sendKey(*harness.window, Qt::Key_H);
    harness.settle();
    EXPECT_TRUE(harness.root->property("chromeVisible").toBool());

    // H must stay inert while a text-editing control owns the keyboard. Real user entry:
    // open the manual-anchor dialog and focus its editable canonical-frame spin box. Honest
    // scope note: with the dialog open the input context is BOTH modal and text-editing, so
    // this proves the user-facing guarantee (H never hides the interface while an editable
    // spin box holds focus) but not the text guard in isolation from the popup guard; the
    // context ladder orders modal above text, and the inspector's threshold spin box (a
    // non-modal editable site) lives inside a loader that this small-window harness never
    // instantiates, so the isolated non-modal case stays a recorded limitation.
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "openManualAnchorsDialog"));
    harness.settle();
    // Popup content lives under the window's overlay, not under the root item's scene-graph
    // subtree - start the objectName walk from the window content item.
    auto* const spinBox =
        findItemByName(harness.window->contentItem(), QStringLiteral("canonicalAnchorFrame"));
    ASSERT_NE(spinBox, nullptr);
    EXPECT_TRUE(spinBox->isVisible())
        << "the anchor dialog's editable spin box must be visible once the dialog opens";
    spinBox->forceActiveFocus();
    harness.settle();
    // Editable spin boxes forward focus to their internal editor, so the window's active
    // focus item is the editor - inside the spin box, whose textEditingInputContext puts the
    // input context on that chain.
    QQuickItem* const focusItem = harness.window->activeFocusItem();
    ASSERT_NE(focusItem, nullptr);
    ASSERT_NE(focusItem, viewport) << "focus must have moved into the spin box's editor";
    bool focusInsideSpinBox = false;
    for (const QQuickItem* cursor = focusItem; cursor != nullptr; cursor = cursor->parentItem()) {
        if (cursor == spinBox) {
            focusInsideSpinBox = true;
            break;
        }
    }
    ASSERT_TRUE(focusInsideSpinBox) << "focus must land inside the editable spin box";
    sendKey(*harness.window, Qt::Key_H);
    harness.settle();
    EXPECT_TRUE(harness.root->property("chromeVisible").toBool())
        << "H must be inert while an editable spin box holds the focus";
    // Leave the edit context exactly the way a user would: Esc closes the dialog and the
    // viewport takes the keyboard back.
    sendKey(*harness.window, Qt::Key_Escape);
    harness.settle();
    viewport->forceActiveFocus();
    harness.settle();

    // The dialog scenario couples the popup guard with the text guard. This isolates the
    // text guard alone: a visible, non-modal, test-owned TextInput declares the same
    // textEditingInputContext contract the editable spin boxes implement. Focus it for real,
    // press H, and require that the keystroke reached the text (real keyboard routing) while
    // the chrome stays put; handing focus back must make H toggle again.
    QQmlComponent textProbeComponent{&harness.engine};
    textProbeComponent.setData(
        "import QtQuick\nTextInput { objectName: \"hGuardTextProbe\"; property bool "
        "textEditingInputContext: true; width: 140; height: 22; x: 8; y: 8; color: \"white\" }",
        QUrl{QStringLiteral("qrc:/h-guard-text-probe")});
    ASSERT_EQ(textProbeComponent.status(), QQmlComponent::Ready)
        << componentErrors(textProbeComponent);
    QQuickItem* const textProbe = qobject_cast<QQuickItem*>(textProbeComponent.create());
    ASSERT_NE(textProbe, nullptr);
    textProbe->setParentItem(harness.window->contentItem());
    textProbe->forceActiveFocus();
    harness.settle();
    ASSERT_EQ(harness.window->activeFocusItem(), textProbe)
        << "the non-modal text probe must own the keyboard";
    // postEvent keys carry their text explicitly (the constructor does not synthesize it),
    // and both guard and positive control use the same primitive: the same H key event
    // posted to the window must reach the focused target through the normal dispatch, so a
    // difference between the two scenarios isolates the focus context rather than the
    // sending mechanism.
    const auto postHKey = [&window = *harness.window]() {
        QCoreApplication::postEvent(
            &window,
            new QKeyEvent{QEvent::KeyPress, Qt::Key_H, Qt::NoModifier, QStringLiteral("h")});
        QCoreApplication::postEvent(
            &window,
            new QKeyEvent{QEvent::KeyRelease, Qt::Key_H, Qt::NoModifier, QStringLiteral("h")});
    };
    postHKey();
    harness.settle();
    EXPECT_TRUE(harness.root->property("chromeVisible").toBool())
        << "H must be inert while a non-modal text input owns the focus";
    EXPECT_EQ(textProbe->property("text").toString(), QStringLiteral("h"))
        << "the keystroke must reach the text input, not be swallowed silently";
    // Positive control with the same event primitive: the identical posted H must toggle
    // once focus is back on the viewport, proving the guard difference is the focus context.
    viewport->forceActiveFocus();
    harness.settle();
    postHKey();
    harness.settle();
    EXPECT_FALSE(harness.root->property("chromeVisible").toBool())
        << "with focus back on the viewport, H toggles the chrome again";
    postHKey();
    harness.settle();
    EXPECT_TRUE(harness.root->property("chromeVisible").toBool());
    delete textProbe;

    // Hiding the chrome shows the restore pill, and the pill names H - never the retired
    // Tab binding the D1 rebind removed.
    sendKey(*harness.window, Qt::Key_H);
    harness.settle();
    EXPECT_FALSE(harness.root->property("chromeVisible").toBool());
    auto* const restorePill =
        harness.root->findChild<QQuickItem*>(QStringLiteral("chromeRestorePill"));
    ASSERT_NE(restorePill, nullptr);
    EXPECT_TRUE(restorePill->isVisible());
    // The pill is a capsule with a glass background and a border: a zero-width rectangle still
    // exposes its centred text but paints no pill at all, which is how it shipped before this
    // assertion existed.
    EXPECT_GE(restorePill->width(), 1.0) << "the restore pill has no area to paint";
    QQuickItem* pillContentRow = nullptr;
    for (QQuickItem* const child : restorePill->childItems()) {
        if (child->inherits("QQuickRow")) {
            pillContentRow = child;
        }
    }
    ASSERT_NE(pillContentRow, nullptr) << "the restore pill lost its content row";
    EXPECT_GE(restorePill->width(), pillContentRow->implicitWidth())
        << "the pill background must cover its content";
    QString pillText;
    const QList<QQuickItem*> pillChildren = restorePill->findChildren<QQuickItem*>();
    for (const QQuickItem* const child : pillChildren) {
        const QString candidate = child->property("text").toString();
        if (!candidate.isEmpty()) {
            pillText += candidate;
            pillText += QLatin1Char(' ');
        }
    }
    EXPECT_NE(pillText.indexOf(QString::fromUtf8("按 H")), -1)
        << "the restore pill must name the H binding";
    EXPECT_EQ(pillText.indexOf(QStringLiteral("Tab")), -1)
        << "the restore pill must not advertise the retired Tab binding";
    sendKey(*harness.window, Qt::Key_H);
    harness.settle();
    EXPECT_TRUE(harness.root->property("chromeVisible").toBool());

    // T alternates the direct look over the actual pair. With sources A/B the effective
    // edge is A<->B, so the canvas focus flips 0 -> 1 -> 0.
    QObject* const pairLookKey = shortcutBySequence(QStringLiteral("T"));
    ASSERT_NE(pairLookKey, nullptr);
    EXPECT_TRUE(pairLookKey->property("enabled").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(pairLookKey, "activated"));
    harness.settle();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 0)
        << "the first T enters the direct look on the pair's first slot";
    ASSERT_TRUE(QMetaObject::invokeMethod(pairLookKey, "activated"));
    harness.settle();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 1)
        << "the second T flips to the pair's second slot";
    ASSERT_TRUE(QMetaObject::invokeMethod(pairLookKey, "activated"));
    harness.settle();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 0) << "T keeps alternating inside the current pair";

    // While playing, T stays inert: no focus flip, no playback command.
    harness.snapshot->playbackState = domain::PlaybackState::kPlaying;
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(harness.root->property("playing").toBool());
    harness.submitted.clear();
    ASSERT_TRUE(QMetaObject::invokeMethod(pairLookKey, "activated"));
    harness.settle();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 0)
        << "a playing session keeps T away from the canvas focus";
    EXPECT_TRUE(harness.submitted.empty()) << "T must not inject playback commands while playing";
    harness.snapshot->playbackState = domain::PlaybackState::kPaused;
    harness.controller->refreshProjection();
    harness.settle();

    // Z shares the double-click toggle: one press leaves the fit state, a second press
    // returns to it (the exact native target is the pixel badge's own contract).
    QObject* const nativeFitKey = shortcutBySequence(QStringLiteral("Z"));
    ASSERT_NE(nativeFitKey, nullptr);
    EXPECT_TRUE(nativeFitKey->property("enabled").toBool());
    auto* const surface = viewport->property("surface").value<QObject*>();
    ASSERT_NE(surface, nullptr);
    const qreal fitScale = surface->property("viewScale").toReal();
    ASSERT_TRUE(QMetaObject::invokeMethod(nativeFitKey, "activated"));
    harness.settle();
    const qreal nativeScale = surface->property("viewScale").toReal();
    EXPECT_NE(nativeScale, fitScale) << "Z must leave the fit state";
    ASSERT_TRUE(QMetaObject::invokeMethod(nativeFitKey, "activated"));
    harness.settle();
    EXPECT_NEAR(surface->property("viewScale").toReal(), fitScale, 1e-6)
        << "the second Z returns to fit";
}

// D3: three predictions with NO explicit GT reference. The C candidate switch must name the
// reason through the visible feedback channel and leave the committed pair untouched instead
// of silently anchoring on source A (the ReviewController canonical-source fallback stays a
// general read-path fallback, not a switch anchor), and the hold-to-peek GT entry - the
// mode-bar button and the backtick hold alike - stays unavailable for the same reason.
// E1: the viewport wipe-orientation button is the discoverable axis entry. Its hit area
// must meet the 32 px theme minimum even though ViewCommandButton defaults to 24 px; a real
// click (window mouse events) must flip the axis, keep the ratio and the view transform, and
// swap the label halves (左右 <-> 上下).
TEST(MainQmlContractTests, ViewportWipeOrientationButtonMeetsHitMinimumAndTogglesAxis) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> paths;
    for (const char name : {'a', 'b'}) {
        paths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"pair-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(paths.back().wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("pair-source", 11), 0);
    }
    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, paths, rate.value(), 120, 400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    ASSERT_EQ(harness.controller->sourceCount(), 2);

    // Switch the video session into wipe mode through the real preference.
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::Wipe);
    harness.window->requestActivate();
    harness.settleAnimations();
    static_cast<void>(harness.window->grabWindow());

    auto* const button =
        harness.root->findChild<QQuickItem*>(QStringLiteral("viewportWipeOrientationButton"));
    ASSERT_NE(button, nullptr);
    EXPECT_TRUE(button->isVisible());
    EXPECT_GE(button->height(), 32.0)
        << "the new entry must meet the 32 px hit-area minimum on its own instance";

    // The orientation state lives on the dualVideoSurface (the viewport mirrors it). Main
    // has no such property, and reading a missing QVariant there converts to 0 - which
    // would make the initial assertion vacuously pass and the post-click one fail. Assert
    // the QVariant is valid before comparing, and set a non-default view first so the
    // "keeps the view" checks cannot be satisfied by a reset to defaults.
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    const QVariant orientationBefore = surface->property("wipeOrientation");
    ASSERT_TRUE(orientationBefore.isValid());
    EXPECT_EQ(orientationBefore.toInt(), 0) << "a fresh session starts vertical";

    const QString verticalLabel = button->property("text").toString();
    EXPECT_NE(verticalLabel.indexOf(QString::fromUtf8("左右")), -1)
        << "vertical label must name 左右 halves";

    // Non-default view through the real interaction API: if the axis toggle reset the view,
    // these saved values would not survive. zoomAt/panBy are Q_INVOKABLE on the typed
    // surface; the QQuickItem* handle cannot call them directly.
    auto* const typedSurface = qobject_cast<ComparisonSurface*>(surface);
    ASSERT_NE(typedSurface, nullptr);
    typedSurface->zoomAt(0.5, 0.5, 1.25);
    typedSurface->panBy(0.05, -0.05);
    harness.settle();
    const qreal ratioBefore = surface->property("wipePosition").toReal();
    const qreal scaleBefore = surface->property("viewScale").toReal();
    const qreal centerXBefore = surface->property("viewCenterX").toReal();
    const qreal centerYBefore = surface->property("viewCenterY").toReal();

    // Real click at the button centre through window mouse events.
    const QPointF buttonCenter =
        button->mapToScene(QPointF{button->width() / 2, button->height() / 2});
    sendMouseMove(*harness.window, buttonCenter);
    harness.settleAnimations();
    SCOPED_TRACE(::testing::Message()
                 << "button enabled=" << button->isEnabled() << " opacity=" << button->opacity()
                 << " mode=" << surface->property("viewMode").toInt()
                 << " input=" << harness.root->property("inputContext").toInt());
    sendMousePress(*harness.window, buttonCenter);
    sendMouseRelease(*harness.window, buttonCenter);
    harness.settle();

    const QVariant orientationAfter = surface->property("wipeOrientation");
    ASSERT_TRUE(orientationAfter.isValid());
    EXPECT_EQ(orientationAfter.toInt(), 1) << "one real click must switch to the horizontal axis";
    const QString horizontalLabel = button->property("text").toString();
    EXPECT_NE(horizontalLabel.indexOf(QString::fromUtf8("上下")), -1)
        << "horizontal label must name 上下 halves";
    EXPECT_EQ(surface->property("wipePosition").toReal(), ratioBefore)
        << "axis toggle keeps the split ratio";
    EXPECT_EQ(surface->property("viewScale").toReal(), scaleBefore) << "axis toggle keeps the zoom";
    EXPECT_DOUBLE_EQ(surface->property("viewCenterX").toReal(), centerXBefore)
        << "axis toggle keeps the pan X";
    EXPECT_DOUBLE_EQ(surface->property("viewCenterY").toReal(), centerYBefore)
        << "axis toggle keeps the pan Y";

    // Second click returns to vertical.
    const QPointF buttonCenter2 =
        button->mapToScene(QPointF{button->width() / 2, button->height() / 2});
    sendMousePress(*harness.window, buttonCenter2);
    sendMouseRelease(*harness.window, buttonCenter2);
    harness.settle();
    const QVariant orientationBack = surface->property("wipeOrientation");
    ASSERT_TRUE(orientationBack.isValid());
    EXPECT_EQ(orientationBack.toInt(), 0);
}

// E1 keyboard evidence: W toggles the wipe split axis only while a real wipe composite is
// on screen, and the Alt arrow pairs are gated to their real axes - in vertical, Alt+Left/
// Right move the split and Alt+Up/Down are inert; in horizontal the roles swap. Real window
// key events drive everything, and the moves route through the same
// wipePositionRequested -> root.wipePosition -> surface path the handle drag uses.
TEST(MainQmlContractTests, WipeAxisKeyboardGatesMatchTheRealAxes) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> paths;
    for (const char name : {'a', 'b'}) {
        paths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"pair-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(paths.back().wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("pair-source", 11), 0);
    }
    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, paths, rate.value(), 120, 400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::Wipe);
    harness.window->requestActivate();
    harness.settleAnimations();
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(viewport, nullptr);
    viewport->forceActiveFocus();
    static_cast<void>(harness.window->grabWindow());
    harness.settle();
    SCOPED_TRACE(::testing::Message()
                 << "window active=" << harness.window->isActive()
                 << " wipe=" << harness.root->property("wipeMode").toBool()
                 << " global=" << harness.root->property("globalMediaShortcutsEnabled").toBool()
                 << " input=" << harness.root->property("inputContext").toInt());

    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    const QVariant orientationBefore = surface->property("wipeOrientation");
    ASSERT_TRUE(orientationBefore.isValid());
    EXPECT_EQ(orientationBefore.toInt(), 0) << "vertical starts the session";

    // W toggles vertical -> horizontal while the composite is live.
    sendKey(*harness.window, Qt::Key_W);
    harness.settle();
    EXPECT_EQ(surface->property("wipeOrientation").toInt(), 1)
        << "W must switch the split axis to horizontal";

    // In horizontal, Alt+Left/Right must be inert: the split no longer moves along X.
    harness.root->setProperty("wipePosition", QVariant{0.5});
    harness.settle();
    sendKey(*harness.window, Qt::Key_Left, Qt::AltModifier);
    harness.settle();
    EXPECT_EQ(harness.root->property("wipePosition").toDouble(), 0.5)
        << "Alt+Left must stay inert in horizontal mode";
    // Alt+Up moves the split up along Y (ratio 0.5 -> 0.49). The delta is a normalized
    // split-ratio step applied to the single ratio state, so the step is exact and identical
    // with normal chrome and in immersive mode (no outer-frame vs surface extent mixing).
    sendKey(*harness.window, Qt::Key_Up, Qt::AltModifier);
    harness.settle();
    EXPECT_NEAR(harness.root->property("wipePosition").toDouble(), 0.49, 1e-6)
        << "Alt+Up must move the horizontal split";

    // Back to vertical: the roles swap. Alt+Up/Down inert, Alt+Left moves.
    sendKey(*harness.window, Qt::Key_W);
    harness.settle();
    EXPECT_EQ(surface->property("wipeOrientation").toInt(), 0);
    harness.root->setProperty("wipePosition", QVariant{0.5});
    harness.settle();
    sendKey(*harness.window, Qt::Key_Up, Qt::AltModifier);
    harness.settle();
    EXPECT_EQ(harness.root->property("wipePosition").toDouble(), 0.5)
        << "Alt+Up must stay inert in vertical mode";
    sendKey(*harness.window, Qt::Key_Left, Qt::AltModifier);
    harness.settle();
    EXPECT_NEAR(harness.root->property("wipePosition").toDouble(), 0.49, 1e-6)
        << "Alt+Left must move the vertical split";
}

// E3: the controller-level ping-pong toggle flips ONLY the walk intent on the current
// loop interval. Each toggle submits SetPlaybackRangeCommand with the SAME [in, out] and
// loop=true; without an armed interval it is a refusal, not a new range. The harness
// snapshot is a manually driven fixture: after every command the fixture is advanced by
// the production projection protocol (the real coordinator projects range/loop/pingPong
// into its published snapshot), so settle-time refreshes keep the controller view
// consistent instead of silently clearing the optimistic projection.
TEST(MainQmlContractTests, PingPongToggleFlipsIntentWithoutTouchingTheInterval) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> paths;
    for (const char name : {'a', 'b'}) {
        paths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"pair-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(paths.back().wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("pair-source", 11), 0);
    }
    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, paths, rate.value(), 120, 400'000));
    harness.snapshot->displayedFrame = domain::FrameId{15};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    // Without a range: the toggle refuses instead of inventing an interval.
    EXPECT_FALSE(harness.controller->togglePlaybackRangePingPong());

    // Arm a loop range, then flip the walk intent twice through the real controller entry.
    // After each command the fixture snapshot is advanced exactly as the real coordinator
    // would project it (setPlaybackRange -> loop state; toggle -> flipped pingPong).
    ASSERT_TRUE(harness.controller->setPlaybackRange(10, 20, true));
    harness.snapshot->playbackRangeIn = domain::FrameId{10};
    harness.snapshot->playbackRangeOut = domain::FrameId{20};
    harness.snapshot->playbackRangeLoop = true;
    harness.snapshot->playbackRangePingPong = false;
    harness.settle();
    EXPECT_EQ(harness.controller->playbackRangeIn(), 10)
        << "the armed range must survive projection before the toggle";
    EXPECT_EQ(harness.controller->playbackRangeOut(), 20);

    ASSERT_TRUE(harness.controller->togglePlaybackRangePingPong());
    harness.snapshot->playbackRangePingPong = true;
    harness.settle();
    EXPECT_TRUE(harness.controller->playbackRangePingPong());

    ASSERT_TRUE(harness.controller->togglePlaybackRangePingPong());
    harness.snapshot->playbackRangePingPong = false;
    harness.settle();
    EXPECT_FALSE(harness.controller->playbackRangePingPong());

    std::vector<
        std::pair<std::optional<bool>, std::optional<std::pair<std::int64_t, std::int64_t>>>>
        rangeCommands;
    for (const application::PlaybackCommand& command : harness.submitted) {
        const auto* setRange = std::get_if<application::SetPlaybackRangeCommand>(&command);
        if (setRange == nullptr) {
            continue;
        }
        std::optional<std::pair<std::int64_t, std::int64_t>> interval;
        if (setRange->range.has_value()) {
            interval = {setRange->range->inInclusive.value(),
                        setRange->range->outInclusive.value()};
        }
        rangeCommands.push_back({setRange->pingPong, interval});
    }
    // Session setup may legitimately submit its own range command; the LAST THREE are ours:
    // arm(loop, no ping-pong) -> toggle ON -> toggle OFF, all on the same [10, 20].
    ASSERT_GE(rangeCommands.size(), 3U);
    const auto& arm = rangeCommands[rangeCommands.size() - 3U];
    const auto& on = rangeCommands[rangeCommands.size() - 2U];
    const auto& off = rangeCommands[rangeCommands.size() - 1U];
    ASSERT_TRUE(arm.first.has_value() && on.first.has_value() && off.first.has_value());
    EXPECT_FALSE(*arm.first) << "arming sets loop without the walk";
    EXPECT_TRUE(*on.first) << "the first toggle must turn the walk ON";
    EXPECT_FALSE(*off.first) << "the second toggle must turn the walk OFF";
    for (const auto* entry : {&arm, &on, &off}) {
        ASSERT_TRUE(entry->second.has_value());
        EXPECT_EQ(entry->second->first, 10);
        EXPECT_EQ(entry->second->second, 20);
    }

    // E3 ENTRY CHAIN (still open): set-range -> toggle ON -> real playRange must submit
    // StartRangePlaybackCommand with pingPong=true. The product fix is in (playRange
    // forwards view_.playbackRangePingPong); the harness-level run of this chain needs the
    // fixture advanced for the playback generation as well and stays on the open list.
}
TEST(MainQmlContractTests, CandidateSwitchWithoutReferenceReportsInsteadOfAnchoringOnA) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> paths;
    for (const char name : {'p', 'q', 'r'}) {
        paths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"pair-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(paths.back().wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("pair-source", 11), 0);
    }
    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installAllPredictionVideoSet(harness.snapshot, paths, rate.value(), 120, 400'000))
        << "an all-prediction three-source set must validate";
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    ASSERT_EQ(harness.controller->sourceCount(), 3);
    // The real projection keeps the canonical fallback in referenceSourceIndex, so the
    // explicit-GT flag is the fact the gate must read: canonical >= 0 but no reference role.
    const int canonicalIndex = harness.controller->canonicalSourceIndex();
    ASSERT_GE(canonicalIndex, 0) << "the no-reference counterexample needs canonical >= 0";
    EXPECT_EQ(harness.root->property("referenceSourceIndex").toInt(), canonicalIndex);
    EXPECT_FALSE(harness.root->property("hasExplicitReference").toBool())
        << "this test needs the all-prediction session: no explicit GT role";

    const int edgeBefore = harness.root->property("differenceEdge").toInt();
    const std::size_t commandsBefore = harness.submitted.size();
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "switchCandidateEdge"));
    harness.settle();
    const QString feedback = harness.root->property("intentMessage").toString();
    EXPECT_TRUE(feedback.contains(QString::fromUtf8("未设置参考")))
        << "the refused switch must say why; got: " << feedback.toStdString();
    EXPECT_EQ(harness.root->property("differenceEdge").toInt(), edgeBefore)
        << "the committed pair must not change without a GT anchor";
    EXPECT_EQ(harness.submitted.size(), commandsBefore)
        << "the refused switch must not submit a pair command";

    // The hold-to-peek GT entry follows the same availability: the mode-bar button is hidden
    // and a real backtick press/release never shows the raw reference.
    auto* const peekButton = findItemByName(qobject_cast<QQuickItem*>(harness.root.get()),
                                            QStringLiteral("differencePeekButton"));
    if (peekButton != nullptr) {
        EXPECT_FALSE(peekButton->isVisible())
            << "the peek button must stay hidden without an identifiable reference";
    }
    EXPECT_FALSE(harness.root->property("differencePeekAvailable").toBool());
    // A manual press (the hold arms through the window-level watcher) proves the hold is
    // inert WHILE pressed, not merely that it ends.
    QKeyEvent backtickPress{QEvent::KeyPress, Qt::Key_QuoteLeft, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &backtickPress);
    harness.settle();
    EXPECT_FALSE(harness.root->property("differencePeekActive").toBool())
        << "the backtick hold must stay inert while pressed without a GT reference";
    QKeyEvent backtickRelease{QEvent::KeyRelease, Qt::Key_QuoteLeft, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &backtickRelease);
    harness.settle();
    EXPECT_FALSE(harness.root->property("differencePeekActive").toBool());
}

TEST(MainQmlContractTests, TAlternatesTheActualThreeSourcePairWithRealKeys) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> paths;
    for (const char name : {'x', 'y', 'z'}) {
        paths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"pair-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(paths.back().wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("pair-source", 11), 0);
    }
    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, paths, rate.value(), 120, 400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    // GT on session slot 1 (source B), so the anchor is not the zero slot.
    identifyReferenceSlot(harness.snapshot, 1);
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    ASSERT_EQ(harness.controller->sourceCount(), 3);
    // The explicit-GT projection: a validated reference role shows up as the flag, while the
    // index keeps pointing at the reference slot for its existing readers.
    EXPECT_TRUE(harness.root->property("hasExplicitReference").toBool())
        << "an identified reference role must project the explicit-GT flag";
    EXPECT_EQ(harness.root->property("referenceSourceIndex").toInt(), 1);

    // Switch the effective comparison pair to B<->C through the real Main edge applier.
    const QVariantList edges = harness.root->property("differenceEdges").toList();
    int targetPreference = -1;
    bool foundEdge = false;
    for (const QVariant& entry : edges) {
        const QVariantMap edge = entry.toMap();
        if (edge.value(QStringLiteral("firstSourceId")).toInt() == 1 &&
            edge.value(QStringLiteral("secondSourceId")).toInt() == 2) {
            targetPreference = edge.value(QStringLiteral("preferenceValue")).toInt();
            foundEdge = true;
            break;
        }
    }
    ASSERT_TRUE(foundEdge) << "the B<->C edge must exist in a three-source session";
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "applyDifferenceEdge", Q_ARG(QVariant, QVariant{targetPreference})));
    harness.settle();
    // The fake session accepts the pair switch exactly like the application layer would (the
    // precedent is the DualReferenceDifference harness): the submitted pair lands in the
    // snapshot so the projection reflects the switch, and a succeeded terminal clears the
    // controller's pending-command state so `busy` does not hold the real-key T path below
    // disabled for the rest of the test.
    ASSERT_TRUE(std::holds_alternative<application::SetActiveComparisonPairCommand>(
        harness.submitted.back()));
    {
        const auto& pairCommand =
            std::get<application::SetActiveComparisonPairCommand>(harness.submitted.back());
        ASSERT_TRUE(pairCommand.pair.has_value());
        auto accepted = std::make_shared<application::SessionSnapshot>(*harness.snapshot);
        accepted->activeComparisonPair = *pairCommand.pair;
        harness.snapshot = accepted;
    }
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(harness.submitted.back()),
        .outcome = application::CommandOutcome::Succeeded,
    });
    // The real-key T shortcut is enabled only while the controller is idle, and the fake
    // session must complete EVERY accepted command the way the application layer does - the
    // startup pair-policy handshakes included - or the oldest pending command keeps `busy`
    // true and a real key press finds the shortcut disabled.
    for (const application::PlaybackCommand& command : harness.submitted) {
        harness.terminals.push_back(application::CommandTerminal{
            .context = application::commandContext(command),
            .outcome = application::CommandOutcome::Succeeded,
        });
    }
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_FALSE(harness.controller->busy()) << "the session must be idle before the real keys";
    EXPECT_EQ(harness.root->property("differenceFirstSlot").toInt(), 1);
    EXPECT_EQ(harness.root->property("differenceSecondSlot").toInt(), 2);

    // Real key delivery (window events, not signal synthesis): T enters the direct look on
    // the pair's first slot (1 = B), the next press flips to slot 2 (C).
    QObject* const reviewShortcuts =
        harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(reviewShortcuts, nullptr);
    QObject* const pairLookKey = [&reviewShortcuts]() {
        const QList<QObject*> declared =
            reviewShortcuts->findChildren<QObject*>(Qt::FindDirectChildrenOnly);
        for (QObject* const object : declared) {
            if (object->property("sequence").toString() == QStringLiteral("T")) {
                return object;
            }
        }
        return static_cast<QObject*>(nullptr);
    }();
    ASSERT_NE(pairLookKey, nullptr);
    // A real key press reaches the shortcut only through its enabled gate, so pin the gate
    // itself: an accidental regression here would otherwise look like "T does nothing".
    EXPECT_TRUE(pairLookKey->property("enabled").toBool())
        << "videoViewShortcutsEnabled="
        << harness.root->property("videoViewShortcutsEnabled").toInt()
        << " inputContext=" << harness.root->property("inputContext").toInt()
        << " overlayVisible=" << harness.root->property("overlayVisible").toInt()
        << " playing=" << harness.root->property("playing").toInt();
    // QML Shortcuts reach activation through the focus item's ShortcutOverride delivery; a
    // real session always has a focused stage (HToggles parks focus the same way before its
    // real keys). Without one the synthesized key press finds no delivery path.
    auto* const stage =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(stage, nullptr);
    stage->forceActiveFocus();
    QKeyEvent tPress{QEvent::KeyPress, Qt::Key_T, Qt::NoModifier};
    QKeyEvent tRelease{QEvent::KeyRelease, Qt::Key_T, Qt::NoModifier};
    static_cast<void>(QCoreApplication::sendEvent(harness.window, &tPress));
    static_cast<void>(QCoreApplication::sendEvent(harness.window, &tRelease));
    harness.settle();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 1)
        << "T must enter on the actual pair's first slot (B), not a hardcoded A";
    static_cast<void>(QCoreApplication::sendEvent(harness.window, &tPress));
    static_cast<void>(QCoreApplication::sendEvent(harness.window, &tRelease));
    harness.settle();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 2)
        << "the second T flips to the actual pair's second slot (C)";

    // Playing sessions keep T inert: no flip, no playback command.
    harness.snapshot->playbackState = domain::PlaybackState::kPlaying;
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(harness.root->property("playing").toBool());
    harness.submitted.clear();
    static_cast<void>(QCoreApplication::sendEvent(harness.window, &tPress));
    static_cast<void>(QCoreApplication::sendEvent(harness.window, &tRelease));
    harness.settle();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 2);
    EXPECT_TRUE(harness.submitted.empty());
}

// Digit keys switch comparison modes with the mode bar's own availability (pair modes need
// two sources, three-source modes stay disabled here), F/+/- drive the viewport zoom path, and
// the backtick hold/lock pair drives the raw-reference peek. The help table must be the
// entries ReviewShortcuts itself declares plus the static mouse tails - not a hand-maintained
// copy.
TEST(MainQmlContractTests, ViewShortcutsSwitchModesZoomAndGenerateHelp) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const reviewShortcuts =
        harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(reviewShortcuts, nullptr);
    auto* const shortcutHelp =
        harness.root->findChild<QObject*>(QStringLiteral("shortcutHelpOverlay"));
    ASSERT_NE(shortcutHelp, nullptr);

    // Shortcut objects carry their declared sequence either as `sequence` or as the first
    // entry of `sequences`; the property itself is the reliable marker among the binding
    // table's direct children.
    const auto shortcutBySequence = [&reviewShortcuts](const QString& wanted) {
        const QList<QObject*> declared =
            reviewShortcuts->findChildren<QObject*>(Qt::FindDirectChildrenOnly);
        for (QObject* const object : declared) {
            if (!object->property("sequence").isValid() &&
                !object->property("sequences").isValid()) {
                continue;
            }
            QString sequence = object->property("sequence").toString();
            if (sequence.isEmpty()) {
                const QVariantList multi = object->property("sequences").toList();
                if (!multi.isEmpty()) {
                    sequence = multi.front().toString();
                }
            }
            if (sequence == wanted) {
                return object;
            }
        }
        return static_cast<QObject*>(nullptr);
    };

    // Two sources: pair-mode keys available, three-source modes follow the mode bar and stay
    // disabled until a third source exists. Keys are driven by emitting each Shortcut's own
    // `activated` signal: the ctest process cannot take window foreground, and Qt matches
    // ApplicationShortcuts only in the active window, so real key events would couple this
    // contract to the runner's foreground rights instead of the bindings under test.
    QObject* const sideKey = shortcutBySequence(QStringLiteral("1"));
    ASSERT_NE(sideKey, nullptr);
    QObject* const wipeKey = shortcutBySequence(QStringLiteral("2"));
    ASSERT_NE(wipeKey, nullptr);
    QObject* const differenceKey = shortcutBySequence(QStringLiteral("3"));
    ASSERT_NE(differenceKey, nullptr);
    QObject* const threeUpKey = shortcutBySequence(QStringLiteral("4"));
    ASSERT_NE(threeUpKey, nullptr);
    EXPECT_TRUE(sideKey->property("enabled").toBool());
    EXPECT_FALSE(threeUpKey->property("enabled").toBool());

    ASSERT_TRUE(QMetaObject::invokeMethod(sideKey, "activated"));
    EXPECT_EQ(harness.preferences.viewModeCode(), ComparisonSurface::SideBySide);
    ASSERT_TRUE(QMetaObject::invokeMethod(wipeKey, "activated"));
    EXPECT_EQ(harness.preferences.viewModeCode(), ComparisonSurface::Wipe);
    ASSERT_TRUE(QMetaObject::invokeMethod(differenceKey, "activated"));
    EXPECT_EQ(harness.preferences.viewModeCode(), ComparisonSurface::Difference);
    harness.settle();

    // Zoom and view-command shortcuts exist and stay enabled with a drawable stage; the
    // viewport-side semantics (fit/native toggle, centred zoom step) are pinned by
    // ViewportPixelScaleTests against real mocked geometry. Pressing them must leave the
    // comparison mode untouched.
    QObject* const fitKey = shortcutBySequence(QStringLiteral("F"));
    ASSERT_NE(fitKey, nullptr);
    QObject* const nativeKey = shortcutBySequence(QStringLiteral("Ctrl+0"));
    ASSERT_NE(nativeKey, nullptr);
    QObject* const zoomInKey = shortcutBySequence(QStringLiteral("Plus"));
    ASSERT_NE(zoomInKey, nullptr);
    QObject* const resetKey = shortcutBySequence(QStringLiteral("R"));
    ASSERT_NE(resetKey, nullptr);
    // D4: the backtick is a real hold now (a window-level watcher, not a Shortcut): press
    // shows the raw reference view, release restores the difference view, auto-repeat pairs
    // never re-trigger it, and a release carrying a modifier pressed mid-hold still ends it.
    // Shift+backtick remains the lock, and a plain hold never unlocks a locked peek.
    QObject* const peekToggleKey = shortcutBySequence(QStringLiteral("`"));
    EXPECT_EQ(peekToggleKey, nullptr) << "the backtick must not be a toggle Shortcut any more";
    QObject* const peekLockKey = shortcutBySequence(QStringLiteral("Shift+`"));
    ASSERT_NE(peekLockKey, nullptr);
    EXPECT_TRUE(fitKey->property("enabled").toBool());
    EXPECT_TRUE(nativeKey->property("enabled").toBool());
    EXPECT_TRUE(zoomInKey->property("enabled").toBool());
    EXPECT_TRUE(resetKey->property("enabled").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(fitKey, "activated"));
    ASSERT_TRUE(QMetaObject::invokeMethod(zoomInKey, "activated"));
    ASSERT_TRUE(QMetaObject::invokeMethod(resetKey, "activated"));
    EXPECT_EQ(harness.preferences.viewModeCode(), ComparisonSurface::Difference);

    // The peek names the reference (GT) source, so the session must identify one.
    EXPECT_TRUE(harness.root->property("differenceMode").toBool());
    identifyReferenceSlot(harness.snapshot, 0);
    harness.controller->refreshProjection();
    harness.settle();
    const auto sendBacktick = [&harness](const QEvent::Type type,
                                         const Qt::KeyboardModifiers modifiers = Qt::NoModifier,
                                         const bool autoRepeat = false) {
        QKeyEvent event{type, Qt::Key_QuoteLeft, modifiers, QStringLiteral("`"), autoRepeat, 1};
        static_cast<void>(QCoreApplication::sendEvent(harness.window, &event));
        QCoreApplication::processEvents();
    };
    // Basic hold: press shows, release restores.
    sendBacktick(QEvent::KeyPress);
    EXPECT_TRUE(harness.root->property("differencePeekActive").toBool());
    sendBacktick(QEvent::KeyRelease);
    EXPECT_FALSE(harness.root->property("differencePeekActive").toBool());
    // Auto-repeat pairs (press and release alike) never change the hold.
    sendBacktick(QEvent::KeyPress);
    sendBacktick(QEvent::KeyPress, Qt::NoModifier, true);
    sendBacktick(QEvent::KeyRelease, Qt::NoModifier, true);
    sendBacktick(QEvent::KeyPress, Qt::NoModifier, true);
    EXPECT_TRUE(harness.root->property("differencePeekActive").toBool())
        << "auto-repeats must not end the hold";
    // A release with a modifier pressed mid-hold still ends the armed hold.
    sendBacktick(QEvent::KeyRelease, Qt::ShiftModifier);
    EXPECT_FALSE(harness.root->property("differencePeekActive").toBool())
        << "a modified release of an armed hold must still restore the difference view";
    // A modified press never starts a hold; its release passes through untouched.
    sendBacktick(QEvent::KeyPress, Qt::ControlModifier);
    EXPECT_FALSE(harness.root->property("differencePeekActive").toBool());
    sendBacktick(QEvent::KeyRelease, Qt::ControlModifier);
    EXPECT_FALSE(harness.root->property("differencePeekActive").toBool());
    // The lock is its own action; a hold on a locked peek neither unlocks nor flickers.
    ASSERT_TRUE(QMetaObject::invokeMethod(peekLockKey, "activated"));
    EXPECT_TRUE(harness.root->property("differencePeekActive").toBool());
    EXPECT_TRUE(harness.root->property("differencePeekLocked").toBool());
    sendBacktick(QEvent::KeyPress);
    EXPECT_TRUE(harness.root->property("differencePeekActive").toBool());
    sendBacktick(QEvent::KeyRelease);
    EXPECT_TRUE(harness.root->property("differencePeekActive").toBool())
        << "releasing the hold keeps a locked peek on screen";
    const QString peekEvidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!peekEvidence.isEmpty()) {
        QDir().mkpath(peekEvidence);
        harness.window->resize(960, 640);
        harness.settle();
        auto* const indicator =
            harness.root->findChild<QQuickItem*>(QStringLiteral("differencePeekIndicator"));
        if (indicator != nullptr) {
            static_cast<void>(
                harness.waitUntil([indicator] { return indicator->opacity() > 0.99; }));
        }
        harness.root->setProperty("intentMessage", QString{});
        harness.window->grabWindow().save(
            QDir{peekEvidence}.filePath(QStringLiteral("gt-peek-locked-960.png")));
    }
    ASSERT_TRUE(QMetaObject::invokeMethod(peekLockKey, "activated"));
    EXPECT_FALSE(harness.root->property("differencePeekActive").toBool());
    EXPECT_FALSE(harness.root->property("differencePeekLocked").toBool());

    // The help model is generated: the binding-table entries (filtered to the active preset)
    // first, then the static mouse tails. The merged "F11 或双击" row is gone; double-click
    // now documents the unified native/fit toggle and full screen stays F11-only.
    const QVariantList helpEntries = reviewShortcuts->property("helpEntries").toList();
    EXPECT_GE(helpEntries.size(), 10);
    shortcutHelp->setProperty("imagePreset", false);
    shortcutHelp->setProperty("playerPreset", false);
    const QVariantList model = shortcutHelp->property("shortcutModel").toList();
    // Entry rows are [keycaps, label, playerLabel, presetMask]; the review preset keeps
    // every row except the player-only ones.
    QVariantList expectedEntries;
    for (const QVariant& entry : helpEntries) {
        const QVariantList row = entry.toList();
        if (row.size() >= 4 && row.at(3).toInt() == 1) {
            continue;
        }
        expectedEntries.push_back(row);
    }
    // Video preset model = filtered media rows + workspace rows + the seven static mouse tails
    // (own the additions: the wheel row (VP-K) and the Ctrl+G row (VP-H) joined the five).
    const QVariantList workspaceEntries = harness.root->property("workspaceHelpEntries").toList();
    // 打开视频+打开图片 merged into one 打开文件 entry (2026-10-14): 8 rows.
    ASSERT_GE(workspaceEntries.size(), 8);
    ASSERT_EQ(model.size(), expectedEntries.size() + workspaceEntries.size() + 7);
    for (int i = 0; i < expectedEntries.size(); ++i) {
        EXPECT_EQ(model.at(static_cast<qsizetype>(i)).toList().front().toString(),
                  expectedEntries.at(static_cast<qsizetype>(i)).toList().front().toString())
            << "help row " << i << " must come from the binding table";
    }
    const auto descriptionFor = [&model](const QString& keys) {
        for (const QVariant& entry : model) {
            const QVariantList pair = entry.toList();
            if (pair.size() == 2 && pair.front().toString() == keys) {
                return pair.back().toString();
            }
        }
        return QString{};
    };
    EXPECT_EQ(descriptionFor(QStringLiteral("1")), QStringLiteral("切换视图：并排"));
    EXPECT_EQ(descriptionFor(QStringLiteral("F")), QStringLiteral("适应窗口"));
    EXPECT_EQ(descriptionFor(QStringLiteral("Ctrl+0")), QStringLiteral("100% 真实尺寸"));
    EXPECT_EQ(descriptionFor(QStringLiteral("F11")), QStringLiteral("全屏"));
    EXPECT_EQ(descriptionFor(QStringLiteral("双击")),
              QStringLiteral("切换 100% 真实尺寸 / 适应窗口"));
    EXPECT_TRUE(descriptionFor(QStringLiteral("F11 或双击")).isEmpty());
}

// Bindings, menu labels and the help table must tell the same story, and no key may be bound
// twice inside one activation context. The menu bar reads its sequences from ShortcutCatalog
// (the same constants Main.qml binds); this test is the tripwire that catches a fresh literal,
// a renamed key, or a second owner of an existing key.
TEST(MainQmlContractTests, ShortcutBindingsMenuAndHelpStayInSync) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    // Every live Shortcut in the window, flattened to its sequence strings.
    const QList<QObject*> allObjects = harness.root->findChildren<QObject*>();
    QStringList sequences;
    for (QObject* const object : allObjects) {
        if (!object->property("sequence").isValid() && !object->property("sequences").isValid()) {
            continue;
        }
        const QString sequence = object->property("sequence").toString();
        if (!sequence.isEmpty()) {
            sequences.push_back(sequence);
            continue;
        }
        const QVariantList multi = object->property("sequences").toList();
        for (const QVariant& entry : multi) {
            if (!entry.toString().isEmpty()) {
                sequences.push_back(entry.toString());
            }
        }
    }
    ASSERT_GE(sequences.size(), 40);

    // Duplicate keys inside one activation context shadow each other. Esc is the one
    // documented overlap: the presentation Esc (full screen / hidden chrome) and the
    // narrow-window drawer Esc are never enabled for the same state. The Ctrl+Tab pair is
    // the second documented one (video task tabs design §8): the image and video tab
    // cycles share the sequences by design, and their enabled bindings are mutually
    // exclusive on the active workspace - the video-tabs tests pin that exclusivity for
    // real, by triggering the bindings in both workspaces.
    const QStringList documentedOverlaps{
        QStringLiteral("Esc"),
        QStringLiteral("Ctrl+Tab"),
        QStringLiteral("Ctrl+Shift+Tab"),
    };
    QStringList sorted = sequences;
    sorted.sort();
    for (qsizetype index = 1; index < sorted.size(); ++index) {
        if (sorted.at(index) == sorted.at(index - 1) &&
            !documentedOverlaps.contains(sorted.at(index))) {
            ADD_FAILURE() << "sequence " << sorted.at(index).toStdString()
                          << " is bound more than once";
        }
    }
    for (const QString& pairSequence :
         {QStringLiteral("Ctrl+Tab"), QStringLiteral("Ctrl+Shift+Tab")}) {
        EXPECT_EQ(sequences.count(pairSequence), 2)
            << pairSequence.toStdString() << " must stay exactly the image/video tab-cycle pair";
    }

    // Menu labels must reference a real binding; Alt+F4 is menu-only because the window
    // manager owns its delivery.
    int labelledMenuItems = 0;
    for (QObject* const item : allObjects) {
        const QVariant label = item->property("shortcutText");
        if (!label.isValid() || label.toString().isEmpty()) {
            continue;
        }
        ++labelledMenuItems;
        if (label.toString() == QStringLiteral("Alt+F4")) {
            continue;
        }
        EXPECT_TRUE(sequences.contains(label.toString()))
            << "menu label " << label.toString().toStdString() << " has no live binding";
    }
    // The merged 打开文件 entry dropped the separate 打开图片 row (2026-10-14).
    ASSERT_GE(labelledMenuItems, 9);

    // The workspace help rows share the same source: every row must be a live binding and
    // must appear in the help model for both workspaces.
    QObject* const shortcutHelp =
        harness.root->findChild<QObject*>(QStringLiteral("shortcutHelpOverlay"));
    ASSERT_NE(shortcutHelp, nullptr);
    const QVariantList workspaceEntries = harness.root->property("workspaceHelpEntries").toList();
    // 打开视频+打开图片 merged into one 打开文件 entry (2026-10-14): 8 rows.
    ASSERT_GE(workspaceEntries.size(), 8);
    const auto modelHasKey = [&shortcutHelp](const bool imagePreset, const QString& keys) {
        shortcutHelp->setProperty("imagePreset", imagePreset);
        shortcutHelp->setProperty("playerPreset", false);
        const QVariantList model = shortcutHelp->property("shortcutModel").toList();
        for (const QVariant& entry : model) {
            const QVariantList pair = entry.toList();
            if (pair.size() == 2 && pair.front().toString() == keys) {
                return true;
            }
        }
        return false;
    };
    for (const QVariant& entry : workspaceEntries) {
        const QString keys = entry.toList().front().toString();
        SCOPED_TRACE(keys.toStdString());
        EXPECT_TRUE(sequences.contains(keys)) << "workspace help row without a binding";
        EXPECT_TRUE(modelHasKey(false, keys)) << "workspace help row missing from video help";
        EXPECT_TRUE(modelHasKey(true, keys)) << "workspace help row missing from image help";
    }
}

// VP-H: Ctrl+G opens a text field, so the field - not the media keys - owns the keyboard while
// it is open. The TextInput's container carries the textEditingInputContext marker Main's
// router walks for; without it the field classified as ordinary canvas focus, the global media
// shortcuts stayed live, and typing a frame number switched view modes under the user.
TEST(MainQmlContractTests, FrameJumpFieldOwnsTheKeyboardWhileItIsOpen) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("jump-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("jump-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("key-source", 10), 0);
    }

    WorkspaceHarness harness;
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::SideBySide);
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        120,
        400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const reviewShortcuts =
        harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    auto* const field = harness.root->findChild<QQuickItem*>(QStringLiteral("frameJumpField"));
    auto* const input = harness.root->findChild<QQuickItem*>(QStringLiteral("frameJumpInput"));
    ASSERT_NE(reviewShortcuts, nullptr);
    ASSERT_NE(field, nullptr);
    ASSERT_NE(input, nullptr);
    ASSERT_FALSE(field->isVisible()) << "the jump field starts closed";
    EXPECT_TRUE(reviewShortcuts->property("shortcutsEnabled").toBool())
        << "precondition: the media shortcuts are live outside the field";

    // Real chord path: the window receives Ctrl+G and the application shortcut opens the field.
    // Key delivery needs a focus item, exactly like a real window (a headless test host leaves
    // the window inactive and focusless until something claims the keyboard), so claim it the
    // same way the other key tests do before sending the chord.
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(viewport, nullptr);
    viewport->forceActiveFocus();
    harness.settle();
    ASSERT_NE(harness.window->activeFocusItem(), nullptr)
        << "precondition: the window has a focus item to route keys through";

    // Focus/activation delivery can still lag window creation on a loaded machine, so retry the
    // chord while the field is still closed; a chord that already opened it is never sent twice
    // (the same key toggles it closed).
    QElapsedTimer openTimer;
    openTimer.start();
    while (!field->isVisible() && openTimer.elapsed() < 5000) {
        sendKey(*harness.window, Qt::Key_G, Qt::ControlModifier);
        harness.settle();
    }
    ASSERT_TRUE(field->isVisible()) << "Ctrl+G must open the jump field; inputContext="
                                    << harness.root->property("inputContext").toInt()
                                    << " windowActive=" << harness.window->isActive();
    EXPECT_EQ(harness.window->activeFocusItem(), input)
        << "the field's text input must own the keyboard while it is open";
    EXPECT_EQ(harness.root->property("inputContext").toInt(), 1)
        << "the field must classify as text editing, not canvas focus";
    EXPECT_FALSE(reviewShortcuts->property("shortcutsEnabled").toBool())
        << "global media shortcuts must stand down while the field is open";

    const int modeBefore = harness.root->property("effectiveViewMode").toInt();
    const auto postDigit = [&window = *harness.window]() {
        QCoreApplication::postEvent(
            &window,
            new QKeyEvent{QEvent::KeyPress, Qt::Key_2, Qt::NoModifier, QStringLiteral("2")});
        QCoreApplication::postEvent(
            &window,
            new QKeyEvent{QEvent::KeyRelease, Qt::Key_2, Qt::NoModifier, QStringLiteral("2")});
    };
    postDigit();
    harness.settle();
    EXPECT_EQ(input->property("text").toString(), QStringLiteral("2"))
        << "the typed digit must reach the field";
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(), modeBefore)
        << "typing a frame number must not switch the comparison mode";

    // Ctrl+G stays the field's own toggle while it is open, and closing hands the media keys
    // back: the same posted digit now selects the wipe mode (positive control).
    sendKey(*harness.window, Qt::Key_G, Qt::ControlModifier);
    harness.settle();
    EXPECT_FALSE(field->isVisible()) << "Ctrl+G toggles the open field closed";
    EXPECT_EQ(harness.root->property("inputContext").toInt(), 0);
    EXPECT_TRUE(reviewShortcuts->property("shortcutsEnabled").toBool());
    postDigit();
    harness.settle();
    EXPECT_NE(harness.root->property("effectiveViewMode").toInt(), modeBefore)
        << "with the field closed the digit selects a view mode again";
}

// UX-15: the split handle advertises its own arrow-key movement, and the jog key handler is a
// window event filter that sees Left/Right before the focused item. While the handle holds
// focus the host must stand the handler down, or the split never moves and the media steps.
TEST(MainQmlContractTests, FocusedSplitHandleOwnsTheStepKeys) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("wipe-a.mp4"));
    const QString pathB = temporaryDirectory.filePath(QStringLiteral("wipe-b.mp4"));
    for (const QString& path : {pathA, pathB}) {
        QFile file{path};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("key-source", 10), 0);
    }

    WorkspaceHarness harness;
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::Wipe);
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot,
        {std::filesystem::path{pathA.toStdWString()}, std::filesystem::path{pathB.toStdWString()}},
        rate.value(),
        120,
        400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const reviewShortcuts =
        harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    auto* const handle = harness.root->findChild<QQuickItem*>(QStringLiteral("wipeHandle"));
    auto* const handler = harness.root->findChild<QObject*>(QStringLiteral("jogKeyHandler"));
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(reviewShortcuts, nullptr);
    ASSERT_NE(handle, nullptr);
    ASSERT_NE(handler, nullptr);
    ASSERT_NE(viewport, nullptr);
    EXPECT_TRUE(handler->property("enabled").toBool())
        << "precondition: the jog key handler is live outside the handle";

    handle->forceActiveFocus();
    harness.settle();
    ASSERT_TRUE(handle->hasActiveFocus()) << "the split handle must be able to hold the keyboard";
    EXPECT_TRUE(reviewShortcuts->property("jogKeysBlocked").toBool())
        << "a focused split handle must report the step keys as its own";
    EXPECT_FALSE(handler->property("enabled").toBool())
        << "the jog key handler must stand down while the split handle owns the arrows";

    // Handing the keyboard back restores the media step keys.
    viewport->forceActiveFocus();
    harness.settle();
    EXPECT_FALSE(reviewShortcuts->property("jogKeysBlocked").toBool());
    EXPECT_TRUE(handler->property("enabled").toBool());
}

} // namespace dvs::ui
