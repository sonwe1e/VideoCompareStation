#include "MainQmlContractHarness.h"

#include <QtCore/qtestsupport_core.h>

#include <latch>
#include <ole2.h>
#include <thread>

namespace dvs::ui {

// P05: the canvas-focus request codes the QML bar emits must mirror the shell's (and thereby
// the domain's) CanvasFocusRequest values. A drift on either side would silently re-target the
// canvas, so the cross-check is a first-class assertion.
TEST(MainQmlContractTests, FullCanvasFocusRequestCodesMatchTheShellEnum) {
    EXPECT_EQ(static_cast<int>(ReviewShellController::CanvasFocusOff), 0);
    EXPECT_EQ(static_cast<int>(ReviewShellController::CanvasFocusReference), 1);
    EXPECT_EQ(static_cast<int>(ReviewShellController::CanvasFocusSourceSlot), 2);
    EXPECT_EQ(static_cast<int>(domain::CanvasFocusRequest::Off),
              static_cast<int>(ReviewShellController::CanvasFocusOff));
    EXPECT_EQ(static_cast<int>(domain::CanvasFocusRequest::Reference),
              static_cast<int>(ReviewShellController::CanvasFocusReference));
    EXPECT_EQ(static_cast<int>(domain::CanvasFocusRequest::SourceSlot),
              static_cast<int>(ReviewShellController::CanvasFocusSourceSlot));
}

// P05/V02: three-source session with an identified GT (slot 2) exposes one equal direct-look
// entry per source - A/B/C - and the GT role is a badge on C's own button, never a fourth
// button. Switching changes only the shell's canvas focus: no playback command crosses the
// boundary (no seek, no re-pairing), and the GT role, the committed pair, the presented frame
// and the viewport's ROI/zoom/pan observation state all survive every switch.
TEST(MainQmlContractTests, FullCanvasFocusSwitchesSourceWithoutSeekOrPairOrRoleChanges) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(bar, nullptr);
    // The per-source focus buttons are Repeater delegates: item tree, not the QObject tree.
    auto* const focusA = findItemByName(bar, QStringLiteral("canvasFocusAButton"));
    ASSERT_NE(focusA, nullptr);
    auto* const focusB = findItemByName(bar, QStringLiteral("canvasFocusBButton"));
    ASSERT_NE(focusB, nullptr);
    auto* const focusC = findItemByName(bar, QStringLiteral("canvasFocusCButton"));
    ASSERT_NE(focusC, nullptr);
    // V02: the separate "看 GT" button is gone; per-source entries are equal and the reference
    // role shows as a badge on the source that carries it.
    EXPECT_EQ(findItemByName(bar, QStringLiteral("canvasFocusGtButton")), nullptr);
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);

    // The bar's request-code properties mirror the shell enum (guarded separately above).
    EXPECT_EQ(bar->property("canvasFocusRequestOff").toInt(),
              static_cast<int>(ReviewShellController::CanvasFocusOff));
    EXPECT_EQ(bar->property("canvasFocusRequestReference").toInt(),
              static_cast<int>(ReviewShellController::CanvasFocusReference));
    EXPECT_EQ(bar->property("canvasFocusRequestSourceSlot").toInt(),
              static_cast<int>(ReviewShellController::CanvasFocusSourceSlot));

    // Three sources with a GT on slot 2: every source has an entry, exactly one carries the
    // GT badge, and no duplicate GT entry exists.
    EXPECT_TRUE(focusA->isVisible());
    EXPECT_TRUE(focusB->isVisible());
    EXPECT_TRUE(focusC->isVisible());
    EXPECT_FALSE(focusA->property("referenceBadge").toBool());
    EXPECT_FALSE(focusB->property("referenceBadge").toBool());
    EXPECT_TRUE(focusC->property("referenceBadge").toBool());
    EXPECT_EQ(harness.controller->referenceSourceIndex(), 2);
    EXPECT_TRUE(harness.shell->canvasFocusIdentity().isEmpty());
    EXPECT_EQ(harness.shell->canvasFocusSlot(), -1);

    // Stage a non-trivial observation context on the surface; the switches below must keep it.
    ASSERT_TRUE(QMetaObject::invokeMethod(surface,
                                          "restoreViewport",
                                          Q_ARG(qreal, 0.4),
                                          Q_ARG(qreal, 0.6),
                                          Q_ARG(qreal, 2.5),
                                          Q_ARG(bool, true),
                                          Q_ARG(qreal, 0.1),
                                          Q_ARG(qreal, 0.2),
                                          Q_ARG(qreal, 0.5),
                                          Q_ARG(qreal, 0.7)));
    const double centerX = surface->property("viewCenterX").toDouble();
    const double centerY = surface->property("viewCenterY").toDouble();
    const double scale = surface->property("viewScale").toDouble();
    const bool roiEnabled = surface->property("roiEnabled").toBool();
    const double roiLeft = surface->property("roiLeft").toDouble();
    const double roiTop = surface->property("roiTop").toDouble();
    const double roiRight = surface->property("roiRight").toDouble();
    const double roiBottom = surface->property("roiBottom").toDouble();
    EXPECT_TRUE(roiEnabled);
    EXPECT_DOUBLE_EQ(scale, 2.5);

    // Enter a pair-relevant mode first: the switches must survive inside it, and the fallback
    // entries below are visible exactly in this state.
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::Difference);
    QCoreApplication::processEvents();
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(), ComparisonSurface::Difference);

    // The baseline every switch below must hold against.
    const QStringList identities = harness.shell->activeSourceIdentities();
    ASSERT_EQ(identities.size(), 3);
    const std::size_t submittedBefore = harness.submitted.size();
    const int edgeBefore = harness.controller->effectiveDifferenceEdge();
    const qint64 frameBefore = harness.controller->currentFrame();
    const qulonglong epochBefore = harness.controller->sessionEpoch();
    const int viewModeBefore = harness.root->property("effectiveViewMode").toInt();

    auto relay = installFocusWiring(harness.engine, bar, *harness.shell);
    ASSERT_NE(relay, nullptr);
    const int offRequest = static_cast<int>(ReviewShellController::CanvasFocusOff);
    const int gtRequest = static_cast<int>(ReviewShellController::CanvasFocusReference);
    const int slotRequest = static_cast<int>(ReviewShellController::CanvasFocusSourceSlot);

    // Click "看 A": the request crosses the QML boundary and lands in the shell as the slot-0
    // focus, with nothing else moving.
    ASSERT_TRUE(QMetaObject::invokeMethod(focusA, "clicked"));
    QCoreApplication::processEvents();
    EXPECT_EQ(relay->property("calls").toInt(), 1);
    EXPECT_EQ(relay->property("lastRequest").toInt(), slotRequest);
    EXPECT_EQ(relay->property("lastSlot").toInt(), 0);
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 0);
    EXPECT_EQ(harness.shell->canvasFocusIdentity(), identities.at(0));
    // The switch itself must submit nothing: the command count does not move. (The startup
    // sequence before the baseline may legitimately carry a pair-policy command; only the
    // delta across the switch is the switch's own traffic.)
    EXPECT_EQ(harness.submitted.size(), submittedBefore);
    for (const auto& command : harness.submitted) {
        EXPECT_EQ(std::get_if<application::SeekFrameCommand>(&command), nullptr);
    }
    EXPECT_EQ(harness.controller->referenceSourceIndex(), 2);
    EXPECT_EQ(harness.controller->effectiveDifferenceEdge(), edgeBefore);
    EXPECT_EQ(harness.controller->currentFrame(), frameBefore);
    EXPECT_EQ(harness.controller->sessionEpoch(), epochBefore);
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(), viewModeBefore);
    EXPECT_FALSE(surface->property("differenceSuppressed").toBool());
    EXPECT_DOUBLE_EQ(surface->property("viewCenterX").toDouble(), centerX);
    EXPECT_DOUBLE_EQ(surface->property("viewCenterY").toDouble(), centerY);
    EXPECT_DOUBLE_EQ(surface->property("viewScale").toDouble(), scale);
    EXPECT_EQ(surface->property("roiEnabled").toBool(), roiEnabled);
    EXPECT_DOUBLE_EQ(surface->property("roiLeft").toDouble(), roiLeft);
    EXPECT_DOUBLE_EQ(surface->property("roiTop").toDouble(), roiTop);
    EXPECT_DOUBLE_EQ(surface->property("roiRight").toDouble(), roiRight);
    EXPECT_DOUBLE_EQ(surface->property("roiBottom").toDouble(), roiBottom);

    // Click "看 B": same-frame switch to the second source, same observation context.
    ASSERT_TRUE(QMetaObject::invokeMethod(focusB, "clicked"));
    QCoreApplication::processEvents();
    EXPECT_EQ(relay->property("calls").toInt(), 2);
    EXPECT_EQ(relay->property("lastSlot").toInt(), 1);
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 1);
    EXPECT_EQ(harness.shell->canvasFocusIdentity(), identities.at(1));
    EXPECT_EQ(harness.submitted.size(), submittedBefore);
    EXPECT_EQ(harness.controller->referenceSourceIndex(), 2);
    EXPECT_EQ(harness.controller->effectiveDifferenceEdge(), edgeBefore);
    EXPECT_DOUBLE_EQ(surface->property("viewScale").toDouble(), scale);

    // Click "看 C" - the GT source, addressed by its own slot like every other source: the
    // request lands on slot 2 and the identity is the reference's frozen identity.
    ASSERT_TRUE(QMetaObject::invokeMethod(focusC, "clicked"));
    QCoreApplication::processEvents();
    EXPECT_EQ(relay->property("calls").toInt(), 3);
    EXPECT_EQ(relay->property("lastRequest").toInt(), slotRequest);
    EXPECT_EQ(relay->property("lastSlot").toInt(), 2);
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 2);
    EXPECT_EQ(harness.shell->canvasFocusIdentity(), identities.at(2));
    EXPECT_EQ(harness.submitted.size(), submittedBefore);

    // The role-based request stays resolvable at the shell level (the keyboard peek family
    // addresses the reference wherever it sits); with GT on slot 2 it names the same source.
    EXPECT_TRUE(harness.shell->requestCanvasFocus(gtRequest, 0));
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 2);

    // Once the focus slot and the reference slot are bound (the production Main.qml wiring),
    // the C entry reads as focused and re-clicking it requests Off, returning to the
    // comparison view.
    ASSERT_TRUE(bar->setProperty("canvasFocusSlot", 2));
    ASSERT_TRUE(QMetaObject::invokeMethod(focusC, "clicked"));
    QCoreApplication::processEvents();
    EXPECT_EQ(relay->property("calls").toInt(), 4);
    EXPECT_EQ(relay->property("lastRequest").toInt(), offRequest);
    EXPECT_TRUE(harness.shell->canvasFocusIdentity().isEmpty());
    EXPECT_EQ(harness.shell->canvasFocusSlot(), -1);
    EXPECT_EQ(harness.submitted.size(), submittedBefore);

    // Refusals change nothing: an out-of-range slot and an unknown request code.
    EXPECT_FALSE(harness.shell->requestCanvasFocus(slotRequest, 7));
    EXPECT_FALSE(harness.shell->requestCanvasFocus(9, 0));
    EXPECT_TRUE(harness.shell->canvasFocusIdentity().isEmpty());
    EXPECT_EQ(harness.submitted.size(), submittedBefore);

    // The original switching entries survive the new group and stay functional: mode buttons,
    // the resident pair-edge group and the fixed-GT candidate switch are visible in this
    // 3-source difference task, and the difference peek is offered next to the new
    // direct-look entries.
    auto* const sideModeButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("sideModeButton"));
    ASSERT_NE(sideModeButton, nullptr);
    EXPECT_TRUE(sideModeButton->isVisible());
    auto* const pairEdge0 = findItemByName(bar, QStringLiteral("pairEdgeButton-0"));
    ASSERT_NE(pairEdge0, nullptr);
    EXPECT_TRUE(pairEdge0->isVisible()) << visibleChainText(pairEdge0);
    auto* const switchCandidate =
        harness.root->findChild<QQuickItem*>(QStringLiteral("switchCandidateButton"));
    ASSERT_NE(switchCandidate, nullptr);
    EXPECT_TRUE(switchCandidate->isVisible()) << visibleChainText(switchCandidate);
    auto* const peekButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("differencePeekButton"));
    ASSERT_NE(peekButton, nullptr);
    EXPECT_TRUE(peekButton->isVisible()) << visibleChainText(peekButton);
    // And a mode entry still works: leaving Difference for side-by-side keeps the focus state
    // alone - view modes and the canvas focus are independent state.
    ASSERT_TRUE(QMetaObject::invokeMethod(sideModeButton, "clicked"));
    QCoreApplication::processEvents();
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(), ComparisonSurface::SideBySide);
    EXPECT_TRUE(harness.shell->canvasFocusIdentity().isEmpty());
}

