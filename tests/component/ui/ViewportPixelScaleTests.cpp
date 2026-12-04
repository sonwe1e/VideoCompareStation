#include "dvs/ui/ComparisonSurface.h"

#include <QCoreApplication>
#include <QDir>
#include <QJSValue>
#include <QKeyEvent>
#include <QMetaObject>
#include <QMouseEvent>
#include <QObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QWheelEvent>
#include <QtTest/qtestkeyboard.h>
#include <QtTest/qtestmouse.h>
#include <QtTest/qtestsystem.h>

#include <algorithm>
#include <gtest/gtest.h>
#include <memory>

namespace dvs::ui {
namespace {

class ViewportPixelScaleTests : public ::testing::Test {
protected:
    void SetUp() override {
        // Same import-path contract as MainQmlContractTests: the engine's default import
        // paths do not include the qml/ tree deployed next to the test binary, so without
        // this the QtQuick.Controls import fails with "module is not installed".
        engine_.addImportPath(
            QDir{QCoreApplication::applicationDirPath()}.filePath(QStringLiteral("qml")));
        // Exercise real viewport bindings and surface geometry without renderer services,
        // media, workers or playback. Pointer and keyboard cases add isolated Qt windows.
        QQmlComponent component{&engine_, QUrl{QStringLiteral("qrc:/qml/ComparisonViewport.qml")}};
        ASSERT_EQ(component.status(), QQmlComponent::Ready)
            << component.errorString().toStdString();
        const QVariantMap properties{
            {QStringLiteral("width"), 800},
            {QStringLiteral("height"), 600},
            {QStringLiteral("preferences"), QVariant::fromValue<QObject*>(nullptr)},
            {QStringLiteral("borderColor"), QStringLiteral("#000000")},
            {QStringLiteral("accentColor"), QStringLiteral("#ffffff")},
            {QStringLiteral("primaryTextColor"), QStringLiteral("#ffffff")},
            {QStringLiteral("mutedTextColor"), QStringLiteral("#888888")},
            {QStringLiteral("chromeVisible"), true},
            {QStringLiteral("effectiveViewMode"), ComparisonSurface::Single},
            {QStringLiteral("wipePosition"), 0.5},
            {QStringLiteral("selectedDifferenceExactness"), 0},
            {QStringLiteral("selectedDifferenceEdge"), QVariantMap{}},
            {QStringLiteral("differenceThresholdEnabled"), false},
            {QStringLiteral("differenceThresholdCode"), 0},
            {QStringLiteral("differenceThresholdPolicy"), 0},
            {QStringLiteral("differenceSuppressed"), false},
            {QStringLiteral("referenceSourceIndex"), 0},
            {QStringLiteral("sourceCount"), 1},
            {QStringLiteral("wipeMode"), false},
            {QStringLiteral("differenceMode"), false},
            {QStringLiteral("analysisGridMode"), false},
            {QStringLiteral("immersiveHudVisible"), false},
            {QStringLiteral("immersiveHudText"), QString{}},
            {QStringLiteral("showFramePending"), false},
            {QStringLiteral("currentFrame"), 0},
            {QStringLiteral("differenceUnavailableDetail"), QString{}},
            {QStringLiteral("combinedAlignmentStatus"), QString{}},
            {QStringLiteral("singleMode"), true},
            {QStringLiteral("differenceFirstSlot"), 0},
            {QStringLiteral("effectiveDifferenceEdge"), ComparisonSurface::Edge0And1},
            {QStringLiteral("sourceNames"), QVariantList{}},
            {QStringLiteral("sourceParentLabels"), QVariantList{}},
            {QStringLiteral("sourceFullPaths"), QVariantList{}},
            {QStringLiteral("sourceMediaInfo"), QVariantList{}},
            {QStringLiteral("frameErrorBannerVisible"), false},
            {QStringLiteral("errorDetail"), QString{}},
            {QStringLiteral("overlayVisible"), false},
            {QStringLiteral("hasErrors"), false},
            {QStringLiteral("busy"), false},
            {QStringLiteral("overlayTitle"), QString{}},
            {QStringLiteral("overlayDetail"), QString{}},
            {QStringLiteral("playbackActive"), false},
        };
        root_.reset(component.createWithInitialProperties(properties));
        ASSERT_NE(root_, nullptr) << component.errorString().toStdString();
        surface_ = root_->findChild<ComparisonSurface*>(QStringLiteral("dualVideoSurface"));
        badge_ = root_->findChild<QQuickItem*>(QStringLiteral("viewportPixelScaleBadge"));
        label_ = root_->findChild<QObject*>(QStringLiteral("viewportPixelScaleLabel"));
        ASSERT_NE(surface_, nullptr);
        ASSERT_NE(badge_, nullptr);
        ASSERT_NE(label_, nullptr);
    }

    static QVariantMap source(const int width,
                              const int height,
                              const int rotation = 0,
                              const int sarNumerator = 1,
                              const int sarDenominator = 1) {
        return {{QStringLiteral("width"), width},
                {QStringLiteral("height"), height},
                {QStringLiteral("rotationDegrees"), rotation},
                {QStringLiteral("sampleAspectNumerator"), sarNumerator},
                {QStringLiteral("sampleAspectDenominator"), sarDenominator}};
    }

    void setSources(const QVariantList& sources, const bool revealCanvasTools = true) {
        root_->setProperty("sourceMediaInfo", sources);
        root_->setProperty("sourceCount", sources.size());
        if (revealCanvasTools && root_->property("canvasToolsAvailable").toBool()) {
            root_->setProperty("canvasToolsRevealed", true);
        }
        QCoreApplication::processEvents();
    }

    [[nodiscard]] double percent() const {
        return badge_->property("effectivePercent").toDouble();
    }

    void clickBadge() {
        ASSERT_TRUE(QMetaObject::invokeMethod(badge_, "clicked"));
        QCoreApplication::processEvents();
    }

