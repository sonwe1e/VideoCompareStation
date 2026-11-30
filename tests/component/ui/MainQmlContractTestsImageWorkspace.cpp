#include "MainQmlContractHarness.h"

#include <QtTest/qtestmouse.h>

namespace dvs::ui {

// The wipe split handle must be reachable and operable from the keyboard and a screen reader:
// Slider role, an accessible name, and a tab stop, with arrow stepping (1%, Shift 5%, clamped,
// own-axis only) handled by WipeHandle.qml itself. The global Alt+arrow shortcuts cover the
// split while focus lives elsewhere; this pins the handle-focused path (UX-15). Step semantics
// are covered by tst_wipe_handle.qml. The reads go through QQmlProperty because Attached
// properties are not QObject dynamic properties.
TEST(MainQmlContractTests, WipeHandleIsKeyboardAdjustable) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{0};
    snapshot->canonicalFrameCount = 10U;
    snapshot->sources = {
        application::SessionSourceView{
            .sourceId = 0U, .role = domain::ComparisonRole::kReference, .displayName = "A"},
        application::SessionSourceView{
            .sourceId = 1U, .role = domain::ComparisonRole::kPrediction, .displayName = "B"},
    };
    ReviewController controller{ReviewController::Dependencies{
        .submit =
            [](application::PlaybackCommand) { return application::PortSubmitResult::Accepted; },
        .snapshot = [snapshot] { return snapshot; },
        .takeCompletedCommands = [] { return std::vector<application::CommandTerminal>{}; },
    }};
    ReviewPreferencesController preferences{std::make_shared<ClosedSettingsRepository>()};
    preferences.setViewMode(ReviewPreferencesController::ViewMode::Wipe);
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
    QCoreApplication::processEvents();

    QObject* const wipeHandle = root->findChild<QObject*>(QStringLiteral("wipeHandle"));
    ASSERT_NE(wipeHandle, nullptr);
    // Accessible.role must be QAccessible::Slider for an adjustable split control. Attached
    // properties live on the attached object, so read them through QQmlProperty, not
    // QObject::property().
    EXPECT_EQ(QQmlProperty(wipeHandle, QStringLiteral("Accessible.role"), qmlContext(wipeHandle))
                  .read()
                  .toInt(),
              static_cast<int>(QAccessible::Slider))
        << "Wipe handle must expose Accessible.Slider.";
    EXPECT_FALSE(QQmlProperty(wipeHandle, QStringLiteral("Accessible.name"), qmlContext(wipeHandle))
                     .read()
                     .toString()
                     .isEmpty())
        << "Wipe handle must expose an accessible name.";
    EXPECT_TRUE(wipeHandle->property("activeFocusOnTab").toBool())
        << "Wipe handle must be tab-focusable.";
}

// The Timeline must be reachable by a screen reader: a Slider role, a name, and tab focus. Qt
// 6.11's Accessible attached type has no numeric value property, so the frame position cannot be
// exposed from QML alone; that gap stays in the backlog and would need a custom accessible
// interface rather than a test-only property.
TEST(MainQmlContractTests, TimelineExposesAccessibleSliderRoleAndName) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{5};
    snapshot->canonicalFrameCount = 30U;
    snapshot->sources = {
        application::SessionSourceView{.sourceId = 0U, .displayName = "A"},
    };
    ReviewController controller{ReviewController::Dependencies{
        .submit =
            [](application::PlaybackCommand) { return application::PortSubmitResult::Accepted; },
        .snapshot = [snapshot] { return snapshot; },
        .takeCompletedCommands = [] { return std::vector<application::CommandTerminal>{}; },
    }};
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
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    QCoreApplication::processEvents();

    QObject* const timeline = root->findChild<QObject*>(QStringLiteral("timelineSlider"));
    ASSERT_NE(timeline, nullptr);
    EXPECT_EQ(QQmlProperty(timeline, QStringLiteral("Accessible.role"), qmlContext(timeline))
                  .read()
                  .toInt(),
              static_cast<int>(QAccessible::Slider))
        << "Timeline must expose Accessible.Slider.";
    EXPECT_FALSE(QQmlProperty(timeline, QStringLiteral("Accessible.name"), qmlContext(timeline))
                     .read()
                     .toString()
                     .isEmpty())
        << "Timeline must expose an accessible name.";
    EXPECT_TRUE(timeline->property("activeFocusOnTab").toBool())
        << "Timeline must be tab-focusable.";
}

TEST(MainQmlContractTests, ImageWorkspaceReloadsViewportSourceAfterImageOpen) {
    // Regression: ImageWorkspace binds viewport.imageUrl to imageReview.imageUrl(slot),
    // a Q_INVOKABLE whose result depends on the controller's content generation. The
    // binding must also read a notified property (contentGeneration), otherwise it is
    // evaluated once at startup and the Image element keeps a stale, generation-0 URL —
    // its first provider request returned null (image not loaded yet) and it never
    // reloads, leaving the viewport permanently black after opening an image.
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kEmpty;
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
    window->resize(960, 640);
    QCoreApplication::processEvents();

    // The image workspace is instantiated on first activation, and this test inspects the
    // viewport before any image is opened, so activate the (empty) workspace first.
    QVariant imageWorkspaceActivated;
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(),
                                          "activateWorkspace",
                                          Q_RETURN_ARG(QVariant, imageWorkspaceActivated),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(imageWorkspaceActivated.toBool());
    QCoreApplication::processEvents();

    auto* const viewport = root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    auto* const imageItem = root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(imageItem, nullptr);

    // Before any image is loaded the binding holds the generation-0 URL and the Image
    // element received a null pixmap from the provider. The provider URL is
    // slot/generation/view-mode/alpha-filter/alpha-threshold/colour-toggle: the colour
    // toggle is part of the identity so flipping it cannot reuse a cached pixmap.
    EXPECT_EQ(viewport->property("imageUrl").toString(),
              QStringLiteral("image://vcs-review/2/0/0/0/0/1"));
    EXPECT_EQ(imageItem->property("source").toString(),
              QStringLiteral("image://vcs-review/2/0/0/0/0/1"));

    QImage image(64, 48, QImage::Format_ARGB32);
    image.fill(QColor(200, 30, 30));
    ASSERT_TRUE(imageReview.openPrimaryImage(std::move(image), QStringLiteral("left")));
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }

    // The binding must re-evaluate (generation 0 -> 1) so the Image element reloads the
    // provider and actually paints the decoded pixels instead of staying black.
    EXPECT_EQ(viewport->property("imageUrl").toString(),
              QStringLiteral("image://vcs-review/2/1/0/0/0/1"));
    EXPECT_EQ(imageItem->property("source").toString(),
              QStringLiteral("image://vcs-review/2/1/0/0/0/1"));
    // 1 == QQuickImage::Ready.
    EXPECT_EQ(imageItem->property("status").toInt(), 1)
        << "Image element must reach Ready after the source URL refreshes.";
    EXPECT_EQ(imageItem->property("sourceSize").toSize(), QSize(64, 48));

    // Channel changes must refresh the provider URL even when the source image is unchanged.
    // Compare against the URL that was actually presented, not a literal: a literal would
    // silently stop proving "the URL changed" the next time the URL contract grows a field.
    const QString rgbaUrl = imageItem->property("source").toString();
    imageReview.setViewMode(ImageReviewController::AlphaGrayView);
    QCoreApplication::processEvents();
    EXPECT_EQ(imageItem->property("source").toString(), imageReview.imageUrl(2));
    EXPECT_NE(imageItem->property("source").toString(), rgbaUrl);
    EXPECT_EQ(imageItem->property("status").toInt(), 1);
    const QString alphaUrl = imageItem->property("source").toString();
    imageReview.setViewMode(ImageReviewController::RgbaView);
    QCoreApplication::processEvents();
    EXPECT_EQ(imageItem->property("source").toString(), imageReview.imageUrl(2));
    EXPECT_NE(imageItem->property("source").toString(), alphaUrl);
}

