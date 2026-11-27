#include "MainQmlContractHarness.h"

namespace dvs::ui {

// I01/V02 acceptance at the real event layer: the QML suite can only emit the image chip's
// own signal (Qt 6 refuses external calls to on* handlers), so the DropArea's enter filter
// and the drop routing need genuine drag events through the window. A valid image URL
// released over chip A/B must route to exactly that slot's replace signal with that URL,
// while a drag without URLs or with a non-image URL leaves both signals silent.
TEST(MainQmlContractTests, ImageChipDropsRouteRealDragEvents) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kEmpty;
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
    ImageReviewController imageReview;
    ColorClipboardController colorClipboard;

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    engine.addImageProvider(QStringLiteral("vcs-review"), new ReviewImageProvider(&imageReview));
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(pilotWindowProperties(imageReview, colorClipboard))};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1280, 800);
    window->show();
    QCoreApplication::processEvents();

    QImage left(32, 32, QImage::Format_ARGB32);
    left.fill(QColor(200, 30, 30));
    QImage right(32, 32, QImage::Format_ARGB32);
    right.fill(QColor(30, 30, 200));
    ASSERT_TRUE(imageReview.openPrimaryImage(std::move(left), QStringLiteral("left.png")));
    ASSERT_TRUE(imageReview.openSecondaryImage(std::move(right), QStringLiteral("right.png")));
    QVariant workspaceActivated;
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(),
                                          "activateWorkspace",
                                          Q_RETURN_ARG(QVariant, workspaceActivated),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(workspaceActivated.toBool());
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }

    QObject* const workspace = root->findChild<QObject*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(workspace, nullptr);
    auto* const chipA = workspace->findChild<QQuickItem*>(QStringLiteral("imageSourceChipA"));
    auto* const chipB = workspace->findChild<QQuickItem*>(QStringLiteral("imageSourceChipB"));
    ASSERT_NE(chipA, nullptr);
    ASSERT_NE(chipB, nullptr);
    ASSERT_TRUE(chipA->isVisible());
    ASSERT_TRUE(chipB->isVisible());

    // Count through a QML relay (the installFocusWiring precedent): the workspace signals
    // are QML-declared, so a script-side connection reads them without string-based
    // SLOT plumbing.
    QQmlComponent counterComponent{&engine};
    counterComponent.setData(
        QByteArrayLiteral("import QtQml\n"
                          "QtObject {\n"
                          "    property var source: null\n"
                          "    property var windowSource: null\n"
                          "    property int primaryCalls: 0\n"
                          "    property int secondaryCalls: 0\n"
                          "    property int windowDrops: 0\n"
                          "    property var lastWindowUrls: []\n"
                          "    property url lastPrimary\n"
                          "    property url lastSecondary\n"
                          "    function connectNow() {\n"
                          "        source.replacePrimaryDropped.connect"
                          "(function(url) {\n"
                          "            primaryCalls += 1;\n"
                          "            lastPrimary = url;\n"
                          "        });\n"
                          "        source.replaceSecondaryDropped.connect"
                          "(function(url) {\n"
                          "            secondaryCalls += 1;\n"
                          "            lastSecondary = url;\n"
                          "        });\n"
                          "        windowSource.dropped.connect(function(drop) {\n"
                          "            windowDrops += 1;\n"
                          "            lastWindowUrls = drop.urls;\n"
                          "        });\n"
                          "    }\n"
                          "}\n"),
        QUrl{});
    ASSERT_EQ(counterComponent.status(), QQmlComponent::Ready) << componentErrors(counterComponent);
    std::unique_ptr<QObject> counter{counterComponent.create()};
    ASSERT_NE(counter, nullptr) << componentErrors(counterComponent);
    QObject* const windowDrop = root->findChild<QObject*>(QStringLiteral("workspaceDropArea"));
    ASSERT_NE(windowDrop, nullptr);
    ASSERT_TRUE(counter->setProperty("source", QVariant::fromValue(workspace)));
    ASSERT_TRUE(counter->setProperty("windowSource", QVariant::fromValue(windowDrop)));
    ASSERT_TRUE(QMetaObject::invokeMethod(counter.get(), "connectNow"));
    const auto primaryCalls = [&] { return counter->property("primaryCalls").toInt(); };
    const auto secondaryCalls = [&] { return counter->property("secondaryCalls").toInt(); };
    const auto windowDrops = [&] { return counter->property("windowDrops").toInt(); };
    const auto capturedPrimary = [&] { return counter->property("lastPrimary").toUrl(); };
    const auto capturedSecondary = [&] { return counter->property("lastSecondary").toUrl(); };
    // The window-level target must stay a live participant of the default open/append
    // path while the chips claim their own drags.
    EXPECT_TRUE(windowDrop->property("enabled").toBool())
        << "the window-level open/append drop target must stay enabled";

    const auto dragDropAtScene =
        [&](QQuickWindow* target, const QPointF& scene, const QList<QUrl>& urls) {
            QMimeData* const mimeData = new QMimeData;
            mimeData->setUrls(urls);
            QDragEnterEvent enter{
                scene.toPoint(), Qt::CopyAction, mimeData, Qt::LeftButton, Qt::NoModifier};
            static_cast<void>(QCoreApplication::sendEvent(target, &enter));
            QDragMoveEvent move{
                scene.toPoint(), Qt::CopyAction, mimeData, Qt::LeftButton, Qt::NoModifier};
            static_cast<void>(QCoreApplication::sendEvent(target, &move));
            QDropEvent drop{scene, Qt::CopyAction, mimeData, Qt::LeftButton, Qt::NoModifier};
            static_cast<void>(QCoreApplication::sendEvent(target, &drop));
            for (int iteration = 0; iteration < 5; ++iteration) {
                QCoreApplication::processEvents();
            }
            mimeData->deleteLater();
            for (int iteration = 0; iteration < 3; ++iteration) {
                QCoreApplication::processEvents();
            }
        };
    const auto dragDropAt = [&](QQuickItem* target, const QList<QUrl>& urls) {
        const QPointF centre{target->width() / 2, target->height() / 2};
        const QPointF scene = target->mapToScene(centre);
        QMimeData* const mimeData = new QMimeData;
        mimeData->setUrls(urls);
        QDragEnterEvent enter{
            scene.toPoint(), Qt::CopyAction, mimeData, Qt::LeftButton, Qt::NoModifier};
        static_cast<void>(QCoreApplication::sendEvent(window, &enter));
        QDragMoveEvent move{
            scene.toPoint(), Qt::CopyAction, mimeData, Qt::LeftButton, Qt::NoModifier};
        static_cast<void>(QCoreApplication::sendEvent(window, &move));
        QDropEvent drop{scene, Qt::CopyAction, mimeData, Qt::LeftButton, Qt::NoModifier};
        static_cast<void>(QCoreApplication::sendEvent(window, &drop));
        for (int iteration = 0; iteration < 5; ++iteration) {
            QCoreApplication::processEvents();
        }
        mimeData->deleteLater();
        for (int iteration = 0; iteration < 3; ++iteration) {
            QCoreApplication::processEvents();
        }
    };

    // A valid single image URL routes to the slot under the cursor.
    const QUrl replacement{QUrl::fromLocalFile(QStringLiteral("C:/fixtures/new-secondary.png"))};
    auto* const chipDropB =
        workspace->findChild<QObject*>(QStringLiteral("imageSourceChipDropAreaB"));
    ASSERT_NE(chipDropB, nullptr);
    {
        // The drop target's OWN geometry must be real before any event: a zero-sized or
        // offset DropArea (anchor chain, content parent, unpolished container) would make
        // every synthetic event land beside the target - this pins the command panel's
        // explicit-relayout discipline for no-render hosts.
        auto* const dropAreaItem = qobject_cast<QQuickItem*>(chipDropB);
        ASSERT_NE(dropAreaItem, nullptr);
        EXPECT_GT(dropAreaItem->width(), 0.0) << "chip B's DropArea must have width";
        EXPECT_GT(dropAreaItem->height(), 0.0) << "chip B's DropArea must have height";
        EXPECT_TRUE(dropAreaItem->contains(dropAreaItem->mapFromScene(dropAreaItem->mapToScene(
            QPointF{dropAreaItem->width() / 2, dropAreaItem->height() / 2}))))
            << "chip B's DropArea must contain its own mapped centre";
    }
    dragDropAt(chipB, {replacement});
    EXPECT_EQ(secondaryCalls(), 1) << "a valid image drop on chip B must reach the B slot";
    EXPECT_EQ(primaryCalls(), 0) << "chip B's drop must not leak into the A slot";
    EXPECT_EQ(capturedSecondary(), replacement);
    EXPECT_EQ(windowDrops(), 0) << "a chip drop must not leak into the open/append path";

    const QUrl otherImage{QUrl::fromLocalFile(QStringLiteral("C:/fixtures/new-primary.png"))};
    dragDropAt(chipA, {otherImage});
    EXPECT_EQ(primaryCalls(), 1) << "a valid image drop on chip A must reach the A slot";
    EXPECT_EQ(secondaryCalls(), 1);
    EXPECT_EQ(capturedPrimary(), otherImage);
    EXPECT_EQ(windowDrops(), 0);

    // The default open/append path must stay live: the same single image dropped on the
    // canvas (away from any chip) reaches the window-level target with the same URL.
    const QPointF canvasPoint{window->width() / 2.0, window->height() * 0.75};
    dragDropAtScene(window, canvasPoint, {replacement});
    EXPECT_EQ(windowDrops(), 1) << "a canvas drop must reach the window-level open target";
    EXPECT_EQ(primaryCalls(), 1) << "a canvas drop must not replace a chip slot";
    EXPECT_EQ(secondaryCalls(), 1);
    const QVariantList droppedUrls = counter->property("lastWindowUrls").toList();
    ASSERT_EQ(droppedUrls.size(), 1);
    EXPECT_EQ(droppedUrls.front().toUrl(), replacement);

    // Counterexample: a drag without URLs stays filtered out.
    const int windowDropsBeforeCounterexamples = windowDrops();
    dragDropAt(chipA, {});
    EXPECT_EQ(primaryCalls(), 1);
    EXPECT_EQ(secondaryCalls(), 1);

    // Counterexample: a non-image URL stays filtered out on both slots. Falling through to
    // the window-level open/append path is acceptable; a chip replacement is not.
    dragDropAt(chipB, {QUrl::fromLocalFile(QStringLiteral("C:/fixtures/clip.mp4"))});
    EXPECT_EQ(primaryCalls(), 1);
    EXPECT_EQ(secondaryCalls(), 1);

    // Counterexample: two URLs at once is not a single-file replacement.
    dragDropAt(chipA, {otherImage, replacement});
    EXPECT_EQ(primaryCalls(), 1);
    EXPECT_EQ(secondaryCalls(), 1);
    EXPECT_GE(windowDrops(), windowDropsBeforeCounterexamples)
        << "fallback drops may reach the open/append target, never a chip slot";
    window->close();
}