    void clickThroughWindow(QQuickItem* button) {
        ASSERT_NE(window_, nullptr);
        ASSERT_TRUE(button->isVisible());
        ASSERT_TRUE(button->isEnabled());
        ASSERT_GT(button->width(), 0.0);
        ASSERT_GT(button->height(), 0.0);
        const QPointF position =
            button->mapToScene(QPointF{button->width() * 0.5, button->height() * 0.5});
        const QPointF globalPosition = window_->mapToGlobal(position);
        QMouseEvent press{QEvent::MouseButtonPress,
                          position,
                          position,
                          globalPosition,
                          Qt::LeftButton,
                          Qt::LeftButton,
                          Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &press);
        QMouseEvent release{QEvent::MouseButtonRelease,
                            position,
                            position,
                            globalPosition,
                            Qt::LeftButton,
                            Qt::NoButton,
                            Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &release);
        QCoreApplication::processEvents();
    }

    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    std::unique_ptr<QObject> root_;
    ComparisonSurface* surface_ = nullptr;
    QQuickItem* badge_ = nullptr;
    QObject* label_ = nullptr;
};

TEST_F(ViewportPixelScaleTests, PortraitFitAndClickUseVideoContentInsteadOfLetterbox) {
    setSources({source(1080, 1920)});
    const double fittedPercent = surface_->height() / 1920.0 * 100.0;
    EXPECT_NEAR(percent(), fittedPercent, 0.001);
    EXPECT_TRUE(badge_->isVisible());
    EXPECT_EQ(label_->property("text").toString(), QStringLiteral("画面 31%"));
    const QVariantMap panel = surface_->sourcePanelRects().front().toMap();
    EXPECT_DOUBLE_EQ(panel.value(QStringLiteral("width")).toDouble(), surface_->width());
    EXPECT_NEAR(panel.value(QStringLiteral("contentWidth")).toDouble(), 336.375, 0.001);
    EXPECT_DOUBLE_EQ(panel.value(QStringLiteral("contentHeight")).toDouble(), 598.0);

    clickBadge();
    EXPECT_NEAR(surface_->viewScale(), 1920.0 / surface_->height(), 0.000001);
    EXPECT_TRUE(badge_->property("pixelExact").toBool());
    EXPECT_EQ(label_->property("text").toString(), QStringLiteral("100% 真实尺寸"));
    clickBadge();
    EXPECT_NEAR(percent(), 100.0, 0.001);
    EXPECT_NEAR(surface_->viewScale(), 1920.0 / surface_->height(), 0.000001);
}

TEST_F(ViewportPixelScaleTests, ReferenceAndWipeUseTheDisplayedSourceAndFullComposite) {
    setSources({source(1920, 1080), source(1080, 1920), source(1080, 1920)});
    root_->setProperty("referenceSourceIndex", 1);
    root_->setProperty("effectiveViewMode", ComparisonSurface::ReferenceFocus);
    EXPECT_EQ(badge_->property("sourceSlot").toInt(), 1);
    EXPECT_NEAR(percent(), surface_->height() / 1920.0 * 100.0, 0.001);

    root_->setProperty("effectiveDifferenceEdge", ComparisonSurface::Edge1And2);
    root_->setProperty("effectiveViewMode", ComparisonSurface::Wipe);
    root_->setProperty("wipeMode", true);
    for (const double split : {0.0, 0.25, 0.8, 1.0}) {
        root_->setProperty("wipePosition", split);
        EXPECT_EQ(badge_->property("sourceSlot").toInt(), 1);
        EXPECT_NEAR(percent(), surface_->height() / 1920.0 * 100.0, 0.001);
        EXPECT_TRUE(badge_->isVisible());
    }
    clickBadge();
    EXPECT_NEAR(percent(), 100.0, 0.001);
}

TEST_F(ViewportPixelScaleTests, CropClearAndRestoreRefreshRotatedContentGeometry) {
    setSources({source(1080, 1920, 90)});
    const double fittedPercent = surface_->width() / 1920.0 * 100.0;
    EXPECT_NEAR(percent(), fittedPercent, 0.001);
    surface_->setRoiNormalized(0.25, 0.1, 0.75, 0.9);
    EXPECT_NEAR(percent(), surface_->width() / 1536.0 * 100.0, 0.001);
    clickBadge();
    EXPECT_NEAR(percent(), 100.0, 0.001);
    EXPECT_TRUE(badge_->property("pixelExact").toBool());
    surface_->clearRoi();
    EXPECT_NEAR(percent(), fittedPercent, 0.001);
    surface_->restoreViewport(0.5, 0.5, 2.0, true, 0.25, 0.1, 0.75, 0.9);
    EXPECT_NEAR(percent(), surface_->width() / 1536.0 * 200.0, 0.001);
    EXPECT_TRUE(badge_->property("uniformScale").toBool());
    surface_->restoreViewport(0.5, 0.5, 1.0, false, 0.0, 0.0, 1.0, 1.0);
    EXPECT_NEAR(percent(), fittedPercent, 0.001);
    EXPECT_TRUE(badge_->property("uniformScale").toBool());
}

TEST_F(ViewportPixelScaleTests, NonSquarePixelsReportBothAxesWithoutClaimingTrueSize) {
    setSources({source(1920, 1080, 0, 4, 3)});
    EXPECT_NEAR(percent(), surface_->width() / 2560.0 * 100.0, 0.001);
    EXPECT_FALSE(badge_->property("uniformScale").toBool());
    EXPECT_EQ(label_->property("text").toString(), QStringLiteral("横 42% · 纵 31%"));
    clickBadge();
    EXPECT_NEAR(percent(), 100.0, 0.001);
    EXPECT_FALSE(badge_->property("pixelExact").toBool());
    EXPECT_EQ(label_->property("text").toString(), QStringLiteral("横 133% · 纵 100%"));
    clickBadge();
    EXPECT_NEAR(percent(), 100.0, 0.001);
    EXPECT_FALSE(badge_->property("pixelExact").toBool());

    setSources({source(160, 90, 0, 4, 3)});
    surface_->resetViewport();
    ASSERT_GT(percent(), 100.0);
    clickBadge();
    EXPECT_LT(surface_->viewScale(), 1.0);
    EXPECT_NEAR(badge_->property("horizontalPercent").toDouble(), 400.0 / 3.0, 0.001);
    EXPECT_NEAR(badge_->property("verticalPercent").toDouble(), 100.0, 0.001);
    EXPECT_FALSE(badge_->property("pixelExact").toBool());
    EXPECT_EQ(label_->property("text").toString(), QStringLiteral("横 133% · 纵 100%"));
    const double belowFitScale = surface_->viewScale();
    clickBadge();
    EXPECT_NEAR(surface_->viewScale(), belowFitScale, 0.000001);
    EXPECT_NEAR(percent(), 100.0, 0.001);
    EXPECT_FALSE(badge_->property("pixelExact").toBool());
}

TEST_F(ViewportPixelScaleTests, InvalidNearOneToOneAndClampedScalesStayHonest) {
    EXPECT_FALSE(badge_->isVisible());
    setSources({source(0, 1920)});
    EXPECT_FALSE(badge_->isVisible());
    setSources({source(800, 600)});
    EXPECT_FALSE(badge_->property("pixelExact").toBool());
    EXPECT_NE(label_->property("text").toString(), QStringLiteral("100% 真实尺寸"));
    clickBadge();
    EXPECT_TRUE(badge_->property("pixelExact").toBool());
    setSources({source(100000, 100000)});
    surface_->resetViewport();
    EXPECT_FALSE(badge_->property("targetReachable").toBool());
    EXPECT_FALSE(badge_->isEnabled());
    EXPECT_EQ(badge_->property("text").toString(), QStringLiteral("100% 不可达"));
    EXPECT_TRUE(
        badge_->property("targetLimitText").toString().contains(QStringLiteral("超过 64 倍上限")));
    EXPECT_TRUE(label_->property("text").toString().contains(QStringLiteral("超过 64 倍上限")));
    EXPECT_TRUE(label_->property("text").toString().startsWith(QStringLiteral("画面 <1%")));
    // Even a programmatic signal cannot perform an unreachable 100% action.
    clickBadge();
    EXPECT_DOUBLE_EQ(surface_->viewScale(), 1.0);
    surface_->zoomAt(0.5, 0.5, 1000.0);
    EXPECT_DOUBLE_EQ(surface_->viewScale(), 64.0);
    EXPECT_NEAR(percent(), surface_->height() / 100000.0 * 6400.0, 0.001);
    EXPECT_FALSE(badge_->property("pixelExact").toBool());

    // A fractional ROI may be smaller than one source pixel. Retain it, but do not
    // offer a native target whose displayed footprint has less than one pixel per axis.
    root_->setProperty("width", 400);
    setSources({source(160, 90)});
    surface_->restoreViewport(0.5, 0.5, 1.0, true, 0.0, 0.0, 0.001, 0.001);
    ASSERT_TRUE(surface_->roiEnabled());
    EXPECT_FALSE(badge_->isEnabled());
    EXPECT_TRUE(label_->property("text").toString().contains(QStringLiteral("显示范围不足")));
    EXPECT_TRUE(
        QQmlProperty::read(badge_, QStringLiteral("Accessible.description"), qmlContext(badge_))
            .toString()
            .contains(QStringLiteral("显示范围不足")));
    EXPECT_LE(badge_->x() + badge_->width(), 400.0);
    clickBadge();
    EXPECT_DOUBLE_EQ(surface_->viewScale(), 1.0);
    EXPECT_DOUBLE_EQ(surface_->roiRight(), 0.001);
    auto* const fit = root_->findChild<QQuickItem*>(QStringLiteral("viewportFitButton"));
    auto* const reset = root_->findChild<QQuickItem*>(QStringLiteral("viewportResetButton"));
    ASSERT_NE(fit, nullptr);
    ASSERT_NE(reset, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(fit, "clicked"));
    EXPECT_TRUE(surface_->roiEnabled());
    EXPECT_FALSE(badge_->isEnabled());
    ASSERT_TRUE(QMetaObject::invokeMethod(reset, "clicked"));
    EXPECT_FALSE(surface_->roiEnabled());
    EXPECT_TRUE(badge_->isEnabled());
}

TEST_F(ViewportPixelScaleTests, FixedActionFromAboveOneToOnePreservesObservation) {
    setSources({source(1920, 1080), source(1080, 1920), source(1080, 1920)});
    root_->setProperty("effectiveViewMode", ComparisonSurface::Wipe);
    root_->setProperty("wipeMode", true);
    root_->setProperty("effectiveDifferenceEdge", ComparisonSurface::Edge1And2);
    root_->setProperty("referenceSourceIndex", 1);
    root_->setProperty("currentFrame", 42);
    root_->setProperty("wipePosition", 0.3);
    surface_->restoreViewport(0.45, 0.55, 8.0, true, 0.1, 0.1, 0.9, 0.9);
    ASSERT_GT(percent(), 100.0);
    for (int repeat = 0; repeat < 2; ++repeat) {
        clickBadge();
        EXPECT_NEAR(percent(), 100.0, 0.001);
        EXPECT_NEAR(surface_->viewCenterX(), 0.45, 0.000001);
        EXPECT_NEAR(surface_->viewCenterY(), 0.55, 0.000001);
        EXPECT_TRUE(surface_->roiEnabled());
        EXPECT_DOUBLE_EQ(surface_->roiLeft(), 0.1);
        EXPECT_DOUBLE_EQ(surface_->roiTop(), 0.1);
        EXPECT_DOUBLE_EQ(surface_->roiRight(), 0.9);
        EXPECT_DOUBLE_EQ(surface_->roiBottom(), 0.9);
        EXPECT_EQ(surface_->differenceEdge(), ComparisonSurface::Edge1And2);
        EXPECT_EQ(surface_->referenceSlot(), 1);
        EXPECT_DOUBLE_EQ(surface_->wipePosition(), 0.3);
        EXPECT_EQ(root_->property("currentFrame").toInt(), 42);
    }
    // A larger visible area must stay in bounds near an edge; use zoomAt's existing clamp.
    surface_->restoreViewport(0.1, 0.9, 8.0, true, 0.1, 0.1, 0.9, 0.9);
    const double targetScale = surface_->viewScale() * 100.0 / percent();
    clickBadge();
    EXPECT_NEAR(surface_->viewCenterX(), 0.5 / targetScale, 0.000001);
    EXPECT_NEAR(surface_->viewCenterY(), 1.0 - 0.5 / targetScale, 0.000001);
}

TEST_F(ViewportPixelScaleTests, FitRetainsRoiAndResetClearsIt) {
    setSources({source(1920, 1080)});
    auto* const fit = root_->findChild<QQuickItem*>(QStringLiteral("viewportFitButton"));
    auto* const reset = root_->findChild<QQuickItem*>(QStringLiteral("viewportResetButton"));
    ASSERT_NE(fit, nullptr);
    ASSERT_NE(reset, nullptr);
    surface_->restoreViewport(0.45, 0.55, 4.0, true, 0.1, 0.2, 0.9, 0.8);
    ASSERT_TRUE(QMetaObject::invokeMethod(fit, "clicked"));
    EXPECT_DOUBLE_EQ(surface_->viewScale(), 1.0);
    EXPECT_DOUBLE_EQ(surface_->viewCenterX(), 0.5);
    EXPECT_DOUBLE_EQ(surface_->viewCenterY(), 0.5);
    EXPECT_TRUE(surface_->roiEnabled());
    EXPECT_DOUBLE_EQ(surface_->roiLeft(), 0.1);
    EXPECT_DOUBLE_EQ(surface_->roiTop(), 0.2);
    EXPECT_DOUBLE_EQ(surface_->roiRight(), 0.9);
    EXPECT_DOUBLE_EQ(surface_->roiBottom(), 0.8);
    surface_->zoomAt(0.5, 0.5, 3.0);
    ASSERT_TRUE(QMetaObject::invokeMethod(reset, "clicked"));
    EXPECT_FALSE(surface_->roiEnabled());
    EXPECT_DOUBLE_EQ(surface_->viewScale(), 1.0);
    EXPECT_DOUBLE_EQ(surface_->viewCenterX(), 0.5);
    EXPECT_DOUBLE_EQ(surface_->viewCenterY(), 0.5);
    // Reset must also fit and recenter a view that has no ROI to clear.
    surface_->restoreViewport(0.4, 0.6, 3.0, false, 0.0, 0.0, 1.0, 1.0);
    ASSERT_TRUE(QMetaObject::invokeMethod(reset, "clicked"));
    EXPECT_DOUBLE_EQ(surface_->viewScale(), 1.0);
    EXPECT_DOUBLE_EQ(surface_->viewCenterX(), 0.5);
    EXPECT_DOUBLE_EQ(surface_->viewCenterY(), 0.5);
}

TEST_F(ViewportPixelScaleTests, PointerActionReachesNativeSizeBelowFitAndPreservesRoi) {
    setSources({source(160, 90)});
    root_->setProperty("currentFrame", 42);
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(801, 601);
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    ASSERT_NE(viewport, nullptr);
    viewport->setSize(QSizeF{801.0, 601.0});
    viewport->setParentItem(window_->contentItem());
    window_->show();
    QCoreApplication::processEvents();
    ASSERT_EQ(window_->width(), 801);
    ASSERT_EQ(window_->height(), 601);
    ASSERT_DOUBLE_EQ(surface_->mapToScene(QPointF{}).x(), 1.0);
    ASSERT_DOUBLE_EQ(surface_->mapToScene(QPointF{}).y(), 1.0);
    const double dpr = window_->effectiveDevicePixelRatio();
    surface_->restoreViewport(0.4, 0.6, 2.0, false, 0.0, 0.0, 1.0, 1.0);
    ASSERT_GT(percent(), 100.0);
    for (int repeat = 0; repeat < 2; ++repeat) {
        clickThroughWindow(badge_);
        EXPECT_NEAR(surface_->viewScale(), 160.0 / (surface_->width() * dpr), 0.000001);
        EXPECT_LT(surface_->viewScale(), 1.0);
        EXPECT_DOUBLE_EQ(surface_->viewCenterX(), 0.5);
        EXPECT_DOUBLE_EQ(surface_->viewCenterY(), 0.5);
        EXPECT_NEAR(percent(), 100.0, 0.001);
        EXPECT_TRUE(badge_->property("pixelExact").toBool());
        EXPECT_EQ(label_->property("text").toString(), QStringLiteral("100% 真实尺寸"));
        EXPECT_FALSE(surface_->roiEnabled());
        EXPECT_EQ(root_->property("currentFrame").toInt(), 42);
    }
    surface_->restoreViewport(0.4, 0.6, 2.0, true, 0.125, 0.25, 0.875, 0.75);
    for (int repeat = 0; repeat < 2; ++repeat) {
        clickThroughWindow(badge_);
        EXPECT_NEAR(surface_->viewScale(), 120.0 / (surface_->width() * dpr), 0.000001);
        EXPECT_LT(surface_->viewScale(), 1.0);
        EXPECT_DOUBLE_EQ(surface_->viewCenterX(), 0.5);
        EXPECT_DOUBLE_EQ(surface_->viewCenterY(), 0.5);
        EXPECT_NEAR(percent(), 100.0, 0.001);
        EXPECT_TRUE(badge_->property("pixelExact").toBool());
        EXPECT_TRUE(surface_->roiEnabled());
        EXPECT_DOUBLE_EQ(surface_->roiLeft(), 0.125);
        EXPECT_DOUBLE_EQ(surface_->roiTop(), 0.25);
        EXPECT_DOUBLE_EQ(surface_->roiRight(), 0.875);
        EXPECT_DOUBLE_EQ(surface_->roiBottom(), 0.75);
        EXPECT_EQ(root_->property("currentFrame").toInt(), 42);
    }
    EXPECT_EQ(badge_->property("text").toString(), QStringLiteral("设为 100%"));
    const auto help = badge_->property("helpText").toString();
    EXPECT_TRUE(help.contains(QStringLiteral("非方形像素")));
    EXPECT_TRUE(help.contains(QStringLiteral("小于适应窗口")));
    EXPECT_TRUE(help.contains(QStringLiteral("完整 ROI 并居中")));
    EXPECT_TRUE(help.contains(QStringLiteral("放大上限")));
    EXPECT_TRUE(help.contains(QStringLiteral("64 倍")));
    EXPECT_TRUE(help.contains(QStringLiteral("实际倍率")));
    EXPECT_EQ(QQmlProperty::read(badge_, QStringLiteral("Accessible.name"), qmlContext(badge_))
                  .toString(),
              badge_->property("text").toString());
    EXPECT_TRUE(
        QQmlProperty::read(badge_, QStringLiteral("Accessible.description"), qmlContext(badge_))
            .toString()
            .contains(label_->property("text").toString()));
    for (const auto* name : {"viewportFitButton", "viewportResetButton"}) {
        auto* const button = root_->findChild<QQuickItem*>(QString::fromLatin1(name));
        ASSERT_NE(button, nullptr);
        EXPECT_FALSE(button->property("helpText").toString().isEmpty());
        EXPECT_EQ(
            QQmlProperty::read(button, QStringLiteral("Accessible.description"), qmlContext(button))
                .toString(),
            button->property("helpText").toString());
    }
}

TEST_F(ViewportPixelScaleTests, KeyboardActionUsesWindowDprAndLeavesTextInputAlone) {
    setSources({source(1920, 1080, 0, 4, 3)});
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(800, 600);
    auto* const item = qobject_cast<QQuickItem*>(root_.get());
    ASSERT_NE(item, nullptr);
    item->setParentItem(window_->contentItem());
    window_->show();
    badge_->forceActiveFocus();
    QCoreApplication::processEvents();
    ASSERT_TRUE(badge_->hasActiveFocus());
    EXPECT_TRUE(badge_->activeFocusOnTab());
    EXPECT_TRUE(badge_->property("blocksGlobalMediaShortcuts").toBool());
    EXPECT_NEAR(percent(), surface_->width() / 2560.0 * window_->devicePixelRatio() * 100.0, 0.001);
    const auto space = [&] {
        QKeyEvent press{QEvent::KeyPress, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" ")};
        QCoreApplication::sendEvent(window_.get(), &press);
        QKeyEvent release{QEvent::KeyRelease, Qt::Key_Space, Qt::NoModifier, QStringLiteral(" ")};
        QCoreApplication::sendEvent(window_.get(), &release);
        QCoreApplication::processEvents();
    };
    space();
    EXPECT_NEAR(percent(), 100.0, 0.001);
    EXPECT_FALSE(badge_->property("pixelExact").toBool());
    space();
    EXPECT_NEAR(percent(), 100.0, 0.001);