TEST(MainQmlContractTests, ImageColorStateIsVisiblePerSideWithoutHover) {
    // COLOR3: the colour state must be readable from the always-visible status strip, per
    // side, and it must be independent of the "format converted to RGBA8" badge. A native
    // RGBA8 image with an embedded ICC profile still reports "配置未应用"; a side without a
    // profile reports the explicit sRGB assumption; both say the display is unverified.
    // Swap, single-side replace, a failed open and a fast pair switch must all keep the
    // badges on the currently committed material.
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kEmpty;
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
    window->resize(960, 640);
    QCoreApplication::processEvents();

    QVariant imageWorkspaceActivated;
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(),
                                          "activateWorkspace",
                                          Q_RETURN_ARG(QVariant, imageWorkspaceActivated),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(imageWorkspaceActivated.toBool());
    QCoreApplication::processEvents();

    auto* const primaryBadge =
        root->findChild<QQuickItem*>(QStringLiteral("imagePrimaryColorStatusBadge"));
    auto* const secondaryBadge =
        root->findChild<QQuickItem*>(QStringLiteral("imageSecondaryColorStatusBadge"));
    auto* const conversionBadge =
        root->findChild<QQuickItem*>(QStringLiteral("displayConversionBadge"));
    ASSERT_NE(primaryBadge, nullptr);
    ASSERT_NE(secondaryBadge, nullptr);
    ASSERT_NE(conversionBadge, nullptr);

    const auto pump = [&imageReview]() {
        QElapsedTimer timer;
        timer.start();
        while (imageReview.openPending() && timer.elapsed() < 5000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        }
        for (int iteration = 0; iteration < 5; ++iteration) {
            QCoreApplication::processEvents();
        }
    };
    const auto rgba8Info = [](int profileStatus) {
        StillImageSourceInfo info;
        info.bitDepth = 8;
        info.channels = 4;
        info.hasAlpha = true;
        info.straightAlpha = true;
        info.sourceFormat = QStringLiteral("rgba");
        info.displayConverted = false;
        info.color.profileStatus = static_cast<ImageColorProfileStatus>(profileStatus);
        return info;
    };

    QImage imageA(64, 48, QImage::Format_ARGB32);
    imageA.fill(QColor(200, 30, 30));
    QImage imageB(32, 24, QImage::Format_ARGB32);
    imageB.fill(QColor(20, 30, 200));

    StillImageSourceInfo primaryInfo =
        rgba8Info(static_cast<int>(ImageColorProfileStatus::EmbeddedSupported));
    // COLOR4: a parsed SDR profile turns the display conversion on (default) and the compact
    // badge must say "converted", still followed by the unverified-display admission.
    primaryInfo.colorSpace = QColorSpace{QColorSpace::DisplayP3};
    primaryInfo.color.profileSha256 =
        QStringLiteral("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef");
    primaryInfo.color.profileDataSpace = QStringLiteral("RGB ");
    primaryInfo.color.profileClass = QStringLiteral("mntr");
    primaryInfo.color.profileVersionMajor = 4;
    StillImageSourceInfo secondaryInfo = rgba8Info(static_cast<int>(ImageColorProfileStatus::None));
    ASSERT_TRUE(imageReview.openPairImages(std::move(imageA),
                                           QStringLiteral("a.png"),
                                           std::move(imageB),
                                           QStringLiteral("b.png"),
                                           -1,
                                           primaryInfo,
                                           secondaryInfo));
    pump();

    EXPECT_TRUE(primaryBadge->isVisible()) << visibleChainText(primaryBadge);
    EXPECT_TRUE(secondaryBadge->isVisible()) << visibleChainText(secondaryBadge);
    const QString aText = primaryBadge->property("text").toString();
    const QString bText = secondaryBadge->property("text").toString();
    EXPECT_TRUE(aText.contains(QStringLiteral("A · 颜色：已转换"))) << aText.toStdString();
    EXPECT_TRUE(aText.contains(QStringLiteral("显示未验证"))) << aText.toStdString();
    EXPECT_TRUE(bText.contains(QStringLiteral("B · 颜色：无配置"))) << bText.toStdString();
    // UX-01: the dot has to mean what the sentence means. A applied its profile, so it keeps
    // the filled information dot; B carries no profile at all, which is an unmeasured state -
    // a hollow neutral ring, never the green that reads as "colour managed".
    EXPECT_FALSE(primaryBadge->property("dotHollow").toBool());
    EXPECT_TRUE(secondaryBadge->property("dotHollow").toBool());
    EXPECT_NE(primaryBadge->property("dotColor"), secondaryBadge->property("dotColor"));
    // A native RGBA8 pair needed no format conversion, so the conversion badge is hidden
    // while the colour state is not: the two facts are no longer coupled.
    EXPECT_FALSE(conversionBadge->isVisible()) << visibleChainText(conversionBadge);

    // COLOR4 observation path: the toggle badge is the in-product way to prove the display
    // derivative is converted while the raw buffer stays untouched.
    auto* const colorDisplayBadge =
        root->findChild<QQuickItem*>(QStringLiteral("imageColorDisplayBadge"));
    auto* const colorDisplayToggle =
        root->findChild<QQuickItem*>(QStringLiteral("imageColorDisplayToggleButton"));
    ASSERT_NE(colorDisplayBadge, nullptr);
    ASSERT_NE(colorDisplayToggle, nullptr);
    EXPECT_TRUE(colorDisplayBadge->isVisible()) << visibleChainText(colorDisplayBadge);
    const QString convertedUrl = imageReview.imageUrl(0);
    const QColor rawPixel = imageReview.rawImageForSlot(0).pixelColor(10, 10);
    const QColor convertedPixel = imageReview.imageForSlot(0).pixelColor(10, 10);
    EXPECT_NE(convertedPixel.rgba(), rawPixel.rgba());
    // The QML function lives on the workspace root; parent walking avoids depending on which
    // Loader wrapper owns the objectName in this harness.
    QObject* imageWorkspace = primaryBadge->parent();
    while (imageWorkspace != nullptr &&
           imageWorkspace->metaObject()->indexOfMethod("toggleColorDisplay()") < 0) {
        imageWorkspace = imageWorkspace->parent();
    }
    ASSERT_NE(imageWorkspace, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(imageWorkspace, "toggleColorDisplay"));
    pump();
    EXPECT_FALSE(imageReview.colorDisplayEnabled());
    EXPECT_TRUE(
        primaryBadge->property("text").toString().contains(QStringLiteral("颜色：转换已关闭")))
        << primaryBadge->property("text").toString().toStdString();
    // With the conversion off nothing is colour-managed on screen any more, so the badge must
    // stop claiming a state and fall back to the hollow "no reading" ring.
    EXPECT_TRUE(primaryBadge->property("dotHollow").toBool())
        << "a disabled display conversion is not an applied colour state";
    EXPECT_NE(imageReview.imageUrl(0), convertedUrl);
    EXPECT_EQ(imageReview.imageForSlot(0).pixelColor(10, 10).rgba(), rawPixel.rgba());
    EXPECT_EQ(imageReview.rawImageForSlot(0).pixelColor(10, 10).rgba(), rawPixel.rgba());
    ASSERT_TRUE(QMetaObject::invokeMethod(imageWorkspace, "toggleColorDisplay"));
    pump();
    EXPECT_TRUE(imageReview.colorDisplayEnabled());
    EXPECT_FALSE(primaryBadge->property("dotHollow").toBool());
    EXPECT_TRUE(primaryBadge->property("text").toString().contains(QStringLiteral("已转换")))
        << primaryBadge->property("text").toString().toStdString();
    EXPECT_EQ(imageReview.imageUrl(0), convertedUrl);
    EXPECT_EQ(imageReview.imageForSlot(0).pixelColor(10, 10).rgba(), convertedPixel.rgba());

    // Swap: the badges follow the sides, not their original slot.
    ASSERT_TRUE(imageReview.swapSides());
    pump();
    EXPECT_TRUE(primaryBadge->property("text").toString().contains(QStringLiteral("无配置")))
        << primaryBadge->property("text").toString().toStdString();
    EXPECT_TRUE(
        secondaryBadge->property("text").toString().contains(QStringLiteral("颜色：已转换")))
        << secondaryBadge->property("text").toString().toStdString();

    // Replace A with a corrupt profile: only A's state changes, B keeps its own.
    QImage imageC(16, 16, QImage::Format_ARGB32);
    imageC.fill(QColor(10, 200, 10));
    StillImageSourceInfo corruptInfo =
        rgba8Info(static_cast<int>(ImageColorProfileStatus::Corrupt));
    ASSERT_TRUE(
        imageReview.openPrimaryImage(std::move(imageC), QStringLiteral("c.png"), corruptInfo));
    pump();
    const QString corruptText = primaryBadge->property("text").toString();
    EXPECT_TRUE(corruptText.contains(QStringLiteral("配置损坏"))) << corruptText.toStdString();
    EXPECT_TRUE(
        secondaryBadge->property("text").toString().contains(QStringLiteral("颜色：已转换")))
        << secondaryBadge->property("text").toString().toStdString();

    // A failed open keeps the committed pair and therefore the same badge state.
    const int failedRequest = imageReview.requestOpenPair(
        QUrl::fromLocalFile(QStringLiteral("Z:/missing-color-contract/a.png")),
        QUrl::fromLocalFile(QStringLiteral("Z:/missing-color-contract/b.png")));
    ASSERT_GT(failedRequest, 0);
    pump();
    EXPECT_FALSE(imageReview.errorText().isEmpty());
    EXPECT_TRUE(primaryBadge->property("text").toString().contains(QStringLiteral("配置损坏")))
        << primaryBadge->property("text").toString().toStdString();

    // Fast pair switch: the badges name the latest committed pair, not the previous one.
    QImage imageD(16, 16, QImage::Format_ARGB32);
    imageD.fill(QColor(5, 5, 5));
    QImage imageE(16, 16, QImage::Format_ARGB32);
    imageE.fill(QColor(6, 6, 6));
    ASSERT_TRUE(
        imageReview.openPairImages(std::move(imageD),
                                   QStringLiteral("d.png"),
                                   std::move(imageE),
                                   QStringLiteral("e.png"),
                                   -1,
                                   rgba8Info(static_cast<int>(ImageColorProfileStatus::None)),
                                   rgba8Info(static_cast<int>(ImageColorProfileStatus::None))));
    pump();
    EXPECT_TRUE(primaryBadge->property("text").toString().contains(QStringLiteral("无配置")))
        << primaryBadge->property("text").toString().toStdString();
    EXPECT_TRUE(secondaryBadge->property("text").toString().contains(QStringLiteral("无配置")))
        << secondaryBadge->property("text").toString().toStdString();

    // Single-side close removes exactly that badge; the surviving side keeps its state.
    ASSERT_TRUE(imageReview.closeSecondary());
    pump();
    EXPECT_TRUE(primaryBadge->isVisible()) << visibleChainText(primaryBadge);
    EXPECT_TRUE(primaryBadge->property("text").toString().contains(QStringLiteral("无配置")))
        << primaryBadge->property("text").toString().toStdString();
    EXPECT_FALSE(secondaryBadge->isVisible()) << visibleChainText(secondaryBadge);

    // Closing A while a pair is committed promotes B into the internal primary slot, so the
    // workspace still shows one image and its own colour state.
    QImage imageF(16, 16, QImage::Format_ARGB32);
    imageF.fill(QColor(7, 7, 7));
    QImage imageG(16, 16, QImage::Format_ARGB32);
    imageG.fill(QColor(8, 8, 8));
    ASSERT_TRUE(
        imageReview.openPairImages(std::move(imageF),
                                   QStringLiteral("f.png"),
                                   std::move(imageG),
                                   QStringLiteral("g.png"),
                                   -1,
                                   rgba8Info(static_cast<int>(ImageColorProfileStatus::None)),
                                   rgba8Info(static_cast<int>(ImageColorProfileStatus::None))));
    pump();
    ASSERT_TRUE(imageReview.closePrimary());
    pump();
    EXPECT_TRUE(primaryBadge->isVisible()) << visibleChainText(primaryBadge);
    EXPECT_TRUE(primaryBadge->property("text").toString().contains(QStringLiteral("无配置")))
        << primaryBadge->property("text").toString().toStdString();
    EXPECT_FALSE(secondaryBadge->isVisible()) << visibleChainText(secondaryBadge);

    // The last image closes to the empty state: no side, no colour badge.
    ASSERT_TRUE(imageReview.closePrimary());
    pump();
    EXPECT_FALSE(primaryBadge->isVisible()) << visibleChainText(primaryBadge);
}

