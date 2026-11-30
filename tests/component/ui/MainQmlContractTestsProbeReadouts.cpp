#include "MainQmlContractHarness.h"

#include <QPainter>
#include <QtTest/qtestmouse.h>

namespace dvs::ui {

TEST(MainQmlContractTests, ImageWorkspaceManualFlickerContract) {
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

    // Switch to compareMode 0 (single / in-place)
    harness.imageReview.setCompareMode(0);
    harness.settle();

    auto* const inPlaceBadge =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageInPlaceBadge"));
    ASSERT_NE(inPlaceBadge, nullptr);
    EXPECT_TRUE(inPlaceBadge->isVisible());

    auto* const primaryViewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    ASSERT_NE(primaryViewport, nullptr);
    EXPECT_EQ(primaryViewport->property("slot").toInt(), 2);

    // The standalone "切至 A / 切至 B" toolbar button is gone: it duplicated the A/B file
    // chips (a click selects that side), Space/T and the in-canvas badge. The chip is now
    // the primary entry, so it must really switch the side - and the removed duplicate must
    // not linger in the tree for an old test to find.
    auto* const chipA = harness.root->findChild<QQuickItem*>(QStringLiteral("imageSourceChipA"));
    auto* const chipB = harness.root->findChild<QQuickItem*>(QStringLiteral("imageSourceChipB"));
    ASSERT_NE(chipA, nullptr);
    ASSERT_NE(chipB, nullptr);
    EXPECT_EQ(harness.root->findChild<QQuickItem*>(QStringLiteral("imageToggleSourceButton")),
              nullptr);
    // Chip B selects B (slot 3).
    ASSERT_TRUE(QMetaObject::invokeMethod(chipB, "clicked"));
    harness.settle();
    EXPECT_EQ(primaryViewport->property("slot").toInt(), 3);
    EXPECT_TRUE(imageWorkspace->property("singleViewShowSecondary").toBool());
    // Chip A selects A again (slot 2).
    ASSERT_TRUE(QMetaObject::invokeMethod(chipA, "clicked"));
    harness.settle();
    EXPECT_EQ(primaryViewport->property("slot").toInt(), 2);
    EXPECT_FALSE(imageWorkspace->property("singleViewShowSecondary").toBool());
    // The in-canvas badge is the compact current-source indicator: it names the side on
    // screen and its two segments are the switch, so it stays readable while blinking.
    auto* const badgeCurrent =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageInPlaceCurrentSegment"));
    auto* const badgeSwitch =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageInPlaceSwitchSegment"));
    auto* const badgeSelectA =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageInPlaceSelectA"));
    auto* const badgeSelectB =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageInPlaceSelectB"));
    ASSERT_NE(badgeCurrent, nullptr);
    ASSERT_NE(badgeSwitch, nullptr);
    ASSERT_NE(badgeSelectA, nullptr);
    ASSERT_NE(badgeSelectB, nullptr);
    // The in-canvas badge is the compact current-source indicator: it names the side on
    // screen and exposes two segments. Their click targets are plain MouseAreas inside a
    // glass plate, which the offscreen/basic render loop this C++ harness runs on cannot
    // route real mouse events into - the same limitation that keeps the A/B chip's drag
    // drop a recorded coverage gap. The click behaviour is therefore verified with real
    // mouseClick calls in tst_image_workspace_manual.qml (A/B badge case); here the
    // structural contract is checked: both segments exist, are visible and sized, and the
    // plate stays inside its host so it can never overlap the neighbouring badge.
    EXPECT_TRUE(badgeCurrent->isVisible());
    EXPECT_TRUE(badgeSwitch->isVisible());
    EXPECT_GT(badgeSelectA->width(), 0.0);
    EXPECT_GT(badgeSelectB->width(), 0.0);
    EXPECT_LE(inPlaceBadge->x() + inPlaceBadge->width(), inPlaceBadge->parentItem()->width());

    // The canvas exposes a full-size click target; Space switches A/B without auto playback.
    auto* const canvasArea =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCanvasMouseArea-2"));
    ASSERT_NE(canvasArea, nullptr);
    EXPECT_TRUE(canvasArea->isVisible());
    EXPECT_GT(canvasArea->width(), 100);

    // Evidence for the consolidated A/B entries: the shot shows the renamed 单图 A/B chip, the
    // A/B file chips as the direct-selection entry and the in-canvas current-source badge.
    const auto badgeEvidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!badgeEvidence.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(badgeEvidence));
        harness.settleAnimations();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(badgeEvidence).filePath(QStringLiteral("image-single-ab-entries.png"))));
    }

    imageWorkspace->forceActiveFocus();
    sendKey(*harness.window, Qt::Key_Space);
    harness.settle();
    EXPECT_EQ(primaryViewport->property("slot").toInt(), 3);
    sendKey(*harness.window, Qt::Key_Space);
    harness.settle();
    EXPECT_EQ(primaryViewport->property("slot").toInt(), 2);

    // A toolbar button must not keep the keyboard: after clicking one, Space still toggles A/B
    // instead of re-running the button (a held AbstractButton maps Space to its own activation,
    // which used to make the help row's "Space / T" promise quietly false after any click).
    // A real mouse press leaves the focus on the button, so reproduce that first.
    auto* const trueSizeButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageTrueSizeButton"));
    ASSERT_NE(trueSizeButton, nullptr);
    trueSizeButton->forceActiveFocus();
    ASSERT_TRUE(QMetaObject::invokeMethod(trueSizeButton, "clicked"));
    harness.settle();
    ASSERT_TRUE(imageWorkspace->property("trueSize").toBool());
    ASSERT_TRUE(imageWorkspace->hasActiveFocus())
        << "a toolbar click must hand the keyboard back to the workspace root";
    sendKey(*harness.window, Qt::Key_Space);
    harness.settle();
    EXPECT_EQ(primaryViewport->property("slot").toInt(), 3)
        << "Space must toggle A/B even right after a toolbar click";
    EXPECT_TRUE(imageWorkspace->property("trueSize").toBool())
        << "Space must not re-run the toolbar button that was clicked";

    // The Fade chip is visible again and clicking it must actually engage the mode: the
    // controller used to reject compareMode 7, so the entry was hidden (C-02).
    auto* const fadeBtn = harness.root->findChild<QQuickItem*>(QStringLiteral("imageModeFade"));
    ASSERT_NE(fadeBtn, nullptr);
    EXPECT_TRUE(fadeBtn->isVisible());
    ASSERT_TRUE(QMetaObject::invokeMethod(fadeBtn, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageReview.compareMode(), 7);
    auto* const fadeOverlay = harness.root->findChild<QQuickItem*>(QStringLiteral("fadeOverlay"));
    ASSERT_NE(fadeOverlay, nullptr);
    EXPECT_TRUE(fadeOverlay->isVisible());
    auto* const fadeSlider =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageFadeSlider"));
    ASSERT_NE(fadeSlider, nullptr);
    EXPECT_TRUE(fadeSlider->isVisible());
    // Optional evidence capture for the visible QML change (same env-gated pattern as the
    // high-depth alpha readout): the shot shows the restored chip, overlay and slider.
    const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        harness.settleAnimations();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("image-fade-mode.png"))));
    }
    // Back to manual flicker: the mode leaves Fade and the primary viewport is restored.
    auto* const manualChip =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageModePrimary"));
    ASSERT_NE(manualChip, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(manualChip, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageReview.compareMode(), 0);

    auto* const badgeText =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageInPlaceBadge"));
    ASSERT_NE(badgeText, nullptr);
    EXPECT_LE(badgeText->x() + badgeText->width(), badgeText->parentItem()->width());

    auto* const diffButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageDiffModeButton"));
    auto* const absDiff = harness.root->findChild<QObject*>(QStringLiteral("imageModeAbsDiff"));
    ASSERT_NE(diffButton, nullptr);
    ASSERT_NE(absDiff, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(absDiff, "triggered"));
    harness.settle();
    EXPECT_EQ(harness.imageReview.compareMode(), 2);
    EXPECT_TRUE(diffButton->property("text").toString().contains(QStringLiteral("绝对差异")));

    auto* const manualMode =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageModePrimary"));
    ASSERT_NE(manualMode, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(manualMode, "clicked"));
    harness.settle();
    EXPECT_EQ(primaryViewport->property("slot").toInt(), 2);

    // The hold-to-peek is a separate behaviour from the A/B switch and must survive the
    // consolidation: in a difference mode the backtick suppresses the difference for as
    // long as it is held and restores it on release. The A/B badge hides while peeking so
    // the user is never told "you are on A" while the canvas shows the peeked original.
    // Press and release are sent separately (sendKey pairs them), so the held state is
    // actually observed rather than skipped over.
    auto* const peekBadge = harness.root->findChild<QQuickItem*>(QStringLiteral("imagePeekBadge"));
    ASSERT_NE(peekBadge, nullptr);
    EXPECT_FALSE(peekBadge->isVisible()) << "no peek outside a difference/fade mode";
    // Enter the absolute-difference mode again so the peek has something to suppress.
    ASSERT_TRUE(QMetaObject::invokeMethod(absDiff, "triggered"));
    harness.settle();
    EXPECT_EQ(harness.imageReview.compareMode(), 2);
    EXPECT_FALSE(inPlaceBadge->isVisible()) << "the A/B badge belongs to the single-image mode";
    imageWorkspace->forceActiveFocus();
    QKeyEvent peekPress{QEvent::KeyPress, Qt::Key_QuoteLeft, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &peekPress);
    harness.settle();
    EXPECT_TRUE(imageWorkspace->property("peekActive").toBool());
    EXPECT_TRUE(peekBadge->isVisible());
    // Evidence for the hold-to-peek that survives the consolidation: the shot shows the
    // peeked original with the badge naming which side is on screen.
    const auto peekEvidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!peekEvidence.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(peekEvidence));
        harness.settleAnimations();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(peekEvidence).filePath(QStringLiteral("image-hold-to-peek.png"))));
    }
    QKeyEvent peekRelease{QEvent::KeyRelease, Qt::Key_QuoteLeft, Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &peekRelease);
    harness.settle();
    EXPECT_FALSE(imageWorkspace->property("peekActive").toBool());
    EXPECT_FALSE(peekBadge->isVisible());
    EXPECT_EQ(harness.imageReview.compareMode(), 2) << "release restores the difference mode";
}