// I01: dropping one video on a source chip replaces exactly that source through the V02
// staged swap - slot count, reference role and displayed position preserved, no playback
// started, no order dialog involved.
TEST(MainQmlContractTests, VideoDroppedOnASourceChipReplacesThatSourceInPlace) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::vector<QString> localPaths;
    for (const auto* const name : {"chip_a.mp4", "chip_b.mp4", "chip_replacement.mp4"}) {
        const QString path = directory.filePath(QString::fromLatin1(name));
        ASSERT_TRUE(writeTestPng(path));
        localPaths.push_back(path);
    }
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.submitted.clear();
    QVariantList urls;
    for (const auto& path : localPaths) {
        urls.push_back(QUrl::fromLocalFile(path));
    }
    ASSERT_TRUE(harness.shell->enqueueStartupRequest(2, urls.mid(0, 2)));
    const application::CommandContext context =
        application::commandContext(harness.submitted.front());
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{localPaths[0].toStdWString()},
                                          std::filesystem::path{localPaths[1].toStdWString()}},
                                         rate.value(),
                                         100,
                                         3'333'334));
    harness.snapshot->displayedFrame = domain::FrameId{0};
    harness.terminals.push_back(application::CommandTerminal{
        .context = context,
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    ASSERT_TRUE(harness.waitUntil([&] { return harness.shell->activeSources().size() == 2; }));
    harness.settle();

    auto* const strip = harness.root->findChild<QQuickItem*>(QStringLiteral("activeSourceStrip"));
    ASSERT_NE(strip, nullptr);
    ASSERT_TRUE(strip->isVisible());
    const QStringList identities = harness.shell->activeSourceIdentities();
    ASSERT_EQ(identities.size(), 2);
    harness.submitted.clear();
    // The strip resolves the drop to the frozen identity of the chip under the cursor; the
    // handler must stage the replacement in that exact slot.
    ASSERT_TRUE(QMetaObject::invokeMethod(strip,
                                          "replaceDropped",
                                          Q_ARG(QString, identities[1]),
                                          Q_ARG(QUrl, QUrl::fromLocalFile(localPaths[2]))));
    harness.settle();
    ASSERT_GE(harness.submitted.size(), 1U);
    const auto* const command =
        std::get_if<application::OpenComparisonCommand>(&harness.submitted.back());
    ASSERT_NE(command, nullptr);
    ASSERT_EQ(command->sources.size(), 2U);
    EXPECT_EQ(command->sources[1].path, std::filesystem::path{localPaths[2].toStdWString()});
    EXPECT_EQ(command->sources[1].role, domain::ComparisonRole::kPrediction);
    EXPECT_EQ(command->sources[0].role, domain::ComparisonRole::kReference);
    EXPECT_EQ(command->intent, application::OpenReviewIntent::ReplaceSources);
    EXPECT_TRUE(command->preserveDisplayedTime);
    EXPECT_EQ(harness.shell->openIntent(), ReviewShellController::ReplaceSources);
    EXPECT_EQ(std::count_if(harness.submitted.begin(),
                            harness.submitted.end(),
                            [](const auto& command) {
                                return std::holds_alternative<application::PlayCommand>(command);
                            }),
              0);
}

// V02 acceptance: replacement refuses an already-open file by canonical identity, not by URL
// spelling. The candidate below names the same file as source A through a redundant path
// segment; the old raw-string compare accepted it and let the session compare a file with
// itself.
TEST(MainQmlContractTests, ReplacingWithAnAlreadyOpenFileUnderAnotherSpellingIsRefused) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    ASSERT_TRUE(QDir{directory.path()}.mkpath(QStringLiteral("sub")));
    std::vector<QString> localPaths;
    for (const auto* const name : {"chip_a.mp4", "chip_b.mp4"}) {
        const QString path = directory.filePath(QString::fromLatin1(name));
        ASSERT_TRUE(writeTestPng(path));
        localPaths.push_back(path);
    }
    const QString spellingVariant = directory.filePath(QStringLiteral("sub/../chip_a.mp4"));
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.submitted.clear();
    QVariantList urls;
    for (const auto& path : localPaths) {
        urls.push_back(QUrl::fromLocalFile(path));
    }
    ASSERT_TRUE(harness.shell->enqueueStartupRequest(2, urls));
    const application::CommandContext context =
        application::commandContext(harness.submitted.front());
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{localPaths[0].toStdWString()},
                                          std::filesystem::path{localPaths[1].toStdWString()}},
                                         rate.value(),
                                         100,
                                         3'333'334));
    harness.snapshot->displayedFrame = domain::FrameId{0};
    harness.terminals.push_back(application::CommandTerminal{
        .context = context,
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    ASSERT_TRUE(harness.waitUntil([&] { return harness.shell->activeSources().size() == 2; }));
    harness.settle();

    auto* const strip = harness.root->findChild<QQuickItem*>(QStringLiteral("activeSourceStrip"));
    ASSERT_NE(strip, nullptr);
    const QStringList identities = harness.shell->activeSourceIdentities();
    ASSERT_EQ(identities.size(), 2);
    harness.submitted.clear();
    ASSERT_TRUE(QMetaObject::invokeMethod(strip,
                                          "replaceDropped",
                                          Q_ARG(QString, identities[1]),
                                          Q_ARG(QUrl, QUrl::fromLocalFile(spellingVariant))));
    harness.settle();
    // The duplicate was refused before intent staging: no command reached the session and the
    // compare set stays untouched.
    EXPECT_TRUE(harness.submitted.empty());
    EXPECT_NE(harness.shell->openIntent(), ReviewShellController::ReplaceSources);
}

// I02: toggle-type shortcuts never auto-repeat. A held Space must not flip play/pause on the
// OS repeat clock, the mode digits must not re-fire, and the two data-affecting workspace
// actions (issue capture, task close) must stay single-shot. Command-type keys (frame steps,
// zoom, in/out) are deliberately not listed - repeating them is their intended behaviour.
TEST(MainQmlContractTests, ToggleShortcutsAndWorkspaceActionsDisableAutoRepeat) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    auto* const reviewShortcuts =
        harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(reviewShortcuts, nullptr);

    const auto shortcutsBySequence = [&harness](const QString& wanted) {
        std::vector<QObject*> found;
        const QList<QObject*> all = harness.root->findChildren<QObject*>();
        for (QObject* const object : all) {
            const QString sequence = object->property("sequence").toString();
            if (sequence == wanted) {
                found.push_back(object);
            }
        }
        return found;
    };

    for (const auto* const sequence : {"Space",
                                       "H",
                                       "F11",
                                       "Esc",
                                       "?",
                                       "C",
                                       "\\",
                                       "Shift+`",
                                       "Z",
                                       "T",
                                       "1",
                                       "2",
                                       "3",
                                       "4",
                                       "5",
                                       "6",
                                       "M",
                                       "Ctrl+W"}) {
        const std::vector<QObject*> shortcuts = shortcutsBySequence(QString::fromLatin1(sequence));
        ASSERT_FALSE(shortcuts.empty()) << "no Shortcut binds " << sequence;
        for (QObject* const shortcut : shortcuts) {
            SCOPED_TRACE(std::string{sequence} + " " + shortcut->objectName().toStdString());
            EXPECT_FALSE(shortcut->property("autoRepeat").toBool());
        }
    }

    // D1: Tab is no longer a shortcut at all - it returns to platform focus navigation. D4:
    // the plain backtick is a window-level hold now, not a per-activation Shortcut.
    EXPECT_TRUE(shortcutsBySequence(QStringLiteral("Tab")).empty())
        << "Tab must stay free for focus navigation; pure mode lives on H";
    EXPECT_TRUE(shortcutsBySequence(QStringLiteral("`")).empty())
        << "the plain backtick is a hold; only Shift+` stays a Shortcut (the lock)";
}