TEST(MainQmlContractTests, ImageWorkspaceWipeHandleMovesSplitPosition) {
    // Regression: ImageWorkspace wired WipeHandle.positionRequested to a method call on
    // the controller (imageReview.setWipePosition(...)), but that method is only the
    // Q_PROPERTY WRITE accessor — not Q_INVOKABLE — so QML threw a TypeError on every
    // drag and the split line never moved. The handler must assign the wipePosition
    // property instead, exactly like compareMode.
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kEmpty;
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
    window->resize(960, 640);
    window->show();
    QCoreApplication::processEvents();

    // A pair plus wipe mode reveals the split overlay and the shared WipeHandle.
    QImage left(32, 32, QImage::Format_ARGB32);
    left.fill(QColor(200, 30, 30));
    QImage right(32, 32, QImage::Format_ARGB32);
    right.fill(QColor(30, 30, 200));
    ASSERT_TRUE(imageReview.openPrimaryImage(std::move(left), QStringLiteral("left")));
    ASSERT_TRUE(imageReview.openSecondaryImage(std::move(right), QStringLiteral("right")));
    imageReview.setCompareMode(ImageReviewController::Wipe);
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
    auto* const handle = workspace->findChild<QQuickItem*>(QStringLiteral("wipeHandle"));
    auto* const overlay = workspace->findChild<QQuickItem*>(QStringLiteral("wipeOverlay"));
    auto* const clip = workspace->findChild<QQuickItem*>(QStringLiteral("wipeClip"));
    ASSERT_NE(handle, nullptr);
    ASSERT_NE(overlay, nullptr);
    ASSERT_NE(clip, nullptr);
    EXPECT_TRUE(handle->isVisible()) << "wipe handle must be visible for a pair in wipe mode";

    // updatePosition(sceneX, sceneY) is the exact path DragHandler.onCentroidChanged drives;
    // it emits positionRequested, whose handler must move the controller position.
    const QPointF overlayOrigin = overlay->mapToScene(QPointF{0.0, 0.0});
    for (const double requested : {0.25, 0.75}) {
        const qreal sceneX = overlayOrigin.x() + overlay->width() * requested;
        const qreal sceneY = overlayOrigin.y() + overlay->height() / 2.0;
        ASSERT_TRUE(QMetaObject::invokeMethod(handle,
                                              "updatePosition",
                                              Q_ARG(QVariant, QVariant{sceneX}),
                                              Q_ARG(QVariant, QVariant{sceneY})));
        QCoreApplication::processEvents();
        EXPECT_NEAR(imageReview.wipePosition(), requested, 1e-3)
            << "dragging the split handle must update the controller wipe position";
    }

    // The on-screen split follows: the clip width and the handle center both track the
    // requested position inside the overlay.
    EXPECT_NEAR(clip->width(), overlay->width() * imageReview.wipePosition(), 1.0);
    const QPointF handleCenter = handle->mapToScene(QPointF{handle->width() / 2.0, 0.0});
    EXPECT_NEAR(
        handleCenter.x(), overlayOrigin.x() + overlay->width() * imageReview.wipePosition(), 1.5);

    // E1: switching to the horizontal axis must move the clip bound and the handle to the Y
    // split while keeping the ratio, the pair and the decoded buffers untouched.
    const qreal ratioBefore = imageReview.wipePosition();
    const int compareModeBefore = imageReview.compareMode();
    imageReview.setWipeOrientation(1);
    QCoreApplication::processEvents();
    EXPECT_EQ(clip->height(), qRound(overlay->height() * imageReview.wipePosition()))
        << "the horizontal clip must bound at the Y split";
    EXPECT_EQ(clip->width(), overlay->width());
    const QPointF handleCenterH = handle->mapToScene(QPointF{0.0, handle->height() / 2.0});
    EXPECT_NEAR(
        handleCenterH.y(), overlayOrigin.y() + overlay->height() * imageReview.wipePosition(), 1.5)
        << "the horizontal handle must ride the Y split";
    EXPECT_EQ(imageReview.wipePosition(), ratioBefore) << "axis switch keeps the split ratio";
    EXPECT_EQ(imageReview.compareMode(), compareModeBefore) << "axis switch keeps the mode";
    // Hover side selection follows the axis: a point below the Y split maps to the primary.
    const QPointF belowSplit = overlay->mapToScene(
        QPointF{overlay->width() / 2.0, overlay->height() * (imageReview.wipePosition() + 0.1)});
    QMouseEvent hoverMove{QEvent::MouseMove,
                          overlay->mapFromScene(belowSplit),
                          belowSplit,
                          Qt::NoButton,
                          Qt::NoButton,
                          Qt::NoModifier};
    QCoreApplication::sendEvent(overlay, &hoverMove);
    QCoreApplication::processEvents();
    // Back to vertical restores the X-bound clip.
    imageReview.setWipeOrientation(0);
    QCoreApplication::processEvents();
    EXPECT_EQ(clip->width(), qRound(overlay->width() * imageReview.wipePosition()));
}