// P05/V02: two-source sessions offer one entry per source; the GT badge follows the slot the
// session identifies as reference, and appears only once that reference is identified. A
// single-source session hides the whole bar, focus group included.
TEST(MainQmlContractTests, FullCanvasFocusGroupShowsOnlyApplicableEntriesPerSession) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(bar, nullptr);
    auto* const focusA = findItemByName(bar, QStringLiteral("canvasFocusAButton"));
    ASSERT_NE(focusA, nullptr);
    auto* const focusB = findItemByName(bar, QStringLiteral("canvasFocusBButton"));
    ASSERT_NE(focusB, nullptr);
    // Two sources means two entries; there is no C entry to find (item tree included).
    EXPECT_EQ(findItemByName(bar, QStringLiteral("canvasFocusCButton")), nullptr);
    const int gtRequest = static_cast<int>(ReviewShellController::CanvasFocusReference);
    const int slotRequest = static_cast<int>(ReviewShellController::CanvasFocusSourceSlot);

    // Two sources, no identified GT yet: A/B entries without any badge.
    EXPECT_EQ(harness.controller->sourceCount(), 2);
    EXPECT_TRUE(focusA->isVisible());
    EXPECT_TRUE(focusB->isVisible());
    EXPECT_FALSE(focusA->property("referenceBadge").toBool());
    EXPECT_FALSE(focusB->property("referenceBadge").toBool());
    // The shell refuses a reference request while no GT is identifiable.
    EXPECT_FALSE(harness.shell->requestCanvasFocus(gtRequest, 0));
    EXPECT_TRUE(harness.shell->canvasFocusIdentity().isEmpty());

    // Identifying the GT on slot 0 badges A's own entry and makes the request resolvable.
    identifyReferenceSlot(harness.snapshot, 0);
    harness.controller->refreshProjection();
    QCoreApplication::processEvents();
    ASSERT_EQ(harness.controller->referenceSourceIndex(), 0);
    EXPECT_TRUE(focusA->isVisible());
    EXPECT_TRUE(focusB->isVisible());
    EXPECT_TRUE(focusA->property("referenceBadge").toBool());
    EXPECT_FALSE(focusB->property("referenceBadge").toBool());
    const QStringList identities = harness.shell->activeSourceIdentities();
    ASSERT_EQ(identities.size(), 2);
    ASSERT_TRUE(harness.shell->requestCanvasFocus(gtRequest, 0));
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 0);
    EXPECT_EQ(harness.shell->canvasFocusIdentity(), identities.at(0));

    // EX-03: shrinking to one source keeps the bar (with the disabled tasks and the reason),
    // but the direct-look group and the pair controls still retire with the second source.
    harness.snapshot->sources.erase(harness.snapshot->sources.begin() + 1);
    harness.snapshot->presentedSources.erase(harness.snapshot->presentedSources.begin() + 1);
    identifyReferenceSlot(harness.snapshot, 0);
    harness.controller->refreshProjection();
    QCoreApplication::processEvents();
    EXPECT_EQ(harness.controller->sourceCount(), 1);
    EXPECT_TRUE(bar->isVisible());
    EXPECT_FALSE(focusA->isVisible());
    const QStringList remaining = harness.shell->activeSourceIdentities();
    ASSERT_EQ(remaining.size(), 1);
    EXPECT_EQ(harness.shell->canvasFocusIdentity(), remaining.at(0));
    EXPECT_FALSE(harness.shell->requestCanvasFocus(slotRequest, 1));
}