// I02: the input context owns the keyboard before the media layer. While the comparison
// dialog is modal, A/D/C/digits/Space must leave the video session untouched (no jog, no
// mode switch, no transport command), and leaving the dialog restores the bindings. The
// image workspace takes the keyboard the same way, and hidden chrome keeps its exits.
TEST(MainQmlContractTests, DialogsAndWorkspacesOwnTheKeyboardBeforeMediaShortcuts) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    QVariantList urls;
    for (const auto* const name : {"modal_a.mp4", "modal_b.mp4"}) {
        const QString path = directory.filePath(QString::fromLatin1(name));
        ASSERT_TRUE(writeTestPng(path));
        urls.push_back(QUrl::fromLocalFile(path));
    }
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.window->requestActivate();
    harness.settleAnimations();
    auto* const reviewShortcuts =
        harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(reviewShortcuts, nullptr);

    // Two staged videos open the A/B/GT order dialog - the modal input context.
    QVariant staged;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "performVideoReview",
                                          Q_RETURN_ARG(QVariant, staged),
                                          Q_ARG(QVariant, QVariant{urls})));
    EXPECT_TRUE(staged.toBool());
    auto* const dialog = harness.root->findChild<QObject*>(QStringLiteral("dropReviewDialog"));
    ASSERT_NE(dialog, nullptr);
    ASSERT_TRUE(dialog->property("visible").toBool());
    // The confirm button must survive the window floor: the source list scrolls inside the
    // shell while header and footer stay pinned.
    harness.window->resize(960, 640);
    harness.settle();
    auto* const dropBody = harness.root->findChild<QQuickItem*>(QStringLiteral("dropBodyScroll"));
    ASSERT_NE(dropBody, nullptr);
    EXPECT_LE(dropBody->height(), 640.0 - 48.0);
    auto* const dropOk = harness.root->findChild<QQuickItem*>(QStringLiteral("dropFooterOkButton"));
    ASSERT_NE(dropOk, nullptr);
    const QPointF dropOkBottom = dropOk->mapToScene(QPointF{0.0, dropOk->height()});
    EXPECT_GT(dropOkBottom.y(), 0.0);
    EXPECT_LE(dropOkBottom.y(), 640.0);
    harness.window->resize(1280, 800);
    harness.settle();
    EXPECT_EQ(harness.root->property("inputContext").toInt(), 3);
    EXPECT_FALSE(harness.root->property("globalMediaShortcutsEnabled").toBool());
    EXPECT_FALSE(reviewShortcuts->property("shortcutsEnabled").toBool());
    EXPECT_FALSE(reviewShortcuts->property("viewShortcutsEnabled").toBool());
    // Jog (bare A/D), candidate switch, digit modes and Space all stay inert while modal.
    harness.submitted.clear();
    sendKey(*harness.window, Qt::Key_A);
    sendKey(*harness.window, Qt::Key_D);
    sendKey(*harness.window, Qt::Key_C);
    sendKey(*harness.window, Qt::Key_1);
    sendKey(*harness.window, Qt::Key_Space);
    harness.settle();
    EXPECT_TRUE(harness.submitted.empty());

    // Esc closes the dialog (the dialog's own key handling); the media layer comes back.
    sendKey(*harness.window, Qt::Key_Escape);
    ASSERT_TRUE(harness.waitUntil([&] { return !dialog->property("visible").toBool(); }));
    EXPECT_EQ(harness.root->property("inputContext").toInt(), 0);
    EXPECT_TRUE(reviewShortcuts->property("shortcutsEnabled").toBool());

    // The image workspace takes the keyboard away from the video session the same way.
    QImage retained{16, 16, QImage::Format_ARGB32};
    retained.fill(QColor(10, 20, 30));
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(std::move(retained),
                                                     QStringLiteral("retained-image")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();
    EXPECT_FALSE(harness.root->property("globalMediaShortcutsEnabled").toBool());
    EXPECT_FALSE(reviewShortcuts->property("viewShortcutsEnabled").toBool());
    harness.submitted.clear();
    sendKey(*harness.window, Qt::Key_Space);
    sendKey(*harness.window, Qt::Key_1);
    harness.settle();
    EXPECT_TRUE(harness.submitted.empty());

    // Hidden chrome is an immersive review, not a trap: H and F11 stay reachable so the
    // interface and full screen can always come back. (D1: H carries pure mode; Tab is no
    // longer a shortcut and keeps its focus-navigation meaning.)
    ASSERT_TRUE(harness.activateWorkspace(0));
    harness.settle();
    harness.shell->setChromeVisible(false);
    harness.settle();
    EXPECT_EQ(harness.root->property("inputContext").toInt(), 0);
    EXPECT_TRUE(harness.root->property("presentationShortcutsEnabled").toBool());
    QObject* chromeShortcut = nullptr;
    QObject* fullScreenShortcut = nullptr;
    const QList<QObject*> all = harness.root->findChildren<QObject*>();
    for (QObject* const object : all) {
        if (object->property("sequence").toString() == QStringLiteral("H")) {
            chromeShortcut = object;
        }
        if (object->property("sequence").toString() == QStringLiteral("F11")) {
            fullScreenShortcut = object;
        }
    }
    ASSERT_NE(chromeShortcut, nullptr);
    ASSERT_NE(fullScreenShortcut, nullptr);
    EXPECT_TRUE(chromeShortcut->property("enabled").toBool());
    EXPECT_TRUE(fullScreenShortcut->property("enabled").toBool());
}