TEST(MainQmlContractTests, ImageWipeCompositesEachSideOverTheViewportBackground) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    QImage primary{64, 64, QImage::Format_ARGB32};
    primary.fill(Qt::red);
    // B's top-left quadrant is transparent. Every other quadrant is half-transparent blue.
    // Different source dimensions put every fourth A grid line on a B grid line.
    QImage secondary{16, 16, QImage::Format_ARGB32};
    secondary.fill(QColor{0, 0, 255, 128});
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            secondary.setPixelColor(x, y, Qt::transparent);
        }
    }
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("A-red"),
                                                   std::move(secondary),
                                                   QStringLiteral("B-alpha")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.imageReview.setCompareMode(ImageReviewController::Wipe);
    harness.imageReview.setWipePosition(0.5);
    harness.imageReview.setZoom(3.0);
    harness.settle();
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const overlay = harness.root->findChild<QQuickItem*>(QStringLiteral("wipeOverlay"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(overlay, nullptr);
    ASSERT_TRUE(workspace->setProperty("backgroundMode", 3));
    ASSERT_TRUE(overlay->isVisible());
    const QString evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidence));
    }
    for (const int orientation : {0, 1}) {
        harness.imageReview.setWipeOrientation(orientation);
        for (const bool grid : {false, true}) {
            SCOPED_TRACE(::testing::Message()
                         << "wipe orientation " << orientation << " grid " << grid);
            ASSERT_TRUE(workspace->setProperty("pixelGridEnabled", grid));
            harness.settleAnimations();
            const QImage picture = harness.window->grabWindow();
            ASSERT_FALSE(picture.isNull());
            if (!evidence.isEmpty()) {
                EXPECT_TRUE(picture.save(
                    QDir(evidence).filePath(QStringLiteral("image-wipe-alpha-%1-grid%2.png")
                                                .arg(orientation)
                                                .arg(grid ? 1 : 0))));
            }
            const qreal step = overlay->property("drawWidth").toReal() / 64.0;
            const QPointF origin{overlay->property("drawX").toReal(),
                                 overlay->property("drawY").toReal()};
            const auto at = [&](const qreal sourceX, const qreal sourceY) {
                const auto point =
                    overlay->mapToScene(origin + QPointF{sourceX * step, sourceY * step});
                return QPoint{qRound(point.x() * picture.width() / harness.window->width()),
                              qRound(point.y() * picture.height() / harness.window->height())};
            };
            const auto check = [&](const QPoint& pixel, const QColor expected) {
                ASSERT_TRUE(picture.rect().contains(pixel));
                const auto actual = picture.pixelColor(pixel);
                EXPECT_NEAR(actual.red(), expected.red(), 1);
                EXPECT_NEAR(actual.green(), expected.green(), 1);
                EXPECT_NEAR(actual.blue(), expected.blue(), 1);
            };
            const QColor blueOnWhite{127, 127, 255};
            check(at(26.5, 26.5), Qt::white);
            check(at(37.5, 26.5), orientation == 0 ? QColor(Qt::red) : blueOnWhite);
            check(at(26.5, 37.5), orientation == 0 ? blueOnWhite : QColor(Qt::red));
            check(at(37.5, 37.5), Qt::red);
            if (grid) {
                const QRectF drawn{origin,
                                   QSizeF{overlay->property("drawWidth").toReal(),
                                          overlay->property("drawHeight").toReal()}};
                for (const bool secondarySide : {false, true}) {
                    const auto name = secondarySide ? QStringLiteral("imagePixelGrid-wipeB")
                                                    : QStringLiteral("imagePixelGrid-wipeA");
                    auto* const gridItem = overlay->findChild<QQuickItem*>(name);
                    ASSERT_NE(gridItem, nullptr);
                    ASSERT_TRUE(gridItem->isVisible());
                    QRectF half = overlay->boundingRect();
                    if (orientation == 0) {
                        const qreal split = overlay->property("splitX").toReal();
                        if (secondarySide) {
                            half.setRight(split);
                        } else {
                            half.setLeft(split);
                        }
                    } else {
                        const qreal split = overlay->property("splitY").toReal();
                        if (secondarySide) {
                            half.setBottom(split);
                        } else {
                            half.setTop(split);
                        }
                    }
                    const QRectF expected = half.intersected(drawn);
                    const QRectF actual =
                        gridItem->mapRectToItem(overlay, gridItem->boundingRect());
                    EXPECT_NEAR(actual.x(), expected.x(), 0.5);
                    EXPECT_NEAR(actual.y(), expected.y(), 0.5);
                    EXPECT_NEAR(actual.width(), expected.width(), 0.5);
                    EXPECT_NEAR(actual.height(), expected.height(), 0.5);
                }
                // On the B side, a line at A x=27 would be foreign. B's own x=6 (A x=24)
                // must still draw. Scan the physical neighbours around each fractional line.
                const auto darkestRed = [&](const QPoint& center) {
                    int darkest = 255;
                    for (int dx = -2; dx <= 2; ++dx) {
                        darkest =
                            std::min(darkest, picture.pixelColor(center + QPoint{dx, 0}).red());
                    }
                    return darkest;
                };
                EXPECT_GE(darkestRed(at(27, 26.5)), 254);
                EXPECT_LT(darkestRed(at(24, 26.5)), 230);
                EXPECT_LT(darkestRed(at(37, 37.5)), 230);
            }
        }
    }
}

TEST(MainQmlContractTests, ImageFadeSliderInterpolatesBothImagesOnTheSelectedBackground) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    // A varies across columns, B across rows: the nine tile centres cover every pairing of
    // transparent, half-transparent and opaque without reopening the workspace.
    constexpr std::array<int, 3> alpha{0, 128, 255};
    QImage primary{48, 48, QImage::Format_ARGB32};
    QImage secondary{primary.size(), QImage::Format_ARGB32};
    for (int y = 0; y < 48; ++y) {
        for (int x = 0; x < 48; ++x) {
            primary.setPixelColor(x, y, QColor{255, 0, 0, alpha.at(x / 16)});
            secondary.setPixelColor(x, y, QColor{0, 0, 255, alpha.at(y / 16)});
        }
    }
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("A-red"),
                                                   std::move(secondary),
                                                   QStringLiteral("B-blue")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.imageReview.setCompareMode(ImageReviewController::Fade);
    harness.settleAnimations();
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const overlay = harness.root->findChild<QQuickItem*>(QStringLiteral("fadeOverlay"));
    auto* const slider = harness.root->findChild<QQuickItem*>(QStringLiteral("imageFadeSlider"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(overlay, nullptr);
    ASSERT_NE(slider, nullptr);
    ASSERT_TRUE(overlay->isVisible());
    ASSERT_TRUE(slider->isVisible());
    const QString evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidence));
    }
    const auto atSource = [&](const QImage& picture, const double x, const double y) {
        const QPointF scene =
            overlay->mapToScene({overlay->property("drawX").toReal() +
                                     x * overlay->property("drawWidth").toReal() / 48.0,
                                 overlay->property("drawY").toReal() +
                                     y * overlay->property("drawHeight").toReal() / 48.0});
        return QPoint{qRound(scene.x() * picture.width() / harness.window->width()),
                      qRound(scene.y() * picture.height() / harness.window->height())};
    };
    for (const int bg : {0, 255}) {
        ASSERT_TRUE(workspace->setProperty("backgroundMode", bg == 0 ? 2 : 3));
        for (const double mix : {0.0, 0.5, 1.0}) {
            SCOPED_TRACE(::testing::Message() << "background " << bg << ", B fraction " << mix);
            const QPointF click{1.0 + mix * (slider->width() - 2.0), slider->height() / 2.0};
            QTest::mouseClick(harness.window,
                              Qt::LeftButton,
                              Qt::NoModifier,
                              slider->mapToScene(click).toPoint());
            harness.settle();
            ASSERT_NEAR(harness.imageReview.fadePosition(), mix, 0.005);
            const QImage picture = harness.window->grabWindow();
            ASSERT_FALSE(picture.isNull());
            if (!evidence.isEmpty()) {
                EXPECT_TRUE(picture.save(QDir(evidence).filePath(
                    QStringLiteral("fade-bg%1-b%2.png").arg(bg).arg(qRound(mix * 100)))));
            }
            for (int row = 0; row < 3; ++row) {
                for (int column = 0; column < 3; ++column) {
                    SCOPED_TRACE(::testing::Message() << "A alpha " << alpha.at(column)
                                                      << ", B alpha " << alpha.at(row));
                    const QPoint pixel =
                        atSource(picture, (column + 0.5) * 16.0, (row + 0.5) * 16.0);
                    ASSERT_TRUE(picture.rect().contains(pixel));
                    const QColor actual = picture.pixelColor(pixel);
                    const double red = (1.0 - mix) * alpha.at(column);
                    const double blue = mix * alpha.at(row);
                    const double background = bg * (1.0 - (red + blue) / 255.0);
                    EXPECT_NEAR(actual.red(), red + background, 2.0);
                    EXPECT_NEAR(actual.green(), background, 2.0);
                    EXPECT_NEAR(actual.blue(), blue + background, 2.0);
                }
            }
        }
    }
    // The small image is already magnified at fit. The physical pixel footprint drives
    // both automatic sampling and the grid, even at the neutral relative zoom.
    ASSERT_TRUE(workspace->setProperty("backgroundMode", 2));
    harness.imageReview.setFadePosition(0.5);
    harness.settle();
    ASSERT_DOUBLE_EQ(harness.imageReview.zoom(), 1.0);
    ASSERT_FALSE(workspace->property("trueSize").toBool());
    ASSERT_FALSE(workspace->property("pixelGridEnabled").toBool());
    const QImage magnified = harness.window->grabWindow();
    ASSERT_FALSE(magnified.isNull());
    ASSERT_GT(overlay->property("drawWidth").toReal() / 48.0 * magnified.width() /
                  harness.window->width(),
              8.0);
    ASSERT_GT(overlay->property("drawHeight").toReal() / 48.0 * magnified.height() /
                  harness.window->height(),
              8.0);
    const auto checkEdge = [&](const double x, const double y, const int red, const int blue) {
        const auto pixel = atSource(magnified, x, y);
        ASSERT_TRUE(magnified.rect().contains(pixel));
        const QColor value = magnified.pixelColor(pixel);
        SCOPED_TRACE(::testing::Message() << "nearest sample at (" << x << ", " << y << ")");
        EXPECT_NEAR(value.red(), red, 2);
        EXPECT_NEAR(value.green(), 0, 2);
        EXPECT_NEAR(value.blue(), blue, 2);
    };
    checkEdge(31.8, 24.0, 64, 64);
    checkEdge(32.2, 24.0, 128, 64);
    checkEdge(24.0, 31.8, 64, 64);
    checkEdge(24.0, 32.2, 64, 128);
    auto* const gridButton =
        workspace->findChild<QQuickItem*>(QStringLiteral("imagePixelGridButton"));
    auto* const grid = overlay->findChild<QQuickItem*>(QStringLiteral("imagePixelGrid-fade"));
    ASSERT_NE(gridButton, nullptr);
    ASSERT_NE(grid, nullptr);
    ASSERT_TRUE(gridButton->isVisible());
    QTest::mouseClick(harness.window,
                      Qt::LeftButton,
                      Qt::NoModifier,
                      gridButton->mapToScene(gridButton->boundingRect().center()).toPoint());
    harness.settle();
    ASSERT_TRUE(workspace->property("pixelGridEnabled").toBool());
    EXPECT_TRUE(grid->isVisible());
    const QImage gridded = harness.window->grabWindow();
    ASSERT_FALSE(gridded.isNull());
    // Both inputs are opaque and uniform here. Only the new vertical grid line darkens
    // this physical-pixel strip; its exact raster position depends on the window DPR.
    const QPoint line = atSource(gridded, 38.0, 38.5);
    int darkest = 255;
    for (int dx = -2; dx <= 2; ++dx) {
        const QPoint pixel = line + QPoint{dx, 0};
        ASSERT_TRUE(gridded.rect().contains(pixel));
        EXPECT_NEAR(magnified.pixelColor(pixel).red(), 128, 2);
        darkest = std::min(darkest, gridded.pixelColor(pixel).red());
    }
    EXPECT_LT(darkest, 100);
    if (!evidence.isEmpty()) {
        EXPECT_TRUE(magnified.save(QDir(evidence).filePath(QStringLiteral("fit-nearest.png"))));
        EXPECT_TRUE(gridded.save(QDir(evidence).filePath(QStringLiteral("fit-grid.png"))));
    }
}