// The probe readout family in a real main window: the copy-colour button and its menu, the
// numeric-format selector, the Alpha filter switch, and the status-bar readout that must stay
// fully readable at the 960px floor. Everything is driven through the real UI objects, and the
// env-gated captures give the visual evidence for the layout claim.
TEST(MainQmlContractTests, ImageProbeReadoutFamilyIsReachableAndReadableAtNarrowWidth) {
    // The copy end is the real adapter the harness hands to the root as initial property:
    // it writes through the system clipboard and verifies by reading the value back, so
    // this test can assert exactly what a user would paste. A QtObject stand-in could not
    // be assigned to the typed colorClipboard boundary anyway.
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    // Height 720 keeps the compact-chrome tier (window height <= 640) off while the width
    // stays at the narrow 960 the probe-readout family is about; the tier folds command
    // clusters this contract does not exercise.
    harness.window->resize(960, 720);
    harness.window->show();
    harness.settle();

    QImage primary(64, 64, QImage::Format_ARGB32);
    primary.fill(QColor(12, 34, 56, 200));
    QImage secondary(64, 64, QImage::Format_ARGB32);
    secondary.fill(QColor(200, 100, 50, 255));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("a.png"),
                                                   std::move(secondary),
                                                   QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(workspace, nullptr);
    EXPECT_EQ(workspace->property("colorClipboard").value<QObject*>(), &harness.colorClipboard);
    // A real sample, produced exactly the way the workspace's hover handler produces one:
    // updateCursorPixel then captureProbeSample. The mouse path into the workspace cannot be
    // driven from this harness (the same offscreen limitation that keeps the A/B chip drag a
    // recorded gap), so the controller entries the handler calls are addressed directly.
    harness.imageReview.updateCursorPixel(ImageReviewController::DisplayPrimarySlot, 10, 20);
    harness.settle();
    ASSERT_TRUE(harness.imageReview.cursorPixel().value(QStringLiteral("valid")).toBool())
        << "a real hover must freeze a probe sample";
    ASSERT_TRUE(
        harness.imageReview.captureProbeSample(ImageReviewController::DisplayPrimarySlot, 10, 20));
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "clearImageHover"));
    harness.settle();
    EXPECT_TRUE(harness.imageReview.cursorPixel().isEmpty());

    // The copy button is enabled by the frozen sample and its menu names the side, the
    // coordinate and the value, so the user knows what they are about to copy.
    auto* const copyButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCopyColorButton"));
    auto* const copyLabel =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCopyColorSample"));
    ASSERT_NE(copyButton, nullptr);
    ASSERT_NE(copyLabel, nullptr);
    EXPECT_TRUE(copyButton->property("enabled").toBool());
    const QString label = copyLabel->property("text").toString();
    EXPECT_TRUE(label.contains(QStringLiteral("A 原图"))) << label.toStdString();
    EXPECT_TRUE(label.contains(QStringLiteral("像素 ("))) << label.toStdString();
    EXPECT_TRUE(label.contains(QStringLiteral("rgb(12, 34, 56)"))) << label.toStdString();

    // The numeric-format selector is the one compact entry for the whole readout family.
    auto* const formatButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageNumericFormatButton"));
    ASSERT_NE(formatButton, nullptr);
    EXPECT_TRUE(formatButton->property("text").toString().contains(QStringLiteral("整数码值")));
    auto* const floatAction =
        harness.root->findChild<QObject*>(QStringLiteral("imageNumericFormatFloat"));
    auto* const integerAction =
        harness.root->findChild<QObject*>(QStringLiteral("imageNumericFormatInteger"));
    ASSERT_NE(floatAction, nullptr);
    ASSERT_NE(integerAction, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(floatAction, "triggered"));
    harness.settle();
    EXPECT_TRUE(formatButton->property("text").toString().contains(QStringLiteral("归一化浮点")));
    EXPECT_EQ(harness.imageReview.channelText(12), QStringLiteral("0.047059"));
    EXPECT_EQ(harness.imageReview.rgbText(12, 34, 56),
              QStringLiteral("rgb(0.047059, 0.133333, 0.219608)"));
    // Hex stays hexadecimal in both forms.
    EXPECT_EQ(harness.imageReview.hexText(12, 34, 56, 200), QStringLiteral("#0C2238C8"));
    // The copy payload follows the format.
    EXPECT_EQ(harness.imageReview.probeColorText(ImageReviewController::ProbeRgb),
              QStringLiteral("rgb(0.047059, 0.133333, 0.219608)"));
    EXPECT_EQ(harness.imageReview.probeColorText(ImageReviewController::ProbeHex),
              QStringLiteral("#0C2238C8"));
    auto* const redColumn = harness.root->findChild<QQuickItem*>(QStringLiteral("imagePairColAR"));
    ASSERT_NE(redColumn, nullptr);
    EXPECT_TRUE(redColumn->isVisible());
    EXPECT_EQ(redColumn->property("text").toString().trimmed(), QStringLiteral("0.047059"));
    auto* const deltaColumn =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imagePairColDeltaR"));
    ASSERT_NE(deltaColumn, nullptr);
    EXPECT_EQ(deltaColumn->property("text").toString(), QStringLiteral("+0.737255"));
    EXPECT_TRUE(copyLabel->property("text").toString().contains(
        QStringLiteral("rgb(0.047059, 0.133333, 0.219608)")));
    // The copy success path is a dedicated case below (ImageCopyColorButtonCopiesTheVerified
    // FrozenSample) so this readout/layout test is never gated on clipboard availability.
    ASSERT_TRUE(QMetaObject::invokeMethod(integerAction, "triggered"));
    harness.settle();

    // The Alpha filter switch sits next to the observation it belongs to and is off by
    // default; its threshold row only appears once it is on.
    auto* const alphaToggle =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageAlphaFilterButton"));
    auto* const alphaRow =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageAlphaFilterRow"));
    ASSERT_NE(alphaToggle, nullptr);
    ASSERT_NE(alphaRow, nullptr);
    EXPECT_FALSE(harness.imageReview.alphaFilterEnabled());
    EXPECT_FALSE(alphaRow->isVisible());
    ASSERT_TRUE(QMetaObject::invokeMethod(alphaToggle, "clicked"));
    EXPECT_TRUE(harness.imageReview.alphaFilterEnabled());
    EXPECT_EQ(harness.imageReview.viewMode(), ImageReviewController::RgbOpaqueView);
    auto* const thresholdSpin =
        harness.root->findChild<QObject*>(QStringLiteral("imageAlphaFilterSpin"));
    ASSERT_NE(thresholdSpin, nullptr);
    thresholdSpin->setProperty("value", 128);
    ASSERT_TRUE(QMetaObject::invokeMethod(thresholdSpin, "valueModified"));
    ASSERT_TRUE(
        harness.imageReview.captureProbeSample(ImageReviewController::DisplayPrimarySlot, 10, 20));
    harness.settle();
    EXPECT_TRUE(alphaRow->isVisible());
    EXPECT_TRUE(alphaToggle->property("text").toString().contains(QStringLiteral("A > 128")));
    auto* const displayedImage =
        harness.root->findChild<QObject*>(QStringLiteral("imageViewport-2"));
    auto* const thresholdSlider =
        harness.root->findChild<QObject*>(QStringLiteral("imageAlphaFilterSlider"));
    ASSERT_NE(displayedImage, nullptr);
    ASSERT_NE(thresholdSlider, nullptr);
    const auto sourceBeforeThreshold = displayedImage->property("source").toUrl();
    thresholdSlider->setProperty("value", 200);
    ASSERT_TRUE(QMetaObject::invokeMethod(thresholdSlider, "moved"));
    ASSERT_TRUE(harness.waitUntil([&] { return harness.imageReview.alphaThreshold() == 200; }));
    EXPECT_NE(displayedImage->property("source").toUrl(), sourceBeforeThreshold)
        << "moving the threshold must invalidate Qt's displayed image, not just the readout";
    EXPECT_EQ(harness.imageReview.imageForSlot(ImageReviewController::DisplayPrimarySlot)
                  .pixelColor(10, 20),
              QColor(39, 39, 39));

    // The structured readout: the coordinate and the hex value are separate fields, and the
    // hex value is not clipped away at this width - its content fits inside its own box
    // rather than being elided behind a tooltip.
    auto* const coordinate =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imagePairCoordA"));
    auto* const hex = harness.root->findChild<QQuickItem*>(QStringLiteral("imagePairHexA"));
    ASSERT_NE(coordinate, nullptr);
    ASSERT_NE(hex, nullptr);
    EXPECT_TRUE(coordinate->isVisible());
    EXPECT_TRUE(hex->isVisible());
    EXPECT_TRUE(hex->property("text").toString().startsWith(QStringLiteral("#")));
    EXPECT_LE(hex->property("contentWidth").toReal(), hex->property("width").toReal() + 0.5)
        << "the hex value must fit its own field instead of being elided";
    // The whole readout block stays inside the status bar's detail area.
    auto* const readoutBlock =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imagePairPixelReadout"));
    ASSERT_NE(readoutBlock, nullptr);
    EXPECT_LE(readoutBlock->x() + readoutBlock->width(), readoutBlock->parentItem()->width() + 0.5)
        << "the readout block must not run past the status bar";
    auto* const hints = harness.root->findChild<QQuickItem*>(QStringLiteral("imageStatusHints"));
    auto* const details =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageStatusDetails"));
    ASSERT_NE(hints, nullptr);
    ASSERT_NE(details, nullptr);
    EXPECT_GE(hints->height(), formatButton->height());
    EXPECT_GE(details->y(), hints->y() + hints->height());
    const QRectF formatBounds{formatButton->position(), formatButton->size()};
    const QRectF copyBounds{copyButton->position(), copyButton->size()};
    EXPECT_FALSE(formatBounds.intersects(copyBounds)) << "the persistent controls must not overlap";
    EXPECT_GE(formatButton->x(), 0);
    EXPECT_LE(copyButton->x() + copyButton->width(), hints->width() + 0.5);

    // The probe keeps reading the original RGBA whatever the filter does, and names the fact
    // that the current threshold hides this pixel. T = 200 is the exact strict-greater
    // boundary for a 200-alpha sample, so the hint is the observable form of that rule.
    // The Alpha toggle selects its RGB observation. Capture again after that view change,
    // then leave the image before changing the threshold and using the copy controls.
    ASSERT_TRUE(
        harness.imageReview.captureProbeSample(ImageReviewController::DisplayPrimarySlot, 10, 20));
    harness.imageReview.setAlphaThreshold(200);
    harness.settle();
    EXPECT_TRUE(
        harness.imageReview.frozenProbeSample().value(QStringLiteral("alphaHidden")).toBool())
        << "A = 200 with T = 200 is hidden, and the readout says so";
    EXPECT_EQ(harness.imageReview.frozenProbeSample().value(QStringLiteral("a")).toInt(), 200);
    // The copy still carries the original sample, never the mask colour.
    EXPECT_EQ(harness.imageReview.probeColorText(ImageReviewController::ProbeRgba),
              QStringLiteral("rgba(12, 34, 56, 200)"));
    // One step down and the same pixel passes again.
    harness.imageReview.setAlphaThreshold(199);
    harness.settle();
    EXPECT_FALSE(
        harness.imageReview.frozenProbeSample().value(QStringLiteral("alphaHidden")).toBool());

    // Evidence for the whole family at the 960px floor.
    const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        harness.settleAnimations();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("image-probe-readout-960.png"))));
        // A wider window keeps the same fields readable, which is the other half of the
        // layout claim.
        harness.window->resize(1440, 900);
        harness.settleAnimations();
        EXPECT_EQ(coordinate->mapToScene({}).y(), redColumn->mapToScene({}).y())
            << "use the available width before wrapping";
        auto* const lastDelta =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imagePairColDeltaAlpha"));
        ASSERT_NE(lastDelta, nullptr);
        EXPECT_EQ(coordinate->mapToScene({}).y(), lastDelta->mapToScene({}).y());
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("image-probe-readout-1440.png"))));
        ASSERT_TRUE(QMetaObject::invokeMethod(floatAction, "triggered"));
        harness.settleAnimations();
        EXPECT_EQ(redColumn->property("text").toString().trimmed(), QStringLiteral("0.047059"));
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory)
                .filePath(QStringLiteral("image-probe-readout-float-1440.png"))));
    }
}