// The in-window modal popups (clip export, sample export, file association, image edit
// scale/fill) are QML Popups, not native windows: nothing but the app's own routing keeps
// workspace shortcuts away from the session behind them. Two layers must hold together - each
// popup declares the popupInputContext marker for the focus walk, and Main.qml aggregates
// their visibility into inputContext - so a popup added without either fails here instead of
// silently stealing keys from the session behind it.
TEST(MainQmlContractTests, ModalPopupsOwnTheKeyboardBeforeWorkspaceShortcuts) {
    // Baseline first: with no popup, menu or text field involved, the workspace owns the keys.
    // Without this the modal assertions below could pass for the wrong reason (a permanently
    // modal input context) and the contract would silently mean nothing.
    {
        WorkspaceHarness harness;
        ASSERT_TRUE(harness.create()) << harness.error;
        harness.window->show();
        harness.settle();
        EXPECT_EQ(harness.root->property("inputContext").toInt(), 0);
        EXPECT_TRUE(harness.root->property("globalMediaShortcutsEnabled").toBool());
        harness.window->close();
    }

    // Behavioural layer, file association: opened through the settings menu, the popup owns the
    // keyboard - M must not log an issue, Ctrl+W must not close the task, Tab must not hide the
    // chrome behind the modal scrim.
    {
        WorkspaceHarness harness;
        harness.withFileAssociation = true;
        ASSERT_TRUE(harness.create()) << harness.error;
        harness.window->show();
        harness.settle();
        auto* const settingsMenu =
            harness.root->findChild<QObject*>(QStringLiteral("settingsMenu"));
        ASSERT_NE(settingsMenu, nullptr);
        ASSERT_TRUE(QMetaObject::invokeMethod(settingsMenu, "open"));
        harness.settle();
        auto* const menuItem =
            harness.root->findChild<QObject*>(QStringLiteral("fileAssociationMenuItem"));
        ASSERT_NE(menuItem, nullptr);
        ASSERT_TRUE(QMetaObject::invokeMethod(menuItem, "triggered"));
        harness.settle();
        auto* const popup =
            harness.root->findChild<QObject*>(QStringLiteral("fileAssociationPopup"));
        ASSERT_NE(popup, nullptr);
        ASSERT_TRUE(popup->property("visible").toBool());
        EXPECT_TRUE(popup->property("popupInputContext").toBool());
        EXPECT_EQ(harness.root->property("inputContext").toInt(), 3);
        EXPECT_TRUE(harness.root->property("anyModalPopupOpen").toBool());
        EXPECT_FALSE(harness.root->property("globalMediaShortcutsEnabled").toBool());
        EXPECT_FALSE(harness.root->property("presentationShortcutsEnabled").toBool());
        harness.submitted.clear();
        sendKey(*harness.window, Qt::Key_M);
        sendKey(*harness.window, Qt::Key_W, Qt::ControlModifier);
        sendKey(*harness.window, Qt::Key_H);
        sendKey(*harness.window, Qt::Key_Tab);
        harness.settle();
        EXPECT_TRUE(harness.submitted.empty());
        EXPECT_TRUE(harness.root->property("chromeVisible").toBool());
        harness.window->close();
    }

    // Behavioural layer, image edit scale dialog: the workspace dialog shell owns the keyboard
    // exactly like the menu-driven popups.
    {
        WorkspaceHarness harness;
        ASSERT_TRUE(harness.create()) << harness.error;
        harness.window->show();
        harness.settle();
        QImage retained{16, 16, QImage::Format_ARGB32};
        retained.fill(QColor(10, 20, 30));
        ASSERT_TRUE(harness.imageReview.openPrimaryImage(std::move(retained),
                                                         QStringLiteral("retained-image")));
        ASSERT_TRUE(harness.activateWorkspace(1));
        harness.settle();
        auto* const editDialogs =
            harness.root->findChild<QObject*>(QStringLiteral("imageEditDialogs"));
        ASSERT_NE(editDialogs, nullptr);
        ASSERT_TRUE(QMetaObject::invokeMethod(editDialogs, "openScale"));
        harness.settle();
        auto* const popup =
            harness.root->findChild<QObject*>(QStringLiteral("imageEditScaleDialog"));
        ASSERT_NE(popup, nullptr);
        EXPECT_TRUE(popup->property("visible").toBool());
        EXPECT_TRUE(popup->property("popupInputContext").toBool());
        EXPECT_EQ(harness.root->property("inputContext").toInt(), 3);
        EXPECT_TRUE(harness.root->property("anyModalPopupOpen").toBool());
        harness.submitted.clear();
        sendKey(*harness.window, Qt::Key_M);
        sendKey(*harness.window, Qt::Key_W, Qt::ControlModifier);
        harness.settle();
        EXPECT_TRUE(harness.submitted.empty());
        harness.window->close();
    }

    // Behavioural layer, clip export: the export dialog is the dangerous one - Ctrl+W while an
    // export runs must not close the session the export belongs to.
    {
        QTemporaryDir temporaryDirectory;
        ASSERT_TRUE(temporaryDirectory.isValid());
        std::vector<std::filesystem::path> sourcePaths;
        for (const char* name : {"modal_export_a.mp4", "modal_export_b.mp4"}) {
            const QString path = temporaryDirectory.filePath(QString::fromLatin1(name));
            QFile file{path};
            ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            ASSERT_EQ(file.write("fake-modal-source", 16), 16);
            file.close();
            sourcePaths.push_back(std::filesystem::path{path.toStdWString()});
        }
        WorkspaceHarness harness;
        harness.withClipExport = true;
        const auto rateResult = domain::RationalRate::create(30, 1);
        ASSERT_TRUE(rateResult);
        ASSERT_TRUE(installValidatedVideoSet(
            harness.snapshot, sourcePaths, rateResult.value(), 12, 400'000));
        harness.snapshot->displayedFrame = domain::FrameId{3};
        harness.snapshot->playbackRangeIn = domain::FrameId{3};
        harness.snapshot->playbackRangeOut = domain::FrameId{7};
        ASSERT_TRUE(harness.create()) << harness.error;
        harness.window->show();
        harness.settle();
        harness.controller->refreshProjection();
        harness.settle();
        harness.shell->setRangeIn(3, static_cast<double>(harness.controller->mediaTimeForFrame(3)));
        harness.shell->setRangeOut(7,
                                   static_cast<double>(harness.controller->mediaTimeForFrame(7)));
        harness.settle();

        auto* const exportChip =
            harness.root->findChild<QObject*>(QStringLiteral("transportExportRangeButton"));
        ASSERT_NE(exportChip, nullptr);
        ASSERT_TRUE(exportChip->property("chipEnabled").toBool());
        ASSERT_TRUE(QMetaObject::invokeMethod(exportChip, "clicked"));
        harness.settle();
        auto* const popup = harness.root->findChild<QObject*>(QStringLiteral("clipExportPopup"));
        ASSERT_NE(popup, nullptr);
        ASSERT_TRUE(popup->property("visible").toBool());
        EXPECT_TRUE(popup->property("popupInputContext").toBool());
        EXPECT_EQ(harness.root->property("inputContext").toInt(), 3);
        EXPECT_TRUE(harness.root->property("anyModalPopupOpen").toBool());
        harness.submitted.clear();
        sendKey(*harness.window, Qt::Key_M);
        sendKey(*harness.window, Qt::Key_W, Qt::ControlModifier);
        sendKey(*harness.window, Qt::Key_H);
        sendKey(*harness.window, Qt::Key_Tab);
        harness.settle();
        EXPECT_TRUE(harness.submitted.empty());
        EXPECT_TRUE(harness.root->property("chromeVisible").toBool());
        harness.window->close();
    }
}

// I02: over the wipe handle the split line owns the gesture - even with the ROI marquee armed,
// a drag on the handle moves the wipe and never commits an ROI. One gesture, one consumer.
TEST(MainQmlContractTests, WipeHandleDragOwnsTheGestureOverTheRoiMarquee) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    std::vector<QString> localPaths;
    for (const auto* const name : {"wipe_gt.mp4", "wipe_pred.mp4"}) {
        const QString path = directory.filePath(QString::fromLatin1(name));
        ASSERT_TRUE(writeTestPng(path));
        localPaths.push_back(path);
    }
    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate.hasValue());
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{localPaths[0].toStdWString()},
                                          std::filesystem::path{localPaths[1].toStdWString()}},
                                         rate.value(),
                                         100,
                                         3'333'334));
    harness.snapshot->displayedFrame = domain::FrameId{0};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.submitted.clear();
    QVariantList urls;
    for (const auto& path : localPaths) {
        urls.push_back(QUrl::fromLocalFile(path));
    }
    ASSERT_TRUE(harness.shell->enqueueStartupRequest(2, urls));
    const application::CommandContext context =
        application::commandContext(harness.submitted.back());
    harness.terminals.push_back(application::CommandTerminal{
        .context = context,
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.controller->refreshProjection();
    ASSERT_TRUE(harness.waitUntil([&] { return harness.shell->activeSources().size() == 2; }));
    harness.preferences.setViewModeCode(ComparisonSurface::Wipe);
    harness.settle();

    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    auto* const wipeHandle = harness.root->findChild<QQuickItem*>(QStringLiteral("wipeHandle"));
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(wipeHandle, nullptr);
    ASSERT_TRUE(wipeHandle->isVisible());
    // Arm the marquee mode so the test proves the handle wins against an armed ROI gesture.
    viewport->setProperty("roiSelectMode", true);
    harness.settle();

    const qreal startX =
        wipeHandle->mapToScene(QPointF{wipeHandle->width() / 2, wipeHandle->height() / 2}).x();
    const qreal startY = wipeHandle->mapToScene(QPointF{0, wipeHandle->height() / 2}).y();
    const auto sendDrag = [&harness](const QPointF& from, const QPointF& to) {
        const QPointF globalFrom = harness.window->mapToGlobal(from.toPoint());
        QMouseEvent press{QEvent::MouseButtonPress,
                          from,
                          from,
                          globalFrom,
                          Qt::LeftButton,
                          Qt::LeftButton,
                          Qt::AltModifier};
        QCoreApplication::sendEvent(harness.window, &press);
        QMouseEvent move{QEvent::MouseMove,
                         to,
                         to,
                         harness.window->mapToGlobal(to.toPoint()),
                         Qt::NoButton,
                         Qt::LeftButton,
                         Qt::AltModifier};
        QCoreApplication::sendEvent(harness.window, &move);
        QMouseEvent release{QEvent::MouseButtonRelease,
                            to,
                            to,
                            harness.window->mapToGlobal(to.toPoint()),
                            Qt::LeftButton,
                            Qt::NoButton,
                            Qt::AltModifier};
        QCoreApplication::sendEvent(harness.window, &release);
        QCoreApplication::processEvents();
    };
    harness.root->setProperty("wipePosition", 0.5);
    harness.settle();
    sendDrag(QPointF{startX, startY}, QPointF{startX - 160, startY});
    EXPECT_NE(harness.root->property("wipePosition").toDouble(), 0.5);
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    EXPECT_FALSE(surface->property("roiEnabled").toBool());
    EXPECT_TRUE(viewport->property("roiSelectMode").toBool());
}

TEST(MainQmlContractTests, ClosingRetainedVideoDoesNotReplaceImageWorkspace) {
    WorkspaceHarness harness;
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString videoPath = directory.filePath(QStringLiteral("retained.mp4"));
    ASSERT_TRUE(writeTestPng(videoPath));
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{videoPath.toStdWString()}},
                                         domain::RationalRate::create(30, 1).value(),
                                         100,
                                         3'333'334));
    harness.snapshot->displayedFrame = domain::FrameId{0};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    QImage retained{16, 16, QImage::Format_ARGB32};
    retained.fill(QColor(10, 20, 30));
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(std::move(retained),
                                                     QStringLiteral("retained-image")));
    ASSERT_TRUE(harness.commitWorkspace(1, QStringLiteral("retained-image")));
    harness.settle();
    QObject* const session = harness.root->findChild<QObject*>(QStringLiteral("workspaceSession"));
    auto* const imageWorkspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(session, nullptr);
    ASSERT_NE(imageWorkspace, nullptr);
    const int revisionBefore = session->property("commitRevision").toInt();
    const QString identityBefore = session->property("committedIdentity").toString();

    ASSERT_TRUE(harness.shell->closeSources());
    const application::CommandContext context =
        application::commandContext(harness.submitted.back());
    harness.snapshot->sessionState = domain::SessionState::kEmpty;
    harness.snapshot->sources.clear();
    harness.snapshot->presentedSources.clear();
    harness.snapshot->validatedComparison.reset();
    harness.snapshot->canonicalTimeline.reset();
    harness.snapshot->displayedFrame.reset();
    harness.snapshot->canonicalFrameCount = 0U;
    harness.terminals.push_back(application::CommandTerminal{
        .context = context,
        .outcome = application::CommandOutcome::Succeeded,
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

TEST(MainQmlContractTests, WorkspaceOpenIntentDoesNotOverrideCommittedWorkspace) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    QObject* const session = harness.root->findChild<QObject*>(QStringLiteral("workspaceSession"));
    ASSERT_NE(session, nullptr);
    // The image workspace is instantiated on first activation; activate it once and return
    // to the committed video workspace so the hidden-panel assertions below address the
    // real item instead of an absent one.
    ASSERT_TRUE(harness.activateWorkspace(1));
    ASSERT_TRUE(harness.activateWorkspace(0));
    auto* const imageWorkspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(imageWorkspace, nullptr);

    const int sourceCountBefore = harness.controller->sourceCount();
    const auto displayedFrameBefore = harness.snapshot->displayedFrame;
    ASSERT_TRUE(harness.beginWorkspaceOpen(1));
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);
    EXPECT_EQ(session->property("pendingMedia").toInt(), 1);
    EXPECT_EQ(harness.controller->sourceCount(), sourceCountBefore);
    EXPECT_EQ(harness.snapshot->displayedFrame, displayedFrameBefore);
    EXPECT_FALSE(imageWorkspace->property("visible").toBool());

    // Cancelling the selector/staging intent must leave the committed video workspace and its
    // position untouched; it must not silently switch to an empty image workspace.
    ASSERT_TRUE(harness.cancelWorkspaceOpen());
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);
    EXPECT_EQ(session->property("pendingMedia").toInt(), -1);
    EXPECT_EQ(harness.controller->sourceCount(), sourceCountBefore);
    EXPECT_EQ(harness.snapshot->displayedFrame, displayedFrameBefore);
    EXPECT_FALSE(imageWorkspace->property("visible").toBool());
}