// P05: the focus names a source by frozen identity, so a source-set change that removes the
// focused source clears the focus instead of silently re-targeting whatever took its slot.
TEST(MainQmlContractTests, CanvasFocusClearsWhenFocusedSourceLeavesActiveSet) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    const QStringList identities = harness.shell->activeSourceIdentities();
    ASSERT_EQ(identities.size(), 3);
    const int slotRequest = static_cast<int>(ReviewShellController::CanvasFocusSourceSlot);
    ASSERT_TRUE(harness.shell->requestCanvasFocus(slotRequest, 1));
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 1);
    EXPECT_EQ(harness.shell->canvasFocusIdentity(), identities.at(1));

    // Remove source B (slot 1) from the session.
    harness.snapshot->sources.erase(harness.snapshot->sources.begin() + 1);
    harness.snapshot->presentedSources.erase(
        std::remove_if(harness.snapshot->presentedSources.begin(),
                       harness.snapshot->presentedSources.end(),
                       [](const application::PresentedSourceState& presented) {
                           return presented.sourceId == 1U;
                       }),
        harness.snapshot->presentedSources.end());
    identifyReferenceSlot(harness.snapshot, 2);
    harness.controller->refreshProjection();
    QCoreApplication::processEvents();

    EXPECT_TRUE(harness.shell->canvasFocusIdentity().isEmpty());
    EXPECT_EQ(harness.shell->canvasFocusSlot(), -1);
}

// P05: the production Main.qml wiring, exercised as shipped - no relay, no manual
// setProperty. Clicking 看A crosses the bar's signal into the shell action, and the shell's
// slot flows back through the bar and viewport bindings to the surface. Re-clicking the now
// checked entry requests Off and the bindings carry -1 all the way back.
TEST(MainQmlContractTests, FullCanvasFocusFlowsThroughTheRealMainQmlWiring) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(bar, nullptr);
    auto* const focusA = findItemByName(bar, QStringLiteral("canvasFocusAButton"));
    ASSERT_NE(focusA, nullptr);
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);

    EXPECT_EQ(harness.shell->canvasFocusSlot(), -1);
    EXPECT_EQ(bar->property("canvasFocusSlot").toInt(), -1);
    EXPECT_EQ(surface->property("canvasFocusSlot").toInt(), -1);
    EXPECT_FALSE(focusA->property("checked").toBool());

    ASSERT_TRUE(QMetaObject::invokeMethod(focusA, "clicked"));
    QCoreApplication::processEvents();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 0);
    EXPECT_EQ(bar->property("canvasFocusSlot").toInt(), 0);
    EXPECT_EQ(surface->property("canvasFocusSlot").toInt(), 0);
    EXPECT_TRUE(focusA->property("checked").toBool());

    // The checked state mirrors the shell through the binding; re-clicking it requests Off.
    ASSERT_TRUE(QMetaObject::invokeMethod(focusA, "clicked"));
    QCoreApplication::processEvents();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), -1);
    EXPECT_EQ(bar->property("canvasFocusSlot").toInt(), -1);
    EXPECT_EQ(surface->property("canvasFocusSlot").toInt(), -1);
    EXPECT_FALSE(focusA->property("checked").toBool());
}

TEST(MainQmlContractTests, ComparisonModeButtonsExitDirectLookEvenForTheCurrentLayout) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(bar, nullptr);
    ASSERT_NE(surface, nullptr);
    auto* const focusA = findItemByName(bar, QStringLiteral("canvasFocusAButton"));
    auto* const focusB = findItemByName(bar, QStringLiteral("canvasFocusBButton"));
    ASSERT_NE(focusA, nullptr);
    ASSERT_NE(focusB, nullptr);
    const auto commandsBefore = harness.submitted.size();
    for (const auto& [name, mode] :
         {std::pair{QStringLiteral("sideModeButton"), ComparisonSurface::SideBySide},
          std::pair{QStringLiteral("wipeModeButton"), ComparisonSurface::Wipe},
          std::pair{QStringLiteral("roiTripletTaskButton"), ComparisonSurface::RoiTriplet}}) {
        auto* const button = findItemByName(bar, name);
        ASSERT_NE(button, nullptr);
        for (auto* focus : {focusA, focusB}) {
            ASSERT_TRUE(QMetaObject::invokeMethod(focus, "clicked"));
            QCoreApplication::processEvents();
            EXPECT_GE(harness.shell->canvasFocusSlot(), 0);
            ASSERT_TRUE(QMetaObject::invokeMethod(button, "clicked"));
            QCoreApplication::processEvents();
            EXPECT_EQ(harness.shell->canvasFocusSlot(), -1);
            EXPECT_EQ(surface->property("canvasFocusSlot").toInt(), -1);
            EXPECT_EQ(bar->property("currentMode").toInt(), static_cast<int>(mode));
        }
    }
    EXPECT_EQ(harness.submitted.size(), commandsBefore) << "layout changes must not seek";
}

// V02: the source chip body is the per-source direct-look entry. One plain click on a chip
// enters that source's full-canvas view through the production Main.qml wiring, a second
// click on the same chip exits, and a click on another chip switches directly. Every switch
// is presentation state only: no playback command crosses the boundary (no seek, no
// re-pairing, no reopen), and the GT role, the committed pair, the presented frame, the view
// mode, the display order and the viewport's ROI/zoom/pan observation state all survive.
TEST(MainQmlContractTests, SourceChipDirectLookSwitchesWithoutTouchingMediaTruthOrObservation) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);
    auto* const strip = harness.root->findChild<QQuickItem*>(QStringLiteral("activeSourceStrip"));
    ASSERT_NE(strip, nullptr);
    // Chips are Repeater delegates: look them up through the item tree.
    auto* const chipA = findItemByName(strip, QStringLiteral("sourceChip-0"));
    ASSERT_NE(chipA, nullptr);
    auto* const chipB = findItemByName(strip, QStringLiteral("sourceChip-1"));
    ASSERT_NE(chipB, nullptr);

    // Stage a non-trivial observation context; every switch below must keep it.
    ASSERT_TRUE(QMetaObject::invokeMethod(surface,
                                          "restoreViewport",
                                          Q_ARG(qreal, 0.35),
                                          Q_ARG(qreal, 0.65),
                                          Q_ARG(qreal, 3.0),
                                          Q_ARG(bool, true),
                                          Q_ARG(qreal, 0.2),
                                          Q_ARG(qreal, 0.1),
                                          Q_ARG(qreal, 0.6),
                                          Q_ARG(qreal, 0.8)));
    EXPECT_DOUBLE_EQ(surface->property("viewScale").toDouble(), 3.0);

    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::Difference);
    QCoreApplication::processEvents();

    const QStringList identities = harness.shell->activeSourceIdentities();
    ASSERT_EQ(identities.size(), 3);
    const QStringList displayOrderBefore = harness.shell->displaySourceIdentities();
    const std::size_t submittedBefore = harness.submitted.size();
    const int referenceBefore = harness.controller->referenceSourceIndex();
    const int edgeBefore = harness.controller->effectiveDifferenceEdge();
    const qint64 frameBefore = harness.controller->currentFrame();
    const qulonglong epochBefore = harness.controller->sessionEpoch();
    const int viewModeBefore = harness.root->property("effectiveViewMode").toInt();

    // Enter B's direct look through the chip body (the exact path TapHandler takes).
    ASSERT_TRUE(QMetaObject::invokeMethod(
        strip, "chipClicked", Q_ARG(QVariant, QVariant::fromValue(chipB))));
    QCoreApplication::processEvents();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 1);
    EXPECT_EQ(harness.shell->canvasFocusIdentity(), identities.at(1));
    EXPECT_TRUE(chipB->property("isCanvasFocus").toBool());
    EXPECT_FALSE(chipA->property("isCanvasFocus").toBool());

    // Same chip again: exit back to the comparison view.
    ASSERT_TRUE(QMetaObject::invokeMethod(
        strip, "chipClicked", Q_ARG(QVariant, QVariant::fromValue(chipB))));
    QCoreApplication::processEvents();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), -1);
    EXPECT_TRUE(harness.shell->canvasFocusIdentity().isEmpty());
    EXPECT_FALSE(chipB->property("isCanvasFocus").toBool());

    // A different chip switches directly, without an Off step in between.
    ASSERT_TRUE(QMetaObject::invokeMethod(
        strip, "chipClicked", Q_ARG(QVariant, QVariant::fromValue(chipA))));
    QCoreApplication::processEvents();
    EXPECT_EQ(harness.shell->canvasFocusSlot(), 0);
    EXPECT_EQ(harness.shell->canvasFocusIdentity(), identities.at(0));

    // The invariant block: nothing but the presentation focus moved.
    EXPECT_EQ(harness.submitted.size(), submittedBefore);
    for (const auto& command : harness.submitted) {
        EXPECT_EQ(std::get_if<application::SeekFrameCommand>(&command), nullptr);
    }
    EXPECT_EQ(harness.controller->referenceSourceIndex(), referenceBefore);
    EXPECT_EQ(harness.controller->effectiveDifferenceEdge(), edgeBefore);
    EXPECT_EQ(harness.controller->currentFrame(), frameBefore);
    EXPECT_EQ(harness.controller->sessionEpoch(), epochBefore);
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(), viewModeBefore);
    EXPECT_EQ(harness.shell->displaySourceIdentities(), displayOrderBefore);
    EXPECT_DOUBLE_EQ(surface->property("viewCenterX").toDouble(), 0.35);
    EXPECT_DOUBLE_EQ(surface->property("viewCenterY").toDouble(), 0.65);
    EXPECT_DOUBLE_EQ(surface->property("viewScale").toDouble(), 3.0);
    EXPECT_TRUE(surface->property("roiEnabled").toBool());
    EXPECT_DOUBLE_EQ(surface->property("roiLeft").toDouble(), 0.2);
    EXPECT_DOUBLE_EQ(surface->property("roiTop").toDouble(), 0.1);
    EXPECT_DOUBLE_EQ(surface->property("roiRight").toDouble(), 0.6);
    EXPECT_DOUBLE_EQ(surface->property("roiBottom").toDouble(), 0.8);
}