// The probe-colour copy through the real production main window: the workspace's copy action
// writes the frozen sample through the real clipboard adapter and verifies the write. The
// success path is a mandatory acceptance condition - the session's clipboard is confirmed
// writable first (a distinct sentinel, retried against transient OLE contention), then the
// real menu action must overwrite that sentinel with the exact payload and report 已复制. A
// session whose clipboard cannot be written at all is skipped, never counted as a pass; a copy
// that only ever reports failure keeps the sentinel and fails here.
TEST(MainQmlContractTests, ImageCopyColorButtonCopiesTheVerifiedFrozenSample) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->resize(960, 640);
    harness.window->show();
    harness.settle();

    QImage primary(64, 64, QImage::Format_ARGB32);
    primary.fill(QColor(12, 34, 56, 200));
    primary.setPixelColor(16, 16, QColor(123, 45, 67));
    QImage secondary(64, 64, QImage::Format_ARGB32);
    secondary.fill(QColor(200, 100, 50, 255));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("a.png"),
                                                   std::move(secondary),
                                                   QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(workspace, nullptr);

    // Freeze a real probe sample exactly the way the hover handler does, then leave the pixel.
    harness.imageReview.updateCursorPixel(ImageReviewController::DisplayPrimarySlot, 10, 20);
    harness.settle();
    ASSERT_TRUE(harness.imageReview.cursorPixel().value(QStringLiteral("valid")).toBool());
    ASSERT_TRUE(
        harness.imageReview.captureProbeSample(ImageReviewController::DisplayPrimarySlot, 10, 20));
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "clearImageHover"));
    harness.settle();

    auto* const copyButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCopyColorButton"));
    auto* const copyRgb = harness.root->findChild<QObject*>(QStringLiteral("imageCopyRgbAction"));
    ASSERT_NE(copyButton, nullptr);
    ASSERT_NE(copyRgb, nullptr);
    ASSERT_TRUE(copyButton->property("enabled").toBool());
    // The action copies format 0 (ProbeRgb); the payload is whatever the controller prints.
    const QString payload = harness.imageReview.probeColorText(ImageReviewController::ProbeRgb);

    // Availability gate: confirm the clipboard is writable by writing a distinct sentinel
    // through the real adapter, retried against transient OLE contention. Persistent failure
    // means no usable clipboard, so the success case is skipped, never counted as a pass.
    QClipboard* const clipboard = QGuiApplication::clipboard();
    if (clipboard == nullptr) {
        GTEST_SKIP()
            << "no GUI clipboard in this session: the copy success path cannot be exercised";
    }
    const QString sentinel = QStringLiteral("DVS-COPY-SENTINEL-should-be-overwritten");
    bool sentinelWritten = false;
    for (int attempt = 0; attempt < 5 && !sentinelWritten; ++attempt) {
        clipboard->setText(sentinel);
        harness.settle();
        sentinelWritten = (clipboard->text() == sentinel);
    }
    if (!sentinelWritten) {
        GTEST_SKIP() << "clipboard not writable in this session (transient or absent): "
                        "the copy success path is not exercised";
    }

    // Drive the real menu action and require a verified success that overwrites the sentinel.
    // A copy that always reports failure never shows 已复制 and fails here; a transient miss is
    // retried.
    QString notice;
    for (int attempt = 0; attempt < 5; ++attempt) {
        ASSERT_TRUE(QMetaObject::invokeMethod(copyRgb, "triggered"));
        harness.settle();
        notice = workspace->property("marqueeNoticeText").toString();
        if (notice.contains(QStringLiteral("已复制"))) {
            break;
        }
    }
    EXPECT_TRUE(notice.contains(QStringLiteral("已复制"))) << notice.toStdString();
    EXPECT_EQ(clipboard->text(), payload);

    // The canvas menu is a separate native popup window. Deliver its mouse events to
    // that window and capture the two rendered surfaces using their real positions.
    auto* const image = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    auto* const menu = harness.root->findChild<QObject*>(QStringLiteral("imageProbeCopyMenu"));
    auto* const hex = harness.root->findChild<QQuickItem*>(QStringLiteral("imageCopyHexAction"));
    ASSERT_NE(image, nullptr);
    ASSERT_NE(menu, nullptr);
    ASSERT_NE(hex, nullptr);
    ASSERT_TRUE(harness.waitUntil([&] {
        return image->isVisible() && image->property("sourceSize").toSize() == QSize(64, 64);
    }));
    static_cast<void>(harness.window->grabWindow());
    const QPointF imagePoint{image->width() * 16.5 / 64, image->height() * 16.5 / 64};
    const QPoint pixel = image->mapToScene(imagePoint).toPoint();
    const QPoint globalPixel = harness.window->mapToGlobal(pixel);
    QTest::mouseClick(harness.window, Qt::RightButton, Qt::NoModifier, pixel);
    ASSERT_TRUE(harness.waitUntil([&] { return menu->property("opened").toBool(); }));
    EXPECT_EQ(harness.imageReview.frozenProbeSample().value(QStringLiteral("x")).toInt(), 16);
    EXPECT_EQ(harness.imageReview.frozenProbeSample().value(QStringLiteral("y")).toInt(), 16);
    auto* const popup = menuPopupWindow(menu);
    ASSERT_NE(popup, nullptr);
    ASSERT_NE(popup, harness.window);
    EXPECT_LE((popup->mapToGlobal(QPoint{}) - globalPixel).manhattanLength(), 4);
    const auto evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidence));
        harness.settleAnimations();
        QImage scene = harness.window->grabWindow();
        const QPoint menuPosition = harness.window->mapFromGlobal(popup->mapToGlobal(QPoint{}));
        QPainter painter(&scene);
        painter.drawImage(menuPosition, popup->grabWindow());
        painter.end();
        ASSERT_TRUE(
            scene.save(QDir(evidence).filePath(QStringLiteral("image-pixel-copy-960.png"))));
    }
    ASSERT_EQ(hex->window(), popup);
    const QPoint menuPoint = hex->mapToScene(hex->boundingRect().center()).toPoint();
    QTest::mouseMove(popup, menuPoint);
    QTest::mouseClick(popup, Qt::LeftButton, Qt::NoModifier, menuPoint);
    ASSERT_TRUE(harness.waitUntil([&] { return !menu->property("visible").toBool(); }));
    EXPECT_EQ(clipboard->text(), QStringLiteral("#7B2D43FF"));
}