TEST(MainQmlContractTests, InvalidImagePairSelectionKeepsCurrentWorkspace) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    QObject* const session = harness.root->findChild<QObject*>(QStringLiteral("workspaceSession"));
    ASSERT_NE(session, nullptr);

    const QVariantList oneImage{QUrl{QStringLiteral("file:///first.png")}};
    QVariantList threeImages = oneImage;
    threeImages.push_back(QUrl{QStringLiteral("file:///second.png")});
    threeImages.push_back(QUrl{QStringLiteral("file:///third.png")});
    const auto rejectsWithoutSwitching = [&](const char* method, const QVariantList& urls) {
        ASSERT_TRUE(harness.beginWorkspaceOpen(1));
        QVariant result;
        ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                              method,
                                              Q_RETURN_ARG(QVariant, result),
                                              Q_ARG(QVariant, QVariant{urls})));
        EXPECT_FALSE(result.toBool());
        EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);
        EXPECT_EQ(session->property("pendingMedia").toInt(), -1);
        EXPECT_FALSE(harness.imageReview.hasPrimary());
        EXPECT_FALSE(harness.root->property("dropError").toString().isEmpty());
    };

    rejectsWithoutSwitching("performImagePairSelection", oneImage);
    rejectsWithoutSwitching("performImagePairSelection", threeImages);
    rejectsWithoutSwitching("performImageReview", threeImages);
}