// V02: the three-source pair selector names the two real files of each edge, so "which clip
// am I comparing" never hides behind the A/B/C slot letters. The letters stay available on
// the "label" role for the inspector rows.
// "任意比较对一步切换": the resident pair-edge button group. Three sources show three
// mutually exclusive buttons beside the mode tasks in every tier; the caption is the slot
// letters (A↔B / A↔C / B↔C) so the group fits the compact row, while the two REAL file
// names (pairLabel) ride on tooltip/helpText/Accessible.name - a same-letter relabel can
// never masquerade as a pair switch (V02, the old combo's contract carried over).
TEST(MainQmlContractTests, PairEdgeButtonGroupNamesRealFilesAndLightsOneEdge) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    // Name the sources like a real GT+two-outputs session; the projection's row filename is
    // the snapshot view's displayName.
    ASSERT_EQ(harness.snapshot->sources.size(), 3U);
    harness.snapshot->sources[0].displayName = "gt.mp4";
    harness.snapshot->sources[1].displayName = "model-1.mp4";
    harness.snapshot->sources[2].displayName = "model-2.mp4";
    harness.controller->refreshProjection();
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::Difference);
    QCoreApplication::processEvents();

    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(bar, nullptr);
    QQuickItem* const edges[3] = {findItemByName(bar, QStringLiteral("pairEdgeButton-0")),
                                  findItemByName(bar, QStringLiteral("pairEdgeButton-1")),
                                  findItemByName(bar, QStringLiteral("pairEdgeButton-2"))};
    for (auto* const edge : edges) {
        ASSERT_NE(edge, nullptr);
        EXPECT_TRUE(edge->isVisible()) << visibleChainText(edge);
    }
    // Captions come from the edge's session slots (String.fromCharCode(65 + slot)).
    EXPECT_EQ(edges[0]->property("text").toString(), QStringLiteral("A↔B"));
    EXPECT_EQ(edges[1]->property("text").toString(), QStringLiteral("A↔C"));
    EXPECT_EQ(edges[2]->property("text").toString(), QStringLiteral("B↔C"));

    // Every offered edge names its two real files; the accessible name of each button is
    // exactly that pairLabel, so hover and assistive tech read the real identity.
    const QVariantList edgeRows = harness.controller->differenceEdges();
    ASSERT_EQ(edgeRows.size(), 3);
    EXPECT_EQ(edgeRows.at(0).toMap().value(QStringLiteral("pairLabel")).toString(),
              QStringLiteral("gt.mp4 ↔ model-1.mp4"));
    EXPECT_EQ(edgeRows.at(1).toMap().value(QStringLiteral("pairLabel")).toString(),
              QStringLiteral("gt.mp4 ↔ model-2.mp4"));
    EXPECT_EQ(edgeRows.at(2).toMap().value(QStringLiteral("pairLabel")).toString(),
              QStringLiteral("model-1.mp4 ↔ model-2.mp4"));
    EXPECT_EQ(QQmlProperty(edges[1], QStringLiteral("Accessible.name"), qmlContext(edges[1]))
                  .read()
                  .toString(),
              QStringLiteral("gt.mp4 ↔ model-2.mp4"));
    // The slot-letter role stays for callers that address slots.
    EXPECT_EQ(edgeRows.at(0).toMap().value(QStringLiteral("label")).toString(),
              QStringLiteral("A ↔ B"));

    // Exactly one button is lit - the default edge A↔B; GT is an optional role, so the
    // candidate-only and reference pairs light up the same way once selected.
    EXPECT_TRUE(edges[0]->property("checked").toBool());
    EXPECT_FALSE(edges[1]->property("checked").toBool());
    EXPECT_FALSE(edges[2]->property("checked").toBool());
}

// The same group in a two-path task: one click switches the compared pair through the
// real command chain and NOTHING else - the mode stays exactly where it was (V02: no
// seek, no mode change, observation kept).
TEST(MainQmlContractTests, PairEdgeButtonGroupSwitchesThePairInOneClick) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(bar, nullptr);
    QQuickItem* const edges[3] = {findItemByName(bar, QStringLiteral("pairEdgeButton-0")),
                                  findItemByName(bar, QStringLiteral("pairEdgeButton-1")),
                                  findItemByName(bar, QStringLiteral("pairEdgeButton-2"))};
    for (auto* const edge : edges)
        ASSERT_NE(edge, nullptr);

    // Resident in every task - the pair is not a difference-only affordance anymore
    // (no pairRelevant gating): layout tasks and difference tasks all keep the group.
    for (const auto mode : {ReviewPreferencesController::ViewMode::SideBySide,
                            ReviewPreferencesController::ViewMode::ThreeUp,
                            ReviewPreferencesController::ViewMode::Wipe,
                            ReviewPreferencesController::ViewMode::Difference}) {
        harness.preferences.setViewMode(mode);
        harness.settle();
        for (auto* const edge : edges)
            EXPECT_TRUE(edge->isVisible()) << visibleChainText(edge);
    }

    // The switch itself, inside a two-path task: exclusive highlight, real command, no
    // mode change. The selection travels as SetActiveComparisonPairCommand through the
    // fake port (D07) and lands the way the application layer would land it.
    const auto landSubmittedPairCommand = [&harness]() -> void {
        ASSERT_TRUE(std::holds_alternative<application::SetActiveComparisonPairCommand>(
            harness.submitted.back()))
            << "the pair button must submit a real pair command, not something else";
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

    EXPECT_TRUE(edges[0]->property("checked").toBool());
    const std::size_t submittedBefore = harness.submitted.size();
    ASSERT_TRUE(QMetaObject::invokeMethod(edges[1], "clicked"));
    harness.settle();
    ASSERT_GT(harness.submitted.size(), submittedBefore)
        << "the pair button must submit a real pair command through the port";
    landSubmittedPairCommand();
    EXPECT_EQ(harness.controller->effectiveDifferenceEdge(), ComparisonSurface::Edge0And2);
    EXPECT_FALSE(edges[0]->property("checked").toBool());
    EXPECT_TRUE(edges[1]->property("checked").toBool());
    EXPECT_FALSE(edges[2]->property("checked").toBool());
    // V02 regression guard: the pair switch never switches the mode.
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(),
              static_cast<int>(ComparisonSurface::Difference));
}