TEST(MainQmlContractTests, SameNamedVideoSourcesExposeParentLabels) {
    // Two sources with identical filenames from different folders must project a
    // parent-folder label per slot so the viewport/strip can disambiguate them, while the
    // full paths stay available for hover tooltips.
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const std::filesystem::path renderDir =
        std::filesystem::path(tempDir.path().toStdWString()) / "render_v1";
    const std::filesystem::path finalDir =
        std::filesystem::path(tempDir.path().toStdWString()) / "render_final";
    ASSERT_TRUE(std::filesystem::create_directory(renderDir));
    ASSERT_TRUE(std::filesystem::create_directory(finalDir));
    const std::array<std::filesystem::path, 2> paths = {renderDir / "shot.mp4",
                                                        finalDir / "shot.mp4"};
    for (const auto& path : paths) {
        QFile file{QString::fromStdWString(path.wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        file.write("same-name-bytes", 15);
    }

    const auto rateResult = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rateResult);
    const domain::RationalRate rate = rateResult.value();

    std::vector<domain::ComparisonSource> comparisonSources;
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
            .displayName = "shot.mp4",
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
    controller.refreshProjection();
    QCoreApplication::processEvents();

    const QStringList parentLabels = controller.sourceParentLabels();
    const QStringList fullPaths = controller.sourceFullPaths();
    ASSERT_EQ(parentLabels.size(), 2);
    ASSERT_EQ(fullPaths.size(), 2);
    EXPECT_EQ(parentLabels.at(0).toStdString(), "render_v1");
    EXPECT_EQ(parentLabels.at(1).toStdString(), "render_final");
    EXPECT_TRUE(fullPaths.at(0).endsWith(QStringLiteral("shot.mp4"), Qt::CaseInsensitive));
    EXPECT_NE(fullPaths.at(0), fullPaths.at(1));

    // The sources model exposes the same per-row data for the strip and viewport labels.
    const QAbstractItemModel* model = controller.sources();
    ASSERT_NE(model, nullptr);
    ASSERT_EQ(model->rowCount(), 2);
    const QModelIndex first = model->index(0, 0);
    const QModelIndex second = model->index(1, 0);
    EXPECT_EQ(first.data(SourceListModel::FilenameRole).toString().toStdString(), "shot.mp4");
    EXPECT_EQ(first.data(SourceListModel::ParentLabelRole).toString().toStdString(), "render_v1");
    EXPECT_EQ(second.data(SourceListModel::ParentLabelRole).toString().toStdString(),
              "render_final");
    EXPECT_TRUE(!first.data(SourceListModel::FullPathRole).toString().isEmpty());
    EXPECT_TRUE(!second.data(SourceListModel::FullPathRole).toString().isEmpty());
}

TEST(MainQmlContractTests, ImageFolderComparisonLoadsSidebarAndOpensFirstPair) {
    // End-to-end folder comparison: two folders with same-named images pair up, the
    // sidebar becomes visible with one row per file, and the first complete pair opens in
    // the image workspace with compare mode SideBySide.
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString leftDir = QDir(tempDir.path()).filePath(QStringLiteral("folder_a"));
    const QString rightDir = QDir(tempDir.path()).filePath(QStringLiteral("folder_b"));
    ASSERT_TRUE(QDir{}.mkpath(leftDir));
    ASSERT_TRUE(QDir{}.mkpath(rightDir));
    for (const QString& folder : {leftDir, rightDir}) {
        for (const char* name : {"frame001.png", "frame002.png"}) {
            ASSERT_TRUE(writeTestPng(QDir(folder).filePath(QString::fromLatin1(name))));
        }
    }
    ASSERT_TRUE(writeTestPng(QDir(leftDir).filePath(QStringLiteral("frame003.png"))));

    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kEmpty;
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
    ImageReviewController imageReview;
    // The root's required clipboard service; the copy tests assert through the real
    // clipboard the adapter writes to.
    ColorClipboardController colorClipboard;
    ImageFolderPairModel folderPairs;
    folderPairs.setAsyncPairOpener(
        [&imageReview](
            const QUrl& primary, const QUrl& secondary, const int pairId, QString* error) {
            const int requestId = imageReview.requestOpenPair(primary, secondary, pairId);
            if (requestId <= 0 && error != nullptr) {
                *error = imageReview.errorText();
            }
            return requestId;
        });
    folderPairs.setAsyncPairCancel(
        [&imageReview](const int requestId) { imageReview.cancelOpenRequest(requestId); });
    folderPairs.setSingleSideOpener([&imageReview](const QUrl& url, const int row, QString* error) {
        const int requestId = imageReview.requestOpenPrimary(url, row);
        if (requestId <= 0 && error != nullptr) {
            *error = imageReview.errorText();
        }
        return requestId;
    });
    QObject::connect(
        &imageReview,
        &ImageReviewController::openFinished,
        &folderPairs,
        [&folderPairs](
            const int requestId, const int pairId, const bool success, const QString& error) {
            if (pairId >= 0) {
                folderPairs.completePairOpen(static_cast<quint64>(requestId), success, error);
                folderPairs.completeSingleSideOpen(static_cast<quint64>(requestId), success, error);
            }
        });

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    engine.rootContext()->setContextProperty(QStringLiteral("imageFolderPairs"), &folderPairs);
    engine.addImageProvider(QStringLiteral("vcs-review"), new ReviewImageProvider(&imageReview));
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(pilotWindowProperties(imageReview, colorClipboard))};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1280, 800);
    QCoreApplication::processEvents();

    // The same function the FolderDialog accepted handler and the two-folder drop invoke.
    root->setProperty("imageFolderLeftUrl", QUrl::fromLocalFile(QDir(leftDir).absolutePath()));
    root->setProperty("imageFolderRightUrl", QUrl::fromLocalFile(QDir(rightDir).absolutePath()));
    QVariant loadResult;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        root.get(), "loadFolderComparison", Q_RETURN_ARG(QVariant, loadResult)));
    EXPECT_TRUE(loadResult.toBool());
    // T4: loadFolderComparison returns when the candidate is accepted; the first pair is
    // only committed after the worker finishes.
    QElapsedTimer firstPairTimer;
    firstPairTimer.start();
    while ((!imageReview.hasPair() || folderPairs.currentPair() != 0) &&
           firstPairTimer.elapsed() < 8000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 2);
        QThread::msleep(1U);
    }
    ASSERT_TRUE(imageReview.hasPair());
    ASSERT_EQ(folderPairs.currentPair(), 0);

    // Three rows: two complete pairs plus the left-only single; first complete opens.
    EXPECT_EQ(folderPairs.pairCount(), 3);
    EXPECT_TRUE(imageReview.hasPair());
    EXPECT_EQ(imageReview.compareMode(), static_cast<int>(ImageReviewController::SideBySide));
    EXPECT_TRUE(
        imageReview.primaryPath().endsWith(QStringLiteral("frame001.png"), Qt::CaseInsensitive));

    QObject* const workspace = root->findChild<QObject*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(workspace, nullptr);
    auto* const sidebar =
        workspace->findChild<QQuickItem*>(QStringLiteral("folderPairSidebarHost"));
    ASSERT_NE(sidebar, nullptr);
    EXPECT_TRUE(sidebar->isVisible()) << "sidebar must be visible after loading folders";
    QObject* const positionLabel =
        sidebar->findChild<QObject*>(QStringLiteral("folderPairPositionLabel"));
    ASSERT_NE(positionLabel, nullptr);
    EXPECT_EQ(positionLabel->property("text").toString(), QStringLiteral("1/3"));

    // Step to the next pair through the sidebar's navigation entry point.
    QVariant stepResult;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        sidebar, "stepPair", Q_RETURN_ARG(QVariant, stepResult), Q_ARG(QVariant, QVariant{1})));
    QElapsedTimer stepTimer;
    stepTimer.start();
    while ((folderPairs.currentPair() != 1 ||
            !imageReview.primaryPath().endsWith(QStringLiteral("frame002.png"),
                                                Qt::CaseInsensitive)) &&
           stepTimer.elapsed() < 8000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 2);
        QThread::msleep(1U);
    }
    EXPECT_TRUE(
        imageReview.primaryPath().endsWith(QStringLiteral("frame002.png"), Qt::CaseInsensitive));
    EXPECT_EQ(folderPairs.currentPair(), 1);
    // The single-sided row 2 must never open.
    EXPECT_FALSE(folderPairs.openPairAt(2));

    // A direct loose-image import leaves the folder task: its list selection and arrow-key
    // navigation must detach so the canvas identity and the list can never diverge.
    QVariantList looseUrls;
    looseUrls.push_back(
        QUrl::fromLocalFile(QDir(leftDir).filePath(QStringLiteral("frame003.png"))));
    QVariant looseOpened;
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(),
                                          "performImageReview",
                                          Q_RETURN_ARG(QVariant, looseOpened),
                                          Q_ARG(QVariant, QVariant{looseUrls})));
    EXPECT_TRUE(looseOpened.toBool());
    QElapsedTimer looseTimer;
    looseTimer.start();
    while (
        (!imageReview.hasPrimary() || imageReview.hasSecondary() || folderPairs.pairCount() != 0) &&
        looseTimer.elapsed() < 8000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 2);
        QThread::msleep(1U);
    }
    EXPECT_EQ(folderPairs.pairCount(), 0);
    EXPECT_EQ(folderPairs.currentPair(), -1);
    EXPECT_FALSE(imageReview.hasSecondary());
    EXPECT_EQ(root->property("workspaceMode").toInt(), 1);
}