TEST(MainQmlContractTests, WorkspaceSwitchPausesAndRetainsVideoSession) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.snapshot->playbackState = domain::PlaybackState::kPlaying;
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(harness.controller->playing());
    const int sourceCountBefore = harness.controller->sourceCount();
    const int frameBefore = harness.controller->currentFrame();

    ASSERT_TRUE(harness.activateWorkspace(1));
    ASSERT_FALSE(harness.submitted.empty());
    const auto* const pause = std::get_if<application::PauseCommand>(&harness.submitted.back());
    ASSERT_NE(pause, nullptr) << "leaving video must pause the hidden session";
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 1);
    EXPECT_EQ(harness.controller->sourceCount(), sourceCountBefore);
    EXPECT_EQ(harness.controller->currentFrame(), frameBefore);

    // Complete the pause terminal: the retained session is then an explicit paused session.
    harness.terminals.push_back(application::CommandTerminal{
        .context = application::commandContext(harness.submitted.back()),
        .outcome = application::CommandOutcome::Succeeded,
    });
    harness.snapshot->playbackState = domain::PlaybackState::kPaused;
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_FALSE(harness.controller->playing());

    // Returning to video shows the same sources and does not issue a close command.
    harness.submitted.clear();
    ASSERT_TRUE(harness.activateWorkspace(0));
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);
    EXPECT_EQ(harness.controller->sourceCount(), sourceCountBefore);
    EXPECT_TRUE(harness.submitted.empty());

    // Even a stale "playing" projection is corrected on return: the workspace never resumes
    // playback implicitly after being hidden behind the image task.
    harness.snapshot->playbackState = domain::PlaybackState::kPlaying;
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(harness.controller->playing());
    harness.submitted.clear();
    ASSERT_TRUE(harness.activateWorkspace(0));
    ASSERT_FALSE(harness.submitted.empty());
    EXPECT_NE(std::get_if<application::PauseCommand>(&harness.submitted.back()), nullptr);
}