    QQmlComponent inputComponent{&engine_};
    inputComponent.setData(
        "import QtQuick; import QtQuick.Controls; Item { width: 800; height: 600; "
        "Dialog { objectName: \"zoomGuardDialog\"; modal: true; width: 240; height: 100; "
        "TextInput { objectName: \"zoomGuardInput\"; width: 100; height: 30 } } }",
        QUrl{});
    std::unique_ptr<QObject> input{inputComponent.create()};
    auto* const inputRoot = qobject_cast<QQuickItem*>(input.get());
    ASSERT_NE(inputRoot, nullptr) << inputComponent.errorString().toStdString();
    inputRoot->setParentItem(window_->contentItem());
    auto* const dialog = input->findChild<QObject*>(QStringLiteral("zoomGuardDialog"));
    auto* const inputItem = input->findChild<QQuickItem*>(QStringLiteral("zoomGuardInput"));
    ASSERT_NE(dialog, nullptr);
    ASSERT_NE(inputItem, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(dialog, "open"));
    QCoreApplication::processEvents();
    ASSERT_TRUE(dialog->property("visible").toBool());
    inputItem->forceActiveFocus();
    ASSERT_TRUE(inputItem->hasActiveFocus());
    surface_->zoomAt(0.5, 0.5, 2.0);
    const auto previousScale = surface_->viewScale();
    space();
    EXPECT_EQ(inputItem->property("text").toString(), QStringLiteral(" "));
    EXPECT_DOUBLE_EQ(surface_->viewScale(), previousScale);
}

TEST_F(ViewportPixelScaleTests, UnavailableControlsLeaveFocusAndTabChainUntilRecovery) {
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(800, 600);
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    ASSERT_NE(viewport, nullptr);
    viewport->setParentItem(window_->contentItem());
    QQmlComponent emptyComponent{&engine_, QUrl{QStringLiteral("qrc:/qml/EmptyReviewView.qml")}};
    std::unique_ptr<QObject> empty{emptyComponent.create()};
    auto* const cover = qobject_cast<QQuickItem*>(empty.get());
    ASSERT_NE(cover, nullptr) << emptyComponent.errorString().toStdString();
    cover->setParentItem(window_->contentItem());
    cover->setSize(QSizeF{800, 600});
    cover->setZ(35);
    QQuickItem* const buttons[]{
        badge_,
        root_->findChild<QQuickItem*>(QStringLiteral("viewportFitButton")),
        root_->findChild<QQuickItem*>(QStringLiteral("viewportResetButton"))};
    for (auto* button : buttons) {
        ASSERT_NE(button, nullptr);
    }
    window_->show();
    window_->requestActivate();
    QCoreApplication::processEvents();
    const auto key = [&](int value) {
        const QString text = value == Qt::Key_Space ? QStringLiteral(" ") : QString{};
        QKeyEvent press{QEvent::KeyPress, value, Qt::NoModifier, text};
        QCoreApplication::sendEvent(window_.get(), &press);
        QKeyEvent release{QEvent::KeyRelease, value, Qt::NoModifier, text};
        QCoreApplication::sendEvent(window_.get(), &release);
        QCoreApplication::processEvents();
    };
    struct State {
        const char* name;
        int sourceKind; // 0: none; 1: valid metadata; 2: invalid metadata.
        int frame;
        bool overlay;
        bool busy;
        bool chrome;
        bool badgeEnabled;
        bool commandsEnabled;
    };
    const State states[]{
        {"empty cover", 0, -1, false, false, true, false, false},
        {"initial loading", 1, -1, true, true, true, false, false},
        {"retained error overlay", 1, 7, true, false, true, false, false},
        {"hidden chrome", 1, 7, false, false, false, false, false},
        {"invalid metadata", 2, 7, false, false, true, false, true},
        {"busy retained frame", 1, 7, false, true, true, true, true},
        {"loaded recovery", 1, 7, false, false, true, true, true},
    };
    const auto apply = [&](const State& state) {
        setSources(state.sourceKind == 0
                       ? QVariantList{}
                       : QVariantList{source(state.sourceKind == 2 ? 0 : 1920, 1080)});
        root_->setProperty("currentFrame", state.frame);
        root_->setProperty("overlayVisible", state.overlay);
        root_->setProperty("busy", state.busy);
        root_->setProperty("chromeVisible", state.chrome);
        root_->setProperty("canvasToolsRevealed", state.commandsEnabled);
        cover->setVisible(state.sourceKind == 0);
        QCoreApplication::processEvents();
    };
    for (const auto& state : states) {
        SCOPED_TRACE(state.name);
        for (int index = 0; index < 3; ++index) {
            auto* const button = buttons[index];
            SCOPED_TRACE(button->objectName().toStdString());
            apply(states[6]);
            surface_->restoreViewport(0.4, 0.6, 2.0, true, 0.1, 0.2, 0.9, 0.8);
            button->forceActiveFocus();
            apply(state);
            const bool available = index == 0 ? state.badgeEnabled : state.commandsEnabled;
            EXPECT_EQ(button->isEnabled(), available);
            if (!available) {
                EXPECT_FALSE(button->hasActiveFocus());
                key(Qt::Key_Space);
                EXPECT_DOUBLE_EQ(surface_->viewScale(), 2.0);
                EXPECT_TRUE(surface_->roiEnabled());
            }
        }
        viewport->forceActiveFocus();
        bool visited[3]{false, false, false};
        // Nine steps cover all five real empty-screen actions and the three view controls.
        for (int step = 0; step < 9; ++step) {
            key(Qt::Key_Tab);
            for (int index = 0; index < 3; ++index) {
                visited[index] = visited[index] || window_->activeFocusItem() == buttons[index];
            }
        }
        for (int index = 0; index < 3; ++index) {
            SCOPED_TRACE(buttons[index]->objectName().toStdString());
            EXPECT_EQ(visited[index], index == 0 ? state.badgeEnabled : state.commandsEnabled);
        }
    }
}

// The unified double-click verb and the keyboard view commands share one set of viewport
// functions: toggleNativeFit flips between 100% and fit, zoomViewStep scales around the
// centre, and resetView clears the ROI on its way back to fit.
TEST_F(ViewportPixelScaleTests, ViewCommandFunctionsToggleNativeFitAndReset) {
    setSources({source(1920, 1080)});
    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "fitToWindow"));
    QCoreApplication::processEvents();
    const double fitPercent = percent();
    EXPECT_NE(fitPercent, 100.0);

    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "toggleNativeFit"));
    QCoreApplication::processEvents();
    EXPECT_NEAR(percent(), 100.0, 0.001);

    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "toggleNativeFit"));
    QCoreApplication::processEvents();
    EXPECT_NEAR(percent(), fitPercent, 0.001);

    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "zoomViewStep", Q_ARG(QVariant, 1.25)));
    QCoreApplication::processEvents();
    EXPECT_GT(percent(), fitPercent);
    EXPECT_LT(percent(), 100.0);

    // zoomToNativeSize is the Ctrl+0 path: it lands on 100% and stays there when already
    // native, instead of toggling back to fit.
    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "zoomToNativeSize"));
    QCoreApplication::processEvents();
    EXPECT_NEAR(percent(), 100.0, 0.001);
    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "zoomToNativeSize"));
    QCoreApplication::processEvents();
    EXPECT_NEAR(percent(), 100.0, 0.001);

    // resetView is more than fitToWindow: it drops a comparison ROI as well.
    surface_->setRoiNormalized(0.25, 0.25, 0.75, 0.75);
    QCoreApplication::processEvents();
    EXPECT_TRUE(surface_->roiEnabled());
    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "resetView"));
    QCoreApplication::processEvents();
    EXPECT_FALSE(surface_->roiEnabled());
    EXPECT_NEAR(percent(), fitPercent, 0.001);
}