// "任意比较对一步切换" fallback: the four full-group views (ThreeUp / ReferenceFocus /
// DualDifference / RoiTriplet) show every source at once, so choosing a pair from one of
// them returns to the last used two-path comparison mode on that pair - 并排 before any
// two-path mode was used, the remembered one afterwards. RoiTriplet is a full-group view
// because its shared-ROI windows cover all sources, not just the active pair.
TEST(MainQmlContractTests, PairSelectionFromFullGroupViewsReturnsToTheLastPairMode) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(bar, nullptr);
    QQuickItem* const edges[3] = {findItemByName(bar, QStringLiteral("pairEdgeButton-0")),
                                  findItemByName(bar, QStringLiteral("pairEdgeButton-1")),
                                  findItemByName(bar, QStringLiteral("pairEdgeButton-2"))};
    for (auto* const edge : edges)
        ASSERT_NE(edge, nullptr);

    const auto landSubmittedPairCommand = [&harness]() -> void {
        ASSERT_TRUE(std::holds_alternative<application::SetActiveComparisonPairCommand>(
            harness.submitted.back()));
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
    const auto clickEdge = [&harness, &landSubmittedPairCommand](QQuickItem* edge) -> void {
        ASSERT_TRUE(QMetaObject::invokeMethod(edge, "clicked"));
        harness.settle();
        landSubmittedPairCommand();
    };

    // First fallback, from ThreeUp: no two-path mode was used yet, so the pair click
    // lands on 并排 (SideBySide) with the chosen pair applied. This pass must run
    // before any mode cycling below - every two-path mode it enters is remembered.
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::ThreeUp);
    harness.settle();
    clickEdge(edges[1]);
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(),
              static_cast<int>(ComparisonSurface::SideBySide));
    EXPECT_EQ(harness.controller->effectiveDifferenceEdge(), ComparisonSurface::Edge0And2);

    // Remembered mode: use 分割线 (Wipe), go full-group again (RoiTriplet), and the
    // same click returns to Wipe - not to the initial default.
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::Wipe);
    harness.settle();
    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::RoiTriplet);
    harness.settle();
    clickEdge(edges[2]);
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(),
              static_cast<int>(ComparisonSurface::Wipe));
    EXPECT_EQ(harness.controller->effectiveDifferenceEdge(), ComparisonSurface::Edge1And2);

    // Pin the full-group set itself (last, because the cycling is remembered): a typo
    // in the QML boolean would otherwise narrow the fallback to a subset of the four
    // views.
    for (const auto mode : {ReviewPreferencesController::ViewMode::SideBySide,
                            ReviewPreferencesController::ViewMode::Wipe,
                            ReviewPreferencesController::ViewMode::Difference,
                            ReviewPreferencesController::ViewMode::AnalysisGrid}) {
        harness.preferences.setViewMode(mode);
        harness.settle();
        EXPECT_FALSE(harness.root->property("fullGroupView").toBool())
            << "two-path modes are not full-group views";
    }
    for (const auto mode : {ReviewPreferencesController::ViewMode::ThreeUp,
                            ReviewPreferencesController::ViewMode::ReferenceFocus,
                            ReviewPreferencesController::ViewMode::RoiTriplet,
                            ReviewPreferencesController::ViewMode::DualDifference}) {
        harness.preferences.setViewMode(mode);
        harness.settle();
        EXPECT_TRUE(harness.root->property("fullGroupView").toBool())
            << "every source-covering view is a full-group view";
    }
}

// C keeps its original meaning ("按 C → 参考不动，换另一个版本"): the fixed-GT candidate
// switch is a pure pair flip and never leaves the current view. The GT-anchored
// DualDifference is the case that would regress - its canvas does not follow the active
// edge (the layout takes the reference slot and the two non-reference slots), so the
// switch must keep it, while the EXPLICIT pair entries (button group, context menu,
// inspector rows) still apply the full-group fallback (the test above).
TEST(MainQmlContractTests, CandidateSwitchKeepsTheDualDifferenceCanvas) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    harness.preferences.setViewMode(ReviewPreferencesController::ViewMode::DualDifference);
    harness.settle();
    ASSERT_EQ(harness.root->property("effectiveViewMode").toInt(),
              static_cast<int>(ComparisonSurface::DualDifference));
    ASSERT_EQ(harness.controller->effectiveDifferenceEdge(), ComparisonSurface::Edge0And1);

    // The C key path runs through the same switchCandidateEdge the button and the folded
    // menu row call; this harness anchors the GT on slot 2 (C), so the flip from {A,B}
    // lands on {A,GT}.
    const std::size_t submittedBefore = harness.submitted.size();
    QVariant switched;
    ASSERT_TRUE(QMetaObject::invokeMethod(
        harness.root.get(), "switchCandidateEdge", Q_RETURN_ARG(QVariant, switched)));
    EXPECT_TRUE(switched.toBool());
    harness.settle();
    ASSERT_GT(harness.submitted.size(), submittedBefore)
        << "the candidate switch must submit a real pair command through the port";
    ASSERT_TRUE(std::holds_alternative<application::SetActiveComparisonPairCommand>(
        harness.submitted.back()));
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
    EXPECT_EQ(harness.controller->effectiveDifferenceEdge(), ComparisonSurface::Edge0And2);
    // The view never left the GT-anchored dual difference.
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(),
              static_cast<int>(ComparisonSurface::DualDifference));
}

// V03: the mode bar is organized by task. The four daily tasks - 并排 / 分割线 / 局部联动 /
// 差异定位 - are one-click top-level entries; the three secondary layouts (三联 / 参考聚焦 /
// 分析网格) live one level down in the labelled 布局 menu and keep driving the same ViewMode
// enum. The 局部联动 task reaches the existing RoiTriplet preset end-to-end: the surface
// maps it to the three-column panorama, the strip stages one window per source, and entering
// it is a pure view change (no playback command crosses the boundary).
TEST(MainQmlContractTests, ModeBarReflowsWithoutOverlappingActions) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    auto* const bar = harness.root->findChild<QQuickItem*>(QStringLiteral("compareModeBar"));
    ASSERT_NE(bar, nullptr);
    const QStringList names{QStringLiteral("sideModeButton"),
                            QStringLiteral("wipeModeButton"),
                            QStringLiteral("roiTripletTaskButton"),
                            QStringLiteral("diffModeButton"),
                            QStringLiteral("differencePeekButton"),
                            QStringLiteral("pairEdgeButton-0"),
                            QStringLiteral("pairEdgeButton-1"),
                            QStringLiteral("pairEdgeButton-2"),
                            QStringLiteral("switchCandidateButton"),
                            QStringLiteral("canvasFocusAButton"),
                            QStringLiteral("canvasFocusBButton"),
                            QStringLiteral("canvasFocusCButton"),
                            QStringLiteral("layoutModesButton"),
                            QStringLiteral("copyComparisonButton"),
                            QStringLiteral("inspectorToggleButton")};
    harness.window->show();
    for (const int width : {960, 1280, 1440, 1920}) {
        harness.window->resize(width, 720);
        for (const auto mode : {ReviewPreferencesController::ViewMode::SideBySide,
                                ReviewPreferencesController::ViewMode::Difference}) {
            harness.preferences.setViewMode(mode);
            QElapsedTimer layoutWait;
            layoutWait.start();
            while (layoutWait.elapsed() < 250) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
                QThread::msleep(5U);
            }
            std::vector<QRectF> occupied;
            std::vector<QString> occupiedNames;
            const auto rectText = [](const QRectF& rect) {
                return QStringLiteral("(%1,%2 %3x%4)")
                    .arg(rect.x())
                    .arg(rect.y())
                    .arg(rect.width())
                    .arg(rect.height())
                    .toStdString();
            };
            for (const auto& name : names) {
                auto* const button = findItemByName(bar, name);
                ASSERT_NE(button, nullptr) << name.toStdString();
                if (!button->isVisible()) {
                    continue;
                }
                const QRectF rect{button->mapToItem(bar, QPointF{}), button->size()};
                EXPECT_TRUE((QRectF{0, 0, bar->width(), bar->height()}.contains(rect)))
                    << width << " " << name.toStdString() << " rect=" << rectText(rect);
                for (std::size_t index = 0; index < occupied.size(); ++index) {
                    const bool intersects = rect.intersects(occupied[index]);
                    if (!intersects) {
                        continue;
                    }
                    // Subtree dump when the stacked-capsule signature appears: parent-relative
                    // x of every modeActions descendant tells whether the inner positioners ran.
                    if (name == QStringLiteral("switchCandidateButton")) {
                        std::function<void(QQuickItem*, const QString&)> dump;
                        dump = [&dump, &rectText](QQuickItem* node, const QString& indent) {
                            qDebug() << (indent + node->objectName() +
                                         " x=" + QString::number(node->x()) +
                                         " y=" + QString::number(node->y()) +
                                         " w=" + QString::number(node->width()));
                            for (QQuickItem* child : node->childItems()) {
                                dump(child, indent + QStringLiteral("  "));
                            }
                        };
                        if (auto* const flow =
                                findItemByName(bar, QStringLiteral("compareModeActions"))) {
                            dump(flow, QString{});
                        }
                    }
                    EXPECT_FALSE(intersects)
                        << width << " " << name.toStdString() << " rect=" << rectText(rect)
                        << " intersects " << occupiedNames[index].toStdString()
                        << " rect=" << rectText(occupied[index]);
                }
                occupied.push_back(rect);
                occupiedNames.push_back(name);
            }
            EXPECT_GE(occupied.size(), 10U);
            const QString evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
            if (!evidence.isEmpty()) {
                ASSERT_TRUE(QDir().mkpath(evidence));
                ASSERT_TRUE(harness.window->grabWindow().save(
                    QDir{evidence}.filePath(QStringLiteral("compare-toolbar-%1-%2.png")
                                                .arg(width)
                                                .arg(static_cast<int>(mode)))));
            }
        }
    }
}