TEST(MainQmlContractTests, PixelProbesWaitForTheSelectedSessionToReachTheCanvas) {
    WorkspaceHarness harness;
    harness.snapshot->sessionEpoch = domain::SessionEpoch{7U};
    ASSERT_TRUE(harness.create()) << harness.error;
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    auto* const surface =
        harness.root->findChild<ComparisonSurface*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(surface, nullptr);
    const QVariantMap point{{QStringLiteral("insideContent"), true},
                            {QStringLiteral("sourceX"), 0.5},
                            {QStringLiteral("sourceY"), 0.5}};
    const auto hover = [&] {
        return QMetaObject::invokeMethod(viewport, "issuePixelReadout", Q_ARG(QVariant, point));
    };
    surface->publishPresentedFrameIdentity(true, 41U, 7U, 1U);
    ASSERT_TRUE(hover());
    ASSERT_TRUE(viewport->property("pixelReadoutPositionValid").toBool());
    harness.snapshot->sessionEpoch = domain::SessionEpoch{8U};
    harness.controller->refreshProjection();
    harness.settle();
    ASSERT_TRUE(hover());
    EXPECT_FALSE(viewport->property("pixelReadoutPositionValid").toBool());
    surface->publishPresentedFrameIdentity(true, 41U, 8U, 1U);
    ASSERT_TRUE(hover());
    EXPECT_TRUE(viewport->property("pixelReadoutPositionValid").toBool());
}

TEST(MainQmlContractTests, VideoPixelGridButtonUsesSurfaceGeometryAndActualSampling) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    auto* const surface =
        harness.root->findChild<ComparisonSurface*>(QStringLiteral("dualVideoSurface"));
    auto* const viewport =
        harness.root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    auto* const button =
        harness.root->findChild<QQuickItem*>(QStringLiteral("videoPixelGridButton"));
    ASSERT_NE(surface, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(button, nullptr);
    EXPECT_GE(button->height(), 32.0);
    surface->setSourceDisplayInfo(
        {QVariantMap{{QStringLiteral("width"), 320}, {QStringLiteral("height"), 180}},
         QVariantMap{{QStringLiteral("width"), 320}, {QStringLiteral("height"), 180}}});
    surface->setVideoFilterMode(ComparisonSurface::VideoFilterPixel);
    surface->zoomAt(0.5, 0.5, 16);
    harness.settleAnimations();
    ASSERT_EQ(surface->pixelGridPanels().size(), 2);
    EXPECT_FALSE(viewport->property("pixelGridEnabled").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(button, "click"));
    ASSERT_TRUE(harness.waitUntil([&] { return viewport->property("pixelGridEnabled").toBool(); }));
    ASSERT_TRUE(harness.waitUntil(
        [&] { return findItemByName(viewport, QStringLiteral("videoPixelGrid")) != nullptr; }));
    QList<QQuickItem*> grids;
    for (auto* child : surface->parentItem()->childItems()) {
        if (child->objectName() == QStringLiteral("videoPixelGrid")) {
            grids.push_back(child);
        }
    }
    ASSERT_EQ(grids.size(), 2);
    for (auto* grid : grids) {
        EXPECT_TRUE(grid->property("active").toBool())
            << "requested=" << grid->property("requested").toBool()
            << " nearest=" << grid->property("nearest").toBool()
            << " step=" << grid->property("stepX").toReal() << ","
            << grid->property("stepY").toReal() << " size=" << grid->width() << ","
            << grid->height();
        EXPECT_LT(grid->property("columns").toInt() + grid->property("rows").toInt(), 1000);
        EXPECT_EQ(grid->parentItem(), surface->parentItem());
    }
    surface->setVideoFilterMode(ComparisonSurface::VideoFilterSmooth);
    harness.settle();
    for (auto* grid : grids) {
        EXPECT_FALSE(grid->property("active").toBool());
    }
    surface->setVideoFilterMode(ComparisonSurface::VideoFilterPixel);
    surface->resetViewport();
    harness.settle();
    int resetGrids = 0;
    for (auto* grid : surface->parentItem()->childItems()) {
        if (grid->objectName() == QStringLiteral("videoPixelGrid")) {
            ++resetGrids;
            EXPECT_FALSE(grid->property("active").toBool());
        }
    }
    EXPECT_EQ(resetGrids, 2);
}

TEST(MainQmlContractTests, ImagePixelGridButtonTracksPhysicalPixelsWithoutChangingSamples) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->resize(960, 640);
    harness.window->show();
    QImage image(96, 64, QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            image.setPixelColor(x, y, QColor(x * 2, y * 3, 180));
        }
    }
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(image, QStringLiteral("grid.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const grid = harness.root->findChild<QQuickItem*>(QStringLiteral("imagePixelGrid-2"));
    auto* const button =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imagePixelGridButton"));
    auto* const preview = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(grid, nullptr);
    ASSERT_NE(button, nullptr);
    ASSERT_NE(preview, nullptr);
    EXPECT_FALSE(grid->property("requested").toBool());
    ASSERT_TRUE(workspace->setProperty("trueSize", true));
    harness.imageReview.setZoom(8);
    harness.settleAnimations();
    static_cast<void>(harness.window->grabWindow());
    const QPointF click = button->mapToScene({button->width() / 2, button->height() / 2});
    sendMouseMove(*harness.window, click);
    harness.settle();
    sendMousePress(*harness.window, click);
    sendMouseRelease(*harness.window, click);
    ASSERT_TRUE(harness.waitUntil([&] { return grid->property("active").toBool(); }))
        << "requested=" << grid->property("requested").toBool()
        << " nearest=" << grid->property("nearest").toBool()
        << " step=" << grid->property("stepX").toReal() << "," << grid->property("stepY").toReal()
        << " size=" << grid->width() << "," << grid->height() << " enabled=" << button->isEnabled()
        << " visible=" << button->isVisible() << " click=" << click.x() << "," << click.y();
    EXPECT_NEAR(grid->property("stepX").toReal() * harness.window->devicePixelRatio(), 8, 0.001);
    EXPECT_NEAR(grid->property("stepY").toReal() * harness.window->devicePixelRatio(), 8, 0.001);
    EXPECT_NEAR(grid->x() + grid->property("originX").toReal(), preview->x(), 0.001);
    EXPECT_NEAR(grid->y() + grid->property("originY").toReal(), preview->y(), 0.001);
    harness.imageReview.updateCursorPixel(2, 35, 30);
    EXPECT_EQ(harness.imageReview.cursorPixel().value(QStringLiteral("r")).toInt(), 70);
    EXPECT_EQ(harness.imageReview.cursorPixel().value(QStringLiteral("g")).toInt(), 90);
    const QString evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("image-pixel-grid-800.png"))));
    }
    harness.imageReview.setZoom(7.9);
    ASSERT_TRUE(harness.waitUntil([&] { return !grid->property("active").toBool(); }));
}