TEST_F(ViewportPixelScaleTests, AnalysisAndViewActionsShareTheAvailableCanvas) {
    setSources({source(1920, 1080), source(1920, 1080)});
    root_->setProperty("effectiveViewMode", ComparisonSurface::SideBySide);
    root_->setProperty("singleMode", false);
    root_->setProperty("alignmentModeName", QStringLiteral("按帧号 (1:1)"));
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    auto* const commands = root_->findChild<QQuickItem*>(QStringLiteral("viewportViewCommands"));
    auto* const filter = root_->findChild<QQuickItem*>(QStringLiteral("viewportVideoFilterBadge"));
    auto* const grid = root_->findChild<QQuickItem*>(QStringLiteral("videoPixelGridButton"));
    auto* const analysis = root_->findChild<QQuickItem*>(QStringLiteral("analysisControlsChrome"));
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(commands, nullptr);
    ASSERT_NE(filter, nullptr);
    ASSERT_NE(grid, nullptr);
    ASSERT_NE(analysis, nullptr);
    window_ = std::make_unique<QQuickWindow>();
    viewport->setParentItem(window_->contentItem());
    window_->show();

    // Include the narrow standalone canvas, the minimum dockable canvas with wipe's
    // extra action, and the docked/undocked widths inside a 960 px window.
    for (const int width : {300, 400, 678, 600, 932}) {
        SCOPED_TRACE(width);
        window_->resize(width, 480);
        viewport->setSize(QSizeF{static_cast<qreal>(width), 480});
        root_->setProperty("wipeMode", width == 600);
        root_->setProperty("effectiveViewMode",
                           width == 600 ? ComparisonSurface::Wipe : ComparisonSurface::SideBySide);
        root_->setProperty("bottomOverlayInset", width == 600 ? 58 : 0);
        QCoreApplication::processEvents();
        QCoreApplication::processEvents();
        const QRectF safeArea = viewport->boundingRect().adjusted(
            8, 8, -8, -8 - root_->property("bottomOverlayInset").toReal());
        QList<QRectF> occupied;
        for (auto* item : {commands, badge_, filter, grid, analysis}) {
            SCOPED_TRACE(item->objectName().toStdString());
            ASSERT_TRUE(item->isVisible());
            const auto bounds = item->mapRectToItem(viewport, item->boundingRect());
            EXPECT_TRUE(safeArea.contains(bounds))
                << "x=" << bounds.x() << ", right=" << bounds.right();
            for (const auto& previous : occupied) {
                EXPECT_FALSE(bounds.intersects(previous));
            }
            occupied.push_back(bounds);
        }
        const auto* const scaleReadout = qobject_cast<QQuickItem*>(label_);
        ASSERT_NE(scaleReadout, nullptr);
        EXPECT_TRUE(badge_->boundingRect().contains(
            scaleReadout->mapRectToItem(badge_, scaleReadout->boundingRect())));
        EXPECT_FALSE(scaleReadout->property("truncated").toBool());
        if (width >= 400) {
            EXPECT_DOUBLE_EQ(grid->x() - (filter->x() + filter->width()), 8.0);
        }
        if (width == 932) {
            EXPECT_DOUBLE_EQ(occupied.front().bottom(), occupied.back().bottom());
        }
        for (auto* button : {filter, grid}) {
            EXPECT_GE(button->width(), 32.0);
            EXPECT_GE(button->height(), 32.0);
            const auto* const label = button->property("contentItem").value<QQuickItem*>();
            ASSERT_NE(label, nullptr);
            EXPECT_GE(label->width(), label->implicitWidth());
            EXPECT_LE(button->width(), std::max(32.0, label->implicitWidth() + 24.0));
        }
        const auto previousFilter = surface_->videoFilterMode();
        clickThroughWindow(filter);
        EXPECT_NE(surface_->videoFilterMode(), previousFilter);
        const bool previous = root_->property("pixelGridEnabled").toBool();
        clickThroughWindow(grid);
        EXPECT_NE(root_->property("pixelGridEnabled").toBool(), previous);
    }
}

// Auto sampling follows the badge's physical percent through the live binding: a clip the
// window itself magnifies at fit zoom samples nearest, and a clip the window downscales
// samples smoothly regardless of the fit-relative zoom (the 1009 P0-1 review counterexample).
TEST_F(ViewportPixelScaleTests, AutoSamplingFollowsTheBadgesPhysicalPercent) {
    setSources({source(320, 180)});
    EXPECT_DOUBLE_EQ(surface_->viewScale(), 1.0);
    EXPECT_GE(percent(), 200.0);
    EXPECT_DOUBLE_EQ(surface_->physicalScalePercent(), percent());
    EXPECT_EQ(surface_->effectiveVideoFilter(), ComparisonSurface::Nearest);

    setSources({source(3840, 2160)});
    EXPECT_LT(percent(), 200.0);
    EXPECT_DOUBLE_EQ(surface_->physicalScalePercent(), percent());
    EXPECT_EQ(surface_->effectiveVideoFilter(), ComparisonSurface::Bilinear);

    // Zooming the large clip to physical >= 200% flips Auto to nearest without any mode
    // change - the same number the badge shows decides the sampler.
    surface_->zoomAt(0.5, 0.5, 10.0);
    EXPECT_GE(percent(), 200.0);
    EXPECT_DOUBLE_EQ(surface_->physicalScalePercent(), percent());
    EXPECT_EQ(surface_->effectiveVideoFilter(), ComparisonSurface::Nearest);
}

// The per-source pixel readout (1009 plan C slice 3): hovering content issues one probe batch
// per source set, deliveries are gated on the still-current pixel coordinate for their slot,
// and rows format the raw YCbCr codes with the frame's bit depth and the source's metadata
// range - the numeric review path, presentation aligned with the image cursorPixel readout.
TEST_F(ViewportPixelScaleTests, PixelReadoutShowsPerSourceRowsAndDropsStaleDeliveries) {
    QVariantList sources;
    for (int slot = 0; slot < 2; ++slot) {
        QVariantMap info = source(slot == 0 ? 16 : 12, 9);
        info.insert(QStringLiteral("colorRange"),
                    slot == 0 ? QStringLiteral("Limited") : QStringLiteral("Full"));
        sources.push_back(info);
    }
    setSources(sources);
    auto* const plate = root_->findChild<QQuickItem*>(QStringLiteral("viewportPixelReadoutPlate"));
    auto* const rows = root_->findChild<QObject*>(QStringLiteral("pixelReadoutRows"));
    ASSERT_NE(plate, nullptr);
    ASSERT_NE(rows, nullptr);
    EXPECT_EQ(rows->property("count").toInt(), 2);
    EXPECT_FALSE(plate->property("visible").toBool());

    const auto move = [this](const qreal x, const qreal y) {
        ASSERT_TRUE(QMetaObject::invokeMethod(
            root_.get(), "handleNavigationMove", Q_ARG(QVariant, x), Q_ARG(QVariant, y)));
        QCoreApplication::processEvents();
    };
    const auto deliver = [this](QVariantMap result) {
        result.insert(QStringLiteral("requestId"), root_->property("pixelReadoutRequestId"));
        if (!result.contains(QStringLiteral("identityValid"))) {
            result.insert(QStringLiteral("identityValid"), surface_->presentedFrameValid());
            result.insert(QStringLiteral("frameId"), surface_->presentedFrameId());
            result.insert(QStringLiteral("sessionEpoch"), surface_->presentedSessionEpoch());
            result.insert(QStringLiteral("playbackGeneration"),
                          surface_->presentedPlaybackGeneration());
        }
        ASSERT_TRUE(QMetaObject::invokeMethod(
            root_.get(), "acceptPixelProbeResult", Q_ARG(QVariant, result)));
        QCoreApplication::processEvents();
    };
    const auto rowText = [this](const int slot) {
        QVariant text;
        if (!QMetaObject::invokeMethod(root_.get(),
                                       "pixelReadoutRowText",
                                       Q_RETURN_ARG(QVariant, text),
                                       Q_ARG(QVariant, slot))) {
            ADD_FAILURE() << "pixelReadoutRowText not invokable";
            return QString{};
        }
        return text.toString();
    };
    const auto batches = [this] { return root_->property("pixelReadoutBatchesIssued").toInt(); };

    surface_->publishPresentedFrameIdentity(true, 7U, 3U, 1U);
    // Single mode fits source 0 (16x9) by width; the viewport centre maps to normalized
    // (0.5, 0.5): pixel (8, 4) for the 16x9 slot and (6, 4) for the 12x9 slot.
    move(399, 299);
    EXPECT_TRUE(root_->property("pixelReadoutPositionValid").toBool());
    EXPECT_TRUE(plate->property("visible").toBool());
    EXPECT_EQ(batches(), 1);
    EXPECT_EQ(rowText(0), QStringLiteral("读取中…"));

    deliver({{QStringLiteral("valid"), true},
             {QStringLiteral("slot"), 0},
             {QStringLiteral("x"), 8},
             {QStringLiteral("y"), 4},
             {QStringLiteral("luma"), 200},
             {QStringLiteral("cb"), 90},
             {QStringLiteral("cr"), 180},
             {QStringLiteral("bitDepth"), 8}});
    EXPECT_TRUE(rowText(0).contains(QStringLiteral("Y 200  Cb 90  Cr 180  NV12 8-bit Limited")));

    deliver({{QStringLiteral("valid"), true},
             {QStringLiteral("slot"), 1},
             {QStringLiteral("x"), 6},
             {QStringLiteral("y"), 4},
             {QStringLiteral("luma"), 100},
             {QStringLiteral("cb"), 30},
             {QStringLiteral("cr"), 220},
             {QStringLiteral("bitDepth"), 10}});
    EXPECT_TRUE(rowText(1).contains(QStringLiteral("Y 100  Cb 30  Cr 220  P010 10-bit Full")));

    // A delivery from the position before the cursor moved on is dropped, not shown: the
    // row keeps the accepted sample and never mixes coordinates with foreign values.
    move(199, 149);
    EXPECT_EQ(batches(), 2);
    deliver({{QStringLiteral("valid"), true},
             {QStringLiteral("slot"), 0},
             {QStringLiteral("x"), 8},
             {QStringLiteral("y"), 4},
             {QStringLiteral("luma"), 111},
             {QStringLiteral("cb"), 11},
             {QStringLiteral("cr"), 11},
             {QStringLiteral("bitDepth"), 8}});
    EXPECT_TRUE(rowText(0).contains(QStringLiteral("Y 200  Cb 90  Cr 180  NV12 8-bit Limited")));

    // Failures carry no values, so they land without a position gate and name their reason.
    deliver({{QStringLiteral("valid"), false},
             {QStringLiteral("slot"), 1},
             {QStringLiteral("reason"), QStringLiteral("no-frame")}});
    EXPECT_EQ(rowText(1), QStringLiteral("帧未就绪"));

    // Leaving the content (or the error overlay arriving) retires the readout.
    move(399, 10);
    EXPECT_FALSE(root_->property("pixelReadoutPositionValid").toBool());
    EXPECT_FALSE(plate->property("visible").toBool());
    root_->setProperty("overlayVisible", true);
    move(399, 299);
    EXPECT_FALSE(root_->property("pixelReadoutPositionValid").toBool());
    root_->setProperty("overlayVisible", false);

    // A paused frame step re-samples the parked cursor; playback never does, so the render
    // loop gains no readback work while frames stream.
    move(399, 299);
    const int parked = batches();
    root_->setProperty("currentFrame", 42);
    surface_->publishPresentedFrameIdentity(true, 8U, 3U, 1U);
    QCoreApplication::processEvents();
    EXPECT_EQ(batches(), parked + 1);
    root_->setProperty("playbackActive", true);
    root_->setProperty("currentFrame", 43);
    surface_->publishPresentedFrameIdentity(true, 9U, 3U, 1U);
    QCoreApplication::processEvents();
    EXPECT_EQ(batches(), parked + 1);

    // A cursor that moves while frames stream must not spend a readback either: the readout
    // retires rather than sampling a position the picture has already moved past.
    move(399, 299);
    EXPECT_TRUE(root_->property("pixelReadoutPositionValid").toBool());
    EXPECT_TRUE(rowText(0).startsWith(QStringLiteral("冻结于第")));
    EXPECT_EQ(batches(), parked + 1);
    root_->setProperty("playbackActive", false);

    // Mouse jitter over one parked pixel must not turn into a readback per event: the same
    // position, frame and presented frame set is already answered.
    move(399, 299);
    const int settled = batches();
    move(399.1, 299.1);
    EXPECT_EQ(batches(), settled);
}

