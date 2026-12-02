#include "MainQmlContractHarness.h"

namespace dvs::ui {

// UX-13 S2: the compact tier (window height <= 640) collapses the image command panel to a
// single band in the viewing state and a chips+tools line plus params plate while editing;
// the wide layout keeps its two bands and acts as the zero-regression witness in the same
// run. UX-19/UX-01 fixtures are untouched - their contracts run at the wide window.
TEST(MainQmlContractTests, ImageCommandPanelCompactTierCollapsesToBands) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> videoPaths;
    for (const char name : {'a', 'b', 'c'}) {
        videoPaths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"evidence-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(videoPaths.back().wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("evidence-source-bytes", 10), 0);
    }
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);

    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, videoPaths, rate.value(), 120, 400'000));
    harness.snapshot->sessionState = domain::SessionState::kReady;
    harness.snapshot->playbackState = domain::PlaybackState::kPaused;
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage imageA(320, 240, QImage::Format_ARGB32);
    QImage imageB(320, 240, QImage::Format_ARGB32);
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 320; ++x) {
            imageA.setPixelColor(x, y, QColor(x % 256, (x / 2) % 256, y % 256, 255));
            imageB.setPixelColor(x, y, QColor((x + 12) % 256, (x / 2) % 256, (y + 5) % 256, 255));
        }
    }
    ASSERT_TRUE(harness.imageReview.openPairImages(
        imageA, QStringLiteral("compact-a.png"), imageB, QStringLiteral("compact-b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const panel = harness.root->findChild<QQuickItem*>(QStringLiteral("imageCommandPanel"));
    ASSERT_NE(panel, nullptr);
    // Main.qml re-names the workspace root (imageWorkspaceRoot) and hosts it in a loader; the
    // tier switch lives on that root.
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(workspace, nullptr);

    // Wide window: the two-band layout is the zero-regression witness.
    harness.window->resize(1440, 900);
    harness.settle();
    harness.settleAnimations();
    EXPECT_FALSE(workspace->property("compactChrome").toBool())
        << "the wide window must stay outside the compact tier";
    const double wideHeight = panel->height();
    EXPECT_GT(wideHeight, 60.0) << wideHeight;

    // Compact tier, viewing state: one command band plus the source identity strip, with
    // the identity chips, the mode row and the on-demand menu all alive in it. The tier
    // threshold is 680 (window minimum + frame rounding band), so the requested 960x640 -
    // settled 961x641 - sits safely inside it. Budget: 48 for the merged command band
    // (mode row + folded session flow) + 32 for the always-on source strip (workspace
    // redesign §2/§10.3 - the A/B identity survives the compact tier).
    harness.window->resize(960, 640);
    harness.settle();
    harness.settleAnimations();
    EXPECT_TRUE(workspace->property("compactChrome").toBool())
        << "the window-derived tier switch must be on at a <= 680 window";
    auto* const fileRow = harness.root->findChild<QQuickItem*>(QStringLiteral("imageFileRow"));
    ASSERT_NE(fileRow, nullptr);
    EXPECT_TRUE(fileRow->isVisible());
    auto* const modeRow = harness.root->findChild<QQuickItem*>(QStringLiteral("imageModeRow"));
    ASSERT_NE(modeRow, nullptr);
    EXPECT_TRUE(modeRow->isVisible());
    auto* const moreButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCompactMoreButton"));
    ASSERT_NE(moreButton, nullptr);
    EXPECT_TRUE(moreButton->isVisible());
    // Self-explaining width diagnostics: a wrap in either flow is what pushes the band past
    // its budget, and the two numbers below name the offender directly.
    EXPECT_LE(panel->height(), 80.0)
        << "compact viewing panel height " << panel->height() << "; fileRow content width "
        << fileRow->property("contentWidth").toDouble() << "; modeRow width " << modeRow->width();

    // Compact tier, edit state: the session line plus the fixed short row (workspace
    // redesign §7/§10.2 - the full parameter stack moved into the right panel, which is a
    // closable drawer at this width, so the short row carries the tool name and the
    // confirm/cancel pair), plus the source strip. imageEditParamsRow is that short row.
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "beginImageEdit"));
    harness.settle();
    harness.settleAnimations();
    auto* const paramsRow =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditParamsRow"));
    ASSERT_NE(paramsRow, nullptr);
    EXPECT_TRUE(paramsRow->isVisible());
    EXPECT_LE(panel->height(), 120.0) << "compact editing panel height " << panel->height()
                                      << "; params short row height " << paramsRow->height();

    // Ending the edit inside the tier must restore the single viewing band - the state the
    // zero-regression witness below is measured against.
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "finishImageEdit"));
    harness.settle();
    harness.settleAnimations();
    EXPECT_LE(panel->height(), 80.0) << "compact viewing band must return after finishing the edit";

    // Back to the wide window: the exact two-band viewing height returns.
    harness.window->resize(1440, 900);
    harness.settle();
    harness.settleAnimations();
    EXPECT_FALSE(workspace->property("compactChrome").toBool())
        << "the wide window must stay outside the compact tier";
    EXPECT_DOUBLE_EQ(panel->height(), wideHeight);
}