TEST(MainQmlContractTests, ModeBarOrganizesTasksWithLayoutSubmenu) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const sideButton = harness.root->findChild<QQuickItem*>(QStringLiteral("sideModeButton"));
    ASSERT_NE(sideButton, nullptr);
    auto* const wipeButton = harness.root->findChild<QQuickItem*>(QStringLiteral("wipeModeButton"));
    ASSERT_NE(wipeButton, nullptr);
    auto* const roiTripletButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("roiTripletTaskButton"));
    ASSERT_NE(roiTripletButton, nullptr);
    auto* const diffButton = harness.root->findChild<QQuickItem*>(QStringLiteral("diffModeButton"));
    ASSERT_NE(diffButton, nullptr);
    auto* const surface = harness.root->findChild<QQuickItem*>(QStringLiteral("dualVideoSurface"));
    ASSERT_NE(surface, nullptr);

    // Four one-click tasks at the top level; the anonymous "…" overflow is gone.
    EXPECT_TRUE(sideButton->isVisible());
    EXPECT_TRUE(wipeButton->isVisible());
    EXPECT_TRUE(wipeButton->property("text").toString().contains(QStringLiteral("分割线")));
    EXPECT_TRUE(roiTripletButton->isVisible());
    EXPECT_TRUE(roiTripletButton->property("enabled").toBool());
    EXPECT_TRUE(diffButton->isVisible());
    EXPECT_TRUE(diffButton->property("text").toString().contains(QStringLiteral("差异定位")));
    EXPECT_EQ(harness.root->findChild<QObject*>(QStringLiteral("moreCompareModesButton")), nullptr);

    // The layout submenu carries the three secondary layouts and nothing else from the old
    // overflow: the RoiTriplet entry moved up, the dual-difference entry moved into the
    // difference menu.
    auto* const layoutButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("layoutModesButton"));
    ASSERT_NE(layoutButton, nullptr);
    EXPECT_TRUE(layoutButton->property("text").toString().contains(QStringLiteral("布局")));
    auto* const threeUpItem =
        harness.root->findChild<QObject*>(QStringLiteral("modeBarThreeUpItem"));
    ASSERT_NE(threeUpItem, nullptr);
    EXPECT_TRUE(threeUpItem->property("enabled").toBool());
    EXPECT_NE(harness.root->findChild<QObject*>(QStringLiteral("modeBarReferenceFocusItem")),
              nullptr);
    EXPECT_NE(harness.root->findChild<QObject*>(QStringLiteral("modeBarAnalysisGridItem")),
              nullptr);
    EXPECT_EQ(harness.root->findChild<QObject*>(QStringLiteral("roiTripletMenuItem")), nullptr);

    // A layout entry still drives the same enum, and the button names the active layout.
    ASSERT_TRUE(QMetaObject::invokeMethod(threeUpItem, "triggered"));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(),
              static_cast<int>(dvs::ui::ComparisonSurface::ThreeUp));
    EXPECT_TRUE(layoutButton->property("text").toString().contains(QStringLiteral("三联")));

    // The 局部联动 task reaches the real preset: mode, panorama mapping, strip and window
    // count, without submitting anything.
    const std::size_t submittedBefore = harness.submitted.size();
    ASSERT_TRUE(QMetaObject::invokeMethod(roiTripletButton, "clicked"));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(), 8);
    EXPECT_EQ(surface->property("viewMode").toInt(),
              static_cast<int>(dvs::ui::ComparisonSurface::ThreeUp));
    EXPECT_TRUE(roiTripletButton->property("checked").toBool());
    auto* const roiStrip = harness.root->findChild<QQuickItem*>(QStringLiteral("roiTripletStrip"));
    ASSERT_NE(roiStrip, nullptr);
    EXPECT_TRUE(roiStrip->property("visible").toBool());
    auto* const windowRepeater =
        harness.root->findChild<QObject*>(QStringLiteral("roiTripletWindowRepeater"));
    ASSERT_NE(windowRepeater, nullptr);
    EXPECT_EQ(windowRepeater->property("count").toInt(), 3);
    EXPECT_EQ(harness.submitted.size(), submittedBefore);

    // Back to a plain task the same way.
    ASSERT_TRUE(QMetaObject::invokeMethod(sideButton, "clicked"));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(),
              static_cast<int>(dvs::ui::ComparisonSurface::SideBySide));
    EXPECT_FALSE(roiStrip->property("visible").toBool());
    EXPECT_EQ(harness.submitted.size(), submittedBefore);

    // UX-13 S4 compact tier (960x640 sits inside the <= 680 window-height band): the same
    // task organization survives the merge - the four daily tasks stay on the row as
    // two-character segmented labels, the secondary layouts and the overflow clusters live
    // in the 更多 menu, and the anonymous overflow this test guards against stays gone.
    harness.window->resize(960, 640);
    harness.settle();
    harness.settleAnimations();
    EXPECT_TRUE(harness.root->property("compactChrome").toBool())
        << "tier diagnostics: window " << harness.window->width() << "x" << harness.window->height()
        << " at DPR " << harness.window->devicePixelRatio();
    EXPECT_TRUE(sideButton->isVisible());
    EXPECT_EQ(sideButton->property("text").toString(), QStringLiteral("并排"));
    EXPECT_TRUE(wipeButton->isVisible());
    EXPECT_TRUE(wipeButton->property("text").toString().contains(QStringLiteral("分割")))
        << "the compact tier shortens 分割线 to its two-character form (ruling Q2)";
    // EX-04: the wide-row helpText sentence survives the shortened label untouched.
    EXPECT_TRUE(wipeButton->property("helpText").toString().contains(QStringLiteral("分界线")));
    EXPECT_TRUE(roiTripletButton->isVisible());
    EXPECT_TRUE(roiTripletButton->property("text").toString().contains(QStringLiteral("局部")));
    EXPECT_TRUE(diffButton->isVisible());
    EXPECT_TRUE(diffButton->property("text").toString().contains(QStringLiteral("差异")));
    EXPECT_EQ(harness.root->findChild<QObject*>(QStringLiteral("moreCompareModesButton")), nullptr);
    auto* const compactMoreButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("compactModeMoreButton"));
    ASSERT_NE(compactMoreButton, nullptr);
    EXPECT_TRUE(compactMoreButton->isVisible());
    EXPECT_FALSE(layoutButton->isVisible()) << "the 布局 submenu folded into the 更多 menu";
    // The folded layout rows drive the same ViewMode enum and carry their digit shortcut.
    auto* const compactThreeUp =
        harness.root->findChild<QObject*>(QStringLiteral("compactThreeUpItem"));
    ASSERT_NE(compactThreeUp, nullptr);
    EXPECT_EQ(compactThreeUp->property("shortcutText").toString(), QStringLiteral("4"));
    EXPECT_TRUE(compactThreeUp->property("helpText").toString().contains(QStringLiteral("三联")));
    ASSERT_TRUE(QMetaObject::invokeMethod(compactThreeUp, "triggered"));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(),
              static_cast<int>(dvs::ui::ComparisonSurface::ThreeUp));
    ASSERT_TRUE(QMetaObject::invokeMethod(sideButton, "clicked"));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_EQ(harness.submitted.size(), submittedBefore);
}