TEST(MainQmlContractTests, ImageSingleCrosshairFollowsPixelsAndHidesOutside) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->resize(960, 640);
    harness.window->show();
    QImage image(80, 60, QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            image.setPixelColor(x, y, QColor(x, y, 180));
        }
    }
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(image, QStringLiteral("single.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settleAnimations();
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const viewport = harness.root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    auto* const preview = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    auto* const crosshair =
        harness.root->findChild<QQuickItem*>(QStringLiteral("syncedCrosshair-2"));
    auto* const coordinates =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCrosshairCoordinateText-2"));
    auto* const vertical =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCrosshairVertical-2"));
    auto* const horizontal =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCrosshairHorizontal-2"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(preview, nullptr);
    ASSERT_NE(crosshair, nullptr);
    ASSERT_NE(coordinates, nullptr);
    ASSERT_NE(vertical, nullptr);
    ASSERT_NE(horizontal, nullptr);
    ASSERT_TRUE(harness.waitUntil(
        [&] { return preview->property("sourceSize").toSize() == QSize(80, 60); }));
    static_cast<void>(harness.window->grabWindow());
    auto* const statusBar = harness.root->findChild<QQuickItem*>(QStringLiteral("imageStatusBar"));
    ASSERT_NE(statusBar, nullptr);
    const qreal statusHeightBeforeSample = statusBar->height();
    const qreal scale = preview->width() / 80.0;
    const QPointF position{preview->x() + 35.75 * scale, preview->y() + 30.75 * scale};
    sendMouseMove(*harness.window, viewport->mapToScene(position));
    ASSERT_TRUE(harness.waitUntil([&] { return crosshair->isVisible(); }));
    EXPECT_TRUE(coordinates->isVisible());
    EXPECT_EQ(statusBar->height(), statusHeightBeforeSample)
        << "hovering must not resize the image underneath the pointer";
    const QVariantMap hover = workspace->property("hoverPoint").toMap();
    EXPECT_EQ(hover.value(QStringLiteral("imgX")).toInt(), 35);
    EXPECT_EQ(hover.value(QStringLiteral("imgY")).toInt(), 30);
    EXPECT_EQ(coordinates->property("text").toString(), QStringLiteral("35, 30"));
    EXPECT_EQ(harness.imageReview.cursorPixel().value(QStringLiteral("r")).toInt(), 35);
    EXPECT_EQ(harness.imageReview.cursorPixel().value(QStringLiteral("g")).toInt(), 30);
    EXPECT_NEAR(crosshair->property("targetX").toReal(), position.x(), 0.01);
    EXPECT_NEAR(crosshair->property("targetY").toReal(), position.y(), 0.01);
    EXPECT_NEAR(vertical->y(), preview->y(), 0.01);
    EXPECT_NEAR(vertical->height(), preview->height(), 0.01);
    EXPECT_NEAR(horizontal->x(), preview->x(), 0.01);
    EXPECT_NEAR(horizontal->width(), preview->width(), 0.01);

    // No new pointer event: a zoom/pan moves different pixels underneath the same cursor.
    harness.imageReview.setZoom(2);
    harness.imageReview.panBy(0.04, -0.03);
    harness.settleAnimations();
    const qreal zoomedScale = preview->width() / 80.0;
    const int zoomedX = qFloor((position.x() - preview->x()) / zoomedScale);
    const int zoomedY = qFloor((position.y() - preview->y()) / zoomedScale);
    EXPECT_EQ(workspace->property("hoverPoint").toMap().value(QStringLiteral("imgX")).toInt(),
              zoomedX);
    EXPECT_EQ(workspace->property("hoverPoint").toMap().value(QStringLiteral("imgY")).toInt(),
              zoomedY);
    EXPECT_NEAR(crosshair->property("targetX").toReal(), position.x(), 0.01);
    EXPECT_NEAR(crosshair->property("targetY").toReal(), position.y(), 0.01);
    EXPECT_EQ(coordinates->property("text").toString(),
              QStringLiteral("%1, %2").arg(zoomedX).arg(zoomedY));
    EXPECT_NEAR(vertical->y(), qMax(0.0, preview->y()), 0.01);
    EXPECT_NEAR(vertical->height(),
                qMin(viewport->height(), preview->y() + preview->height()) - vertical->y(),
                0.01);
    EXPECT_NEAR(horizontal->width(),
                qMin(viewport->width(), preview->x() + preview->width()) - horizontal->x(),
                0.01);

    // A smaller image panned partly off-screen must stop both hairlines at its visible edge.
    harness.imageReview.resetView();
    harness.imageReview.setZoom(0.8);
    harness.imageReview.panBy(-0.4, -0.4);
    harness.settleAnimations();
    static_cast<void>(harness.window->grabWindow());
    sendMouseMove(*harness.window,
                  viewport->mapToScene(QPointF{(preview->x() + preview->width()) / 2,
                                               (preview->y() + preview->height()) / 2}));
    harness.settle();
    EXPECT_TRUE(crosshair->isVisible());
    EXPECT_NEAR(vertical->height(),
                qMin(viewport->height(), preview->y() + preview->height()) -
                    qMax(0.0, preview->y()),
                0.01);
    EXPECT_NEAR(horizontal->width(),
                qMin(viewport->width(), preview->x() + preview->width()) - qMax(0.0, preview->x()),
                0.01);

    harness.imageReview.resetView();
    harness.settleAnimations();
    sendMouseMove(*harness.window, viewport->mapToScene(position));
    harness.settle();
    const QString evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        harness.root->setProperty("intentMessage", QString{});
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("single-image-crosshair.png"))));
    }
    ASSERT_GT(preview->x(), 2.0);
    sendMouseMove(*harness.window, viewport->mapToScene(QPointF{preview->x() / 2, position.y()}));
    harness.settle();
    EXPECT_FALSE(crosshair->isVisible());
    EXPECT_TRUE(workspace->property("hoverPoint").isNull());
    EXPECT_TRUE(harness.imageReview.cursorPixel().isEmpty());

    sendMouseMove(*harness.window,
                  viewport->mapToScene(QPointF{preview->x() + 79.75 * scale, position.y()}));
    harness.settle();
    EXPECT_TRUE(crosshair->isVisible());
    EXPECT_EQ(workspace->property("hoverPoint").toMap().value(QStringLiteral("imgX")).toInt(), 79);
    sendMouseMove(*harness.window,
                  viewport->mapToScene(QPointF{preview->x() + 80.25 * scale, position.y()}));
    harness.settle();
    EXPECT_FALSE(crosshair->isVisible());
    EXPECT_TRUE(harness.imageReview.cursorPixel().isEmpty());

    // Manual A/B uses the side actually displayed; side-by-side keeps normalized linkage,
    // with the coordinate tag expressed in each image's own pixel dimensions.
    QImage secondary(40, 30, QImage::Format_ARGB32);
    secondary.fill(QColor(111, 112, 113));
    ASSERT_TRUE(harness.imageReview.openPairImages(
        image, QStringLiteral("a.png"), secondary, QStringLiteral("b.png")));
    workspace->setProperty("singleViewShowSecondary", true);
    harness.settleAnimations();
    static_cast<void>(harness.window->grabWindow());
    const qreal secondaryScale = preview->width() / 40.0;
    sendMouseMove(*harness.window,
                  viewport->mapToScene(QPointF{preview->x() + 20.75 * secondaryScale,
                                               preview->y() + 15.75 * secondaryScale}));
    harness.settle();
    EXPECT_TRUE(crosshair->isVisible());
    EXPECT_EQ(coordinates->property("text").toString(), QStringLiteral("20, 15"));
    EXPECT_EQ(harness.imageReview.cursorPixel().value(QStringLiteral("r")).toInt(), 111);
    harness.imageReview.setCompareMode(1);
    harness.settleAnimations();
    static_cast<void>(harness.window->grabWindow());
    const qreal pairedScale = preview->width() / 80.0;
    sendMouseMove(*harness.window,
                  viewport->mapToScene(QPointF{preview->x() + 35.75 * pairedScale,
                                               preview->y() + 30.75 * pairedScale}));
    harness.settle();
    auto* const syncedCoordinates =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCrosshairCoordinateText-3"));
    ASSERT_NE(syncedCoordinates, nullptr);
    EXPECT_TRUE(crosshair->isVisible());
    EXPECT_TRUE(syncedCoordinates->isVisible());
    EXPECT_EQ(syncedCoordinates->property("text").toString(), QStringLiteral("17, 15"));
}