// UX-13 S3: the compact tier collapses the image status bar to a single hints band (<= 40)
// with the readout tables lifting into the on-demand panel above the bar; the wide layout
// keeps the two-band bar and acts as the zero-regression witness. The resident entries
// (numeric-format toggle, colour copy) and the summary-line warnings stay on the band in
// every state - nothing user-resident is squeezed into a menu.
TEST(MainQmlContractTests, ImageStatusBarCompactTierCollapsesToSingleBand) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> videoPaths;
    for (const char name : {'a', 'b', 'c'}) {
        videoPaths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"evidence-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(videoPaths.back().wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("evidence-source-bytes", 10), 0);
    }
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);

    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, videoPaths, rate.value(), 120, 400'000));
    harness.snapshot->sessionState = domain::SessionState::kReady;
    harness.snapshot->playbackState = domain::PlaybackState::kPaused;
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage imageA(320, 240, QImage::Format_ARGB32);
    QImage imageB(320, 240, QImage::Format_ARGB32);
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 320; ++x) {
            imageA.setPixelColor(x, y, QColor(x % 256, (x / 2) % 256, y % 256, 255));
            imageB.setPixelColor(x, y, QColor((x + 12) % 256, (x / 2) % 256, (y + 5) % 256, 255));
        }
    }
    ASSERT_TRUE(harness.imageReview.openPairImages(
        imageA, QStringLiteral("compact-a.png"), imageB, QStringLiteral("compact-b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("imageStatusBar"));
    ASSERT_NE(bar, nullptr);
    // Main.qml re-names the workspace root (imageWorkspaceRoot); the tier switch lives there.
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(workspace, nullptr);
    auto* const hints = harness.root->findChild<QQuickItem*>(QStringLiteral("imageStatusHints"));
    ASSERT_NE(hints, nullptr);
    auto* const details =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageStatusDetails"));
    ASSERT_NE(details, nullptr);
    auto* const formatButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageNumericFormatButton"));
    ASSERT_NE(formatButton, nullptr);
    auto* const copyButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCopyColorButton"));
    ASSERT_NE(copyButton, nullptr);
    auto* const detailsButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCompactDetailsButton"));
    ASSERT_NE(detailsButton, nullptr);
    auto* const overlayPanel =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCompactDetailsPanel"));
    ASSERT_NE(overlayPanel, nullptr);

    // Wide window: the two-band bar is the zero-regression witness.
    harness.window->resize(1440, 900);
    harness.settle();
    harness.settleAnimations();
    EXPECT_FALSE(workspace->property("compactChrome").toBool())
        << "the wide window must stay outside the compact tier";
    const double wideHeight = bar->height();
    EXPECT_GT(wideHeight, 60.0) << wideHeight;

    // Compact tier: a single band with the resident entries and warnings on it; the tables
    // are folded (details hidden, overlay closed).
    harness.window->resize(960, 640);
    harness.settle();
    harness.settleAnimations();
    EXPECT_TRUE(workspace->property("compactChrome").toBool())
        << "the window-derived tier switch must be on at a <= 680 window";
    EXPECT_LE(bar->height(), 40.0) << "compact status bar height " << bar->height();
    EXPECT_TRUE(hints->isVisible());
    EXPECT_TRUE(formatButton->isVisible()) << "numeric format toggle stays resident";
    EXPECT_TRUE(copyButton->isVisible()) << "colour copy entry stays resident";
    // Compact width discipline (the S2 chip-cap ruling): the dot / three-state signal stays
    // visible, the label elides, the tooltip keeps the full wording.
    EXPECT_LE(formatButton->width(), 90.0)
        << "compact numeric-format cap: " << formatButton->width();
    EXPECT_LE(copyButton->width(), 80.0) << "compact colour-copy cap: " << copyButton->width();
    EXPECT_TRUE(detailsButton->isVisible());
    EXPECT_FALSE(details->isVisible()) << "tables start folded at the compact tier";
    EXPECT_FALSE(overlayPanel->isVisible()) << "details overlay starts closed";

    // Explicit expand: the tables lift into the panel above the bar and the bar keeps its
    // single-band height while the overlay is open. On failure, dump every direct child of
    // the bar and of the hints row (name/visible/position/size) plus the tier state and the
    // details parent, so the 62-vs-40 contributor names itself instead of being guessed at.
    ASSERT_TRUE(QMetaObject::invokeMethod(detailsButton, "clicked"));
    harness.settle();
    harness.settleAnimations();
    EXPECT_TRUE(overlayPanel->isVisible());
    EXPECT_TRUE(details->isVisible()) << "the tables must be readable while expanded";
    QString barChildrenDump;
    for (QQuickItem* const child : bar->childItems()) {
        barChildrenDump += QStringLiteral("\n  bar child '%1' visible=%2 height=%3")
                               .arg(child->objectName(),
                                    child->isVisible() ? QStringLiteral("1") : QStringLiteral("0"),
                                    QString::number(child->height()));
    }
    QString hintsChildrenDump;
    for (QQuickItem* const child : hints->childItems()) {
        if (!child->isVisible() && child->implicitWidth() <= 0)
            continue;
        hintsChildrenDump +=
            QStringLiteral(
                "\n  hint child '%1' visible=%2 x=%3 y=%4 width=%5 height=%6 implicit=%7x%8")
                .arg(child->objectName(),
                     child->isVisible() ? QStringLiteral("1") : QStringLiteral("0"),
                     QString::number(child->x()),
                     QString::number(child->y()),
                     QString::number(child->width()),
                     QString::number(child->height()),
                     QString::number(child->implicitWidth()),
                     QString::number(child->implicitHeight()));
    }
    EXPECT_LE(bar->height(), 40.0)
        << "expanded overlay must not grow the bar: bar=" << bar->height() << "; bar width "
        << bar->width() << "; hints width " << hints->width() << "; hints implicitHeight "
        << hints->implicitHeight()
        << "; compactChrome=" << workspace->property("compactChrome").toBool()
        << "; statusHints height " << hints->height() << "; statusDetails implicitHeight "
        << details->property("implicitHeight").toDouble() << "; details parent '"
        << (details->parentItem() ? details->parentItem()->objectName().toStdString()
                                  : std::string())
        << "';" << barChildrenDump.toStdString() << hintsChildrenDump.toStdString();

    // Collapse again: tables fold, the summary line stays.
    ASSERT_TRUE(QMetaObject::invokeMethod(detailsButton, "clicked"));
    harness.settle();
    harness.settleAnimations();
    EXPECT_FALSE(overlayPanel->isVisible());
    EXPECT_FALSE(details->isVisible());

    // Back to the wide window, still without a probe sample: the exact two-band height
    // returns. (A wide bar grows with a populated readout - pre-existing behaviour, not a
    // tier effect - so the sample is frozen only after this round trip, below.)
    harness.window->resize(1440, 900);
    harness.settle();
    harness.settleAnimations();
    EXPECT_FALSE(workspace->property("compactChrome").toBool())
        << "the wide window must stay outside the compact tier";
    EXPECT_TRUE(details->isVisible());
    EXPECT_FALSE(detailsButton->isVisible());
    EXPECT_DOUBLE_EQ(bar->height(), wideHeight);

    // The panel exists to carry the readout: back in the compact tier, freeze a sample the
    // way the workspace's hover handler does (the offscreen harness cannot drive the mouse
    // into the viewport) and expand. The lifted tables populate without moving the bar; the
    // panel grows upward from its one-way geometry binding and stays clear of the bar.
    harness.window->resize(960, 640);
    harness.settle();
    harness.settleAnimations();
    ASSERT_TRUE(workspace->property("compactChrome").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(detailsButton, "clicked"));
    harness.settle();
    harness.settleAnimations();
    ASSERT_TRUE(overlayPanel->isVisible());
    harness.imageReview.updateCursorPixel(ImageReviewController::DisplayPrimarySlot, 40, 30);
    harness.settle();
    ASSERT_TRUE(
        harness.imageReview.captureProbeSample(ImageReviewController::DisplayPrimarySlot, 40, 30));
    harness.settle();
    // The readout is a Flow inside the details block; a render pass lays it out (the same
    // reason the wide-window hover contract grabs before measuring).
    static_cast<void>(harness.window->grabWindow());
    harness.settle();
    EXPECT_GT(details->property("implicitHeight").toDouble(), 0.0)
        << "the expanded tables must carry the frozen sample";
    EXPECT_GT(overlayPanel->height(), 24.0) << overlayPanel->height();
    EXPECT_LE(bar->height(), 40.0) << "the sample must not grow the compact bar: " << bar->height();
    EXPECT_LE(overlayPanel->y() + overlayPanel->height(), bar->y())
        << "the panel must sit above the bar it was lifted from";
    ASSERT_TRUE(QMetaObject::invokeMethod(detailsButton, "clicked"));
    harness.settle();
    harness.settleAnimations();
    EXPECT_FALSE(overlayPanel->isVisible());
    EXPECT_FALSE(details->isVisible());
}

// UX-14 (docs/engineering/visual-review-backlog.md, "identity rail" session): the task-tab
// strip and the active-source chips share ONE 36 px band above the command bar at every tier,
// tabs on the left and chips closing the band at the window's right edge. Before this the two
// bands were stacked - the tab strip (36) over the source strip (40) - and both were
// left-packed, so each row's right half stood empty while 76 px of height went to two thin
// strips. The command bar below now owns the whole row at both tiers.
//
// What this test still protects (all of it UX-13 S4 behaviour, unchanged): the compact tier
// collapses the chips to letter + status dot with the folded name on the chip's tooltip, keeps
// the four daily mode tasks as two-character labels, and folds the direct-look group, the
// layout submenu, the candidate switch and the exports into the on-demand 更多 menu; every
// folded entry drives the exact signal its wide-row twin drives. The pair-edge button group and
// the hold-to-peek GT entry stay on the row (a menu row cannot be held down). What changed is
// only WHERE the strip lives: it is no longer a second full-width row, so the placement
// assertions below name the rail contract instead of a stacked-row contract.
TEST(MainQmlContractTests, CompactTierCollapsesSourceChipsIntoTheIdentityRail) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    // Self-explaining tier diagnostics (the S4 gate lesson): the failure message names the
    // settled window size and the screen scale, so a tier that refuses to flip points at
    // the platform geometry instead of leaving the reader to guess.
    const auto tierDiagnostics = [&harness] {
        return QStringLiteral("tier diagnostics: window %1x%2 at DPR %3")
            .arg(harness.window->width())
            .arg(harness.window->height())
            .arg(harness.window->devicePixelRatio())
            .toStdString();
    };

    auto* const strip = harness.root->findChild<QQuickItem*>(QStringLiteral("activeSourceStrip"));
    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(strip, nullptr);
    ASSERT_NE(bar, nullptr);
    auto* const wipeButton = findItemByName(bar, QStringLiteral("wipeModeButton"));
    ASSERT_NE(wipeButton, nullptr);

    // Wide witness (1440x900): the identity rail (chips closing it at the right edge) and the
    // command bar underneath owning the full row, with the full 分割线 label.
    EXPECT_FALSE(harness.root->property("compactChrome").toBool()) << tierDiagnostics();
    EXPECT_DOUBLE_EQ(strip->y(), 0.0);
    EXPECT_DOUBLE_EQ(strip->height(), 36.0) << "the identity rail is the minimum bar row";
    EXPECT_DOUBLE_EQ(bar->y(), 36.0) << "the command bar sits directly under the rail";
    EXPECT_DOUBLE_EQ(bar->height(), 40.0);
    EXPECT_DOUBLE_EQ(bar->x(), 0.0);
    EXPECT_DOUBLE_EQ(bar->width(), static_cast<double>(harness.window->width()))
        << "the command bar owns the whole row: it no longer shares it with the chips";
    EXPECT_GT(strip->x(), 0.0) << "the chips close the rail; they do not open it";
    EXPECT_NEAR(strip->x() + strip->width(), harness.window->width(), 1.0)
        << "the strip ends at the rail's right edge";
    EXPECT_TRUE(wipeButton->property("text").toString().contains(QStringLiteral("分割线")));

    // Compact tier (960x640 floor): the same rail contract, only the chip presentation
    // collapses - the command bar still owns the full row, so the folded entries have more
    // room than they had when the strip shared it.
    harness.window->resize(960, 640);
    harness.settle();
    harness.settleAnimations();
    EXPECT_TRUE(harness.root->property("compactChrome").toBool())
        << "the floor-size window must sit inside the compact tier; " << tierDiagnostics();
    EXPECT_DOUBLE_EQ(strip->height(), 36.0) << "the rail does not change height with the tier";
    EXPECT_DOUBLE_EQ(bar->height(), 40.0);
    EXPECT_DOUBLE_EQ(strip->y(), 0.0);
    EXPECT_DOUBLE_EQ(bar->y(), 36.0) << "the command bar sits under the rail, never beside it";
    EXPECT_DOUBLE_EQ(bar->x(), 0.0);
    EXPECT_DOUBLE_EQ(bar->width(), static_cast<double>(harness.window->width()));
    EXPECT_LE(strip->y() + strip->height(), bar->y())
        << "the rail must not overlap the command bar it sits on";
    EXPECT_NEAR(strip->x() + strip->width(), harness.window->width(), 1.0)
        << "the strip still ends at the window's right edge";
    EXPECT_LT(strip->width(), static_cast<double>(harness.window->width()) / 2.0)
        << "the compact strip narrows to its letter+dot chips";
    // S4-2 arithmetic pin: the strip width must be the EXACT value of the component's
    // constant-arithmetic row budget, mirrored term by term from ActiveSourceStrip.qml -
    // compactChipWidth 52, chipSpacing 7, trailingButtonWidth 34, and for this state
    // (three sources, not singleMode, no selection) compactTrailingButtonCount = 1 (the
    // manage button alone: add needs sourceCount < 3, close needs singleMode, remove
    // needs a selection). So compactRowWidth = 48 + 3*(52+7) + (1*34 + (1-1)*7) = 259.
    // This pins the no-render-host discipline itself: the constant formula and the
    // rendered row can never drift apart (corroborated by the s4-after evidence).
    EXPECT_DOUBLE_EQ(strip->width(), 259.0)
        << "compactRowWidth = 48 + 3*(52+7) + (1*34 + (1-1)*7); a drift means the QML row "
        << "budget and the placement algebra diverged";
    // S4-1 single-line form: the last visible trailing control (manage, in this state)
    // must stay inside the narrowed strip - the row budget has to actually cover the
    // controls it is derived from.
    auto* const manageButton = strip->findChild<QQuickItem*>(QStringLiteral("manageSourcesButton"));
    ASSERT_NE(manageButton, nullptr);
    ASSERT_TRUE(manageButton->isVisible());
    const QPointF manageTopLeft = manageButton->mapToItem(strip, QPointF{0.0, 0.0});
    EXPECT_LE(manageTopLeft.x() + manageButton->width(), strip->width())
        << "the last visible trailing control (" << manageTopLeft.x() << "+"
        << manageButton->width() << ") must stay inside the narrowed strip (" << strip->width()
        << ")";

    // The chips collapsed to the letter+dot width and stay inside the narrowed strip.
    auto* const chipA = findItemByName(strip, QStringLiteral("sourceChip-0"));
    ASSERT_NE(chipA, nullptr);
    EXPECT_LE(chipA->width(), 56.0) << "compact chip width: " << chipA->width();
    const QPointF chipTopLeft = chipA->mapToItem(strip, QPointF{0.0, 0.0});
    EXPECT_GE(chipTopLeft.x(), 0.0);
    EXPECT_LE(chipTopLeft.x() + chipA->width(), strip->width())
        << "the collapsed chip must stay inside the narrowed strip";
    // The folded name and role state ride the compact tooltip (D4: long names move into the
    // tooltip; nothing the wide row printed is silently lost). VcsToolTip is a ToolTip
    // (Popup-derived), so it never joins the QQuickItem childItems walk - and the chips are
    // view delegates, which get a visual parent but no QObject parent under the strip, so a
    // strip- or root-scoped findChild cannot see into them at all. The delegate root item is
    // the QObject root of everything created inside the chip, so the lookup starts there.
    auto* const chipTip = chipA->findChild<QObject*>(QStringLiteral("sourceChipCompactTip-0"));
    ASSERT_NE(chipTip, nullptr) << "compact tip candidates: " << [chipItem = chipA] {
        QStringList names;
        const auto chipChildren = chipItem->findChildren<QObject*>();
        for (const auto* candidate : chipChildren)
            if (candidate->objectName().contains(QStringLiteral("Tip")))
                names << candidate->objectName();
        names << QStringLiteral("chip-children=%1").arg(chipChildren.size());
        return names.join(u", ").toStdString();
    }();
    const QString tipText = chipTip->property("text").toString();
    EXPECT_TRUE(tipText.contains(QStringLiteral("A"))) << tipText.toStdString();

    // V02 direct look through the chip body: the plain click path is the wide-row one, and
    // the chip's own highlight carries the focused-source state on the merged row.
    ASSERT_TRUE(QMetaObject::invokeMethod(
        strip, "chipClicked", Q_ARG(QVariant, QVariant::fromValue(chipA))));
    harness.settle();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 0);
    EXPECT_TRUE(chipA->property("isCanvasFocus").toBool());
    // The folded direct-look row mirrors the same shell state and requests Off the same way.
    auto* const compactFocusA =
        harness.root->findChild<QObject*>(QStringLiteral("compactCanvasFocusAItem"));
    ASSERT_NE(compactFocusA, nullptr);
    EXPECT_TRUE(compactFocusA->property("checked").toBool())
        << "the folded 看A row must mirror the canvas focus";
    ASSERT_TRUE(QMetaObject::invokeMethod(compactFocusA, "triggered"));
    harness.settle();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), -1);
    EXPECT_FALSE(compactFocusA->property("checked").toBool());

    // The resident pair-edge group switches the edge through the same edgeRequested
    // signal every pair entry drives. The pair selection travels as
    // SetActiveComparisonPairCommand through the fake port (D07), so it lands the way
    // the TAlternatesTheActualThreeSourcePairWithRealKeys precedent lands it: the
    // submitted pair writes back into the snapshot, succeeded terminals come back for
    // every pending command (so `busy` clears the way the application layer would), and
    // the projection refreshes.
    const auto landSubmittedPairCommand = [&harness]() -> void {
        ASSERT_TRUE(std::holds_alternative<application::SetActiveComparisonPairCommand>(
            harness.submitted.back()))
            << "the pair entry must submit a real pair command, not something else";
        const auto& pairCommand =
            std::get<application::SetActiveComparisonPairCommand>(harness.submitted.back());
        ASSERT_TRUE(pairCommand.pair.has_value());
        auto accepted = std::make_shared<application::SessionSnapshot>(*harness.snapshot);
        accepted->activeComparisonPair = *pairCommand.pair;
        harness.snapshot = accepted;
        for (const application::PlaybackCommand& command : harness.submitted) {
            harness.terminals.push_back(application::CommandTerminal{
                .context = application::commandContext(command),
                .outcome = application::CommandOutcome::Succeeded,
            });
        }
        harness.controller->refreshProjection();
        harness.settle();
    };

    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::Difference);
    harness.settle();
    // The pair-edge group stays ON the merged row in the compact tier (letter captions),
    // and the 更多 menu no longer carries the folded pair rows: neither the old combo nor
    // the folded radio rows exist anywhere in the tree.
    EXPECT_EQ(bar->findChild<QQuickItem*>(QStringLiteral("pairCombo")), nullptr)
        << "the combo was replaced by the resident button group";
    EXPECT_EQ(harness.root->findChild<QObject*>(QStringLiteral("compactPairEdgeItem-1")), nullptr)
        << "the folded pair rows left the 更多 menu with the group going resident";
    QQuickItem* const inlineEdge1 = findItemByName(bar, QStringLiteral("pairEdgeButton-1"));
    ASSERT_NE(inlineEdge1, nullptr);
    EXPECT_TRUE(inlineEdge1->isVisible()) << visibleChainText(inlineEdge1);
    // Inline means inside the merged 40 px band: the button must sit on the single row
    // and inside the bar's own bounds.
    const QPointF inlineEdgeTopLeft = inlineEdge1->mapToItem(bar, QPointF{0.0, 0.0});
    EXPECT_GE(inlineEdgeTopLeft.y(), 0.0);
    EXPECT_LE(inlineEdgeTopLeft.y() + inlineEdge1->height(), bar->height());
    EXPECT_GE(inlineEdgeTopLeft.x(), 0.0);
    EXPECT_LE(inlineEdgeTopLeft.x() + inlineEdge1->width(), bar->width());
    const QString edgeLabel = inlineEdge1->property("text").toString();
    EXPECT_TRUE(edgeLabel.contains(QStringLiteral("↔"))) << edgeLabel.toStdString();
    const int edgeBefore = harness.controller->effectiveDifferenceEdge();
    const std::size_t submittedBeforeEdge = harness.submitted.size();
    ASSERT_TRUE(QMetaObject::invokeMethod(inlineEdge1, "clicked"));
    harness.settle();
    ASSERT_GT(harness.submitted.size(), submittedBeforeEdge)
        << "the inline pair button must submit a real pair command through the port";
    landSubmittedPairCommand();
    EXPECT_NE(harness.controller->effectiveDifferenceEdge(), edgeBefore)
        << "the inline pair button must drive the real edge";
    // A pair click from a two-path task (Difference) switches the pair only: even in the
    // compact tier the mode must not move (V02).
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(),
              static_cast<int>(ComparisonSurface::Difference));
    // The folded candidate switch flips the edge the same way C does, and both folded rows
    // keep their explanation (EX-04) and their shortcut in the trailing column.
    auto* const compactSwitch =
        harness.root->findChild<QObject*>(QStringLiteral("compactSwitchCandidateItem"));
    ASSERT_NE(compactSwitch, nullptr);
    EXPECT_EQ(compactSwitch->property("shortcutText").toString(), QStringLiteral("C"));
    EXPECT_TRUE(compactSwitch->property("helpText").toString().contains(QStringLiteral("按 C")))
        << "the folded row carries the wide-row button's own sentence";
    const int edgeAfterPairSwitch = harness.controller->effectiveDifferenceEdge();
    const std::size_t submittedBeforeSwitch = harness.submitted.size();
    ASSERT_TRUE(QMetaObject::invokeMethod(compactSwitch, "triggered"));
    harness.settle();
    ASSERT_GT(harness.submitted.size(), submittedBeforeSwitch)
        << "the folded candidate switch must submit a real pair command through the port";
    landSubmittedPairCommand();
    EXPECT_NE(harness.controller->effectiveDifferenceEdge(), edgeAfterPairSwitch)
        << "the folded candidate switch must flip the compared pair";
    // The hold-to-peek GT entry stays on the merged row in a difference task with a valid
    // reference: a menu row cannot be held down (D4 folding rule).
    auto* const peekButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("differencePeekButton"));
    ASSERT_NE(peekButton, nullptr);
    EXPECT_TRUE(peekButton->isVisible()) << visibleChainText(peekButton);

    // Back to the wide window WHILE the three sources are still live: the exact stacked
    // layout, the full labels and the wide direct-look buttons return. The single-source
    // EX-03 pass below runs last and never restores the topology:
    // ReviewController::sourceCount() is the SourceListModel row count
    // (ReviewController.cpp:2574), refreshProjection propagates shrinkage only (row
    // additions travel the open-command chain), so a snapshot re-grow is a silent no-op
    // for the model - shrinking, never restoring, is the only in-place topology change
    // this harness can make.
    harness.window->resize(1440, 900);
    harness.settle();
    harness.settleAnimations();
    EXPECT_FALSE(harness.root->property("compactChrome").toBool()) << tierDiagnostics();
    EXPECT_DOUBLE_EQ(bar->y(), 36.0)
        << "the rail keeps the command bar at the same y in both tiers";
    EXPECT_DOUBLE_EQ(bar->x(), 0.0);
    EXPECT_TRUE(wipeButton->property("text").toString().contains(QStringLiteral("分割线")));
    // The direct-look buttons are Repeater delegates: like the strip chips, they live in the
    // item tree with no QObject parent under the bar, so the lookup walks childItems.
    auto* const wideFocusA = findItemByName(bar, QStringLiteral("canvasFocusAButton"));
    ASSERT_NE(wideFocusA, nullptr)
        << "the three-source projection must still own the direct-look group"
        << " (controller sourceCount=" << harness.controller->sourceCount()
        << ", bar sourceCount=" << bar->property("sourceCount").toInt()
        << ", repeater count=" << [&bar]() -> int {
        auto* const repeater =
            bar->findChild<QObject*>(QStringLiteral("canvasFocusButtonRepeater"));
        return repeater == nullptr ? -1 : repeater->property("count").toInt();
    }();
    EXPECT_TRUE(wideFocusA->isVisible());

    // EX-03 in the merged row's vocabulary, as the closing pass (tier-independent
    // assertions): a single video keeps the four tasks visible and disabled with the
    // reason printed beside them, and the add entry stays one click away.
    harness.snapshot->sources.resize(1);
    harness.snapshot->presentedSources.resize(1);
    harness.controller->refreshProjection();
    harness.settle();
    EXPECT_EQ(harness.controller->sourceCount(), 1);
    auto* const singleHint = bar->findChild<QObject*>(QStringLiteral("singleSourceCompareHint"));
    ASSERT_NE(singleHint, nullptr);
    EXPECT_TRUE(singleHint->property("visible").toBool());
    EXPECT_EQ(singleHint->property("text").toString(), QStringLiteral("对比需要至少两个视频"));
    EXPECT_FALSE(wipeButton->property("enabled").toBool());
    auto* const addVideo = bar->findChild<QObject*>(QStringLiteral("modeBarAddVideoButton"));
    ASSERT_NE(addVideo, nullptr);
    EXPECT_TRUE(addVideo->property("visible").toBool());
    // A single-source session has no pair edges at all, so the resident group loses its
    // whole model: no ghost button may stay offered on the row.
    EXPECT_EQ(findItemByName(bar, QStringLiteral("pairEdgeButton-0")), nullptr)
        << "the pair-edge buttons must retire when the session has no edges";
}