TEST_F(ViewportPixelScaleTests, LeavingTheViewportRetiresOnlyThePreviousHoverRequest) {
    setSources({source(16, 9)});
    surface_->publishPresentedFrameIdentity(true, 7U, 3U, 1U);
    auto* const navigation = root_->findChild<QQuickItem*>(QStringLiteral("viewportNavigation"));
    ASSERT_NE(navigation, nullptr);
    const auto hover = [this] {
        return QMetaObject::invokeMethod(
            root_.get(), "handleNavigationMove", Q_ARG(QVariant, 399), Q_ARG(QVariant, 299));
    };
    const auto batches = [this] { return root_->property("pixelReadoutBatchesIssued").toInt(); };
    ASSERT_TRUE(hover());
    ASSERT_EQ(batches(), 1);
    ASSERT_TRUE(QMetaObject::invokeMethod(navigation, "exited"));
    ASSERT_FALSE(root_->property("pixelReadoutPositionValid").toBool());
    ASSERT_TRUE(hover());
    EXPECT_EQ(batches(), 2);
    ASSERT_TRUE(hover());
    EXPECT_EQ(batches(), 2);

    root_->setProperty("chromeVisible", false);
    ASSERT_TRUE(hover());
    surface_->publishPresentedFrameIdentity(true, 8U, 3U, 1U);
    ASSERT_TRUE(hover());
    EXPECT_EQ(batches(), 2);
    root_->setProperty("chromeVisible", true);
    ASSERT_TRUE(hover());
    EXPECT_EQ(batches(), 3);
    root_->setProperty("visible", false);
    ASSERT_TRUE(hover());
    surface_->publishPresentedFrameIdentity(true, 9U, 3U, 1U);
    EXPECT_EQ(batches(), 3);
}

// The readout answers for the frame on screen. A delivery that describes another frame set (a
// seek or a source switch happened between the request and the answer) is dropped rather than
// shown next to the current position, a value that outlived its frame is labelled frozen instead
// of presented as current, and a failure from a replaced session is dropped too.
TEST_F(ViewportPixelScaleTests, PixelReadoutValidatesFrameIdentityAndLabelsFrozenValues) {
    setSources({source(16, 9)});
    auto* const plate = root_->findChild<QQuickItem*>(QStringLiteral("viewportPixelReadoutPlate"));
    ASSERT_NE(plate, nullptr);
    const auto move = [this](const qreal x, const qreal y) {
        ASSERT_TRUE(QMetaObject::invokeMethod(
            root_.get(), "handleNavigationMove", Q_ARG(QVariant, x), Q_ARG(QVariant, y)));
        QCoreApplication::processEvents();
    };
    const auto deliver = [this](QVariantMap result) {
        result.insert(QStringLiteral("requestId"), root_->property("pixelReadoutRequestId"));
        if (!result.contains(QStringLiteral("identityValid"))) {
            result.insert(QStringLiteral("identityValid"), surface_->presentedFrameValid());
            result.insert(QStringLiteral("frameId"), surface_->presentedFrameId());
            result.insert(QStringLiteral("sessionEpoch"), surface_->presentedSessionEpoch());
            result.insert(QStringLiteral("playbackGeneration"),
                          surface_->presentedPlaybackGeneration());
        }
        ASSERT_TRUE(QMetaObject::invokeMethod(
            root_.get(), "acceptPixelProbeResult", Q_ARG(QVariant, result)));
        QCoreApplication::processEvents();
    };
    const auto rowText = [this] {
        QVariant text;
        if (!QMetaObject::invokeMethod(root_.get(),
                                       "pixelReadoutRowText",
                                       Q_RETURN_ARG(QVariant, text),
                                       Q_ARG(QVariant, 0))) {
            ADD_FAILURE() << "pixelReadoutRowText not invokable";
            return QString{};
        }
        return text.toString();
    };
    // Identity of the frame set the surface presents, published by the render node the same way
    // a real probe answer is stamped.
    const auto present = [this](const qulonglong frameId,
                                const qulonglong sessionEpoch,
                                const qulonglong playbackGeneration) {
        ASSERT_TRUE(QMetaObject::invokeMethod(surface_,
                                              "publishPresentedFrameIdentity",
                                              Q_ARG(bool, true),
                                              Q_ARG(qulonglong, frameId),
                                              Q_ARG(qulonglong, sessionEpoch),
                                              Q_ARG(qulonglong, playbackGeneration)));
        QCoreApplication::processEvents();
    };
    const auto validResult = [](const qulonglong frameId,
                                const qulonglong sessionEpoch,
                                const qulonglong playbackGeneration) {
        return QVariantMap{
            {QStringLiteral("valid"), true},
            {QStringLiteral("identityValid"), true},
            {QStringLiteral("slot"), 0},
            {QStringLiteral("x"), 8},
            {QStringLiteral("y"), 4},
            {QStringLiteral("luma"), 200},
            {QStringLiteral("cb"), 90},
            {QStringLiteral("cr"), 180},
            {QStringLiteral("bitDepth"), 8},
            {QStringLiteral("frameId"), QVariant::fromValue(frameId)},
            {QStringLiteral("sessionEpoch"), QVariant::fromValue(sessionEpoch)},
            {QStringLiteral("playbackGeneration"), QVariant::fromValue(playbackGeneration)},
        };
    };

    // Frame 7 of session 3 / generation 1 is on screen; the parked cursor is answered by it.
    present(7U, 3U, 1U);
    move(399, 299);
    EXPECT_TRUE(plate->property("visible").toBool());
    deliver(validResult(7U, 3U, 1U));
    EXPECT_EQ(
        rowText(),
        QStringLiteral("像素 (8, 4)  Y 200  Cb 90  Cr 180  NV12 8-bit 范围未知 来源格式未知"));

    // The seek moved on to frame 8 before the answer arrived: the frame-7 answer is dropped, and
    // the value the row keeps is labelled as belonging to the frame it came from. The stale answer
    // carries different values, so accepting it would visibly change the row.
    present(8U, 3U, 1U);
    QVariantMap stale = validResult(7U, 3U, 1U);
    stale.insert(QStringLiteral("luma"), 111);
    stale.insert(QStringLiteral("cb"), 11);
    stale.insert(QStringLiteral("cr"), 11);
    deliver(stale);
    EXPECT_EQ(
        rowText(),
        QStringLiteral(
            "冻结于第 8 帧 · 像素 (8, 4)  Y 200  Cb 90  Cr 180  NV12 8-bit 范围未知 来源格式未知"));
    deliver(validResult(8U, 3U, 1U));
    EXPECT_EQ(
        rowText(),
        QStringLiteral("像素 (8, 4)  Y 200  Cb 90  Cr 180  NV12 8-bit 范围未知 来源格式未知"));

    // A value that is still displayed while the presented frame moved on is labelled frozen.
    present(9U, 3U, 1U);
    EXPECT_EQ(
        rowText(),
        QStringLiteral(
            "冻结于第 9 帧 · 像素 (8, 4)  Y 200  Cb 90  Cr 180  NV12 8-bit 范围未知 来源格式未知"));

    // A failure carries no frame of its own, so it is only honest while the screen still shows
    // the frame set the request was made against: a moved-on screen drops it instead of
    // overwriting the row with a stale complaint.
    deliver(QVariantMap{{QStringLiteral("valid"), false},
                        {QStringLiteral("identityValid"), true},
                        {QStringLiteral("frameId"), QVariant::fromValue<qulonglong>(8U)},
                        {QStringLiteral("sessionEpoch"), QVariant::fromValue<qulonglong>(3U)},
                        {QStringLiteral("playbackGeneration"), QVariant::fromValue<qulonglong>(1U)},
                        {QStringLiteral("slot"), 0},
                        {QStringLiteral("reason"), QStringLiteral("device-busy")}});
    EXPECT_EQ(
        rowText(),
        QStringLiteral(
            "冻结于第 9 帧 · 像素 (8, 4)  Y 200  Cb 90  Cr 180  NV12 8-bit 范围未知 来源格式未知"));

    // A source that is not already 4:2:0 was resampled into the frame planes the probe reads, so
    // the row says so instead of implying the file's own chroma survived.
    setSources({source(16, 9)});
    root_->setProperty(
        "sourceMediaInfo",
        QVariantList{QVariantMap{{QStringLiteral("width"), 16},
                                 {QStringLiteral("height"), 9},
                                 {QStringLiteral("pixelFormat"), QStringLiteral("yuv444p")}}});
    QCoreApplication::processEvents();
    deliver(validResult(9U, 3U, 1U));
    EXPECT_EQ(rowText(),
              QStringLiteral(
                  "像素 (8, 4)  Y 200  Cb 90  Cr 180  NV12 8-bit 范围未知 来源 yuv444p 已转换"));

    // The replacement happens to have the same frame number and pixel coordinate.
    const int previousBatches = root_->property("pixelReadoutBatchesIssued").toInt();
    ASSERT_TRUE(root_->setProperty("sourceEpoch", 4));
    move(399, 299);
    EXPECT_FALSE(plate->isVisible());
    EXPECT_EQ(root_->property("pixelReadoutBatchesIssued").toInt(), previousBatches);
    deliver(validResult(9U, 3U, 1U));
    EXPECT_EQ(rowText(), QStringLiteral("读取中…"));
    present(9U, 4U, 1U);
    move(399, 299);
    EXPECT_TRUE(plate->isVisible());
    EXPECT_EQ(rowText(), QStringLiteral("读取中…"));
    deliver(validResult(9U, 3U, 1U));
    EXPECT_EQ(rowText(), QStringLiteral("读取中…"));
    deliver(QVariantMap{{QStringLiteral("valid"), false},
                        {QStringLiteral("slot"), 0},
                        {QStringLiteral("reason"), QStringLiteral("missing-slot")}});
    EXPECT_EQ(rowText(), QStringLiteral("该源无帧"));
    present(10U, 4U, 1U);
    EXPECT_EQ(rowText(), QStringLiteral("读取中…"));
}

TEST_F(ViewportPixelScaleTests, PixelReadoutRejectsReplacedRequestsAndEveryIdentityDimension) {
    setSources({source(16, 9)});
    surface_->publishPresentedFrameIdentity(true, 7U, 3U, 1U);
    const auto move = [this](int x, int y) {
        ASSERT_TRUE(QMetaObject::invokeMethod(
            root_.get(), "handleNavigationMove", Q_ARG(QVariant, x), Q_ARG(QVariant, y)));
    };
    const auto deliver = [this](const QVariantMap& result) {
        ASSERT_TRUE(QMetaObject::invokeMethod(
            root_.get(), "acceptPixelProbeResult", Q_ARG(QVariant, result)));
    };
    const auto values = [this] {
        return root_->property("pixelReadoutResults").value<QJSValue>().toVariant().toMap();
    };
    move(399, 299);
    const int firstRequest = root_->property("pixelReadoutRequestId").toInt();
    QVariantMap sample{{QStringLiteral("valid"), true},
                       {QStringLiteral("identityValid"), true},
                       {QStringLiteral("requestId"), firstRequest},
                       {QStringLiteral("slot"), 0},
                       {QStringLiteral("x"), 8},
                       {QStringLiteral("y"), 4},
                       {QStringLiteral("frameId"), 7},
                       {QStringLiteral("sessionEpoch"), 3},
                       {QStringLiteral("playbackGeneration"), 1},
                       {QStringLiteral("luma"), 200}};
    deliver(sample);
    move(199, 149);
    move(399, 299);
    QVariantMap stale = sample;
    stale[QStringLiteral("luma")] = 111;
    deliver(stale);
    stale[QStringLiteral("valid")] = false;
    stale[QStringLiteral("reason")] = QStringLiteral("device-busy");
    deliver(stale);
    const auto accepted = [&values] { return values().value(QStringLiteral("0")).toMap(); };
    EXPECT_EQ(accepted().value(QStringLiteral("luma")).toInt(), 200);
    sample[QStringLiteral("requestId")] = root_->property("pixelReadoutRequestId");
    for (const QString& key : {QStringLiteral("frameId"),
                               QStringLiteral("sessionEpoch"),
                               QStringLiteral("playbackGeneration")}) {
        stale = sample;
        stale[key] = stale[key].toInt() + 1;
        stale[QStringLiteral("luma")] = 111;
        deliver(stale);
        EXPECT_EQ(accepted().value(QStringLiteral("luma")).toInt(), 200) << key.toStdString();
    }
    root_->setProperty("playbackActive", true);
    sample[QStringLiteral("luma")] = 111;
    deliver(sample);
    EXPECT_EQ(accepted().value(QStringLiteral("luma")).toInt(), 200);
}