TEST(MainQmlContractTests, ImageSingleCrosshairTracksTheCroppedWorkingCopy) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->resize(960, 640);
    harness.window->show();
    QImage image(80, 60, QImage::Format_ARGB32);
    image.fill(QColor(180, 40, 60));
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(image, QStringLiteral("crop.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settleAnimations();
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const viewport = harness.root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    auto* const preview = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    auto* const crosshair =
        harness.root->findChild<QQuickItem*>(QStringLiteral("syncedCrosshair-2"));
    auto* const coordinates =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCrosshairCoordinateText-2"));
    auto* const readout =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imagePixelReadoutCoordinate"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(preview, nullptr);
    ASSERT_NE(crosshair, nullptr);
    ASSERT_NE(coordinates, nullptr);
    ASSERT_NE(readout, nullptr);
    ASSERT_TRUE(harness.imageEdit.beginSession(2, QStringLiteral("crop.png"), QUrl{}));
    ASSERT_TRUE(harness.imageEdit.cropToImageRect(10, 8, 60, 40));
    harness.settleAnimations();
    ASSERT_TRUE(harness.waitUntil(
        [&] { return preview->property("sourceSize").toSize() == QSize(60, 40); }));
    static_cast<void>(harness.window->grabWindow());
    const qreal scale = preview->width() / 60.0;
    const QPointF start{preview->x() + 7.25 * scale, preview->y() + 6.25 * scale};
    const QPointF end{preview->x() + 40.25 * scale, preview->y() + 30.25 * scale};
    // A press also locates the crosshair, even before a move event is delivered.
    sendMousePress(*harness.window, viewport->mapToScene(start));
    harness.settle();
    EXPECT_TRUE(crosshair->isVisible());
    EXPECT_EQ(coordinates->property("text").toString(), QStringLiteral("7, 6"));
    const QPointF dragPosition = viewport->mapToScene(end);
    QMouseEvent drag{QEvent::MouseMove,
                     dragPosition,
                     harness.window->mapToGlobal(dragPosition.toPoint()),
                     Qt::NoButton,
                     Qt::LeftButton,
                     Qt::NoModifier};
    QCoreApplication::sendEvent(harness.window, &drag);
    harness.settle();
    EXPECT_TRUE(crosshair->isVisible());
    EXPECT_EQ(coordinates->property("text").toString(), QStringLiteral("40, 30"));
    const QVariantMap selection = workspace->property("cropSelection").toMap();
    EXPECT_EQ(selection.value(QStringLiteral("x")).toInt(), 7);
    EXPECT_EQ(selection.value(QStringLiteral("y")).toInt(), 6);
    EXPECT_EQ(selection.value(QStringLiteral("width")).toInt(), 33);
    EXPECT_EQ(selection.value(QStringLiteral("height")).toInt(), 24);
    EXPECT_TRUE(harness.imageReview.cursorPixel().isEmpty());
    EXPECT_EQ(readout->property("text").toString(), QStringLiteral("编辑副本 · 像素 (40, 30)"));
    sendMouseRelease(*harness.window, viewport->mapToScene(end));
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "applyCropSelection"));
    harness.settleAnimations();
    EXPECT_EQ(harness.imageEdit.editedImage().size(), QSize(33, 24));
    static_cast<void>(harness.window->grabWindow());
    const qreal nextScale = preview->width() / 33.0;
    const QPointF position{preview->x() + 13.25 * nextScale, preview->y() + 10.25 * nextScale};
    sendMouseMove(*harness.window, viewport->mapToScene(position));
    harness.settle();
    EXPECT_TRUE(crosshair->isVisible());
    EXPECT_EQ(coordinates->property("text").toString(), QStringLiteral("13, 10"));
    EXPECT_EQ(readout->property("text").toString(), QStringLiteral("编辑副本 · 像素 (13, 10)"));
    const QString evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        harness.root->setProperty("intentMessage", QString{});
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("crop-crosshair.png"))));
    }
    ASSERT_TRUE(harness.imageEdit.rotateImage(1));
    harness.settleAnimations();
    ASSERT_EQ(preview->property("sourceSize").toSize(), QSize(24, 33));
    const qreal rotatedScale = preview->width() / 24.0;
    const int rotatedX = qFloor((position.x() - preview->x()) / rotatedScale);
    const int rotatedY = qFloor((position.y() - preview->y()) / rotatedScale);
    EXPECT_EQ(coordinates->property("text").toString(),
              QStringLiteral("%1, %2").arg(rotatedX).arg(rotatedY));
    EXPECT_NEAR(crosshair->property("targetX").toReal(), position.x(), 0.01);
    EXPECT_NEAR(crosshair->property("targetY").toReal(), position.y(), 0.01);
    EXPECT_TRUE(harness.imageReview.cursorPixel().isEmpty());
    ASSERT_TRUE(harness.imageEdit.undo());
    harness.settleAnimations();
    EXPECT_EQ(coordinates->property("text").toString(), QStringLiteral("13, 10"));
}

TEST(MainQmlContractTests, ImageWorkspaceSyncedCrosshairExistsInSideBySide) {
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

    harness.imageReview.setCompareMode(1); // SideBySide
    harness.settle();

    auto* const crosshair2 =
        harness.root->findChild<QQuickItem*>(QStringLiteral("syncedCrosshair-2"));
    ASSERT_NE(crosshair2, nullptr);

    auto* const crosshair3 =
        harness.root->findChild<QQuickItem*>(QStringLiteral("syncedCrosshair-3"));
    ASSERT_NE(crosshair3, nullptr);
}

TEST(MainQmlContractTests, TimelineUncachedHoverShowsTimecodePillAndGuide) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const tracks = harness.root->findChild<QQuickItem*>(QStringLiteral("timelineSlider"));
    ASSERT_NE(tracks, nullptr);

    auto* const popup =
        harness.root->findChild<QQuickItem*>(QStringLiteral("timelineThumbnailPopup"));
    ASSERT_NE(popup, nullptr);

    auto* const hoverGuide =
        harness.root->findChild<QQuickItem*>(QStringLiteral("timelineHoverGuide"));
    ASSERT_NE(hoverGuide, nullptr);

    // Initial state: mouse not hovering timeline, popup and hover guide are not active/visible.
    EXPECT_FALSE(popup->isVisible());
    EXPECT_FALSE(hoverGuide->isVisible());

    // Hover over frame 50 (uncached preview).
    tracks->setProperty("hoverFrame", 50);
    QMetaObject::invokeMethod(tracks, "previewRequested", Q_ARG(int, 50));
    harness.settle();

    // With our dual-mode implementation, even uncached frames display the compact timecode pill.
    // VP-L: the popup waits for a resting pointer, so mark the dwell as elapsed the way a pause
    // would; the dwell timing itself is pinned by the QML suite's resting-pointer case.
    popup->setProperty("dwellElapsed", true);
    harness.settle();
    EXPECT_TRUE(popup->isVisible());
    EXPECT_FALSE(popup->property("hasThumbnail").toBool());
    EXPECT_TRUE(hoverGuide->isVisible());

    auto* const timecodeText = popup->findChild<QObject*>(QStringLiteral("previewTimecodeText"));
    ASSERT_NE(timecodeText, nullptr);
    EXPECT_TRUE(timecodeText->property("text").toString().contains(QStringLiteral("第 51 帧")));

    // When mouse exits the timeline, hover frame resets and popup hides.
    tracks->setProperty("hoverFrame", -1);
    harness.settle();
    EXPECT_FALSE(popup->isVisible());
    EXPECT_FALSE(hoverGuide->isVisible());
}