// Flow176 UI rework evidence harness. Runs the same measurement and screenshot protocol
// before and after the layout rework (gated by DVS_REVIEW_EVIDENCE_DIR): identical window
// sizes, identical session states. The chrome-height, canvas-space and OSC-height claims are
// read from these captures, never from the plan's numbers. All geometry is recorded in
// logical pixels at the current QT_SCALE_FACTOR; each DPI run uses its own evidence dir.
TEST(MainQmlContractTests, ChromeGeometryAndScreenshotEvidence) {
    BindingLoopCounter loopWarnings;
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> videoPaths;
    for (const char name : {'a', 'b', 'c'}) {
        videoPaths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"evidence-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(videoPaths.back().wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("evidence-source-bytes", 10), 0);
    }
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);

    WorkspaceHarness harness;
    // The edit-mode capture needs the step-3 edit controller in the QML context.
    harness.withImageEdit = true;
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, videoPaths, rate.value(), 120, 400'000));
    harness.snapshot->sessionState = domain::SessionState::kReady;
    harness.snapshot->playbackState = domain::PlaybackState::kPaused;
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    // The witness asks for a 1440x900 client area. On a high-DPI desktop whose available height is
    // only 894 logical pixels, a framed window is clamped 6 px short and the case has to skip -
    // even though the application itself captures 1440x900 on the same screen
    // (out/verification/2026-11-26-render: transport y=690..863). A frameless window keeps the
    // client area it asks for, and grabWindow() records the client area anyway.
    harness.window->setFlag(Qt::FramelessWindowHint, true);
    harness.window->show();
    harness.settle();

    const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
    }
    QStringList geometryLines;
    geometryLines << QStringLiteral("# logical pixels; scale=%1")
                         .arg(QString::number(harness.window->devicePixelRatio(), 'g', 4));

    const auto recordItem = [&geometryLines, &harness](const char* prefix,
                                                       const QString& name,
                                                       const bool required = false) {
        auto* const item = harness.root->findChild<QQuickItem*>(name);
        if (item == nullptr) {
            // Required anchors must exist: an evidence capture that silently skips a missing
            // milestone records a filename the picture behind it may not match.
            if (required) {
                ADD_FAILURE() << "evidence anchor missing: " << name.toStdString();
            }
            geometryLines << QStringLiteral("%1.%2=missing").arg(QLatin1String{prefix}, name);
            return static_cast<QQuickItem*>(nullptr);
        }
        geometryLines << QStringLiteral("%1.%2.visible=%3")
                             .arg(QLatin1String{prefix}, name, item->isVisible() ? "1" : "0");
        geometryLines << QStringLiteral("%1.%2.w=%3")
                             .arg(QLatin1String{prefix},
                                  name,
                                  QString::number(item->width(), 'f', 1));
        geometryLines << QStringLiteral("%1.%2.h=%3")
                             .arg(QLatin1String{prefix},
                                  name,
                                  QString::number(item->height(), 'f', 1));
        geometryLines << QStringLiteral("%1.%2.x=%3")
                             .arg(QLatin1String{prefix}, name, QString::number(item->x(), 'f', 1));
        geometryLines << QStringLiteral("%1.%2.y=%3")
                             .arg(QLatin1String{prefix}, name, QString::number(item->y(), 'f', 1));
        return item;
    };
    const auto recordStageArea = [&geometryLines](const char* prefix,
                                                  const QQuickItem* workspace,
                                                  const QQuickItem* topChrome,
                                                  const QQuickItem* statusBar) {
        if (workspace == nullptr || topChrome == nullptr || statusBar == nullptr) {
            geometryLines << QStringLiteral("%1.stage=unmeasured").arg(QLatin1String{prefix});
            return;
        }
        // The real stage (canvas) box: ImageWorkspace anchors the stage between the command
        // panel (+12 top margin) and the status bar (-12 bottom margin), inset 12 left/right.
        const qreal stageTop = topChrome->y() + topChrome->height() + 12.0;
        const qreal stageBottom = statusBar->y() - 12.0;
        const qreal stageHeight = stageBottom - stageTop;
        const qreal stageWidth = qMax(0.0, workspace->width() - 24.0);
        geometryLines << QStringLiteral("%1.stage.h=%2")
                             .arg(QLatin1String{prefix}, QString::number(stageHeight, 'f', 1));
        geometryLines << QStringLiteral("%1.stage.w=%2")
                             .arg(QLatin1String{prefix}, QString::number(stageWidth, 'f', 1));
        geometryLines << QStringLiteral("%1.stage.area=%2")
                             .arg(QLatin1String{prefix},
                                  QString::number(stageHeight * stageWidth, 'f', 0));
    };
    const auto recordWindow = [&geometryLines, &harness](const QString& prefix) {
        geometryLines << QStringLiteral("%1.window.w=%2").arg(prefix).arg(harness.window->width());
        geometryLines << QStringLiteral("%1.window.h=%2").arg(prefix).arg(harness.window->height());
    };
    const auto shot = [&harness, &evidenceDirectory](const char* name) {
        if (evidenceDirectory.isEmpty()) {
            return;
        }
        harness.settleAnimations();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QString::fromLatin1(name))));
    };

    // ---- Video workspace, default comparison view at the working size. ----
    // The 1440x900 evidence window must land on a screen whose available area fits BOTH
    // dimensions (a largest-area screen can still be too narrow or too short, e.g. a
    // portrait display); otherwise Windows clamps the window and the capture would
    // silently show a different geometry than the filename claims. Try each candidate in
    // turn and record what every screen achieved; the guard below skips the scenario as
    // NOT evidenced when none fits.
    {
        QStringList screensReport;
        for (QScreen* screen : QGuiApplication::screens()) {
            const QRect available = screen->availableGeometry();
            screensReport << QStringLiteral("%1 %2x%3@%4")
                                 .arg(screen->name())
                                 .arg(available.width())
                                 .arg(available.height())
                                 .arg(QString::number(screen->devicePixelRatio(), 'g', 3));
        }
        geometryLines
            << QStringLiteral("screens: %1").arg(screensReport.join(QStringLiteral("; ")));
        for (QScreen* screen : QGuiApplication::screens()) {
            const QRect available = screen->availableGeometry();
            harness.window->setScreen(screen);
            harness.window->setGeometry(available.x() + (available.width() - 1440) / 2,
                                        available.y() + (available.height() - 900) / 2,
                                        1440,
                                        900);
            harness.settle();
            geometryLines << QStringLiteral("screen %1 candidate: requested 1440x900 "
                                            "achieved %2x%3")
                                 .arg(screen->name())
                                 .arg(harness.window->width())
                                 .arg(harness.window->height());
            if (harness.window->width() == 1440 && harness.window->height() == 900) {
                break;
            }
        }
    }
    harness.window->resize(1440, 900);
    harness.settle();
    harness.settleAnimations();
    if (harness.window->width() != 1440 || harness.window->height() != 900) {
        geometryLines << QStringLiteral("video1440.window.clamped=%1x%2 - the 1440x900 "
                                        "evidence scenario was NOT captured this run")
                             .arg(harness.window->width())
                             .arg(harness.window->height());
        if (!evidenceDirectory.isEmpty()) {
            QFile clampedReport{
                QDir(evidenceDirectory).filePath(QStringLiteral("chrome-geometry.txt"))};
            static_cast<void>(clampedReport.open(QIODevice::WriteOnly | QIODevice::Append));
            clampedReport.write(geometryLines.join(QLatin1Char{'\n'}).toUtf8());
        }
        GTEST_SKIP() << "no screen fits the 1440x900 evidence window at the current scale: "
                        "achieved "
                     << harness.window->width() << "x" << harness.window->height() << " at DPR "
                     << harness.window->devicePixelRatio();
    }
    // The evidence comparison needs identical actual sizes: a window clamped by the screen
    // edge must fail here instead of being compared as if it were 1440x900.
    EXPECT_EQ(harness.window->width(), 1440);
    EXPECT_EQ(harness.window->height(), 900);
    shot("video-default-1440.png");
    recordWindow(QStringLiteral("video1440"));
    {
        // UX-14 identity rail: the chips close a 36 px band directly under the menu bar and the
        // command bar owns the full row under it (this harness runs without the task host, so
        // the rail holds the chips alone here; the sequence widgets/UI 1440 production capture
        // adds a task tab at the rail's left end). The strip keeps only the width its own
        // controls need, so nothing right of it is reserved.
        auto* const stripItem = recordItem("video1440", QStringLiteral("activeSourceStrip"), true);
        auto* const modeBarItem = recordItem("video1440", QStringLiteral("compareModeBar"), true);
        ASSERT_NE(stripItem, nullptr);
        ASSERT_NE(modeBarItem, nullptr);
        EXPECT_DOUBLE_EQ(stripItem->y(), 0.0);
        EXPECT_DOUBLE_EQ(stripItem->height(), 36.0);
        EXPECT_DOUBLE_EQ(modeBarItem->y(), 36.0);
        EXPECT_DOUBLE_EQ(modeBarItem->height(), 40.0);
        EXPECT_DOUBLE_EQ(modeBarItem->x(), 0.0);
        EXPECT_DOUBLE_EQ(modeBarItem->width(), 1440.0);
        EXPECT_GT(stripItem->x(), 0.0) << "the chips close the rail at its far end";
        EXPECT_NEAR(stripItem->x() + stripItem->width(), 1440.0, 1.0);
        EXPECT_LT(stripItem->width(), 720.0) << "the rail gives the chips only what they need";
    }
    recordItem("video1440", QStringLiteral("transport"), true);
    recordItem("video1440", QStringLiteral("mediaViewportFocusTarget"), true);
    recordItem("video1440", QStringLiteral("viewportPixelReadoutPlate"));

    // In/out range state: the transport grows its range cluster.
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "setInPoint"));
    harness.settle();
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "setOutPoint"));
    harness.settle();
    EXPECT_GE(harness.shell->inFrame(), 0) << "the range capture must show a real range";
    shot("video-range-1440.png");
    recordItem("videoRange1440", QStringLiteral("transport"), true);

    // Three-source ROI triplet preset.
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::RoiTriplet);
    harness.settle();
    harness.settleAnimations();
    {
        auto* const strip = recordItem("videoRoi1440", QStringLiteral("roiTripletStrip"), true);
        ASSERT_NE(strip, nullptr);
        EXPECT_TRUE(strip->isVisible()) << "the ROI capture must show the triplet strip";
    }
    shot("video-roi-triplet-1440.png");
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::SideBySide);
    harness.settle();

    // Docked inspector: the third major surface after the canvas and the transport, and the only
    // one no capture covered. Recorded at the wide window so the panel's claim on the canvas
    // width, its own tab strip and the splitter are all in the picture and in the geometry file.
    harness.shell->setInspectorVisible(true);
    harness.settle();
    harness.settleAnimations();
    ASSERT_TRUE(harness.root->property("inspectorDocked").toBool())
        << "the wide window must dock the inspector rather than drawer it";
    shot("video-inspector-1440.png");
    recordItem("videoInspector1440", QStringLiteral("tabbedInspector"), true);
    recordItem("videoInspector1440", QStringLiteral("mediaViewportFocusTarget"), true);
    harness.shell->setInspectorVisible(false);
    harness.settle();
    harness.settleAnimations();

    // Immersion (the fullscreen/immersive budget had no capture until now): chrome collapses and
    // the canvas takes the window. Recording the window plus the picture host makes "the canvas
    // really owns the frame edge to edge" checkable instead of inferred from the margin code.
    harness.shell->setChromeVisible(false);
    harness.settle();
    harness.settleAnimations();
    shot("video-immersive-1440.png");
    recordWindow(QStringLiteral("videoImmersive1440"));
    recordItem("videoImmersive1440", QStringLiteral("mediaViewportFocusTarget"), true);
    recordItem("videoImmersive1440", QStringLiteral("immersiveReviewHud"), false);
    harness.shell->setChromeVisible(true);
    harness.settle();
    harness.settleAnimations();

    // Supported floor size.
    harness.window->resize(960, 640);
    harness.settle();
    harness.settleAnimations();
    EXPECT_EQ(harness.window->width(), 960);
    // The OS clamps at the window minimum and the settled height dithers 640/641 with frame
    // rounding; both are the floor size for the capture.
    EXPECT_GE(harness.window->height(), 640);
    EXPECT_LE(harness.window->height(), 641);
    shot("video-min-960.png");
    recordWindow(QStringLiteral("video960"));
    // UX-13 S1 baseline prep: the floor-size capture used to record only the transport, so the
    // narrow-window chrome budget (two top rows + docked transport) had no measured baseline.
    // Mirror the video1440 anchors exactly - same names, same requiredness - so the S1
    // before/after comparison covers every chrome row at 960x640 too.
    // UX-14: the rail contract above holds at the floor size as well. The compact tier no
    // longer merges two rows - there is only one top band plus the command bar at every tier -
    // and the reduction now shows up as the strip's compact letter+dot width, not as a shared
    // row. The command bar keeps the whole width, which is also where the 更多 fold lives.
    {
        auto* const stripItem = recordItem("video960", QStringLiteral("activeSourceStrip"), true);
        auto* const modeBarItem = recordItem("video960", QStringLiteral("compareModeBar"), true);
        ASSERT_NE(stripItem, nullptr);
        ASSERT_NE(modeBarItem, nullptr);
        EXPECT_TRUE(harness.root->property("compactChrome").toBool())
            << "the 960x640 floor window must sit inside the compact tier; tier diagnostics: "
            << "window " << harness.window->width() << "x" << harness.window->height() << " at DPR "
            << harness.window->devicePixelRatio();
        EXPECT_DOUBLE_EQ(stripItem->y(), 0.0);
        EXPECT_DOUBLE_EQ(stripItem->height(), 36.0);
        EXPECT_DOUBLE_EQ(modeBarItem->y(), 36.0) << "the command bar sits under the rail";
        EXPECT_DOUBLE_EQ(modeBarItem->height(), 40.0);
        EXPECT_DOUBLE_EQ(modeBarItem->x(), 0.0);
        EXPECT_DOUBLE_EQ(modeBarItem->width(), 960.0);
        EXPECT_LE(stripItem->y() + stripItem->height(), modeBarItem->y());
        EXPECT_NEAR(stripItem->x() + stripItem->width(), 960.0, 1.0);
        EXPECT_LT(stripItem->width(), 480.0)
            << "the compact strip narrows to its letter+dot chips instead of the full width";
    }
    recordItem("video960", QStringLiteral("transport"), true);
    recordItem("video960", QStringLiteral("mediaViewportFocusTarget"), true);
    recordItem("video960", QStringLiteral("viewportPixelReadoutPlate"));
    // The compact transport height is the sum of its visible layers plus one spacing step between
    // consecutive layers, so the total alone cannot say which layer is worth shrinking. Recording
    // the layers makes the next attempt at a compact-tier reduction answerable from evidence
    // instead of from arithmetic in a comment.
    recordItem("video960", QStringLiteral("transportPlaybackLayer"), true);
    recordItem("video960", QStringLiteral("transportRangeRow"), true);
    recordItem("video960", QStringLiteral("transportProtocolRow"));
    recordItem("video960", QStringLiteral("transportExpandedLayer"));

    // ---- Image workspace: one pair, every comparison mode + edit mode. ----
    QImage imageA(320, 240, QImage::Format_ARGB32);
    QImage imageB(320, 240, QImage::Format_ARGB32);
    for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 320; ++x) {
            imageA.setPixelColor(x, y, QColor(x % 256, (x / 2) % 256, y % 256, 255));
            imageB.setPixelColor(x, y, QColor((x + 12) % 256, (x / 2) % 256, (y + 5) % 256, 255));
        }
    }
    ASSERT_TRUE(harness.imageReview.openPairImages(
        imageA, QStringLiteral("evidence-a.png"), imageB, QStringLiteral("evidence-b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.window->resize(1440, 900);
    harness.settle();
    harness.settleAnimations();

    shot("image-default-1440.png");
    recordWindow(QStringLiteral("image1440"));
    recordStageArea("image1440",
                    recordItem("image1440", QStringLiteral("imageWorkspaceRoot"), true),
                    recordItem("image1440", QStringLiteral("imageCommandPanel"), true),
                    recordItem("image1440", QStringLiteral("imageStatusBar"), true));
    // The two floating stage corner badges: their x/y prove which corner inset they use (the
    // layout keeps them on Theme.spaceGroup).
    recordItem("image1440", QStringLiteral("imageInPlaceBadge"));
    recordItem("image1440", QStringLiteral("imagePeekBadge"));

    // Every mode capture asserts the controller state, so a screenshot filename always
    // describes the mode the picture actually shows.
    const auto clickItem = [&harness](const QString& name, const char* method) {
        auto* const item = harness.root->findChild<QQuickItem*>(name);
        EXPECT_NE(item, nullptr) << name.toStdString();
        return item != nullptr && QMetaObject::invokeMethod(item, method);
    };
    const auto clickMode = [&](const QString& name, const int expectedMode) {
        EXPECT_TRUE(clickItem(name, "clicked")) << name.toStdString();
        harness.settle();
        EXPECT_EQ(harness.imageReview.compareMode(), expectedMode)
            << "capture state mismatch after " << name.toStdString();
    };

    clickMode(QStringLiteral("imageModeSide"), 1);
    {
        auto* const secondary =
            harness.root->findChild<QQuickItem*>(QStringLiteral("secondaryViewport"));
        ASSERT_NE(secondary, nullptr);
        EXPECT_TRUE(secondary->isVisible());
    }
    shot("image-side-by-side-1440.png");
    clickMode(QStringLiteral("imageModeWipe"), 5);
    {
        auto* const wipe = harness.root->findChild<QQuickItem*>(QStringLiteral("wipeOverlay"));
        ASSERT_NE(wipe, nullptr);
        EXPECT_TRUE(wipe->isVisible());
    }
    shot("image-wipe-1440.png");
    clickMode(QStringLiteral("imageModeFade"), 7);
    {
        auto* const fade = harness.root->findChild<QQuickItem*>(QStringLiteral("fadeOverlay"));
        ASSERT_NE(fade, nullptr);
        EXPECT_TRUE(fade->isVisible());
    }
    shot("image-fade-1440.png");
    clickMode(QStringLiteral("imageModePrimary"), 0);
    EXPECT_TRUE(clickItem(QStringLiteral("imageModeAbsDiff"), "triggered"));
    EXPECT_TRUE(harness.waitUntil([&harness] { return harness.imageReview.hasDiffResult(); }))
        << "the diff capture needs a real difference result";
    harness.settle();
    EXPECT_EQ(harness.imageReview.compareMode(), 2);
    {
        auto* const diff = harness.root->findChild<QQuickItem*>(QStringLiteral("diffViewport"));
        ASSERT_NE(diff, nullptr);
        EXPECT_TRUE(diff->isVisible());
    }
    // P3 second cut: the difference statistics live in the image inspector's 对比 page, so
    // the evidence capture must open the panel through the shell's shared 检查器 switch -
    // otherwise the capture would miss the table the redesign moved the numbers into.
    EXPECT_TRUE(harness.shell->setProperty("inspectorVisible", true));
    harness.settle();
    {
        auto* const paramsPanel =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageParamsPanel"));
        ASSERT_NE(paramsPanel, nullptr);
        EXPECT_TRUE(paramsPanel->isVisible()) << "the inspector must ride the capture";
    }
    shot("image-diff-1440.png");
    EXPECT_TRUE(harness.shell->setProperty("inspectorVisible", false));
    harness.settle();

    clickMode(QStringLiteral("imageModePrimary"), 0);
    EXPECT_TRUE(clickItem(QStringLiteral("imageEditStartButton"), "clicked"));
    harness.settle();
    EXPECT_TRUE(harness.imageEdit.property("active").toBool())
        << "the edit capture must show an active edit session";
    // The edit workspace's primary surface is the parameter panel. Record whether the wide
    // window docks it on entry - a viewer with a ribbon and no parameters is not an editor, and
    // at 1440x900 the dock rule has room for it.
    {
        auto* const paramsPanel =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageParamsPanel"));
        ASSERT_NE(paramsPanel, nullptr);
        EXPECT_TRUE(paramsPanel->isVisible())
            << "entering edit mode must show the parameter panel at the wide size";
        recordItem("imageEdit1440", QStringLiteral("imageParamsPanel"), true);
        recordItem("imageEdit1440", QStringLiteral("imageEditToolRail"), true);
    }
    shot("image-edit-1440.png");
    recordStageArea("imageEdit1440",
                    recordItem("imageEdit1440", QStringLiteral("imageWorkspaceRoot"), true),
                    recordItem("imageEdit1440", QStringLiteral("imageCommandPanel"), true),
                    recordItem("imageEdit1440", QStringLiteral("imageStatusBar"), true));
    EXPECT_TRUE(clickItem(QStringLiteral("imageEditStartButton"), "clicked"));
    harness.settle();
    EXPECT_TRUE(harness.imageEdit.active());
    EXPECT_FALSE(harness.imageEdit.editingVisible());

    harness.window->resize(960, 640);
    harness.settle();
    harness.settleAnimations();
    EXPECT_EQ(harness.window->width(), 960);
    // Same floor-size tolerance as the video capture above: 640/641 both count.
    EXPECT_GE(harness.window->height(), 640);
    EXPECT_LE(harness.window->height(), 641);
    shot("image-min-960.png");
    recordWindow(QStringLiteral("image960"));
    recordStageArea("image960",
                    recordItem("image960", QStringLiteral("imageWorkspaceRoot"), true),
                    recordItem("image960", QStringLiteral("imageCommandPanel"), true),
                    recordItem("image960", QStringLiteral("imageStatusBar"), true));

    // S3: the lifted readout panel while open. "Readable while expanded" has no number of
    // its own, so it gets a picture: freeze a sample the way the hover handler does (the
    // offscreen harness cannot drive the mouse into the viewport), expand, capture, fold.
    {
        auto* const detailsButton =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageCompactDetailsButton"));
        ASSERT_NE(detailsButton, nullptr);
        ASSERT_TRUE(detailsButton->isVisible());
        harness.imageReview.updateCursorPixel(ImageReviewController::DisplayPrimarySlot, 40, 30);
        harness.settle();
        ASSERT_TRUE(harness.imageReview.captureProbeSample(
            ImageReviewController::DisplayPrimarySlot, 40, 30));
        harness.settle();
        ASSERT_TRUE(QMetaObject::invokeMethod(detailsButton, "clicked"));
        shot("image-details-960.png");
        ASSERT_TRUE(QMetaObject::invokeMethod(detailsButton, "clicked"));
        harness.settle();
    }

    geometryLines << QStringLiteral("binding_loops=%1").arg(loopWarnings.count());
    if (!evidenceDirectory.isEmpty()) {
        QFile geometryFile{QDir(evidenceDirectory).filePath(QStringLiteral("chrome-geometry.txt"))};
        ASSERT_TRUE(geometryFile.open(QIODevice::WriteOnly | QIODevice::Text));
        ASSERT_TRUE(geometryFile.write(geometryLines.join('\n').toUtf8() + '\n'));
    }
}

// UX ledger 2026-11-26 (docs/plans/ux-polish-2026-11-26.md): the 960x640 chrome evidence measured
// transport.height = 139, and 139 - 80 - 42 = 17 left 17 px unexplained. The 80 px bar figure was
// measured in the wide tier, where the row spacing is spaceMain = 8; at the 960 px design floor
// the compact tier runs the same bar at spaceMicro = 4, and the measured decomposition is:
//   139 = 4 (spaceMicro lead-in) + 42 (timeline) + 13 (thumb clearance)
//         + 76 (bar: 40 playback row + 4 spacing + 32 range row) + 4 (spaceMicro trail-out).
// The 16 px readout rides INSIDE the bar band (readoutOverlay), so it spends no height. Every
// pixel is a designed row or a documented inset; the exact values are pinned here, so a silently
// inserted spacer, retuned inset or extra visible row fails with the per-child dump.
TEST(MainQmlContractTests, CompactTransportPanelHeightLeavesNoUnexplainedPixels) {
    QTemporaryDir temporaryDirectory;
    ASSERT_TRUE(temporaryDirectory.isValid());
    std::vector<std::filesystem::path> videoPaths;
    for (const char name : {'a', 'b', 'c'}) {
        videoPaths.push_back(std::filesystem::path{
            (temporaryDirectory.filePath(QString{"transport-height-%1.mp4"}.arg(QLatin1Char{name})))
                .toStdWString()});
        QFile file{QString::fromStdWString(videoPaths.back().wstring())};
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_GT(file.write("transport-height-source", 22), 0);
    }
    const auto rate = domain::RationalRate::create(30, 1);
    ASSERT_TRUE(rate);

    WorkspaceHarness harness;
    ASSERT_TRUE(installValidatedVideoSet(harness.snapshot, videoPaths, rate.value(), 120, 400'000));
    harness.snapshot->sessionState = domain::SessionState::kReady;
    harness.snapshot->playbackState = domain::PlaybackState::kPaused;
    harness.snapshot->displayedFrame = domain::FrameId{41};
    ASSERT_TRUE(harness.create()) << harness.error;
    // The case is about the compact tier at the declared 960 px design floor, not the host
    // display: a frameless window keeps the requested client area on any screen, and the
    // harness already publishes a virtual 1440x900 screen for the window fit.
    harness.window->setFlag(Qt::FramelessWindowHint, true);
    harness.window->show();
    harness.settle();
    harness.window->resize(960, 640);
    harness.settle();
    harness.settleAnimations();
    ASSERT_EQ(harness.window->width(), 960);
    ASSERT_GE(harness.window->height(), 640);
    // The evidence capture that recorded 139 px ran with an in/out range set; keep the same
    // session state so the range row is populated and the overlay decision is the measured one.
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "setInPoint"));
    harness.settle();
    ASSERT_TRUE(QMetaObject::invokeMethod(harness.root.get(), "setOutPoint"));
    harness.settle();

    auto* const transport = harness.root->findChild<QQuickItem*>(QStringLiteral("transport"));
    auto* const panel = harness.root->findChild<QQuickItem*>(QStringLiteral("oscPanel"));
    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("transportBar"));
    auto* const tracks = harness.root->findChild<QQuickItem*>(QStringLiteral("timelineSlider"));
    auto* const readout = harness.root->findChild<QQuickItem*>(QStringLiteral("oscReadout"));
    ASSERT_NE(transport, nullptr);
    ASSERT_NE(panel, nullptr);
    ASSERT_NE(bar, nullptr);
    ASSERT_NE(tracks, nullptr);
    ASSERT_NE(readout, nullptr);
    ASSERT_TRUE(transport->isVisible());
    ASSERT_TRUE(harness.root->property("compactChrome").toBool())
        << "the 960x640 floor window must sit inside the compact tier; window="
        << harness.window->width() << "x" << harness.window->height();
    ASSERT_TRUE(transport->property("compactChrome").toBool());
    ASSERT_TRUE(transport->property("docked").toBool())
        << "a three-source session docks the panel the 139 px evidence measured";
    ASSERT_TRUE(transport->property("readoutOverlay").toBool())
        << "the compact readout must ride inside the bar band instead of owning a row";

    const auto itemText = [](const QQuickItem* item) {
        return item->objectName().isEmpty() ? QStringLiteral("<anonymous>") : item->objectName();
    };
    const auto yInPanel = [transport](const QQuickItem* item) {
        return item->mapToItem(transport, QPointF{0.0, 0.0}).y();
    };

    QStringList rows;
    for (QQuickItem* child : panel->childItems()) {
        if (!child->isVisible() || child->height() <= 0.0) {
            continue;
        }
        rows << QStringLiteral("%1 y=%2 h=%3")
                    .arg(itemText(child))
                    .arg(yInPanel(child))
                    .arg(child->height());
    }
    QQuickItem* barColumn = nullptr;
    for (QQuickItem* child : bar->childItems()) {
        if (child->property("spacing").isValid()) {
            barColumn = child;
            break;
        }
    }
    ASSERT_NE(barColumn, nullptr) << "the transport bar must keep its row positioner";
    QStringList layers;
    qreal layerHeightSum = 0.0;
    int visibleLayers = 0;
    for (QQuickItem* layer : barColumn->childItems()) {
        if (!layer->isVisible() || layer->height() <= 0.0) {
            continue;
        }
        layers << QStringLiteral("%1 h=%2").arg(itemText(layer)).arg(layer->height());
        layerHeightSum += layer->height();
        ++visibleLayers;
    }
    const qreal barSpacing = barColumn->property("spacing").toReal();
    const qreal layerSpacingSum = std::max(0, visibleLayers - 1) * barSpacing;

    const qreal leadInset = yInPanel(tracks);
    const qreal clearanceInset = yInPanel(bar) - (yInPanel(tracks) + tracks->height());
    const qreal trailInset = transport->height() - (yInPanel(bar) + bar->height());
    // A negative inset means a row is painted outside the panel band. The height sum still adds
    // up in that case, because the same pixels are counted twice, so a residual-only check
    // cannot see it: each inset is therefore also required to be non-negative.
    EXPECT_GE(leadInset, 0.0) << "the lead inset must not be negative";
    EXPECT_GE(clearanceInset, 0.0) << "the clearance inset must not be negative";
    EXPECT_GE(trailInset, 0.0) << "the trail inset must not be negative";
    const qreal stackedRowSum = tracks->height() + bar->height();
    const qreal residual =
        transport->height() - (stackedRowSum + leadInset + clearanceInset + trailInset);

    QStringList measurement;
    measurement << QStringLiteral(
                       "window=%1x%2 dpr=%3 compactChrome=%4 docked=%5 readoutOverlay=%6")
                       .arg(harness.window->width())
                       .arg(harness.window->height())
                       .arg(QString::number(harness.window->devicePixelRatio(), 'g', 4))
                       .arg(harness.root->property("compactChrome").toBool())
                       .arg(transport->property("docked").toBool())
                       .arg(transport->property("readoutOverlay").toBool());
    measurement << QStringLiteral("panel=%1x%2 transport.height=%3")
                       .arg(panel->width())
                       .arg(panel->height())
                       .arg(transport->height());
    measurement << QStringLiteral("visible panel children with height > 0 (%1):").arg(rows.size());
    for (const QString& row : rows) {
        measurement << QStringLiteral("  %1").arg(row);
    }
    measurement << QStringLiteral("bar layers (%1): %2; spacing=%3")
                       .arg(visibleLayers)
                       .arg(layers.join(QStringLiteral(", ")))
                       .arg(barSpacing);
    measurement << QStringLiteral("insets: lead=%1 clearance=%2 trail=%3")
                       .arg(leadInset)
                       .arg(clearanceInset)
                       .arg(trailInset);
    measurement << QStringLiteral("arithmetic: %1 + %2 + %3 + %4 + %5 = %6; panel=%7 residual=%8")
                       .arg(leadInset)
                       .arg(tracks->height())
                       .arg(clearanceInset)
                       .arg(bar->height())
                       .arg(trailInset)
                       .arg(leadInset + tracks->height() + clearanceInset + bar->height() +
                            trailInset)
                       .arg(transport->height())
                       .arg(residual);
    const std::string measurementText = measurement.join(QLatin1Char{'\n'}).toStdString();

    // Docked, the panel fills the control: one more way for a panel-level inset or spacer to
    // appear without any row changing.
    EXPECT_DOUBLE_EQ(panel->height(), transport->height()) << measurementText;

    // The readout is 16 px tall, but it is painted inside the bar band. Pin that geometry: if it
    // ever becomes a stacked row, the panel would grow by its height and this case must say so.
    EXPECT_GE(yInPanel(readout), yInPanel(bar) - 1.0) << measurementText;
    EXPECT_LE(yInPanel(readout) + readout->height(), yInPanel(bar) + bar->height() + 1.0)
        << "the readout must ride inside the bar band, not own a row\n"
        << measurementText;

    // The bar is a Column: the visible layer heights plus its own spacing are its whole height.
    EXPECT_EQ(visibleLayers, 2) << measurementText;
    EXPECT_NEAR(layerHeightSum + layerSpacingSum, bar->height(), 1.0)
        << "transport bar pixels do not add up:\n"
        << measurementText;
    EXPECT_DOUBLE_EQ(layerHeightSum, 72.0) << "playback row 40 + range row 32\n" << measurementText;
    EXPECT_DOUBLE_EQ(layerSpacingSum, 4.0)
        << "the compact tier spends exactly one spaceMicro step between its layers\n"
        << measurementText;
    EXPECT_DOUBLE_EQ(bar->height(), 76.0) << measurementText;

    // The panel: the two stacked rows plus the three documented insets, with the exact values
    // the feature spec and the QML comments name. A retuned inset fails even though it is
    // "explained" by the live spacing/padding read.
    EXPECT_EQ(rows.size(), 3) << measurementText;
    EXPECT_DOUBLE_EQ(leadInset, 4.0) << "spaceMicro lead-in above the timeline\n"
                                     << measurementText;
    EXPECT_DOUBLE_EQ(tracks->height(), 42.0) << measurementText;
    EXPECT_DOUBLE_EQ(clearanceInset, 13.0)
        << "the 13 px thumb-clearance gap between the timeline and the bar\n"
        << measurementText;
    EXPECT_DOUBLE_EQ(trailInset, 4.0) << "spaceMicro trail-out below the bar\n" << measurementText;
    EXPECT_NEAR(residual, 0.0, 1.0)
        << "unexplained pixels appeared in the compact transport panel:\n"
        << measurementText;
    EXPECT_DOUBLE_EQ(transport->height(), 139.0) << measurementText;
}

// The viewport was split out of the workspace file and now receives its two collaborators through
// required properties. Omitting one of those arguments is only a QML warning: the object still
// constructs, with a null it will dereference at runtime, and no existing case notices. This walks
// every instantiation and fails if either property is missing, which is the shape a new site would
// take if someone copies an instantiation and drops a line.
TEST(MainQmlContractTests, EveryImageViewportIsWiredToItsWorkspaceAndCommandHud) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();

    QImage image(32, 32, QImage::Format_ARGB32);
    image.fill(QColor(10, 20, 30));
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(std::move(image), QStringLiteral("image-a")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    QList<QQuickItem*> viewports;
    for (QQuickItem* const item : harness.root->findChildren<QQuickItem*>()) {
        if (item->metaObject()->indexOfProperty("workspace") >= 0 &&
            item->metaObject()->indexOfProperty("commandHud") >= 0) {
            viewports.append(item);
        }
    }
    ASSERT_FALSE(viewports.isEmpty())
        << "the image workspace must instantiate at least one viewport";

    for (QQuickItem* const viewport : viewports) {
        const QVariant workspace = viewport->property("workspace");
        const QVariant commandHud = viewport->property("commandHud");
        EXPECT_TRUE(workspace.value<QObject*>() != nullptr)
            << "every viewport needs its workspace; a missing argument is only a warning at load";
        EXPECT_TRUE(commandHud.value<QObject*>() != nullptr)
            << "every viewport needs the command hud it reads its visibility from";
    }
}

// The pane is the main content surface, so it must announce itself to assistive technology: an
// empty or duplicated name makes A, B and the difference view indistinguishable to a screen
// reader. The viewport publishes the three strings for exactly this check, which walks every
// instantiation instead of naming the current ones.
TEST(MainQmlContractTests, EveryImageViewportAnnouncesWhichPaneItIs) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();

    QImage image(32, 32, QImage::Format_ARGB32);
    image.fill(QColor(10, 20, 30));
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(std::move(image), QStringLiteral("image-a")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    QStringList announcedSlots;
    int panes = 0;
    for (QQuickItem* const item : harness.root->findChildren<QQuickItem*>()) {
        if (item->metaObject()->indexOfProperty("accessibleName") < 0) {
            continue;
        }
        ++panes;
        const QString slotName = item->property("slotName").toString();
        const QString name = item->property("accessibleName").toString();
        const QString description = item->property("accessibleDescription").toString();
        EXPECT_FALSE(slotName.isEmpty()) << "a pane must name its slot";
        EXPECT_FALSE(name.isEmpty()) << "a pane must announce something";
        EXPECT_TRUE(name.startsWith(slotName))
            << name.toStdString() << " must start with its slot name";
        EXPECT_FALSE(description.isEmpty()) << "a pane must describe what it currently shows";
        EXPECT_FALSE(announcedSlots.contains(slotName))
            << "two panes must not announce the same slot: " << slotName.toStdString();
        announcedSlots.append(slotName);
    }
    EXPECT_GE(panes, 1) << "the image workspace must instantiate at least one viewport";
}

} // namespace dvs::ui