// The peek indicator names the source the difference canvas is showing and stays up for as long as
// the peek holds, so a locked peek cannot be mistaken for the difference view once the transient
// HUD line has faded. It is absent outside difference mode and while the peek is off.
TEST_F(ViewportPixelScaleTests, PeekIndicatorNamesTheReferenceSourceWhileThePeekHolds) {
    auto* const indicator =
        root_->findChild<QQuickItem*>(QStringLiteral("differencePeekIndicator"));
    ASSERT_NE(indicator, nullptr);
    // The plate's text lives in a child Text item; the plate itself carries no text property.
    const auto indicatorText = [indicator] {
        QString text;
        for (QQuickItem* const child : indicator->childItems()) {
            QVariant label = child->property("text");
            if (label.isValid() && label.typeId() == QMetaType::QString) {
                text = label.toString();
            }
        }
        return text;
    };

    root_->setProperty("differenceMode", true);
    QCoreApplication::processEvents();
    EXPECT_FALSE(indicator->property("visible").toBool());

    root_->setProperty("pixelReadoutPositionValid", true);
    root_->setProperty("differencePeekActive", true);
    root_->setProperty("differenceSuppressed", true);
    root_->setProperty("differencePeekTargetLabel", QStringLiteral("B · clip.mp4"));
    QCoreApplication::processEvents();
    EXPECT_TRUE(indicator->property("visible").toBool());
    EXPECT_FALSE(root_->property("pixelReadoutPositionValid").toBool());
    EXPECT_TRUE(indicatorText().contains(QStringLiteral("直看 GT")));
    EXPECT_TRUE(indicatorText().contains(QStringLiteral("B · clip.mp4")));

    // The lock is stated on the plate itself, not only in the message that fades away.
    root_->setProperty("differencePeekLocked", true);
    QCoreApplication::processEvents();
    EXPECT_TRUE(indicatorText().contains(QStringLiteral("已锁定")));

    root_->setProperty("differencePeekActive", false);
    QCoreApplication::processEvents();
    EXPECT_FALSE(indicator->property("visible").toBool());
}

TEST_F(ViewportPixelScaleTests, ImmersivePlaybackMessageFitsTheCanvasAtBothWidths) {
    const QString message = QStringLiteral("播放中 · 第 12345 / 36000 帧 · 目标 1.00× · "
                                           "实际 0.97× · 播放器跳过 12 组");
    root_->setProperty("chromeVisible", false);
    root_->setProperty("immersiveHudText", message);
    auto* const hud = root_->findChild<QQuickItem*>(QStringLiteral("immersiveReviewHud"));
    ASSERT_NE(hud, nullptr);
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    ASSERT_NE(viewport, nullptr);
    window_ = std::make_unique<QQuickWindow>();
    viewport->setParentItem(window_->contentItem());
    window_->resize(900, 240);
    viewport->setSize(window_->size());
    window_->show();
    static_cast<void>(window_->grabWindow());
    root_->setProperty("immersiveHudVisible", true);
    qreal wideHeight = 0;
    for (const int width : {900, 300}) {
        window_->resize(width, 240);
        viewport->setSize(window_->size());
        ASSERT_TRUE(QTest::qWaitFor([&] { return hud->opacity() >= 0.99; }))
            << "visible=" << hud->isVisible() << " exposed=" << window_->isExposed()
            << " opacity=" << hud->opacity();
        const QImage shot = window_->grabWindow();
        ASSERT_FALSE(shot.isNull());
        ASSERT_TRUE(hud->isVisible());
        const qreal scale = static_cast<qreal>(shot.width()) / width;
        const QPointF origin = hud->mapToScene(QPointF());
        const QRect hudPixels(qRound(origin.x() * scale),
                              qRound(origin.y() * scale),
                              qRound(hud->width() * scale),
                              qRound(hud->height() * scale));
        const QRect interior = hudPixels.adjusted(3, 3, -3, -3).intersected(shot.rect());
        int brightPixels = 0;
        for (int y = interior.top(); y <= interior.bottom(); ++y) {
            for (int x = interior.left(); x <= interior.right(); ++x) {
                if (qGray(shot.pixel(x, y)) > 160) {
                    ++brightPixels;
                }
            }
        }
        EXPECT_GT(brightPixels, 30);
        EXPECT_GE(hud->x(), 12.0);
        EXPECT_LE(hud->x() + hud->width(), width - 12.0);
        if (width == 900) {
            wideHeight = hud->height();
        } else {
            EXPECT_GT(hud->height(), wideHeight);
            const QString evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
            if (!evidence.isEmpty()) {
                ASSERT_TRUE(QDir().mkpath(evidence));
                EXPECT_TRUE(
                    shot.save(QDir(evidence).filePath(QStringLiteral("immersive-narrow.png"))));
            }
        }
    }
}

TEST_F(ViewportPixelScaleTests, NarrowCanvasKeepsFullAlignmentDetailsOffThePictureUntilOpened) {
    setSources({source(1920, 1080), source(1920, 1080)});
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(400, 254);
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    ASSERT_NE(viewport, nullptr);
    viewport->setSize(window_->size());
    viewport->setParentItem(window_->contentItem());
    root_->setProperty("currentFrame", 41);
    root_->setProperty("alignmentModeName", QStringLiteral("人工锚点"));
    root_->setProperty("differenceMode", true);
    root_->setProperty("inexactReason", QStringLiteral("源 B 时间戳不同"));
    root_->setProperty("sourceNames",
                       QStringList{QStringLiteral("A.mp4"), QStringLiteral("B.mp4")});
    window_->show();
    static_cast<void>(window_->grabWindow());
    auto* const button = root_->findChild<QQuickItem*>(QStringLiteral("alignmentDetailsButton"));
    auto* const popup = root_->findChild<QObject*>(QStringLiteral("alignmentDetailsPopup"));
    auto* const text = root_->findChild<QQuickItem*>(QStringLiteral("alignmentDetailText"));
    auto* const warning = root_->findChild<QQuickItem*>(QStringLiteral("inexactDifferenceBanner"));
    auto* const missing =
        root_->findChild<QQuickItem*>(QStringLiteral("differenceUnavailableOverlay"));
    auto* const error = root_->findChild<QQuickItem*>(QStringLiteral("frameErrorBanner"));
    ASSERT_NE(button, nullptr);
    ASSERT_NE(popup, nullptr);
    ASSERT_NE(text, nullptr);
    ASSERT_NE(warning, nullptr);
    ASSERT_NE(missing, nullptr);
    ASSERT_NE(error, nullptr);
    EXPECT_FALSE(button->isVisible());
    const QString mapping =
        QStringLiteral("B：第 45 帧（锚点 +3 帧，100%）\n"
                       "B：已按序列映射，置信度 82%，第 48 帧缺失、第 52 帧重复\n"
                       "B：手动锚点 42↔45");
    root_->setProperty("combinedAlignmentStatus", mapping);
    static_cast<void>(window_->grabWindow());
    ASSERT_TRUE(button->isVisible());
    EXPECT_TRUE(button->activeFocusOnTab());
    EXPECT_GE(button->height(), 32);
    const auto bounds = [](const QQuickItem* item) {
        return item->mapRectToScene(item->boundingRect());
    };
    ASSERT_TRUE(warning->isVisible());
    EXPECT_FALSE(bounds(button).intersects(bounds(warning)));
    root_->setProperty("frameErrorBannerVisible", true);
    root_->setProperty("errorDetail", QStringLiteral("无法打开替换文件，仍显示上一帧。"));
    ASSERT_TRUE(error->isVisible());
    EXPECT_FALSE(bounds(error).intersects(bounds(warning)));
    EXPECT_FALSE(bounds(button).intersects(bounds(error)));
    root_->setProperty("frameErrorBannerVisible", false);
    root_->setProperty("differenceUnavailableDetail", QStringLiteral("B 在此位置缺帧"));
    ASSERT_TRUE(missing->isVisible());
    EXPECT_FALSE(bounds(button).intersects(bounds(missing)));
    root_->setProperty("differenceUnavailableDetail", QString{});
    const QString evidence = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    const auto capture = [&](const QString& filename) {
        if (!evidence.isEmpty()) {
            ASSERT_TRUE(QDir().mkpath(evidence));
            ASSERT_TRUE(window_->grabWindow().save(QDir(evidence).filePath(filename)));
        }
    };
    capture(QStringLiteral("alignment-status-compact.png"));
    QTest::mouseClick(window_.get(),
                      Qt::LeftButton,
                      Qt::NoModifier,
                      button->mapToScene(button->boundingRect().center()).toPoint());
    ASSERT_TRUE(popup->property("visible").toBool());
    const QString heading = QStringLiteral("打开时的第 42 帧\n");
    EXPECT_EQ(text->property("text").toString(), heading + mapping);
    auto* const bar = root_->findChild<QQuickItem*>(QStringLiteral("alignmentDetailScrollBar"));
    ASSERT_NE(bar, nullptr);
    EXPECT_FALSE(bar->isVisible());
    capture(QStringLiteral("alignment-status-details.png"));
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    ASSERT_FALSE(popup->property("visible").toBool());
    const QString longReport =
        (mapping + QLatin1Char{'\n'}).repeated(12) + QStringLiteral("分析完成");
    root_->setProperty("combinedAlignmentStatus", longReport);
    button->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window_.get(), Qt::Key_Space);
    ASSERT_TRUE(popup->property("visible").toBool());
    root_->setProperty("currentFrame", 1);
    root_->setProperty("combinedAlignmentStatus", QStringLiteral("下一帧的映射"));
    static_cast<void>(window_->grabWindow());
    EXPECT_LE(popup->property("height").toReal(), window_->height() - 24);
    EXPECT_GT(text->property("contentHeight").toReal(), popup->property("height").toReal());
    EXPECT_TRUE(bar->isVisible());
    EXPECT_GE(bounds(bar).left(), bounds(text).right() - text->property("rightPadding").toReal());
    QTest::keyClick(window_.get(), Qt::Key_End, Qt::ControlModifier);
    EXPECT_EQ(text->property("cursorPosition").toInt(), heading.size() + longReport.size());
    auto* const scroll = root_->findChild<QObject*>(QStringLiteral("alignmentDetailScroll"));
    ASSERT_NE(scroll, nullptr);
    auto* const flickable = scroll->property("contentItem").value<QQuickItem*>();
    ASSERT_NE(flickable, nullptr);
    EXPECT_GT(flickable->property("contentY").toReal(), 0);
    QTest::keyClick(window_.get(), Qt::Key_A, Qt::ControlModifier);
    EXPECT_EQ(text->property("selectedText").toString(), heading + longReport);
    root_->setProperty("combinedAlignmentStatus", QString{});
    root_->setProperty("playbackActive", true);
    EXPECT_TRUE(button->isVisible());
    EXPECT_TRUE(popup->property("visible").toBool());
    EXPECT_EQ(text->property("selectedText").toString(), heading + longReport);
    root_->setProperty("videoSessionEpoch", 2);
    EXPECT_FALSE(popup->property("visible").toBool());
    EXPECT_FALSE(button->isVisible());
    root_->setProperty("playbackActive", false);
    root_->setProperty("combinedAlignmentStatus", mapping);
    clickThroughWindow(button);
    ASSERT_TRUE(popup->property("visible").toBool());
    viewport->setEnabled(false);
    EXPECT_FALSE(popup->property("visible").toBool());
}