TEST(MainQmlContractTests, TimelineDecodedHoverReplacesTheNeighbourImageAndItsCaption) {
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString samplePath = directory.filePath(QStringLiteral("sample.png"));
    QImage sample{100, 50, QImage::Format_RGB32};
    const QColor sampleColor{180, 100, 30};
    sample.fill(sampleColor);
    ASSERT_TRUE(sample.save(samplePath));

    WorkspaceHarness harness;
    harness.withPreviewThumbnails = true;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(
        harness.snapshot, {"source-a.mp4", "reference-b.mp4"}, rate.value(), 240, 8'000'000, 1U));
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.controller->refreshProjection();
    ASSERT_EQ(harness.controller->canonicalSourceIndex(), 0);
    ASSERT_EQ(harness.controller->referenceSourceIndex(), 1);
    constexpr int kTarget = 51;
    ASSERT_TRUE(harness.shell->setRangeIn(kTarget, 1.7));
    harness.engine.rootContext()->setContextProperty(QStringLiteral("dvsTestScreenWidth"), 800);
    harness.engine.rootContext()->setContextProperty(QStringLiteral("dvsTestScreenHeight"), 480);
    harness.window->show();
    harness.settleAnimations();
    ASSERT_EQ(harness.window->size(), QSize(800, 480));
    auto* const tracks = harness.root->findChild<QQuickItem*>(QStringLiteral("timelineSlider"));
    auto* const cache = harness.root->findChild<QObject*>(QStringLiteral("timelineThumbnailCache"));
    auto* const popup =
        harness.root->findChild<QQuickItem*>(QStringLiteral("timelineThumbnailPopup"));
    ASSERT_NE(tracks, nullptr);
    ASSERT_NE(cache, nullptr);
    ASSERT_NE(popup, nullptr);
    const auto sampleUrl = QUrl::fromLocalFile(samplePath);
    ASSERT_TRUE(cache->setProperty("urls", QVariantMap{{QStringLiteral("50"), sampleUrl}}));
    const auto point =
        tracks->mapToScene({tracks->width() * kTarget / 239.0, tracks->height() / 2});
    QTest::mouseMove(harness.window, point.toPoint());
    ASSERT_TRUE(harness.waitUntil([&] { return popup->isVisible(); }));
    ASSERT_EQ(tracks->property("hoverFrame").toInt(), kTarget);

    auto* const badge = popup->findChild<QQuickItem*>(QStringLiteral("previewApproximateBadge"));
    auto* const title = popup->findChild<QQuickItem*>(QStringLiteral("previewTimecodeText"));
    auto* const marker =
        popup->findChild<QQuickItem*>(QStringLiteral("previewComparisonStateText"));
    auto* const source =
        popup->findChild<QQuickItem*>(QStringLiteral("previewThumbnailSourceLabel"));
    ASSERT_NE(badge, nullptr);
    ASSERT_NE(title, nullptr);
    ASSERT_NE(marker, nullptr);
    ASSERT_NE(source, nullptr);
    EXPECT_TRUE(source->isVisible());
    EXPECT_EQ(source->property("text").toString(), QStringLiteral("视口取样"));
    EXPECT_EQ(popup->property("thumbnailSource").toUrl(), sampleUrl);
    EXPECT_EQ(popup->property("sampleFrame").toInt(), 50);
    EXPECT_TRUE(popup->property("isApproximate").toBool());
    EXPECT_TRUE(badge->isVisible());
    EXPECT_TRUE(badge->property("text").toString().contains(QStringLiteral("第 51 帧")));
    const auto hoverTitle = title->property("text").toString();
    EXPECT_TRUE(hoverTitle.contains(harness.controller->timecodeForFrame(kTarget, false)));
    EXPECT_TRUE(hoverTitle.contains(QStringLiteral("第 52 帧")));
    EXPECT_TRUE(marker->isVisible());
    EXPECT_TRUE(marker->property("text").toString().contains(QStringLiteral("区间起点标记")));
    const auto evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    const auto verifyPicture = [&](const QColor& expected, const QString& filename) {
        for (auto* label : {title, marker, source, badge}) {
            if (label->isVisible()) {
                EXPECT_TRUE(popup->boundingRect().contains(
                    label->mapRectToItem(popup, label->boundingRect())))
                    << label->objectName().toStdString();
            }
        }
        const QPointF middle = popup->mapToScene({popup->width() / 2, 36});
        QImage scene;
        ASSERT_TRUE(harness.waitUntil([&] {
            scene = harness.window->grabWindow();
            const QPoint pixel = (middle * scene.devicePixelRatio()).toPoint();
            return scene.rect().contains(pixel) && scene.pixelColor(pixel) == expected;
        }));
        if (!evidence.isEmpty()) {
            ASSERT_TRUE(QDir().mkpath(evidence));
            EXPECT_TRUE(scene.save(QDir(evidence).filePath(filename)));
        }
    };
    verifyPicture(sampleColor, QStringLiteral("timeline-preview-neighbour.png"));

    ASSERT_TRUE(harness.previewThumbnailsStub->setProperty("framesReady", QVariantList{kTarget}));
    ASSERT_TRUE(harness.waitUntil([&] {
        return popup->property("thumbnailSource").toUrl().host() ==
               QStringLiteral("nearby-strip-test");
    }));
    verifyPicture(QColor(64, 96, 128), QStringLiteral("timeline-preview-exact.png"));
    EXPECT_EQ(popup->property("sampleFrame").toInt(), kTarget);
    EXPECT_FALSE(popup->property("isApproximate").toBool());
    EXPECT_FALSE(badge->isVisible());
    EXPECT_EQ(title->property("text").toString(), hoverTitle);
    EXPECT_TRUE(marker->isVisible());
    EXPECT_TRUE(marker->property("text").toString().contains(QStringLiteral("时间线")));
    EXPECT_TRUE(source->isVisible());
    EXPECT_EQ(source->property("text").toString(), QStringLiteral("主源 A"));
    ASSERT_TRUE(
        installValidatedVideoSet(harness.snapshot, {"source-a.mp4"}, rate.value(), 240, 8'000'000));
    harness.controller->refreshProjection();
    EXPECT_FALSE(source->isVisible());
}

// VP-01: the timeline's live drag state must reach the shell. timelineDragging used to be a
// property nothing ever assigned, so while the pointer scrubbed the timeline the playhead, the
// frame counter and the "release to seek" hint all stayed frozen on the last committed frame.
TEST(MainQmlContractTests, TimelineScrubDrivesThePlayheadAndTheReadouts) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    const QString pathA = temporaryDirectory.filePath(QStringLiteral("scrub-a.mp4"));
    {
        QFile file{pathA};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("key-source", 10), 0);
    }
    WorkspaceHarness harness;
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot,
                                         {std::filesystem::path{pathA.toStdWString()}},
                                         rate.value(),
                                         120,
                                         400'000));
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const tracks = harness.root->findChild<QQuickItem*>(QStringLiteral("timelineSlider"));
    ASSERT_NE(tracks, nullptr);
    EXPECT_FALSE(harness.root->property("timelineDragging").toBool());
    auto* const transport = harness.root->findChild<QQuickItem*>(QStringLiteral("transport"));
    ASSERT_NE(transport, nullptr);
    auto* const wide = transport->findChild<QQuickItem*>(QStringLiteral("transportFrameReadout"));
    auto* const compact = transport->findChild<QQuickItem*>(QStringLiteral("frameCounterText"));
    ASSERT_NE(wide, nullptr);
    ASSERT_NE(compact, nullptr);
    ASSERT_TRUE(transport->setProperty("compactChrome", false));
    harness.settle();
    const auto trackStart = [&] { return tracks->mapToScene(QPointF()).x(); };
    const qreal restingStart = trackStart();

    // The transport bridges the timeline's own drag state (the real pointer path is covered by
    // ui.player_osc's press/release cases); the shell binding is what was missing.
    tracks->setProperty("dragging", true);
    harness.settle();
    EXPECT_TRUE(harness.root->property("timelineDragging").toBool())
        << "a live scrub must reach the shell";

    // A preview request while scrubbing moves the playhead and arms the release hint.
    ASSERT_TRUE(QMetaObject::invokeMethod(tracks, "previewRequested", Q_ARG(int, 40)));
    harness.settle();
    const int totalFrames = harness.root->property("totalFrames").toInt();
    ASSERT_GT(totalFrames, 1);
    EXPECT_NEAR(harness.root->property("timelineProgress").toReal(),
                40.0 / static_cast<double>(totalFrames - 1),
                1e-6)
        << "the playhead must follow the preview frame while scrubbing";
    EXPECT_TRUE(harness.root->property("frameText").toString().contains(QStringLiteral("松开跳转")))
        << "the release-to-seek hint must show while scrubbing";

    // The transport reads the preview frame and its timecode during the drag...
    EXPECT_EQ(transport->property("currentFrame").toInt(), 40);
    EXPECT_EQ(harness.root->property("currentFrame").toInt(), 41);
    EXPECT_TRUE(wide->isVisible());
    EXPECT_EQ(wide->property("text").toString(), QStringLiteral("预览第 41 帧"));
    EXPECT_NEAR(trackStart(), restingStart, 0.5);
    const QString evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidence.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidence));
        const QImage image = harness.window->grabWindow();
        ASSERT_FALSE(image.isNull());
        EXPECT_TRUE(image.save(QDir(evidence).filePath(QStringLiteral("timeline-scrub.png"))));
    }
    ASSERT_TRUE(transport->setProperty("compactChrome", true));
    harness.settle();
    EXPECT_TRUE(compact->isVisible());
    EXPECT_EQ(compact->property("text").toString(), QStringLiteral("预览第 41 / 120 帧"));

    // ...and the release hands everything back to the committed frame.
    tracks->setProperty("dragging", false);
    harness.settle();
    EXPECT_FALSE(harness.root->property("timelineDragging").toBool());
    EXPECT_EQ(transport->property("currentFrame").toInt(), 41);
    EXPECT_EQ(wide->property("text").toString(), QStringLiteral("第 42 帧"));
    EXPECT_EQ(compact->property("text").toString(), QStringLiteral("第 42 / 120 帧"));
}

TEST(MainQmlContractTests, ImmersiveModeBottomEdgeWakesOverlayOsc) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    auto* const transport = harness.root->findChild<QQuickItem*>(QStringLiteral("transport"));
    ASSERT_NE(transport, nullptr);
    EXPECT_TRUE(transport->isVisible());

    // Enter immersive mode by hiding chrome.
    harness.shell->setChromeVisible(false);
    harness.settle();
    EXPECT_FALSE(harness.root->property("chromeVisible").toBool());
    EXPECT_FALSE(transport->isVisible());

    auto* const wakeStrip =
        harness.root->findChild<QQuickItem*>(QStringLiteral("immersiveWakeStrip"));
    ASSERT_NE(wakeStrip, nullptr);
    EXPECT_TRUE(wakeStrip->isVisible());

    auto* const hud = harness.root->findChild<QQuickItem*>(QStringLiteral("immersiveReviewHud"));
    ASSERT_NE(hud, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(),
                                          "showImmersiveHud",
                                          Q_ARG(QVariant, QVariant{QStringLiteral("播放中")})));
    ASSERT_TRUE(hud->isVisible());
    const auto hudBottom = [&] { return hud->mapToScene(QPointF(0, hud->height())).y(); };
    const qreal restingBottom = hudBottom();

    // Trigger edge wake.
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "revealImmersiveOsc"));
    harness.settle();
    EXPECT_TRUE(harness.root->property("immersiveOscRevealed").toBool());
    EXPECT_TRUE(transport->isVisible());
    EXPECT_EQ(harness.root->property("oscState").toInt(), 1);
    EXPECT_LE(hudBottom(), transport->mapToScene(QPointF()).y() - 7.0);

    // After resetting revealed state, transport hides again.
    harness.root->setProperty("immersiveOscRevealed", false);
    harness.settle();
    EXPECT_FALSE(transport->isVisible());
    EXPECT_EQ(harness.root->property("oscState").toInt(), 2);
    EXPECT_NEAR(hudBottom(), restingBottom, 1.0);
}