TEST(MainQmlContractTests, FolderSidebarExposesPairingContextAndOpensMissingSide) {
    // T6: the sidebar states the pairing rule and outcome counts, a single-sided row
    // opens the side that exists, the selection stays visible while stepping through a
    // long folder, and the wipe halves carry their A/B identity.
    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    const QString leftDir = QDir(tempDir.path()).filePath(QStringLiteral("folder_a"));
    const QString rightDir = QDir(tempDir.path()).filePath(QStringLiteral("folder_b"));
    ASSERT_TRUE(QDir{}.mkpath(leftDir));
    ASSERT_TRUE(QDir{}.mkpath(rightDir));
    // Enough pairs to scroll: the sidebar viewport shows far fewer than 40 rows.
    for (int index = 0; index < 40; ++index) {
        const QString name = QStringLiteral("pair_%1.png").arg(index, 3, 10, QLatin1Char('0'));
        ASSERT_TRUE(writeTestPng(QDir(leftDir).filePath(name)));
        ASSERT_TRUE(writeTestPng(QDir(rightDir).filePath(name)));
    }
    ASSERT_TRUE(writeTestPng(QDir(rightDir).filePath(QStringLiteral("only_right.png"))));

    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kEmpty;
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
    ImageReviewController imageReview;
    // The root's required clipboard service; the copy tests assert through the real
    // clipboard the adapter writes to.
    ColorClipboardController colorClipboard;
    ImageFolderPairModel folderPairs;
    folderPairs.setAsyncPairOpener(
        [&imageReview](
            const QUrl& primary, const QUrl& secondary, const int pairId, QString* error) {
            const int requestId = imageReview.requestOpenPair(primary, secondary, pairId);
            if (requestId <= 0 && error != nullptr) {
                *error = imageReview.errorText();
            }
            return requestId;
        });
    folderPairs.setAsyncPairCancel(
        [&imageReview](const int requestId) { imageReview.cancelOpenRequest(requestId); });
    folderPairs.setSingleSideOpener([&imageReview](const QUrl& url, const int row, QString* error) {
        const int requestId = imageReview.requestOpenPrimary(url, row);
        if (requestId <= 0 && error != nullptr) {
            *error = imageReview.errorText();
        }
        return requestId;
    });
    QObject::connect(
        &imageReview,
        &ImageReviewController::openFinished,
        &folderPairs,
        [&folderPairs](
            const int requestId, const int pairId, const bool success, const QString& error) {
            if (pairId >= 0) {
                folderPairs.completePairOpen(static_cast<quint64>(requestId), success, error);
                folderPairs.completeSingleSideOpen(static_cast<quint64>(requestId), success, error);
            }
        });

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    engine.rootContext()->setContextProperty(QStringLiteral("imageFolderPairs"), &folderPairs);
    engine.addImageProvider(QStringLiteral("vcs-review"), new ReviewImageProvider(&imageReview));
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(pilotWindowProperties(imageReview, colorClipboard))};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1280, 800);
    QCoreApplication::processEvents();

    // The image workspace is instantiated on first activation, and this environment never
    // renders frames (positioner relayouts are frame-driven), so the workspace must be
    // created while the layout is still stable — before the folder flow starts changing
    // content state. A real session settles the same layouts on its first rendered frame.
    QVariant workspaceActivatedEarly;
    ASSERT_TRUE(QMetaObject::invokeMethod(root.get(),
                                          "activateWorkspace",
                                          Q_RETURN_ARG(QVariant, workspaceActivatedEarly),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(workspaceActivatedEarly.toBool());
    QCoreApplication::processEvents();

    root->setProperty("imageFolderLeftUrl", QUrl::fromLocalFile(QDir(leftDir).absolutePath()));
    root->setProperty("imageFolderRightUrl", QUrl::fromLocalFile(QDir(rightDir).absolutePath()));
    QVariant loadResult;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        root.get(), "loadFolderComparison", Q_RETURN_ARG(QVariant, loadResult)));
    EXPECT_TRUE(loadResult.toBool());
    // Rows sort as only_right.png, pair_000.png ... pair_039.png: the first complete
    // pair is row 1.
    QElapsedTimer firstPairTimer;
    firstPairTimer.start();
    while ((!imageReview.hasPair() || folderPairs.currentPair() != 1) &&
           firstPairTimer.elapsed() < 8000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 2);
        QThread::msleep(1U);
    }
    ASSERT_TRUE(imageReview.hasPair());
    ASSERT_EQ(folderPairs.currentPair(), 1);
    ASSERT_EQ(folderPairs.pairCount(), 41);

    QObject* const workspace = root->findChild<QObject*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(workspace, nullptr);
    auto* const sidebar =
        workspace->findChild<QQuickItem*>(QStringLiteral("folderPairSidebarHost"));
    ASSERT_NE(sidebar, nullptr);
    EXPECT_TRUE(sidebar->isVisible());

    // The pairing rule and the outcome counts are stated, and "paired" never claims
    // content equality: 40 complete rows plus one right-only single.
    QObject* const ruleLabel = sidebar->findChild<QObject*>(QStringLiteral("folderPairRuleLabel"));
    QObject* const countsLabel =
        sidebar->findChild<QObject*>(QStringLiteral("folderPairCountsLabel"));
    ASSERT_NE(ruleLabel, nullptr);
    ASSERT_NE(countsLabel, nullptr);
    EXPECT_TRUE(ruleLabel->property("text").toString().contains(QStringLiteral("大小写")));
    EXPECT_EQ(countsLabel->property("text").toString(),
              QStringLiteral("完整 40 · 缺失 1 · 大小写冲突 0"));

    // The workspace status bar names the committed row.
    QObject* const contextLabel =
        workspace->findChild<QObject*>(QStringLiteral("imagePairContextLabel"));
    ASSERT_NE(contextLabel, nullptr);
    EXPECT_TRUE(contextLabel->property("visible").toBool());
    EXPECT_TRUE(contextLabel->property("text").toString().contains(QStringLiteral("第 2/41 行")));
    // The single-sided row 0 opens the side that exists: the canvas shows only that
    // image and the list selection advances to the row it belongs to.
    QVariant missingOpen;
    ASSERT_TRUE(QMetaObject::invokeMethod(sidebar,
                                          "openMissingSide",
                                          Q_RETURN_ARG(QVariant, missingOpen),
                                          Q_ARG(QVariant, QVariant{0})));
    EXPECT_TRUE(missingOpen.toBool());
    QElapsedTimer missingTimer;
    missingTimer.start();
    while ((!imageReview.hasPrimary() || imageReview.hasSecondary() ||
            folderPairs.currentPair() != 0) &&
           missingTimer.elapsed() < 8000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 2);
        QThread::msleep(1U);
    }
    EXPECT_TRUE(imageReview.hasPrimary());
    EXPECT_FALSE(imageReview.hasSecondary());
    EXPECT_TRUE(imageReview.primaryPath().endsWith(QStringLiteral("only_right.png")));
    EXPECT_EQ(folderPairs.currentPair(), 0);
    EXPECT_TRUE(contextLabel->property("text").toString().contains(QStringLiteral("仅 B 存在")));
    QObject* const positionLabel =
        sidebar->findChild<QObject*>(QStringLiteral("folderPairPositionLabel"));
    ASSERT_NE(positionLabel, nullptr);
    EXPECT_EQ(positionLabel->property("text").toString(), QStringLiteral("1/41"));

    // Back to a complete pair; the wipe halves carry their A/B identity, with the left
    // half showing the secondary (B) image and the right half the primary (A).
    QVariant stepBack;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        sidebar, "stepPair", Q_RETURN_ARG(QVariant, stepBack), Q_ARG(QVariant, QVariant{-1})));
    QElapsedTimer wipeTimer;
    wipeTimer.start();
    while ((!imageReview.hasPair() || folderPairs.currentPair() != 40) &&
           wipeTimer.elapsed() < 8000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 2);
        QThread::msleep(1U);
    }
    ASSERT_TRUE(imageReview.hasPair());
    imageReview.setCompareMode(ImageReviewController::Wipe);
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    QObject* const wipeLeft = workspace->findChild<QObject*>(QStringLiteral("wipeIdentityLeft"));
    QObject* const wipeRight = workspace->findChild<QObject*>(QStringLiteral("wipeIdentityRight"));
    ASSERT_NE(wipeLeft, nullptr);
    ASSERT_NE(wipeRight, nullptr);
    const QString leftText = wipeLeft->property("text").toString();
    const QString rightText = wipeRight->property("text").toString();
    EXPECT_TRUE(leftText.startsWith(QStringLiteral("B · ")));
    EXPECT_TRUE(rightText.startsWith(QStringLiteral("A · ")));
    // Same-named files are disambiguated by parent folder: the left half must name the
    // secondary's folder and the right half the primary's, never the reverse.
    EXPECT_TRUE(leftText.contains(QStringLiteral("folder_b")));
    EXPECT_TRUE(rightText.contains(QStringLiteral("folder_a")));
    // Keyboard stepping keeps the selected row visible: after walking well past one
    // viewport of rows, the committed row is still inside the list's visible window.
    int steppedRow = 40;
    for (int step = 0; step < 20; ++step) {
        QVariant stepNext;
        ASSERT_TRUE(QMetaObject::invokeMethod(
            sidebar, "stepPair", Q_RETURN_ARG(QVariant, stepNext), Q_ARG(QVariant, QVariant{1})));
        QElapsedTimer stepTimer;
        stepTimer.start();
        while (folderPairs.currentPair() == steppedRow && stepTimer.elapsed() < 8000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 2);
            QThread::msleep(1U);
        }
        ASSERT_NE(folderPairs.currentPair(), steppedRow) << "step " << step;
        steppedRow = folderPairs.currentPair();
    }
    auto* const pairList = sidebar->findChild<QQuickItem*>(QStringLiteral("folderPairList"));
    ASSERT_NE(pairList, nullptr);
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_EQ(pairList->property("currentIndex").toInt(), steppedRow);
    auto* const currentItem = pairList->property("currentItem").value<QQuickItem*>();
    ASSERT_NE(currentItem, nullptr);

    const qreal contentY = pairList->property("contentY").toDouble();
    EXPECT_GE(currentItem->y() + currentItem->height(), contentY - 1.0);
    EXPECT_LE(currentItem->y(), contentY + pairList->property("height").toDouble() + 1.0);
}