TEST(MainQmlContractTests, ImageWorkspaceArrowsDoNotDriveHiddenVideo) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(viewport, nullptr);

    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();
    // The image workspace is instantiated on first activation, so the lookup follows it.
    auto* const imageWorkspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(imageWorkspace, nullptr);
    EXPECT_TRUE(imageWorkspace->property("visible").toBool());
    EXPECT_TRUE(imageWorkspace->hasActiveFocus())
        << "the image workspace must be the actual key receiver while it is visible";
    const std::size_t submittedBefore = harness.submitted.size();
    sendKey(*harness.window, Qt::Key_Right);
    EXPECT_EQ(harness.submitted.size(), submittedBefore)
        << "arrow keys in the image workspace must not step the hidden video";

    ASSERT_TRUE(harness.activateWorkspace(0));
    harness.settle();
    // Activating a workspace hands focus to the viewport, which is a frame after the switch under
    // load; the claim is that the viewport ends up focused, so wait for it instead of demanding it
    // in the same frame.
    EXPECT_TRUE(harness.waitUntil([&] { return viewport->hasActiveFocus(); }, 2000));
    sendKey(*harness.window, Qt::Key_Right);
    ASSERT_GT(harness.submitted.size(), submittedBefore);
    const auto* const step = std::get_if<application::StepFramesCommand>(&harness.submitted.back());
    ASSERT_NE(step, nullptr);
    EXPECT_EQ(step->delta, 1);
}

// D-044: Left and A are the same product gesture, so both must drive the one jog: the shared
// active projection the jog HUD reads, the same direction, the same step stream, and the same
// Esc cancel. The split arrow accelerator is exactly what used to lose the HUD and Esc here,
// and a second key handler owning one of the keys is the regression this case guards.
TEST(MainQmlContractTests, HeldArrowKeyDrivesTheJogHudAndEscapeExactlyLikeTheLetterKey) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    // The jog keys reach the window-level event filter either way, but the Esc cancel is an
    // application Shortcut and only fires for the active window.
    harness.window->requestActivate();
    ASSERT_TRUE(harness.waitUntil([&] { return harness.window->isActive(); }, 3000))
        << "application shortcuts need an active window";

    auto* const shortcuts = harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(shortcuts, nullptr);
    auto* const actions = shortcuts->property("actions").value<QObject*>();
    ASSERT_NE(actions, nullptr)
        << "ReviewShortcuts must expose the actions projection the jog HUD reads";
    auto* const hud = harness.root->findChild<QObject*>(QStringLiteral("jogHud"));
    ASSERT_NE(hud, nullptr) << "the jog HUD must exist in the review transport";

    struct WalkObservation {
        int direction = 0;
        QString hudText;
        bool hudVisible = false;
        std::size_t stepsDuringHold = 0;
        bool activeAfterEscape = true;
        bool hudVisibleAfterEscape = true;
        std::size_t stepsAtEscape = 0;
        std::size_t stepsAfterEscape = 0;
    };

    const auto countBackwardSteps = [&harness] {
        return static_cast<std::size_t>(std::count_if(
            harness.submitted.begin(),
            harness.submitted.end(),
            [](const application::PlaybackCommand& command) {
                const auto* const step = std::get_if<application::StepFramesCommand>(&command);
                return step != nullptr && step->delta == -1;
            }));
    };

    const auto holdAndCancel = [&](const int key) {
        WalkObservation observation;
        harness.submitted.clear();
        // A physical hold is one press and no release until the walk has been cancelled.
        QKeyEvent press{QEvent::KeyPress, key, Qt::NoModifier};
        QCoreApplication::sendEvent(harness.window, &press);
        if (!harness.waitUntil([&] { return actions->property("jogActive").toBool(); }, 3000)) {
            ADD_FAILURE() << "a held frame-step key must arm the jog";
            return observation;
        }
        EXPECT_TRUE(harness.controller->jogActive());
        observation.direction = actions->property("jogDirection").toInt();
        if (!harness.waitUntil([&] { return !hud->property("text").toString().isEmpty(); }, 3000)) {
            ADD_FAILURE() << "the jog HUD must read the held direction";
        }
        observation.hudText = hud->property("text").toString();
        observation.hudVisible = hud->property("visible").toBool();
        if (!harness.waitUntil([&] { return harness.controller->jogging(); }, 3000)) {
            ADD_FAILURE() << "the hold threshold must start the walk for this key";
            return observation;
        }
        harness.settleAnimations(120);
        observation.stepsDuringHold = countBackwardSteps();

        // Esc is the documented non-release end of a walk; it must work for this key exactly as
        // it does for the other one, and the HUD must clear with it.
        sendKey(*harness.window, Qt::Key_Escape);
        if (!harness.waitUntil([&] { return !actions->property("jogActive").toBool(); }, 3000)) {
            ADD_FAILURE() << "Escape must cancel the walk";
        }
        observation.activeAfterEscape = actions->property("jogActive").toBool();
        observation.hudVisibleAfterEscape = hud->property("visible").toBool();
        observation.stepsAtEscape = harness.submitted.size();
        // Past two pacing intervals: a cancelled walk that left its timer feeding would step here.
        harness.settleAnimations(150);
        observation.stepsAfterEscape = harness.submitted.size();
        EXPECT_FALSE(harness.controller->jogging());

        QKeyEvent release{QEvent::KeyRelease, key, Qt::NoModifier};
        QCoreApplication::sendEvent(harness.window, &release);
        harness.settle();
        return observation;
    };

    const WalkObservation arrow = holdAndCancel(Qt::Key_Left);
    const WalkObservation letter = holdAndCancel(Qt::Key_A);

    // One implementation, one behaviour: identical projection, HUD and step stream.
    EXPECT_EQ(arrow.direction, -1);
    EXPECT_EQ(letter.direction, -1);
    EXPECT_TRUE(arrow.hudVisible);
    EXPECT_TRUE(letter.hudVisible);
    EXPECT_EQ(arrow.hudText, letter.hudText);
    EXPECT_FALSE(arrow.hudText.isEmpty());
    EXPECT_EQ(arrow.stepsDuringHold, letter.stepsDuringHold);
    EXPECT_GE(arrow.stepsDuringHold, 2U) << "the tap and the walk must both reach the controller";
    EXPECT_FALSE(arrow.activeAfterEscape);
    EXPECT_FALSE(letter.activeAfterEscape);
    EXPECT_FALSE(arrow.hudVisibleAfterEscape);
    EXPECT_FALSE(letter.hudVisibleAfterEscape);
    EXPECT_EQ(arrow.stepsAfterEscape, arrow.stepsAtEscape);
    EXPECT_EQ(letter.stepsAfterEscape, letter.stepsAtEscape);

    // Window deactivation (Alt+Tab) is the other non-release end: the event filter releases the
    // held key, the walk stops feeding and the HUD clears without waiting for a key release.
    harness.submitted.clear();
    QKeyEvent deactivatePress{QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &deactivatePress);
    ASSERT_TRUE(harness.waitUntil([&] { return actions->property("jogActive").toBool(); }, 3000));
    QEvent deactivate{QEvent::WindowDeactivate};
    QCoreApplication::sendEvent(harness.window, &deactivate);
    ASSERT_TRUE(harness.waitUntil([&] { return !actions->property("jogActive").toBool(); }, 3000))
        << "window deactivation must end the held walk";
    EXPECT_FALSE(harness.controller->jogging());
    EXPECT_FALSE(hud->property("visible").toBool());
    const std::size_t stepsAtDeactivation = harness.submitted.size();
    harness.settleAnimations(150);
    EXPECT_EQ(harness.submitted.size(), stepsAtDeactivation)
        << "a deactivated walk must not keep submitting steps";
    QKeyEvent deactivateRelease{QEvent::KeyRelease, Qt::Key_Right, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &deactivateRelease);
    harness.settle();
}