// V03: with three sources and an identified GT, the difference-locating task recommends the
// GT-anchored dual difference by name, and entering it keeps the task button in charge (the
// button stays checked and names the 双参考 flavor). D2: the hold-to-peek GT entry follows
// the whole 差异定位 task - button and keyboard share one availability, so the dual layout
// (a GT-anchored difference flavour with the reference on screen) shows it too.
TEST(MainQmlContractTests, DualDifferenceGuidanceNamesTheBaseline) {
    ThreeSourceFocusHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;

    auto* const diffButton = harness.root->findChild<QQuickItem*>(QStringLiteral("diffModeButton"));
    ASSERT_NE(diffButton, nullptr);
    auto* const dualItem =
        harness.root->findChild<QObject*>(QStringLiteral("dualDifferenceMenuItem"));
    ASSERT_NE(dualItem, nullptr);
    // Menu rows only carry their visibility once the popup materializes them.
    auto* const diffMenu = harness.root->findChild<QObject*>(QStringLiteral("diffFlavorMenu"));
    ASSERT_NE(diffMenu, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(diffMenu, "open"));
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_TRUE(dualItem->property("visible").toBool());
    EXPECT_TRUE(dualItem->property("enabled").toBool());
    EXPECT_TRUE(dualItem->property("text").toString().contains(QStringLiteral("GT 基准")));
    auto* const peekButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("differencePeekButton"));
    ASSERT_NE(peekButton, nullptr);

    const std::size_t submittedBefore = harness.submitted.size();
    ASSERT_TRUE(QMetaObject::invokeMethod(dualItem, "triggered"));
    for (int iteration = 0; iteration < 8; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_EQ(harness.root->property("effectiveViewMode").toInt(), 9);
    EXPECT_TRUE(diffButton->property("checked").toBool());
    EXPECT_TRUE(diffButton->property("text").toString().contains(QStringLiteral("双参考")));
    // D2: the peek button and the ` key share one availability condition, and the
    // GT-anchored dual layout qualifies - no hidden-but-triggerable states either way.
    EXPECT_TRUE(peekButton->isVisible()) << visibleChainText(peekButton);
    EXPECT_TRUE(peekButton->property("enabled").toBool());
    // Entering a layout is still a pure view change.
    EXPECT_EQ(harness.submitted.size(), submittedBefore);
}

// V03: a three-source session without an identified GT must not be pushed into a dual
// difference against a silently chosen pseudo-baseline. The entry explains what is missing
// and stays disabled until a reference is set; the two pair-difference flavors remain the
// offered way to describe source-vs-source differences.
TEST(MainQmlContractTests, DualDifferenceWithoutReferenceStaysExplainedAndDisabled) {
    WorkspaceHarness harness;
    ASSERT_TRUE(harness.create()) << harness.error;
    // Grow the two-source session to three, without any identified reference.
    harness.snapshot->sources.push_back(application::SessionSourceView{
        .sourceId = 2U,
        .role = domain::ComparisonRole::kPrediction,
        .displayName = "C",
    });
    harness.snapshot->presentedSources.push_back(application::PresentedSourceState{
        .sourceId = 2U,
        .sourceFrameId = domain::FrameId{41},
        .matchKind = application::FrameMatchKind::ExactIndex,
    });
    harness.controller->refreshProjection();
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    ASSERT_EQ(harness.controller->sourceCount(), 3);
    EXPECT_LT(harness.controller->referenceSourceIndex(), 0);

    auto* const dualItem =
        harness.root->findChild<QObject*>(QStringLiteral("dualDifferenceMenuItem"));
    ASSERT_NE(dualItem, nullptr);
    auto* const diffMenu = harness.root->findChild<QObject*>(QStringLiteral("diffFlavorMenu"));
    ASSERT_NE(diffMenu, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(diffMenu, "open"));
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    EXPECT_TRUE(dualItem->property("visible").toBool());
    EXPECT_FALSE(dualItem->property("enabled").toBool());
    EXPECT_TRUE(dualItem->property("text").toString().contains(QStringLiteral("需先设置参考源")));
    auto* const pureItem = harness.root->findChild<QObject*>(QStringLiteral("diffPureMenuItem"));
    ASSERT_NE(pureItem, nullptr);
    EXPECT_TRUE(pureItem->property("enabled").toBool());

    // Identifying the reference turns the guidance on - same entry, now resolvable.
    identifyReferenceSlot(harness.snapshot, 1);
    harness.controller->refreshProjection();
    for (int iteration = 0; iteration < 5; ++iteration) {
        QCoreApplication::processEvents();
    }
    ASSERT_EQ(harness.controller->referenceSourceIndex(), 1);
    EXPECT_TRUE(dualItem->property("enabled").toBool());
    EXPECT_TRUE(dualItem->property("text").toString().contains(QStringLiteral("GT 基准")));
}

// Step-2 comparison export: the capture is the bare comparison picture - the rendered
// comparison with every overlapping overlay suppressed and no annotation bar. Cropping alone
// would keep the chrome, because the labels, badges, commands and the floating transport all
// overlap the picture rect.
TEST(MainQmlContractTests, ComparisonExportSuppressesSiblingOverlays) {
    // A synthetic tree: a picture with a chrome sibling inside the viewport, plus a transport
    // overlay one level further up (the PlayerOsc case). The capture must contain the picture
    // and none of the overlays - cropping alone would keep them, because they overlap the
    // picture rect.
    QQuickWindow window;
    window.resize(200, 100);
    window.show();
    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    QQmlComponent component{&engine};
    component.setData(R"qml(
import QtQuick
Item {
    // Stage level: the floating transport overlays the bottom of the picture, exactly like
    // PlayerOsc does over the comparison stage. It is a sibling of the viewport, not of the
    // picture, so a one-level suppression would miss it.
    Rectangle {
        objectName: "transport"
        x: 0
        y: 60
        width: 200
        height: 40
        color: "#ff0000"
    }
    Item {
        // Viewport level.
        anchors.fill: parent
        Rectangle {
            objectName: "picture"
            anchors.fill: parent
            color: "#204080"
        }
        Rectangle {
            objectName: "chrome"
            x: 40
            y: 20
            width: 80
            height: 40
            color: "#00ff00"
        }
    }
}
)qml",
                      QUrl{});
    if (component.status() != QQmlComponent::Ready) {
        qWarning() << "comparison-export chrome probe failed to compile:"
                   << component.errorString();
    }
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);
    std::unique_ptr<QObject> holder{component.create()};
    ASSERT_NE(holder, nullptr) << componentErrors(component);
    auto* const rootItem = qobject_cast<QQuickItem*>(holder.get());
    ASSERT_NE(rootItem, nullptr);
    rootItem->setParentItem(window.contentItem());
    rootItem->setSize(QSizeF{200.0, 100.0});
    for (int iteration = 0; iteration < 10; ++iteration) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    auto* const picture = rootItem->findChild<QQuickItem*>(QStringLiteral("picture"));
    ASSERT_NE(picture, nullptr);

    ComparisonExportController controller;
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("capture.png"));
    if (!controller.saveComparison(
            picture, QStringList{QStringLiteral("provenance line")}, QUrl::fromLocalFile(path))) {
        // grabWindow() yields nothing on a desktop that cannot render; the production path
        // reports exactly that instead of saving.
        if (controller.lastStatus().contains(QStringLiteral("无法抓取当前画面"))) {
            GTEST_SKIP() << "window capture unavailable on this desktop: "
                         << controller.lastStatus().toStdString();
        }
        FAIL() << controller.lastStatus().toStdString();
    }
    QImage saved;
    ASSERT_TRUE(saved.load(path));
    // +1 geometry family diagnostics: the settled window size against the request tells
    // whether an edge strip of unpainted buffer rides inside a window-level grab.
    qWarning() << "comparison-export synthetic window settled at" << window.width() << "x"
               << window.height() << "(requested 200x100)";
    // Every pixel the picture owns is picture-coloured: the chrome sibling never reaches the
    // capture. The sampling loop clamps to the picture's own device rect, inset one pixel -
    // the window buffer can carry an unpainted edge strip at the clip boundary from the +1
    // geometry family (white pixels drifting along the top edge; reclassified from "S2
    // leak"). The inset only skips that boundary row: the overlapping chrome sits INSIDE the
    // picture rect, so if the suppression walk ever missed it, this loop still fails - the
    // end-to-end suppression exercise is intact.
    const double dpr = window.devicePixelRatio();
    const QRectF pictureScene = picture->mapRectToScene(picture->boundingRect());
    const QRect sampleRect = QRect{static_cast<int>(pictureScene.x() * dpr) + 1,
                                   static_cast<int>(pictureScene.y() * dpr) + 1,
                                   static_cast<int>(pictureScene.width() * dpr) - 2,
                                   static_cast<int>(pictureScene.height() * dpr) - 2}
                                 .intersected(saved.rect());
    ASSERT_FALSE(sampleRect.isEmpty())
        << "empty sample rect; grab size " << saved.width() << "x" << saved.height();
    for (int y = sampleRect.top(); y <= sampleRect.bottom(); ++y) {
        for (int x = sampleRect.left(); x <= sampleRect.right(); ++x) {
            const QColor pixel = saved.pixelColor(x, y);
            ASSERT_TRUE(pixel.red() == 0x20 && pixel.green() == 0x40 && pixel.blue() == 0x80)
                << "viewport chrome leaked into the comparison capture at " << x << "," << y
                << " pixel=" << pixel.name().toStdString();
        }
    }
    // The provenance travels in the file's text metadata, never in the pixels.
    EXPECT_TRUE(saved.text(QStringLiteral("Description")).contains(QStringLiteral("provenance")));
}