TEST_F(ViewportPixelScaleTests, PausedCanvasToolsRevealOnDemandAndCanStayHidden) {
    setSources({source(1920, 1080)}, false);
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(800, 600);
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    ASSERT_NE(viewport, nullptr);
    viewport->setParentItem(window_->contentItem());
    window_->show();
    window_->requestActivate();
    QCoreApplication::processEvents();

    auto* const readout =
        root_->findChild<QQuickItem*>(QStringLiteral("viewportPixelReadoutPlate"));
    auto* const fit = root_->findChild<QQuickItem*>(QStringLiteral("viewportFitButton"));
    auto* const filter = root_->findChild<QQuickItem*>(QStringLiteral("viewportVideoFilterBadge"));
    auto* const roi = root_->findChild<QQuickItem*>(QStringLiteral("viewportRoiSelectButton"));
    QQuickItem* const tools[]{
        fit,
        badge_,
        filter,
        roi,
        root_->findChild<QQuickItem*>(QStringLiteral("videoPixelGridButton")),
        root_->findChild<QQuickItem*>(QStringLiteral("analysisControlsChrome"))};
    ASSERT_NE(readout, nullptr);
    for (const auto* tool : tools) {
        ASSERT_NE(tool, nullptr);
    }
    const auto expectTools = [&](const bool visible) {
        for (const auto* tool : tools) {
            SCOPED_TRACE(tool->objectName().toStdString());
            EXPECT_EQ(tool->isVisible(), visible);
            EXPECT_EQ(tool->isEnabled(), visible);
        }
    };
    const auto move = [&](const QPointF& position) {
        QMouseEvent moveEvent{QEvent::MouseMove,
                              position,
                              position,
                              window_->mapToGlobal(position),
                              Qt::NoButton,
                              Qt::NoButton,
                              Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &moveEvent);
        QCoreApplication::processEvents();
    };

    root_->setProperty("currentFrame", 42);
    root_->setProperty("pixelGridEnabled", true);
    surface_->setVideoFilterMode(ComparisonSurface::VideoFilterSmooth);
    surface_->restoreViewport(0.4, 0.6, 2.4, true, 0.125, 0.25, 0.875, 0.75);
    expectTools(false);
    move({399, 299});
    EXPECT_TRUE(readout->isVisible());
    expectTools(false);

    // Use the visible row's location for the passive wake zone, even while it is hidden.
    move(fit->mapToScene(fit->boundingRect().center()));
    expectTools(true);
    root_->setProperty("canvasMenuOpen", true);
    move({396, 298});
    QTest::qWait(1250);
    expectTools(true);
    root_->setProperty("canvasMenuOpen", false);
    QTest::qWait(1250);
    expectTools(false);

    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "focusCanvasTools"));
    ASSERT_TRUE(fit->hasActiveFocus());
    expectTools(true);
    QTest::qWait(1250);
    expectTools(true);

    root_->setProperty("canvasToolsHidden", true);
    move({400, 300});
    move(fit->mapToScene(fit->boundingRect().center()));
    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "focusCanvasTools"));
    expectTools(false);
    EXPECT_FALSE(readout->isVisible());
    EXPECT_FALSE(fit->hasActiveFocus());
    QTest::keyClick(window_.get(), Qt::Key_Tab);
    EXPECT_FALSE(fit->hasActiveFocus());
    EXPECT_EQ(root_->property("currentFrame").toInt(), 42);
    EXPECT_DOUBLE_EQ(surface_->viewScale(), 2.4);
    EXPECT_DOUBLE_EQ(surface_->viewCenterX(), 0.4);
    EXPECT_DOUBLE_EQ(surface_->viewCenterY(), 0.6);
    EXPECT_TRUE(surface_->roiEnabled());
    EXPECT_DOUBLE_EQ(surface_->roiLeft(), 0.125);
    EXPECT_DOUBLE_EQ(surface_->roiTop(), 0.25);
    EXPECT_DOUBLE_EQ(surface_->roiRight(), 0.875);
    EXPECT_DOUBLE_EQ(surface_->roiBottom(), 0.75);
    EXPECT_EQ(surface_->videoFilterMode(), ComparisonSurface::VideoFilterSmooth);
    EXPECT_TRUE(root_->property("pixelGridEnabled").toBool());

    root_->setProperty("canvasToolsHidden", false);
    move({401, 301});
    EXPECT_TRUE(readout->isVisible());
    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "focusCanvasTools"));
    expectTools(true);
    clickThroughWindow(filter);
    EXPECT_EQ(surface_->videoFilterMode(), ComparisonSurface::VideoFilterPixel);
    clickThroughWindow(roi);
    EXPECT_TRUE(root_->property("roiSelectMode").toBool());
}

// I02: the wheel zoom must stay centred on the pointer, not on the viewport - the focus point
// decides which content survives the zoom, so a right-bottom pointer has to pull the view
// centre right and down while the keyboard zoom keeps the centre.
TEST_F(ViewportPixelScaleTests, WheelZoomCentersOnThePointerNotTheViewportCenter) {
    setSources({source(1600, 900)});
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(801, 601);
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    ASSERT_NE(viewport, nullptr);
    viewport->setSize(QSizeF{801.0, 601.0});
    viewport->setParentItem(window_->contentItem());
    window_->show();
    QCoreApplication::processEvents();
    surface_->resetViewport();
    ASSERT_DOUBLE_EQ(surface_->viewScale(), 1.0);
    ASSERT_DOUBLE_EQ(surface_->viewCenterX(), 0.5);

    const auto sendWheel = [this](const QPointF& localPosition, const int delta) {
        const QPointF globalPosition = window_->mapToGlobal(localPosition.toPoint());
        QWheelEvent wheel{localPosition,
                          globalPosition,
                          QPoint{},
                          QPoint{0, delta},
                          Qt::NoButton,
                          Qt::NoModifier,
                          Qt::NoScrollPhase,
                          false};
        QCoreApplication::sendEvent(window_.get(), &wheel);
        QCoreApplication::processEvents();
    };

    // Pointer in the right-lower quadrant of the content; nothing chrome covers it.
    const QPointF pointer{600, 450};
    sendWheel(pointer, 120);
    EXPECT_GT(surface_->viewScale(), 1.0);
    EXPECT_GT(surface_->viewCenterX(), 0.52);
    EXPECT_GT(surface_->viewCenterY(), 0.52);
    // The keyboard flavour keeps the geometric centre, which is what separates the two paths.
    surface_->resetViewport();
    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "zoomViewStep", Q_ARG(QVariant, 1.25)));
    QCoreApplication::processEvents();
    EXPECT_GT(surface_->viewScale(), 1.0);
    EXPECT_NEAR(surface_->viewCenterX(), 0.5, 0.0001);
    EXPECT_NEAR(surface_->viewCenterY(), 0.5, 0.0001);
}