TEST(MainQmlContractTests, EmptyReviewViewExposesFileAndFolderEntryPoints) {
    WorkspaceHarness harness;
    harness.snapshot->sources.clear();
    harness.snapshot->presentedSources.clear();
    harness.snapshot->sessionState = domain::SessionState::kEmpty;
    harness.snapshot->displayedFrame.reset();
    harness.snapshot->canonicalFrameCount = 0U;
    harness.controller->refreshProjection();
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const openFilesBtn =
        harness.root->findChild<QQuickItem*>(QStringLiteral("emptyOpenFilesButton"));
    ASSERT_NE(openFilesBtn, nullptr);
    EXPECT_TRUE(openFilesBtn->isVisible());

    auto* const openFolderBtn =
        harness.root->findChild<QQuickItem*>(QStringLiteral("emptyOpenFolderButton"));
    ASSERT_NE(openFolderBtn, nullptr);
    EXPECT_TRUE(openFolderBtn->isVisible());

    auto* const openImagePairBtn =
        harness.root->findChild<QQuickItem*>(QStringLiteral("emptyOpenImagePairButton"));
    ASSERT_NE(openImagePairBtn, nullptr);
    EXPECT_TRUE(openImagePairBtn->isVisible());

    auto* const compareFoldersBtn =
        harness.root->findChild<QQuickItem*>(QStringLiteral("emptyCompareFoldersButton"));
    ASSERT_NE(compareFoldersBtn, nullptr);
    EXPECT_TRUE(compareFoldersBtn->isVisible());
    const QString evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidence));
        for (const QSize size : {QSize{960, 640}, QSize{1440, 900}}) {
            harness.window->resize(size);
            harness.settleAnimations();
            ASSERT_TRUE(harness.window->grabWindow().save(
                QDir{evidence}.filePath(QStringLiteral("welcome-%1.png").arg(size.width()))));
        }
    }
}

TEST(MainQmlContractTests, ImageWorkspaceZoomResetAndTrueSizeContract) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage primary(64, 64, QImage::Format_ARGB32);
    primary.fill(QColor(255, 0, 0));
    QImage secondary(64, 64, QImage::Format_ARGB32);
    secondary.fill(QColor(0, 255, 0));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("primary"),
                                                   std::move(secondary),
                                                   QStringLiteral("secondary")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const imageWorkspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(imageWorkspace, nullptr);

    // Zoom to 300%
    harness.imageReview.setZoom(3.0);
    harness.settle();
    EXPECT_DOUBLE_EQ(harness.imageReview.zoom(), 3.0);

    // 100% button resets zoom to 1.0 and sets trueSize to true
    auto* const trueSizeBtn =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageTrueSizeButton"));
    ASSERT_NE(trueSizeBtn, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(trueSizeBtn, "clicked"));
    harness.settle();
    EXPECT_TRUE(imageWorkspace->property("trueSize").toBool());
    EXPECT_DOUBLE_EQ(harness.imageReview.zoom(), 1.0);

    // Zoom to 2.0 while in trueSize
    harness.imageReview.setZoom(2.0);
    harness.settle();
    EXPECT_DOUBLE_EQ(harness.imageReview.zoom(), 2.0);

    // Fit button resets trueSize to false and resets view (zoom 1.0, pan 0.5)
    auto* const fitBtn = harness.root->findChild<QQuickItem*>(QStringLiteral("imageFitButton"));
    ASSERT_NE(fitBtn, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(fitBtn, "clicked"));
    harness.settle();
    EXPECT_FALSE(imageWorkspace->property("trueSize").toBool());
    EXPECT_DOUBLE_EQ(harness.imageReview.zoom(), 1.0);
    EXPECT_DOUBLE_EQ(harness.imageReview.panX(), 0.5);
    EXPECT_DOUBLE_EQ(harness.imageReview.panY(), 0.5);

    // Reset view button resets trueSize to false and resets view
    imageWorkspace->setProperty("trueSize", true);
    harness.imageReview.setZoom(4.0);
    harness.settle();
    auto* const resetViewBtn =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageResetViewButton"));
    ASSERT_NE(resetViewBtn, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(resetViewBtn, "clicked"));
    harness.settle();
    EXPECT_FALSE(imageWorkspace->property("trueSize").toBool());
    EXPECT_DOUBLE_EQ(harness.imageReview.zoom(), 1.0);
    EXPECT_DOUBLE_EQ(harness.imageReview.panX(), 0.5);
}