// UX-JOG-01: the rate is the setting, not the distance the walk actually covers. Once a held
// arrow has walked for kAccelerationThreshold (300 ms after the 250 ms hold threshold) every
// frame interval carries five frames, so a HUD that keeps saying "1.0x" is confidently wrong
// exactly while the user relies on it. The step marker must be absent before the threshold,
// name five frames after it, and be gone after release. The accessible name must say the same
// thing in words instead of relying on the arrows and the step notation.
TEST(MainQmlContractTests, HeldArrowKeyJogHudNamesTheAcceleratedStepOnlyWhileAccelerated) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const shortcuts = harness.root->findChild<QObject*>(QStringLiteral("reviewShortcuts"));
    ASSERT_NE(shortcuts, nullptr);
    auto* const actions = shortcuts->property("actions").value<QObject*>();
    ASSERT_NE(actions, nullptr)
        << "ReviewShortcuts must expose the actions projection the jog HUD reads";
    auto* const hud = harness.root->findChild<QObject*>(QStringLiteral("jogHud"));
    ASSERT_NE(hud, nullptr) << "the jog HUD must exist in the review transport";

    const auto hudText = [&] { return hud->property("text").toString(); };
    const auto accessibleText = [&] {
        return QQmlProperty(hud, QStringLiteral("Accessible.name"), qmlContext(hud))
            .read()
            .toString();
    };
    const QString normalText = QStringLiteral("▶▶ 1.0×");
    const QString acceleratedText = QStringLiteral("▶▶ 1.0× · 5 帧/步");

    QKeyEvent press{QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &press);
    ASSERT_TRUE(harness.waitUntil([&] { return actions->property("jogActive").toBool(); }, 3000))
        << "a held frame-step key must arm the jog";

    // Before the acceleration threshold: exactly today's format, with no step marker. The walk
    // really does carry one frame per interval here, so the nominal rate is the whole truth.
    EXPECT_EQ(hudText(), normalText) << "the unaccelerated HUD must keep today's format";
    EXPECT_FALSE(hudText().contains(QStringLiteral("帧/步")))
        << "the step marker must not appear before the walk accelerates";
    EXPECT_EQ(accessibleText(), QStringLiteral("正向 1.0 倍"))
        << "the screen-reader text must keep today's wording before acceleration";

    // After 300 ms of walking: the HUD must name the five-frame step the state machine is
    // actually integrating, while still reporting the nominal rate setting next to it.
    ASSERT_TRUE(
        harness.waitUntil([&] { return hudText().contains(QStringLiteral("5 帧/步")); }, 3000))
        << "after 300 ms of walking the jog HUD must name the effective five-frame step";
    EXPECT_EQ(hudText(), acceleratedText);
    EXPECT_EQ(accessibleText(), QStringLiteral("正向 1.0 倍，每步 5 帧"))
        << "the screen-reader text must say the accelerated step in words";

    // The pill grows when it names the step. It must still fit the row it lives in: a longer
    // label that overflows would push the frame counter out of view instead of informing anyone,
    // which is the failure mode a text-only assertion cannot see.
    {
        auto* const hudItem = qobject_cast<QQuickItem*>(hud);
        ASSERT_NE(hudItem, nullptr) << "the jog pill must be an item";
        QQuickItem* const hudRow = hudItem->parentItem();
        ASSERT_NE(hudRow, nullptr) << "the jog pill must live in a row";
        ASSERT_GT(hudRow->width(), 0.0);
        EXPECT_LE(hudItem->width(), hudRow->width() + 1.0)
            << "the accelerated pill must fit its row: " << hudItem->width() << " of "
            << hudRow->width();
        const QRectF pill =
            hudItem->mapRectToItem(hudRow, QRectF(0.0, 0.0, hudItem->width(), hudItem->height()));
        EXPECT_GE(pill.left(), -1.0) << "the accelerated pill must not start outside its row";
        EXPECT_LE(pill.right(), hudRow->width() + 1.0)
            << "the accelerated pill must not overhang its row";
    }

    // Release ends the walk: the pill hides and the accessible text clears, exactly as today.
    QKeyEvent release{QEvent::KeyRelease, Qt::Key_Right, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &release);
    ASSERT_TRUE(harness.waitUntil([&] { return !actions->property("jogActive").toBool(); }, 3000))
        << "releasing the key must end the walk";
    EXPECT_TRUE(hudText().isEmpty());
    EXPECT_FALSE(hud->property("visible").toBool());
    EXPECT_TRUE(accessibleText().isEmpty());

    // A fresh hold starts at today's format again: the marker describes the live step, not the
    // previous hold, so the HUD can never keep a stale acceleration label.
    QKeyEvent secondPress{QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &secondPress);
    ASSERT_TRUE(harness.waitUntil([&] { return actions->property("jogActive").toBool(); }, 3000));
    EXPECT_EQ(hudText(), normalText)
        << "a new walk must not inherit the previous walk's step marker";
    EXPECT_EQ(accessibleText(), QStringLiteral("正向 1.0 倍"));
    QKeyEvent secondRelease{QEvent::KeyRelease, Qt::Key_Right, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &secondRelease);
    harness.settle();
}

TEST(MainQmlContractTests, CloseCurrentTaskOnlyClosesActiveWorkspace) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage image(32, 32, QImage::Format_ARGB32);
    image.fill(QColor(10, 20, 30));
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(std::move(image), QStringLiteral("image-a")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();
    ASSERT_TRUE(harness.imageReview.hasPrimary());

    // Ctrl+W in the image workspace closes only that task and reveals the retained video.
    sendKey(*harness.window, Qt::Key_W, Qt::ControlModifier);
    harness.settle();
    EXPECT_FALSE(harness.imageReview.hasPrimary());
    EXPECT_EQ(harness.controller->sourceCount(), 2);
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 0);

    // Ctrl+W in the video workspace closes only the video task; the retained image is shown
    // and remains loaded.
    QImage retained(16, 16, QImage::Format_ARGB32);
    retained.fill(QColor(40, 50, 60));
    ASSERT_TRUE(
        harness.imageReview.openPrimaryImage(std::move(retained), QStringLiteral("retained")));
    ASSERT_TRUE(harness.activateWorkspace(0));
    harness.settle();
    EXPECT_EQ(harness.root->property("inputContext").toInt(), 0);
    EXPECT_TRUE(harness.root->property("activeTaskHasMedia").toBool());
    EXPECT_TRUE(harness.root->property("globalMediaShortcutsEnabled").toBool());
    harness.submitted.clear();
    sendKey(*harness.window, Qt::Key_W, Qt::ControlModifier);
    harness.settle();
    ASSERT_FALSE(harness.submitted.empty());
    EXPECT_NE(std::get_if<application::CloseSessionCommand>(&harness.submitted.back()), nullptr);
    EXPECT_EQ(harness.root->property("workspaceMode").toInt(), 1);
    EXPECT_TRUE(harness.imageReview.hasPrimary());
}

} // namespace dvs::ui