TEST(MainQmlContractTests, HighBitDepthAlphaIsVisibleInPixelReadout) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();
    // The image workspace is instantiated on first activation, and this test inspects the
    // pixel readout before and after an image opens, so activate the workspace up front.
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();
    auto* workspace = harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    // The readout is now a structured block: the coordinate is its own fixed-width field
    // and the high-depth detail is a separate labelled line, so the test reads the fields
    // it names instead of one elided sentence.
    auto* readout = harness.root->findChild<QQuickItem*>(QStringLiteral("imagePixelReadoutNative"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(readout, nullptr);
    struct LoaderReset final {
        ~LoaderReset() {
            ImageReviewController::setProcessStillImageLoader({});
        }
    } reset;
    ImageReviewController::setProcessStillImageLoader([](const QByteArray&,
                                                         QImage* image,
                                                         QImage* native,
                                                         StillImageSourceInfo* info,
                                                         std::string*) {
        *image = QImage(1, 1, QImage::Format_ARGB32);
        image->fill(QColor(0, 0, 0, 128));
        *native = QImage(1, 1, QImage::Format_RGBA64);
        *reinterpret_cast<QRgba64*>(native->bits()) = qRgba64(0, 0, 0, 32768);
        info->bitDepth = 16;
        info->hasAlpha = true;
        info->channels = 4;
        info->sourceFormat = QStringLiteral("rgba64le");
        info->displayConverted = true;
        return true;
    });
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const auto path = directory.filePath(QStringLiteral("deep.png"));
    QImage input(1, 1, QImage::Format_ARGB32);
    input.fill(Qt::transparent);
    ASSERT_TRUE(input.save(path));
    ASSERT_TRUE(harness.imageReview.openPrimary(QUrl::fromLocalFile(path)));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();
    harness.imageReview.updateCursorPixel(ImageReviewController::PrimarySlot, 0, 0);
    harness.settle();
    const auto text = readout->property("text").toString();
    EXPECT_TRUE(text.contains(QStringLiteral("A 32768"))) << text.toStdString();
    EXPECT_TRUE(text.contains(QStringLiteral("50.0008%"))) << text.toStdString();
    // Evidence for the structured two-line readout at the 960px floor: the shot shows the
    // coordinate, the hex value, the alpha percentage and the high-depth detail laid out as
    // their own fields instead of one elided sentence.
    const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        harness.settleAnimations();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("high-depth-alpha.png"))));
        // The same readout in the normalized-float form, so the layout claim covers both.
        harness.imageReview.setNumericFormat(ImageReviewController::NormalizedFloat);
        harness.settle();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("high-depth-alpha-float.png"))));
        harness.imageReview.setNumericFormat(ImageReviewController::IntegerCodeValues);
    }
}

TEST(MainQmlContractTests, ImageWorkspaceAlphaAndBackgroundSelectionContract) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    // Create an image pair with alpha transparency.
    QImage primary(64, 64, QImage::Format_ARGB32);
    primary.fill(QColor(255, 0, 0, 128));
    QImage secondary(64, 64, QImage::Format_ARGB32);
    secondary.fill(QColor(0, 255, 0, 200));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("primary_with_alpha"),
                                                   std::move(secondary),
                                                   QStringLiteral("secondary_with_alpha")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const imageWorkspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(imageWorkspace, nullptr);

    // Initial state: viewMode = 0 (RgbaView), backgroundMode = 1 (neutral checkerboard —
    // the default, so the content area never tints color judgment of translucent pixels).
    EXPECT_EQ(harness.imageReview.viewMode(), 0);
    EXPECT_EQ(imageWorkspace->property("backgroundMode").toInt(), 1);

    auto* const alphaBadge =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageAlphaObservationBadge"));
    ASSERT_NE(alphaBadge, nullptr);
    EXPECT_FALSE(alphaBadge->isVisible());

    // Evidence capture for the visible default-background change (same env-gated pattern
    // as the high-depth alpha and fade-mode shots): the default state renders the neutral
    // checkerboard behind the translucent pair, with no observation badge.
    const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("image-default-checkerboard.png"))));
    }

    // Give focus to imageWorkspace so keyboard events reach it.
    imageWorkspace->forceActiveFocus();
    harness.settle();

    // Press 'A' to toggle Alpha Gray view.
    sendKey(*harness.window, Qt::Key_A);
    harness.settle();
    EXPECT_EQ(harness.imageReview.viewMode(), 1);
    EXPECT_TRUE(alphaBadge->isVisible());

    // Press 'A' again to toggle back to RGBA.
    sendKey(*harness.window, Qt::Key_A);
    harness.settle();
    EXPECT_EQ(harness.imageReview.viewMode(), 0);
    EXPECT_FALSE(alphaBadge->isVisible());

    // Press 'O' to toggle RGB Opaque view.
    sendKey(*harness.window, Qt::Key_O);
    harness.settle();
    EXPECT_EQ(harness.imageReview.viewMode(), 2);
    EXPECT_TRUE(alphaBadge->isVisible());

    // Press 'O' again to toggle back to RGBA.
    sendKey(*harness.window, Qt::Key_O);
    harness.settle();
    EXPECT_EQ(harness.imageReview.viewMode(), 0);
    EXPECT_FALSE(alphaBadge->isVisible());

    // Background changes through the explicit menu selection. The checkerboard IS the
    // default now, so selecting it explicitly keeps the observation badge hidden.
    auto* const checkerItem =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageBgChecker"));
    ASSERT_NE(checkerItem, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(checkerItem, "triggered"));
    harness.settle();
    EXPECT_EQ(imageWorkspace->property("backgroundMode").toInt(), 1);
    EXPECT_FALSE(alphaBadge->isVisible());

    // The old cycling shortcut no longer changes the selected background.
    sendKey(*harness.window, Qt::Key_B);
    harness.settle();
    EXPECT_EQ(imageWorkspace->property("backgroundMode").toInt(), 1);

    auto* const blackItem = harness.root->findChild<QQuickItem*>(QStringLiteral("imageBgBlack"));
    ASSERT_NE(blackItem, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(blackItem, "triggered"));
    harness.settle();
    EXPECT_EQ(imageWorkspace->property("backgroundMode").toInt(), 2);
    EXPECT_TRUE(alphaBadge->isVisible());

    auto* const darkItem = harness.root->findChild<QQuickItem*>(QStringLiteral("imageBgDark"));
    ASSERT_NE(darkItem, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(darkItem, "triggered"));
    harness.settle();
    EXPECT_EQ(imageWorkspace->property("backgroundMode").toInt(), 0);
    // Dark is no longer the default, so it counts as an active observation background.
    EXPECT_TRUE(alphaBadge->isVisible());
    // Returning to the default checkerboard hides the badge again.
    imageWorkspace->setProperty("backgroundMode", 1);
    harness.settle();
    EXPECT_FALSE(alphaBadge->isVisible());

    // View-mode menu item toggles: triggering "Alpha Gray" sets viewMode 1, triggering
    // again returns to RGBA (the chip was promoted into the 观察 dropdown menu).
    auto* const alphaGrayItem =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewAlphaGray"));
    ASSERT_NE(alphaGrayItem, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(alphaGrayItem, "triggered"));
    harness.settle();
    EXPECT_EQ(harness.imageReview.viewMode(), 1);
    EXPECT_TRUE(alphaBadge->isVisible());

    ASSERT_TRUE(QMetaObject::invokeMethod(alphaGrayItem, "triggered"));
    harness.settle();
    EXPECT_EQ(harness.imageReview.viewMode(), 0);
    EXPECT_FALSE(alphaBadge->isVisible());

    // Reset background to the default (neutral checkerboard).
    imageWorkspace->setProperty("backgroundMode", 1);
    harness.settle();
    EXPECT_FALSE(alphaBadge->isVisible());

    // Verify shortcut help has imagePreset set when in image workspace.
    auto* const shortcutHelp =
        harness.root->findChild<QObject*>(QStringLiteral("shortcutHelpOverlay"));
    ASSERT_NE(shortcutHelp, nullptr);
    EXPECT_TRUE(shortcutHelp->property("imagePreset").toBool());
}

} // namespace dvs::ui