// The production root declares its pilot services as required typed properties and the
// production loader verifies their identity before showing the window. These
// counterexamples exercise the REAL Main.qml contract with the REAL services the
// composition root supplies:
//   correct services    -> creation and verification both succeed;
//   missing entirely    -> creation itself fails on the required property;
//   missing clipboard   -> creation fails on that property as well;
//   explicit null       -> creation succeeds, the production verifier rejects;
//   wrong-typed object  -> Qt warns and degrades the property to null, the verifier rejects.
TEST(MainQmlContractTests, SingleImageOpenArmsTheDirectoryCursorAndOneStepOpensTheNeighbour) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QTemporaryDir folder;
    ASSERT_TRUE(folder.isValid());
    // One real 1x1 PNG, written twice: the cursor reads names and suffixes, the decode still
    // has to succeed for the open to commit.
    const QByteArray png = QByteArray::fromBase64(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJ"
        "RU5ErkJggg==");
    const auto writeImage = [&folder, &png](const QString& name) {
        const QString path = QDir{folder.path()}.filePath(name);
        QFile file{path};
        if (!file.open(QIODevice::WriteOnly)) {
            return QUrl{};
        }
        file.write(png);
        file.close();
        return QUrl::fromLocalFile(path);
    };
    const QUrl first = writeImage(QStringLiteral("shot1.png"));
    const QUrl second = writeImage(QStringLiteral("shot2.png"));
    ASSERT_FALSE(first.isEmpty());
    ASSERT_FALSE(second.isEmpty());

    QVariant opened;
    ASSERT_TRUE(
        QMetaObject::invokeMethod(harness.root.get(),
                                  "performImageReview",
                                  Q_RETURN_ARG(QVariant, opened),
                                  Q_ARG(QVariant, QVariant::fromValue(QVariantList{first}))));
    ASSERT_TRUE(opened.toBool());
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageFolderCursor.count() == 2 && harness.imageReview.hasPrimary();
    })) << "a committed single image must arm the directory cursor";

    EXPECT_EQ(harness.root->property("imageFolderBrowseText").toString(), QStringLiteral("1 / 2"));

    QVariant stepped;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "stepImageFolder",
                                          Q_RETURN_ARG(QVariant, stepped),
                                          Q_ARG(QVariant, QVariant{1})));
    ASSERT_TRUE(stepped.toBool());
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageFolderCursor.currentIndex() == 2;
    })) << "one right-step must commit the next image in the same directory";

    EXPECT_EQ(QFileInfo{harness.imageReview.primaryPath()}.fileName(), QStringLiteral("shot2.png"));
    EXPECT_EQ(harness.root->property("imageFolderBrowseText").toString(), QStringLiteral("2 / 2"));

    // Backwards past the first image is a boundary, not a wrap: the committed image stays.
    QVariant again;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "stepImageFolder",
                                          Q_RETURN_ARG(QVariant, again),
                                          Q_ARG(QVariant, QVariant{1})));
    EXPECT_FALSE(again.toBool());
    harness.settle();
    EXPECT_EQ(QFileInfo{harness.imageReview.primaryPath()}.fileName(), QStringLiteral("shot2.png"));

    // A delete in Explorer while the window is hidden must not leave a stale sequence: the
    // activation hook re-scans, and a cleared cursor (pair or folder task) stays empty.
    ASSERT_TRUE(QFile::remove(QDir{folder.path()}.filePath(QStringLiteral("shot1.png"))));
    QVariant refreshed;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "refreshImageFolderCursor", Q_RETURN_ARG(QVariant, refreshed)));
    EXPECT_TRUE(refreshed.toBool());
    EXPECT_EQ(harness.imageFolderCursor.count(), 1);

    harness.imageFolderCursor.clear();
    QVariant refreshedEmpty;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "refreshImageFolderCursor", Q_RETURN_ARG(QVariant, refreshedEmpty)));
    EXPECT_FALSE(refreshedEmpty.toBool()) << "a pair/folder task must not gain a directory list";
    EXPECT_EQ(harness.imageFolderCursor.count(), 0);
}

TEST(MainQmlContractTests, DirtyEditCopyBlocksDirectoryStepping) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QTemporaryDir folder;
    ASSERT_TRUE(folder.isValid());
    const QByteArray png = QByteArray::fromBase64(
        "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mNk+M9QDwADhgGAWjR9awAAAABJ"
        "RU5ErkJggg==");
    const auto writeImage = [&folder, &png](const QString& name) {
        const QString path = QDir{folder.path()}.filePath(name);
        QFile file{path};
        if (!file.open(QIODevice::WriteOnly)) {
            return QUrl{};
        }
        file.write(png);
        file.close();
        return QUrl::fromLocalFile(path);
    };
    const QUrl first = writeImage(QStringLiteral("shot1.png"));
    const QUrl second = writeImage(QStringLiteral("shot2.png"));
    ASSERT_FALSE(first.isEmpty());
    ASSERT_FALSE(second.isEmpty());

    QVariant opened;
    ASSERT_TRUE(
        QMetaObject::invokeMethod(harness.root.get(),
                                  "performImageReview",
                                  Q_RETURN_ARG(QVariant, opened),
                                  Q_ARG(QVariant, QVariant::fromValue(QVariantList{first}))));
    ASSERT_TRUE(opened.toBool());
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return harness.imageFolderCursor.count() == 2 && harness.imageReview.hasPrimary();
    }));

    ASSERT_TRUE(harness.imageEdit.beginSession(
        ImageReviewController::DisplayPrimarySlot, QStringLiteral("shot1"), first));
    ASSERT_TRUE(harness.imageEdit.fillImageRect(0, 0, 1, 1, QColor(10, 20, 30, 255)));
    ASSERT_TRUE(harness.imageEdit.dirty());

    // Stepping would end the session and drop the in-memory working copy; the refusal has to
    // happen before the open request, not after the image has already been replaced.
    QVariant stepped;
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "stepImageFolder",
                                          Q_RETURN_ARG(QVariant, stepped),
                                          Q_ARG(QVariant, QVariant{1})));
    EXPECT_FALSE(stepped.toBool());
    harness.settle();
    EXPECT_TRUE(harness.imageEdit.dirty());
    EXPECT_EQ(QFileInfo{harness.imageReview.primaryPath()}.fileName(), QStringLiteral("shot1.png"));

    // The direct open paths share the same refusal: a dialog, a drop or the recent list must not
    // replace the image under a dirty session either.
    QVariant openedAgain;
    ASSERT_TRUE(
        QMetaObject::invokeMethod(harness.root.get(),
                                  "performImageReview",
                                  Q_RETURN_ARG(QVariant, openedAgain),
                                  Q_ARG(QVariant, QVariant::fromValue(QVariantList{second}))));
    EXPECT_FALSE(openedAgain.toBool());
    harness.settle();
    EXPECT_EQ(QFileInfo{harness.imageReview.primaryPath()}.fileName(), QStringLiteral("shot1.png"));

    // Ctrl+W would close the task while the working copy still lives only in memory.
    QVariant closed;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "closeCurrentTask", Q_RETURN_ARG(QVariant, closed)));
    EXPECT_FALSE(closed.toBool());
    harness.settle();
    EXPECT_TRUE(harness.imageReview.hasPrimary());
    EXPECT_TRUE(harness.imageEdit.dirty());

    // A clean session has nothing to lose: it must not block the open, and it must not survive
    // on top of a different image.
    harness.imageEdit.endSession();
    ASSERT_TRUE(harness.imageEdit.beginSession(
        ImageReviewController::DisplayPrimarySlot, QStringLiteral("shot1"), first));
    ASSERT_FALSE(harness.imageEdit.dirty());
    QVariant cleanOpen;
    ASSERT_TRUE(
        QMetaObject::invokeMethod(harness.root.get(),
                                  "performImageReview",
                                  Q_RETURN_ARG(QVariant, cleanOpen),
                                  Q_ARG(QVariant, QVariant::fromValue(QVariantList{second}))));
    EXPECT_TRUE(cleanOpen.toBool());
    ASSERT_TRUE(harness.waitUntil([&harness] {
        return QFileInfo{harness.imageReview.primaryPath()}.fileName() ==
               QStringLiteral("shot2.png");
    }));
    EXPECT_FALSE(harness.imageEdit.active());
}

} // namespace dvs::ui