// I02: the ROI marquee gets a visible affordance - the 框选区域 button arms it with a cross
// cursor, a plain drag then draws the comparison ROI, and Esc or the button leaves it. While
// disarmed the same plain drag stays pan, so the default navigation never changes.
TEST_F(ViewportPixelScaleTests, RoiSelectButtonArmsMarqueeWhilePlainDragStaysPan) {
    setSources({source(1600, 900)});
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(801, 601);
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    ASSERT_NE(viewport, nullptr);
    viewport->setSize(QSizeF{801.0, 601.0});
    viewport->setParentItem(window_->contentItem());
    viewport->forceActiveFocus();
    window_->show();
    QCoreApplication::processEvents();

    auto* const navigation = root_->findChild<QQuickItem*>(QStringLiteral("viewportNavigation"));
    auto* const roiButton =
        root_->findChild<QQuickItem*>(QStringLiteral("viewportRoiSelectButton"));
    ASSERT_NE(navigation, nullptr);
    ASSERT_NE(roiButton, nullptr);

    const auto sendClick = [this](QQuickItem* item) {
        const QPointF position =
            item->mapToScene(QPointF{item->width() * 0.5, item->height() * 0.5});
        const QPointF globalPosition = window_->mapToGlobal(position.toPoint());
        QMouseEvent press{QEvent::MouseButtonPress,
                          position,
                          position,
                          globalPosition,
                          Qt::LeftButton,
                          Qt::LeftButton,
                          Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &press);
        QMouseEvent release{QEvent::MouseButtonRelease,
                            position,
                            position,
                            globalPosition,
                            Qt::LeftButton,
                            Qt::NoButton,
                            Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &release);
        QCoreApplication::processEvents();
    };
    const auto sendDrag = [this](const QPointF& from, const QPointF& to) {
        const QPointF globalFrom = window_->mapToGlobal(from.toPoint());
        QMouseEvent press{QEvent::MouseButtonPress,
                          from,
                          from,
                          globalFrom,
                          Qt::LeftButton,
                          Qt::LeftButton,
                          Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &press);
        QMouseEvent move{QEvent::MouseMove,
                         to,
                         to,
                         window_->mapToGlobal(to.toPoint()),
                         Qt::NoButton,
                         Qt::LeftButton,
                         Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &move);
        QMouseEvent release{QEvent::MouseButtonRelease,
                            to,
                            to,
                            window_->mapToGlobal(to.toPoint()),
                            Qt::LeftButton,
                            Qt::NoButton,
                            Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &release);
        QCoreApplication::processEvents();
    };

    // Disarmed: the plain drag pans (visible only once zoomed in) and never sets an ROI.
    ASSERT_TRUE(QMetaObject::invokeMethod(root_.get(), "zoomViewStep", Q_ARG(QVariant, 1.25)));
    QCoreApplication::processEvents();
    ASSERT_GT(surface_->viewScale(), 1.0);
    const double centerXBefore = surface_->viewCenterX();
    sendDrag(QPointF{400, 300}, QPointF{300, 300});
    EXPECT_NE(surface_->viewCenterX(), centerXBefore);
    EXPECT_FALSE(surface_->roiEnabled());
    surface_->resetViewport();

    // Armed through the visible button: cross cursor, the same plain drag is the marquee.
    sendClick(roiButton);
    QCoreApplication::processEvents();
    EXPECT_TRUE(root_->property("roiSelectMode").toBool());
    EXPECT_TRUE(roiButton->property("checked").toBool());
    EXPECT_EQ(navigation->property("cursorShape").toInt(), static_cast<int>(Qt::CrossCursor));
    sendDrag(QPointF{200, 200}, QPointF{600, 450});
    EXPECT_TRUE(surface_->roiEnabled());
    // Source-normalized rect of the dragged box: left/right from the horizontal span, top/
    // bottom from the vertical span inside the letterboxed content (content 799x450 at
    // y 76..526 in the 801x601 viewport).
    EXPECT_NEAR(surface_->roiLeft(), (200.0 - 1.0) / 799.0, 0.02);
    EXPECT_NEAR(surface_->roiRight(), (600.0 - 1.0) / 799.0, 0.02);
    EXPECT_NEAR(surface_->roiTop(), (200.0 - 76.0) / 450.0, 0.03);
    EXPECT_NEAR(surface_->roiBottom(), (450.0 - 76.0) / 450.0, 0.03);

    // I10: a marquee that starts inside the content but is released in the letterbox is
    // dropped, never silently - the component records a non-empty reason, the ROI is left
    // untouched, and roiSelectMode stays armed (only Esc, the toggle button or resetView()
    // leave it, per the documented contract). QtTest/QSignalSpy is not linked to this suite,
    // so the reason is observed through lastRoiRejectReason, which the reject path sets right
    // before emitting roiRejected().
    surface_->clearRoi();
    ASSERT_FALSE(surface_->roiEnabled());
    root_->setProperty("lastRoiRejectReason", QString());
    sendDrag(QPointF{200, 200}, QPointF{400, 40});
    EXPECT_FALSE(surface_->roiEnabled());
    EXPECT_TRUE(root_->property("roiSelectMode").toBool());
    EXPECT_FALSE(root_->property("lastRoiRejectReason").toString().isEmpty());

    // Esc leaves the mode; the cursor returns to the pan arrow.
    QKeyEvent escapePress{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
    QKeyEvent escapeRelease{QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier};
    QCoreApplication::sendEvent(window_.get(), &escapePress);
    QCoreApplication::sendEvent(window_.get(), &escapeRelease);
    QCoreApplication::processEvents();
    EXPECT_FALSE(root_->property("roiSelectMode").toBool());
    EXPECT_EQ(navigation->property("cursorShape").toInt(), static_cast<int>(Qt::ArrowCursor));
    EXPECT_FALSE(roiButton->property("checked").toBool());
}

TEST_F(ViewportPixelScaleTests, ThreeSourcePixelReadoutFitsNarrowCanvasAndLongFrozenValues) {
    auto info = source(16384, 16384);
    info.insert(QStringLiteral("pixelFormat"), QStringLiteral("yuv444p10le"));
    info.insert(QStringLiteral("colorRange"), QStringLiteral("Limited"));
    setSources({info, info, info});
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    auto* const plate = root_->findChild<QQuickItem*>(QStringLiteral("viewportPixelReadoutPlate"));
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(plate, nullptr);
    window_ = std::make_unique<QQuickWindow>();
    viewport->setParentItem(window_->contentItem());
    window_->show();
    surface_->zoomAt(0.5, 0.5, 3.0);
    ASSERT_GT(surface_->viewScale(), 1.0);
    surface_->publishPresentedFrameIdentity(true, 123455U, 1U, 1U);
    const QVariantMap point{{QStringLiteral("insideContent"), true},
                            {QStringLiteral("sourceX"), 0.75},
                            {QStringLiteral("sourceY"), 0.75}};
    ASSERT_TRUE(
        QMetaObject::invokeMethod(root_.get(), "issuePixelReadout", Q_ARG(QVariant, point)));
    const auto deliver = [&](const int slot, const int frameId) {
        const int luma = slot == 0 ? 0 : 1023;
        const QVariantMap sample{
            {QStringLiteral("requestId"), root_->property("pixelReadoutRequestId")},
            {QStringLiteral("valid"), true},
            {QStringLiteral("identityValid"), true},
            {QStringLiteral("frameId"), frameId},
            {QStringLiteral("sessionEpoch"), 1},
            {QStringLiteral("playbackGeneration"), 1},
            {QStringLiteral("slot"), slot},
            {QStringLiteral("x"), 12288},
            {QStringLiteral("y"), 12288},
            {QStringLiteral("luma"), luma},
            {QStringLiteral("cb"), 1023 - luma},
            {QStringLiteral("cr"), luma},
            {QStringLiteral("bitDepth"), 10}};
        ASSERT_TRUE(QMetaObject::invokeMethod(
            root_.get(), "acceptPixelProbeResult", Q_ARG(QVariant, sample)));
    };
    for (int slot = 0; slot < 3; ++slot) {
        deliver(slot, 123455);
    }
    const auto directory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!directory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(directory));
    }
    for (const QSize size : {QSize{300, 360}, QSize{400, 284}, QSize{450, 320}, QSize{900, 450}}) {
        const bool mixedFormats = size.width() == 400 || size.width() == 900;
        auto otherInfo = info;
        if (mixedFormats) {
            otherInfo[QStringLiteral("pixelFormat")] = QStringLiteral("yuv422p10le");
        }
        root_->setProperty("sourceMediaInfo", QVariantList{info, otherInfo, info});
        window_->resize(size);
        viewport->setSize(size);
        for (const bool frozen : {false, true}) {
            SCOPED_TRACE(::testing::Message() << "canvas " << size.width() << " frozen " << frozen);
            const bool mixedFrames = frozen && size.width() == 900;
            if (mixedFrames) {
                // Only B has returned the next frame when playback freezes the readout.
                surface_->publishPresentedFrameIdentity(true, 123456U, 1U, 1U);
                deliver(1, 123456);
            }
            root_->setProperty("playbackActive", frozen);
            QCoreApplication::processEvents();
            static_cast<void>(window_->grabWindow());
            const QImage capture = window_->grabWindow();
            ASSERT_TRUE(plate->isVisible());
            ASSERT_FALSE(capture.isNull());
            if (!directory.isEmpty()) {
                EXPECT_TRUE(capture.save(
                    QDir(directory).filePath(QStringLiteral("pixel-readout-%1-%2.png")
                                                 .arg(size.width())
                                                 .arg(frozen ? "frozen" : "current"))));
            }
            const QRectF card = plate->mapRectToItem(viewport, plate->boundingRect());
            EXPECT_TRUE(viewport->boundingRect().contains(card));
            QList<QQuickItem*> pending = plate->childItems();
            QStringList texts;
            while (!pending.isEmpty()) {
                QQuickItem* const item = pending.takeLast();
                if (!item->isVisible()) {
                    continue;
                }
                pending.append(item->childItems());
                const QString text = item->property("text").toString();
                if (text.isEmpty() || item->metaObject()->indexOfProperty("truncated") < 0) {
                    continue;
                }
                SCOPED_TRACE(text.toStdString());
                texts.push_back(text);
                EXPECT_FALSE(item->property("truncated").toBool());
                EXPECT_TRUE(plate->boundingRect()
                                .adjusted(-0.5, -0.5, 0.5, 0.5)
                                .contains(item->mapRectToItem(plate, item->boundingRect())));
                EXPECT_LE(item->property("contentWidth").toReal(), item->width() + 1.0);
            }
            for (const QString& sourceLabel :
                 {QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}) {
                EXPECT_TRUE(texts.contains(sourceLabel));
            }
            EXPECT_EQ(texts.count(QStringLiteral("(12288, 12288)")), 3);
            EXPECT_EQ(texts.filter(QStringLiteral("Y 1023  Cb 0  Cr 1023")).size(), 2);
            EXPECT_EQ(texts.filter(QStringLiteral("来源 yuv444p10le 已转换")).size(),
                      mixedFormats ? 2 : 1);
            EXPECT_EQ(texts.filter(QStringLiteral("来源 yuv422p10le 已转换")).size(),
                      mixedFormats ? 1 : 0);
            if (frozen) {
                EXPECT_EQ(texts.filter(QStringLiteral("冻结于第 123456 帧")).size(),
                          mixedFrames ? 2 : 1);
                EXPECT_EQ(texts.filter(QStringLiteral("冻结于第 123457 帧")).size(),
                          mixedFrames ? 1 : 0);
            } else {
                EXPECT_EQ(texts.count(QStringLiteral("Δ +1023 -1023 +1023")), 2);
            }
        }
    }
}

// I02: the transparent HUD plates sit above the canvas but must never consume a pointer
// gesture meant for the viewport below. Text items accept the left button for rich-text
// links and controls for their own activation, so "does not block" is behavioural, not
// structural: with the canvas zoomed in (content covering the whole viewport), a drag that
// starts on each visible plate must still pan the view.
TEST_F(ViewportPixelScaleTests, HudPlatesStayTransparentToCanvasInput) {
    setSources({source(1600, 900)});
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(801, 601);
    auto* const viewport = qobject_cast<QQuickItem*>(root_.get());
    ASSERT_NE(viewport, nullptr);
    viewport->setSize(QSizeF{801.0, 601.0});
    viewport->setParentItem(window_->contentItem());
    window_->show();
    QCoreApplication::processEvents();

    const auto sendWheel = [this](const QPointF& localPosition, const int delta) {
        const QPointF globalPosition = window_->mapToGlobal(localPosition.toPoint());
        QWheelEvent wheel{localPosition,
                          globalPosition,
                          QPoint{},
                          QPoint{0, delta},
                          Qt::NoButton,
                          Qt::NoModifier,
                          Qt::NoScrollPhase,
                          false};
        QCoreApplication::sendEvent(window_.get(), &wheel);
        QCoreApplication::processEvents();
    };
    const auto drag = [this](const QPointF& from, const QPointF& to) {
        QMouseEvent press{QEvent::MouseButtonPress,
                          from,
                          from,
                          window_->mapToGlobal(from.toPoint()),
                          Qt::LeftButton,
                          Qt::LeftButton,
                          Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &press);
        QMouseEvent move{QEvent::MouseMove,
                         to,
                         to,
                         window_->mapToGlobal(to.toPoint()),
                         Qt::NoButton,
                         Qt::LeftButton,
                         Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &move);
        QMouseEvent release{QEvent::MouseButtonRelease,
                            to,
                            to,
                            window_->mapToGlobal(to.toPoint()),
                            Qt::LeftButton,
                            Qt::NoButton,
                            Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &release);
        QCoreApplication::processEvents();
    };

    // Zoom in once: the pan-gesture plates sit over the fitted content rect, where a plain
    // drag pans the canvas.
    sendWheel(QPointF{400, 300}, 120);
    ASSERT_GT(surface_->viewScale(), 1.0);

    // Arm each plate's visibility the way the product does.
    root_->setProperty("pixelReadoutPositionValid", true);
    root_->setProperty("differenceThresholdEnabled", true);
    root_->setProperty("differenceMode", true);
    root_->setProperty("differencePeekActive", true);
    QCoreApplication::processEvents();

    const auto centerOf = [this](const QString& name) {
        auto* const plate = root_->findChild<QQuickItem*>(name);
        EXPECT_NE(plate, nullptr) << name.toStdString();
        return plate == nullptr
                   ? QPointF{}
                   : plate->mapToScene(QPointF{plate->width() * 0.5, plate->height() * 0.5});
    };
    // The readout and peek plates sit over the fitted content: a drag starting on them must
    // pan the canvas right through the plate. Each drag zooms one step deeper first so the
    // centre has travel room again.
    for (const QString& name :
         {QStringLiteral("viewportPixelReadoutPlate"), QStringLiteral("differencePeekIndicator")}) {
        SCOPED_TRACE(name.toStdString());
        sendWheel(QPointF{400, 300}, 120);
        ASSERT_GT(surface_->viewScale(), 1.0);
        const QPointF center = centerOf(name);
        ASSERT_FALSE(center.isNull());
        const double centerXBefore = surface_->viewCenterX();
        drag(center, center + QPointF{120, 0});
        EXPECT_NE(surface_->viewCenterX(), centerXBefore);
        EXPECT_FALSE(surface_->roiEnabled());
    }

    // The bottom plates sit in the letterbox band where the fitted content does not reach, so
    // pan is not the observable - the press itself is: a press outside content still focuses
    // the canvas (viewportNavigation.onPressed -> forceActiveFocus). Hand focus to the plate
    // first, press on it, and only a press that reached the canvas can give the viewport
    // active focus back.
    const auto assertPressFocusesCanvasThrough = [&](const QString& name) {
        SCOPED_TRACE(name.toStdString());
        auto* const plate = root_->findChild<QQuickItem*>(name);
        ASSERT_NE(plate, nullptr);
        plate->forceActiveFocus();
        ASSERT_TRUE(plate->hasActiveFocus());
        ASSERT_FALSE(viewport->hasActiveFocus());
        const QPointF center = centerOf(name);
        ASSERT_FALSE(center.isNull());
        const QPointF global = window_->mapToGlobal(center.toPoint());
        QMouseEvent press{QEvent::MouseButtonPress,
                          center,
                          center,
                          global,
                          Qt::LeftButton,
                          Qt::LeftButton,
                          Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &press);
        QMouseEvent release{QEvent::MouseButtonRelease,
                            center,
                            center,
                            global,
                            Qt::LeftButton,
                            Qt::NoButton,
                            Qt::NoModifier};
        QCoreApplication::sendEvent(window_.get(), &release);
        QCoreApplication::processEvents();
        EXPECT_TRUE(viewport->hasActiveFocus());
    };
    assertPressFocusesCanvasThrough(QStringLiteral("analysisControlsChrome"));

    // The immersive HUD lives in the chrome-hidden review; same rule under it.
    root_->setProperty("chromeVisible", false);
    root_->setProperty("immersiveHudVisible", true);
    root_->setProperty("immersiveHudText", QStringLiteral("hud"));
    QCoreApplication::processEvents();
    assertPressFocusesCanvasThrough(QStringLiteral("immersiveReviewHud"));
}

} // namespace
} // namespace dvs::ui