// Step-2 comparison export wiring: the toolbar button copies the bare comparison picture to
// the clipboard, and the controller saves the same capture as a PNG whose provenance lives in
// the file's text metadata.
TEST(MainQmlContractTests, CopyComparisonButtonPutsBarePictureOnClipboard) {
    auto snapshot = std::make_shared<application::SessionSnapshot>();
    snapshot->graphicsReady = true;
    snapshot->sessionState = domain::SessionState::kReady;
    snapshot->playbackState = domain::PlaybackState::kPaused;
    snapshot->displayedFrame = domain::FrameId{11};
    snapshot->canonicalFrameCount = 12U;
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
            .sourceFrameId = domain::FrameId{11},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
        application::PresentedSourceState{
            .sourceId = 1U,
            .sourceFrameId = domain::FrameId{11},
            .matchKind = application::FrameMatchKind::ExactIndex,
        },
    };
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
    preferences.setViewMode(ReviewPreferencesController::ViewMode::Wipe);
    ReviewShellController shell{controller, preferences};
    ReviewSessionFacade facade{controller, preferences, shell};
    ComparisonExportController exportController;

    QQmlEngine engine;
    engine.addImportPath(
        QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
    engine.rootContext()->setContextProperty(QStringLiteral("reviewController"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewPreferences"), &preferences);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewSession"), &shell);
    engine.rootContext()->setContextProperty(QStringLiteral("reviewFacade"), &facade);
    engine.rootContext()->setContextProperty(QStringLiteral("comparisonExport"), &exportController);
    QQmlComponent component{&engine, QUrl{QStringLiteral("qrc:/qml/Main.qml")}};
    ASSERT_EQ(component.status(), QQmlComponent::Ready) << componentErrors(component);

    std::unique_ptr<QObject> root{
        component.createWithInitialProperties(defaultPilotWindowProperties())};
    ASSERT_NE(root, nullptr) << componentErrors(component);
    auto* const window = qobject_cast<QQuickWindow*>(root.get());
    ASSERT_NE(window, nullptr);
    window->resize(1440, 900);
    window->show();
    QCoreApplication::processEvents();

    auto* const copyButton = root->findChild<QQuickItem*>(QStringLiteral("copyComparisonButton"));
    ASSERT_NE(copyButton, nullptr);
    EXPECT_TRUE(copyButton->isVisible());
    auto* const saveButton = root->findChild<QQuickItem*>(QStringLiteral("saveComparisonButton"));
    ASSERT_NE(saveButton, nullptr);
    EXPECT_TRUE(saveButton->isVisible());
    auto* const viewport = root->findChild<QQuickItem*>(QStringLiteral("mediaViewportFocusTarget"));
    ASSERT_NE(viewport, nullptr);
    // The capture target is the comparison surface itself, not the whole viewport: the
    // viewport's chrome (labels, badges, commands) and the floating transport must stay out
    // of the shared image, and the controller suppresses every overlapping sibling up the
    // ancestor chain to achieve that.
    const QVariant pictureValue = viewport->property("comparisonPicture");
    auto* const picture = pictureValue.value<QQuickItem*>();
    ASSERT_NE(picture, nullptr);
    EXPECT_EQ(picture->parentItem()->parentItem(), viewport);

    auto* const clipboard = QGuiApplication::clipboard();
    ASSERT_NE(clipboard, nullptr);
    QImage sentinel(3, 3, QImage::Format_RGBA8888);
    sentinel.fill(Qt::black);
    if (QGuiApplication::platformName() == QStringLiteral("windows")) {
        // Materialize the tiny sentinel before giving up OLE ownership. This models the
        // existing native clipboard contents independently of Qt's deferred image object.
        bool seeded = false;
        for (int attempt = 0; attempt < 3 && !seeded; ++attempt) {
            clipboard->setImage(sentinel);
            seeded = clipboard->ownsClipboard() && OleFlushClipboard() == S_OK;
            if (!seeded) {
                QTest::qWait(50);
            }
        }
        ASSERT_TRUE(seeded);
        ASSERT_EQ(clipboard->image().size(), sentinel.size());

        // Hold OpenClipboard on another thread for the entire real capture and write.
        // Releasing the latch before assertions lets the worker close it on every outcome.
        std::latch ready{1};
        std::latch release{1};
        bool locked = false;
        std::jthread holder{[&] {
            locked = OpenClipboard(nullptr) != FALSE;
            ready.count_down();
            release.wait();
            if (locked) {
                CloseClipboard();
            }
        }};
        ready.wait();
        QVariant accepted;
        const bool invoked = QMetaObject::invokeMethod(
            root.get(), "copyComparisonImage", Q_RETURN_ARG(QVariant, accepted));
        release.count_down();
        holder.join();
        ASSERT_TRUE(locked);
        ASSERT_TRUE(invoked);
        if (exportController.lastStatus().contains(QStringLiteral("无法抓取当前画面"))) {
            GTEST_SKIP() << "window capture unavailable on this desktop";
        }
        EXPECT_FALSE(accepted.toBool());
        EXPECT_TRUE(exportController.lastStatus().contains(QStringLiteral("剪贴板")));
        EXPECT_TRUE(
            root->property("intentMessage").toString().contains(QStringLiteral("复制失败")));
        const QImage kept = clipboard->image();
        ASSERT_EQ(kept.size(), sentinel.size());
        EXPECT_EQ(kept.pixelColor(0, 0), sentinel.pixelColor(0, 0));
    } else {
        clipboard->setImage(sentinel);
    }

    for (int attempt = 0; attempt < 3; ++attempt) {
        ASSERT_TRUE(QMetaObject::invokeMethod(copyButton, "clicked"));
        if (!exportController.lastStatus().contains(QStringLiteral("剪贴板"))) {
            break;
        }
        QTest::qWait(50);
    }
    // grabWindow() yields nothing on a desktop that cannot render, and the production
    // path reports exactly that instead of copying: the self-hosted runner hit this
    // between attached sessions (run 37719185877) while the same test passed whenever
    // a session was attached. Skip only on that reported capture failure; a reported
    // success with the sentinel still on the clipboard stays a hard failure.
    if (exportController.lastStatus().contains(QStringLiteral("无法抓取当前画面"))) {
        GTEST_SKIP() << "window capture unavailable on this desktop: "
                     << exportController.lastStatus().toStdString();
    }
    ASSERT_TRUE(exportController.lastStatus().contains(QStringLiteral("已复制")))
        << exportController.lastStatus().toStdString();
    const QImage pasted = clipboard->image();
    ASSERT_FALSE(pasted.isNull());
    EXPECT_NE(pasted.size(), sentinel.size());
    // The capture is the picture's device-pixel rect with no annotation bar appended.
    const qreal devicePixelRatio = window->devicePixelRatio();
    EXPECT_NEAR(pasted.width(), picture->width() * devicePixelRatio, 3.0);
    EXPECT_NEAR(pasted.height(), picture->height() * devicePixelRatio, 3.0);

    // The same capture saves transactionally as a PNG file.
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString path = directory.filePath(QStringLiteral("comparison.png"));
    ASSERT_TRUE(exportController.saveComparison(
        picture, QStringList{QStringLiteral("A"), QStringLiteral("B")}, QUrl::fromLocalFile(path)));
    QFile saved{path};
    ASSERT_TRUE(saved.open(QIODevice::ReadOnly));
    const QByteArray bytes = saved.readAll();
    ASSERT_GT(bytes.size(), 1000);
    // PNG magic: the saved file is a real PNG.
    EXPECT_EQ(static_cast<std::uint8_t>(bytes[0]), 0x89U);
    EXPECT_EQ(bytes[1], 'P');
    EXPECT_EQ(bytes[2], 'N');
    EXPECT_EQ(bytes[3], 'G');
    EXPECT_TRUE(exportController.lastStatus().contains(QStringLiteral("已保存")))
        << exportController.lastStatus().toStdString();
}

} // namespace dvs::ui
