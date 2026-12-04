#include "MainQmlContractHarness.h"

namespace dvs::ui {

// Step-3 image editing: entering edit mode shows the working copy in the pane, a crop drag
// in viewport coordinates becomes an image-pixel crop, undo/redo walk it, and the committed
// original buffer stays untouched.
TEST(MainQmlContractTests, ImageEditModeCropsAWorkingCopyAndKeepsTheOriginal) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage primary(64, 48, QImage::Format_ARGB32);
    primary.fill(QColor(180, 40, 60, 200));
    QImage secondary(32, 32, QImage::Format_ARGB32);
    secondary.fill(QColor(20, 160, 90));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("a.png"),
                                                   std::move(secondary),
                                                   QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    ASSERT_NE(workspace, nullptr);
    auto* const startButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditStartButton"));
    ASSERT_NE(startButton, nullptr);
    const bool compact = workspace->property("compactChrome").toBool();
    EXPECT_EQ(startButton->isVisible(), !compact);
    if (compact) {
        auto* const more =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageCompactMoreButton"));
        ASSERT_NE(more, nullptr);
        EXPECT_TRUE(more->isVisible());
    }
    const auto toggleEdit = [&harness, workspace, startButton] {
        if (workspace->property("compactChrome").toBool()) {
            auto* const more =
                harness.root->findChild<QObject*>(QStringLiteral("imageCompactMoreButton"));
            if (more == nullptr || !QMetaObject::invokeMethod(more, "clicked")) {
                return false;
            }
            harness.settle();
            auto* const menu = qvariant_cast<QObject*>(workspace->property("compactMoreMenu"));
            if (menu == nullptr) {
                return false;
            }
            auto* const action =
                menu->findChild<QObject*>(QStringLiteral("imageCompactEditToggleItem"));
            const bool activated =
                action != nullptr && QMetaObject::invokeMethod(action, "triggered");
            return QMetaObject::invokeMethod(menu, "close") && activated;
        }
        return QMetaObject::invokeMethod(startButton, "clicked");
    };
    auto* const applyCrop =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditApplyCropButton"));
    auto* const undoButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditUndoButton"));
    auto* const redoButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditRedoButton"));
    ASSERT_NE(applyCrop, nullptr);
    ASSERT_NE(undoButton, nullptr);
    ASSERT_NE(redoButton, nullptr);
    auto* const viewport = harness.root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    auto* const preview = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(preview, nullptr);

    // Entering edit mode starts the session from the committed original.
    ASSERT_TRUE(toggleEdit());
    harness.settle();
    EXPECT_TRUE(harness.imageEdit.active());
    EXPECT_TRUE(workspace->property("editModeActive").toBool());
    EXPECT_EQ(harness.imageEdit.imageWidth(), 64);
    EXPECT_EQ(harness.imageEdit.imageHeight(), 48);
    // A high scale factor can leave too little logical width to dock the parameter panel.
    // In that layout the real "参数" action opens the same crop controls as a drawer.
    if (!workspace->property("imagePanelDocked").toBool()) {
        auto* const openPanel =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditBandOpenPanelButton"));
        ASSERT_NE(openPanel, nullptr);
        ASSERT_TRUE(openPanel->isVisible());
        ASSERT_TRUE(QMetaObject::invokeMethod(openPanel, "clicked"));
        harness.settle();
    }
    EXPECT_TRUE(applyCrop->isVisible());
    EXPECT_FALSE(undoButton->property("enabled").toBool());
    // The pane now serves the working copy through the edit provider.
    const QString editedSource = preview->property("source").toString();
    EXPECT_TRUE(editedSource.startsWith(QStringLiteral("image://dvs-edit/")))
        << editedSource.toStdString();

    // A drag in viewport coordinates maps to an image-pixel selection.
    const qreal scale =
        preview->width() / static_cast<qreal>(preview->property("sourceSize").toSize().width());
    ASSERT_GT(scale, 0.0);
    viewport->setProperty("cropStart", QPointF{preview->x() + 8 * scale, preview->y() + 6 * scale});
    viewport->setProperty("cropCurrent",
                          QPointF{preview->x() + 40 * scale, preview->y() + 30 * scale});
    ASSERT_TRUE(QMetaObject::invokeMethod(
        workspace,
        "updateCropSelection",
        Q_ARG(QVariant, QVariant::fromValue(static_cast<QObject*>(viewport)))));
    const QVariantMap selection = workspace->property("cropSelection").toMap();
    ASSERT_FALSE(selection.isEmpty());
    EXPECT_NEAR(selection.value(QStringLiteral("x")).toInt(), 8, 1);
    EXPECT_NEAR(selection.value(QStringLiteral("y")).toInt(), 6, 1);
    EXPECT_NEAR(selection.value(QStringLiteral("width")).toInt(), 32, 1);
    EXPECT_NEAR(selection.value(QStringLiteral("height")).toInt(), 24, 1);
    EXPECT_TRUE(applyCrop->property("enabled").toBool());

    // Applying the crop edits the working copy only.
    ASSERT_TRUE(QMetaObject::invokeMethod(applyCrop, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.imageWidth(), 32);
    EXPECT_EQ(harness.imageEdit.imageHeight(), 24);
    EXPECT_TRUE(harness.imageEdit.dirty());
    EXPECT_TRUE(undoButton->property("enabled").toBool());
    EXPECT_TRUE(workspace->property("cropSelection").toMap().isEmpty());
    EXPECT_EQ(harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot).size(),
              QSize(64, 48));

    // The visible plate, the ribbon's last action and the stage each have their own edge.
    auto* const plate = workspace->findChild<QQuickItem*>(QStringLiteral("imageCommandPanel"));
    auto* const editBar = workspace->findChild<QQuickItem*>(QStringLiteral("imageEditBarHost"));
    auto* const editRow = workspace->findChild<QQuickItem*>(QStringLiteral("imageEditRow"));
    auto* const params = workspace->findChild<QQuickItem*>(QStringLiteral("imageEditParamsRow"));
    auto* const stage = workspace->findChild<QQuickItem*>(QStringLiteral("imageStage"));
    ASSERT_NE(plate, nullptr);
    ASSERT_NE(editBar, nullptr);
    ASSERT_NE(editRow, nullptr);
    ASSERT_NE(params, nullptr);
    ASSERT_NE(stage, nullptr);
    workspace->setProperty("imagePanelDrawerOpen", false);
    const QSize previousSize = harness.window->size();
    // At high DPR the native screen can be shorter than the breakpoint. The matrix still
    // checks the visible plate at the actual client size in those configurations.
    QList<QSize> sizes{previousSize};
    const auto available = harness.window->screen()->availableGeometry().size();
    const auto frame = harness.window->frameMargins();
    if (available.width() - frame.left() - frame.right() >= 960 &&
        available.height() - frame.top() - frame.bottom() >= 681) {
        sizes.append({QSize{960, 679}, QSize{960, 680}, QSize{960, 681}});
    }
    for (const QSize& size : sizes) {
        SCOPED_TRACE(QStringLiteral("%1x%2").arg(size.width()).arg(size.height()).toStdString());
        harness.window->resize(size);
        ASSERT_TRUE(harness.waitUntil([&] { return harness.window->size() == size; }));
        static_cast<void>(harness.window->grabWindow());
        harness.settle();
        EXPECT_EQ(workspace->property("compactChrome").toBool(), size.height() <= 680);
        const QRectF hostRect = editBar->mapRectToScene(editBar->boundingRect());
        const QRectF plateRect = plate->mapRectToScene(plate->boundingRect());
        const QRectF stageRect = stage->mapRectToScene(stage->boundingRect());
        qreal lastBottom = hostRect.top();
        for (auto* row : {editRow, params}) {
            if (!row->isVisible()) {
                continue;
            }
            EXPECT_NEAR(row->mapToScene(QPointF{}).x(), stageRect.left(), 0.5);
            for (auto* item : row->childItems()) {
                if (!item->isVisible() || item->width() <= 0 || item->height() <= 0) {
                    continue;
                }
                const QRectF rect = item->mapRectToScene(item->boundingRect());
                EXPECT_TRUE(plateRect.contains(rect)) << item->objectName().toStdString();
                EXPECT_GE(rect.top(), hostRect.top() + 4.0);
                lastBottom = std::max(lastBottom, rect.bottom());
            }
        }
        EXPECT_NEAR(hostRect.bottom() - lastBottom, 4.0, 0.5);
        EXPECT_NEAR(plateRect.bottom(), hostRect.bottom(), 0.5);
        EXPECT_NEAR(stageRect.top() - plateRect.bottom(), 4.0, 0.5);
    }
    harness.window->resize(previousSize);
    harness.settle();

    // Undo/redo walk the crop while the original keeps its pixels.
    ASSERT_TRUE(QMetaObject::invokeMethod(undoButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.imageWidth(), 64);
    EXPECT_EQ(harness.imageEdit.imageHeight(), 48);
    EXPECT_EQ(harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot).size(),
              QSize(64, 48));
    ASSERT_TRUE(QMetaObject::invokeMethod(redoButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.imageWidth(), 32);

    // Returning to review restores the committed pane, preserving the working copy/history.
    ASSERT_TRUE(toggleEdit());
    harness.settle();
    EXPECT_TRUE(harness.imageEdit.active());
    EXPECT_TRUE(harness.imageEdit.dirty());
    EXPECT_TRUE(harness.imageEdit.canUndo());
    EXPECT_FALSE(workspace->property("editModeActive").toBool());
    EXPECT_TRUE(
        preview->property("source").toString().startsWith(QStringLiteral("image://vcs-review/")))
        << preview->property("source").toString().toStdString();
    ASSERT_TRUE(toggleEdit());
    harness.settle();
    EXPECT_TRUE(workspace->property("editModeActive").toBool());
    EXPECT_EQ(harness.imageEdit.imageWidth(), 32);
    ASSERT_TRUE(harness.imageEdit.undo());
    EXPECT_EQ(harness.imageEdit.imageWidth(), 64);
    ASSERT_TRUE(harness.imageEdit.redo());
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "requestDiscardEdit"));
    auto* const discard =
        harness.root->findChild<QObject*>(QStringLiteral("imageDiscardEditDialog"));
    ASSERT_NE(discard, nullptr);
    EXPECT_TRUE(discard->property("visible").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(discard, "reject"));
    EXPECT_TRUE(harness.imageEdit.active());
    EXPECT_EQ(harness.imageEdit.imageWidth(), 32);
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "requestDiscardEdit"));
    auto* const confirmDiscard =
        harness.root->findChild<QObject*>(QStringLiteral("imageConfirmDiscardEditButton"));
    ASSERT_NE(confirmDiscard, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(confirmDiscard, "clicked"));
    EXPECT_FALSE(harness.imageEdit.active());
    EXPECT_EQ(harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot).size(),
              QSize(64, 48));
}

TEST(MainQmlContractTests, ImageCropOverlayHandlesAndActionButtons) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    QImage original(64, 48, QImage::Format_ARGB32);
    original.fill(QColor(100, 120, 140, 255));
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(original, QStringLiteral("crop_overlay.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));

    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const startButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditStartButton"));
    auto* const viewport = harness.root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    auto* const preview = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(startButton, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(preview, nullptr);

    // Enter edit mode
    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
    harness.settle();
    EXPECT_TRUE(harness.imageEdit.active());

    // Before any drag, cropOverlay is hidden
    auto* const cropOverlay =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCropOverlay-2"));
    ASSERT_NE(cropOverlay, nullptr);
    EXPECT_FALSE(cropOverlay->isVisible());

    // Drag crop rectangle
    const qreal scale =
        preview->width() / static_cast<qreal>(preview->property("sourceSize").toSize().width());
    ASSERT_GT(scale, 0.0);
    viewport->setProperty("cropStart",
                          QPointF{preview->x() + 10 * scale, preview->y() + 8 * scale});
    viewport->setProperty("cropCurrent",
                          QPointF{preview->x() + 42 * scale, preview->y() + 32 * scale});
    ASSERT_TRUE(QMetaObject::invokeMethod(
        workspace,
        "updateCropSelection",
        Q_ARG(QVariant, QVariant::fromValue(static_cast<QObject*>(viewport)))));

    // Overlay, action bar, handles and scrims are now visible
    EXPECT_TRUE(cropOverlay->isVisible());
    auto* const cropActionBar =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCropActionBar-2"));
    auto* const floatingCancel =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCropCancelButton-2"));
    auto* const floatingApply =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCropApplyButton-2"));
    auto* const handleBr =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCropHandle-br-2"));
    auto* const scrimTop =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCropScrimTop-2"));
    auto* const scrimBottom =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCropScrimBottom-2"));
    auto* const scrimLeft =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCropScrimLeft-2"));
    auto* const scrimRight =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCropScrimRight-2"));
    auto* const canvasMouseArea =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageCanvasMouseArea-2"));
    ASSERT_NE(cropActionBar, nullptr);
    ASSERT_NE(floatingCancel, nullptr);
    ASSERT_NE(floatingApply, nullptr);
    ASSERT_NE(handleBr, nullptr);
    ASSERT_NE(scrimTop, nullptr);
    ASSERT_NE(scrimBottom, nullptr);
    ASSERT_NE(scrimLeft, nullptr);
    ASSERT_NE(scrimRight, nullptr);
    ASSERT_NE(canvasMouseArea, nullptr);
    EXPECT_TRUE(cropActionBar->isVisible());
    EXPECT_TRUE(handleBr->isVisible());
    EXPECT_TRUE(scrimTop->isVisible());
    EXPECT_TRUE(scrimBottom->isVisible());
    EXPECT_TRUE(scrimLeft->isVisible());
    EXPECT_TRUE(scrimRight->isVisible());

    // Scrims strictly abut the crop bounding box without overlapping it
    const auto boxLeft = cropOverlay->property("boxLeft").toReal();
    const auto boxTop = cropOverlay->property("boxTop").toReal();
    const auto boxWidth = cropOverlay->property("boxWidth").toReal();
    const auto boxHeight = cropOverlay->property("boxHeight").toReal();
    EXPECT_NEAR(scrimTop->y() + scrimTop->height(), boxTop, 0.5);
    EXPECT_NEAR(scrimBottom->y(), boxTop + boxHeight, 0.5);
    EXPECT_NEAR(scrimLeft->x() + scrimLeft->width(), boxLeft, 0.5);
    EXPECT_NEAR(scrimRight->x(), boxLeft + boxWidth, 0.5);

    // Canvas mouse area accepts RightButton for smooth panning
    const int acceptedButtons = canvasMouseArea->property("acceptedButtons").toInt();
    EXPECT_TRUE((acceptedButtons & static_cast<int>(Qt::RightButton)) != 0);

    // Canceling through floatingCancel clears cropSelection and hides overlay
    ASSERT_TRUE(QMetaObject::invokeMethod(floatingCancel, "clicked"));
    harness.settle();
    EXPECT_TRUE(workspace->property("cropSelection").toMap().isEmpty());
    EXPECT_FALSE(cropOverlay->isVisible());

    const QSize previousSize = harness.window->size();
    harness.window->resize(960, 640);
    static_cast<void>(harness.window->grabWindow());
    harness.settle();
    ASSERT_FALSE(workspace->property("imagePanelDocked").toBool());
    auto* const paramsPanel = workspace->findChild<QQuickItem*>(QStringLiteral("imageParamsPanel"));
    auto* const interactions =
        viewport->findChild<QQuickItem*>(QStringLiteral("cropInteractionArea-2"));
    ASSERT_NE(paramsPanel, nullptr);
    ASSERT_NE(interactions, nullptr);
    for (const bool drawerOpen : {false, true}) {
        SCOPED_TRACE(drawerOpen);
        workspace->setProperty("imagePanelDrawerOpen", drawerOpen);
        harness.settle();
        ASSERT_EQ(paramsPanel->isVisible(), drawerOpen);
        for (const int x : {0, 32}) {
            for (const int y : {0, 24}) {
                const QString corner = (y == 0 ? QStringLiteral("t") : QStringLiteral("b")) +
                                       (x == 0 ? QStringLiteral("l") : QStringLiteral("r"));
                SCOPED_TRACE(corner.toStdString());
                workspace->setProperty("cropSelection",
                                       QVariantMap{{QStringLiteral("x"), x},
                                                   {QStringLiteral("y"), y},
                                                   {QStringLiteral("width"), 32},
                                                   {QStringLiteral("height"), 24}});
                static_cast<void>(harness.window->grabWindow());
                harness.settle();

                QRectF available = viewport->boundingRect();
                if (drawerOpen) {
                    available.setRight(paramsPanel->mapToItem(viewport, QPointF{}).x());
                }
                const auto plate =
                    cropActionBar->mapRectToItem(viewport, cropActionBar->boundingRect());
                EXPECT_TRUE(available.adjusted(7.5, 7.5, -7.5, -7.5).contains(plate));
                for (auto* button : {floatingCancel, floatingApply}) {
                    EXPECT_TRUE(
                        plate.adjusted(7.5, 3.5, -7.5, -3.5)
                            .contains(button->mapRectToItem(viewport, button->boundingRect())));
                }
                auto* const handle = viewport->findChild<QQuickItem*>(
                    QStringLiteral("imageCropHandle-%1-2").arg(corner));
                ASSERT_NE(handle, nullptr);
                const auto exposedHandle =
                    available.intersected(handle->mapRectToItem(viewport, handle->boundingRect()));
                if (!exposedHandle.isEmpty()) {
                    EXPECT_FALSE(plate.intersects(exposedHandle));
                    const auto position = viewport->mapToScene(exposedHandle.center());
                    sendMouseMove(*harness.window, position);
                    sendMousePress(*harness.window, position);
                    EXPECT_EQ(interactions->property("currentMode").toString(), corner);
                    sendMouseRelease(*harness.window, position);
                }
            }
        }
    }
    workspace->setProperty("imagePanelDrawerOpen", false);
    harness.window->resize(previousSize);
    static_cast<void>(harness.window->grabWindow());
    harness.settle();

    // Re-create crop selection
    viewport->setProperty("cropStart", QPointF{preview->x() + 4 * scale, preview->y() + 4 * scale});
    viewport->setProperty("cropCurrent",
                          QPointF{preview->x() + 36 * scale, preview->y() + 28 * scale});
    ASSERT_TRUE(QMetaObject::invokeMethod(
        workspace,
        "updateCropSelection",
        Q_ARG(QVariant, QVariant::fromValue(static_cast<QObject*>(viewport)))));
    EXPECT_TRUE(cropOverlay->isVisible());

    // Applying through floatingApply commits the crop
    ASSERT_TRUE(QMetaObject::invokeMethod(floatingApply, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.imageWidth(), 32);
    EXPECT_EQ(harness.imageEdit.imageHeight(), 24);
    EXPECT_TRUE(workspace->property("cropSelection").toMap().isEmpty());
    EXPECT_FALSE(cropOverlay->isVisible());
}

TEST(MainQmlContractTests, ImageEditRepeatedCropUsesUpdatedPreviewCoordinates) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    QImage original(80, 60, QImage::Format_ARGB32);
    for (int y = 0; y < original.height(); ++y) {
        for (int x = 0; x < original.width(); ++x) {
            original.setPixelColor(x, y, QColor(x * 3, y * 4, 80, 200));
        }
    }
    ASSERT_TRUE(harness.imageReview.openPrimaryImage(original, QStringLiteral("crop.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const viewport = harness.root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    auto* const preview = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    auto* const start =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditStartButton"));
    auto* const apply =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditApplyCropButton"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(preview, nullptr);
    ASSERT_NE(start, nullptr);
    ASSERT_NE(apply, nullptr);
    ASSERT_TRUE(QMetaObject::invokeMethod(start, "clicked"));
    const auto crop = [&](const QRect& rectangle, const QSize currentSize) {
        if (!harness.waitUntil([&]() {
                return preview->property("sourceSize").toSize() == currentSize &&
                       preview->width() > 0;
            })) {
            return false;
        }
        const qreal scale = preview->width() / currentSize.width();
        viewport->setProperty(
            "cropStart",
            QPointF{preview->x() + rectangle.x() * scale, preview->y() + rectangle.y() * scale});
        viewport->setProperty("cropCurrent",
                              QPointF{preview->x() + (rectangle.x() + rectangle.width()) * scale,
                                      preview->y() + (rectangle.y() + rectangle.height()) * scale});
        return QMetaObject::invokeMethod(
                   workspace,
                   "updateCropSelection",
                   Q_ARG(QVariant, QVariant::fromValue(static_cast<QObject*>(viewport)))) &&
               QMetaObject::invokeMethod(apply, "clicked");
    };
    ASSERT_TRUE(crop(QRect(10, 8, 50, 36), QSize(80, 60)));
    const QImage first = original.copy(10, 8, 50, 36);
    EXPECT_EQ(harness.imageEdit.editedImage(), first);
    harness.imageReview.setZoom(2.0);
    harness.imageReview.panBy(0.07, -0.04);
    harness.settle();
    ASSERT_TRUE(crop(QRect(7, 5, 25, 18), first.size()));
    const QImage second = original.copy(17, 13, 25, 18);
    EXPECT_EQ(harness.imageEdit.editedImage(), second);
    ASSERT_TRUE(harness.imageEdit.undo());
    EXPECT_EQ(harness.imageEdit.editedImage(), first);
    ASSERT_TRUE(harness.imageEdit.undo());
    EXPECT_EQ(harness.imageEdit.editedImage(), original);
    ASSERT_TRUE(harness.imageEdit.redo());
    ASSERT_TRUE(harness.imageEdit.redo());
    EXPECT_EQ(harness.imageEdit.editedImage(), second);
    EXPECT_EQ(harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot), original);
    // A second crop dragged from the letterbox must retain only the portion inside the image.
    ASSERT_TRUE(harness.imageEdit.undo());
    ASSERT_TRUE(crop(QRect(-5, -4, 30, 22), first.size()));
    EXPECT_EQ(harness.imageEdit.editedImage(), first.copy(0, 0, 25, 18));
}

TEST(MainQmlContractTests, ImageEditTransformMenuChangesTheWorkingPixelsAndRetiresSelections) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    // Height 720 keeps the compact-chrome tier (window height <= 640) off: this contract
    // drives the wide-layout transform button that the tier folds into the 更多 menu; the
    // compact band layout has its own dedicated contract.
    harness.window->resize(960, 720);
    QImage original(80, 60, QImage::Format_ARGB32);
    for (int y = 0; y < original.height(); ++y) {
        for (int x = 0; x < original.width(); ++x) {
            original.setPixelColor(x, y, QColor(x * 3, y * 4, x + y, 255));
        }
    }
    const QImage secondary = original.flipped(Qt::Horizontal);
    ASSERT_TRUE(harness.imageReview.openPairImages(
        original, QStringLiteral("transform.png"), secondary, QStringLiteral("secondary.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const start =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditStartButton"));
    auto* const button =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditTransformButton"));
    auto* const viewport = harness.root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    auto* const preview = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    auto* const undo = harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditUndoButton"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(start, nullptr);
    ASSERT_NE(button, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(preview, nullptr);
    ASSERT_NE(undo, nullptr);
    const std::array<QString, 5> items{QStringLiteral("imageEditMirrorHorizontalItem"),
                                       QStringLiteral("imageEditFlipVerticalItem"),
                                       QStringLiteral("imageEditRotateClockwiseItem"),
                                       QStringLiteral("imageEditRotateCounterclockwiseItem"),
                                       QStringLiteral("imageEditRotateHalfTurnItem")};
    const std::array<QImage, 5> expected{original.flipped(Qt::Horizontal),
                                         original.flipped(Qt::Vertical),
                                         original.transformed(QTransform{}.rotate(90)),
                                         original.transformed(QTransform{}.rotate(-90)),
                                         secondary.flipped(Qt::Horizontal | Qt::Vertical)};
    for (std::size_t index = 0; index < items.size(); ++index) {
        SCOPED_TRACE(items[index].toStdString());
        const bool editingSecondary = index == 4;
        harness.imageReview.setCompareMode(editingSecondary ? 0 : 2);
        workspace->setProperty("singleViewShowSecondary", editingSecondary);
        ASSERT_TRUE(QMetaObject::invokeMethod(start, "clicked"));
        harness.settle();
        // P3 second cut: whole-image operations live in the right parameter panel, which
        // is a closable drawer at this window width (the canvas guard keeps 600 px).
        // Open it the way the band's 参数 entry does, then the transform group is on
        // screen and the menu contract below drives the real visible button.
        workspace->setProperty("imagePanelDrawerOpen", true);
        harness.settle();
        EXPECT_EQ(harness.imageReview.compareMode(), editingSecondary ? 0 : 2);
        EXPECT_EQ(workspace->property("compareMode").toInt(), 0);
        EXPECT_TRUE(viewport->isVisible());
        EXPECT_EQ(harness.imageEdit.sourceSlot(), editingSecondary ? 3 : 2);
        // Changing the review-side switch cannot redirect an already active edit session.
        workspace->setProperty("singleViewShowSecondary", !editingSecondary);
        EXPECT_EQ(viewport->property("slot").toInt(), editingSecondary ? 3 : 2);
        // The surviving direct-selection entries are the A/B file chips (the standalone
        // "切至 A / 切至 B" toolbar button is gone - it duplicated them, Space/T and the
        // in-canvas badge). They must stay inert during an edit session so a side switch
        // can never retarget the working copy, exactly as the removed button did.
        auto* const sourceChipA =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageSourceChipA"));
        auto* const sourceChipB =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageSourceChipB"));
        auto* const sourceBadge =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageInPlaceBadge"));
        ASSERT_NE(sourceChipA, nullptr);
        ASSERT_NE(sourceChipB, nullptr);
        ASSERT_NE(sourceBadge, nullptr);
        EXPECT_FALSE(sourceChipA->isEnabled());
        EXPECT_FALSE(sourceChipB->isEnabled());
        EXPECT_FALSE(sourceBadge->isVisible());
        // The deleted duplicate must not come back: no toolbar button may still offer the
        // A/B switch that the chips, Space/T and the badge already cover.
        EXPECT_EQ(harness.root->findChild<QQuickItem*>(QStringLiteral("imageToggleSourceButton")),
                  nullptr);
        ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "toggleSinglePairSource"));
        EXPECT_EQ(workspace->property("singleViewShowSecondary").toBool(), !editingSecondary);
        EXPECT_EQ(harness.imageEdit.sourceSlot(), editingSecondary ? 3 : 2)
            << "the review-side switch must not redirect an active edit session";
        EXPECT_TRUE(button->isVisible());
        EXPECT_TRUE(button->property("enabled").toBool());
        workspace->setProperty("cropSelection",
                               QVariantMap{{QStringLiteral("x"), 4},
                                           {QStringLiteral("y"), 3},
                                           {QStringLiteral("width"), 10},
                                           {QStringLiteral("height"), 8}});
        ASSERT_TRUE(QMetaObject::invokeMethod(button, "clicked"));
        harness.settle();
        auto* const item = harness.root->findChild<QQuickItem*>(items[index]);
        ASSERT_NE(item, nullptr);
        const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
        if (index == 0 && !evidenceDirectory.isEmpty()) {
            ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
            harness.settleAnimations();
            ASSERT_TRUE(harness.window->grabWindow().save(
                QDir(evidenceDirectory)
                    .filePath(QStringLiteral("image-transform-toolbar-960.png"))));
            auto* const popup =
                harness.root->findChild<QObject*>(QStringLiteral("imageEditTransformMenu"));
            ASSERT_NE(popup, nullptr);
            auto* const popupSurface = menuPopupWindow(popup);
            ASSERT_NE(popupSurface, nullptr);
            ASSERT_TRUE(popupSurface->grabWindow().save(
                QDir(evidenceDirectory).filePath(QStringLiteral("image-transform-menu.png"))));
        }
        harness.imageReview.setZoom(2.0);
        harness.imageReview.panBy(0.08, -0.05);
        ASSERT_TRUE(QMetaObject::invokeMethod(item, "triggered"));
        auto* const menu =
            harness.root->findChild<QObject*>(QStringLiteral("imageEditTransformMenu"));
        ASSERT_NE(menu, nullptr);
        ASSERT_TRUE(QMetaObject::invokeMethod(menu, "close"));
        ASSERT_TRUE(harness.waitUntil([&]() { return !menu->property("visible").toBool(); }));
        harness.settle();
        ASSERT_TRUE(harness.waitUntil(
            [&]() { return preview->property("sourceSize").toSize() == expected[index].size(); }));
        EXPECT_EQ(harness.imageEdit.editedImage(), expected[index]);
        EXPECT_DOUBLE_EQ(harness.imageReview.zoom(), 1.0);
        EXPECT_DOUBLE_EQ(harness.imageReview.panX(), 0.5);
        EXPECT_DOUBLE_EQ(harness.imageReview.panY(), 0.5);
        EXPECT_TRUE(workspace->property("cropSelection").isNull());
        EXPECT_TRUE(viewport->property("label").toString().contains(QStringLiteral("编辑副本")));
        EXPECT_TRUE(viewport->property("label").toString().contains(
            QStringLiteral("%1×%2").arg(expected[index].width()).arg(expected[index].height())));
        // Let Qt Quick polish the changed layout before sending window-level pointer input.
        harness.settleAnimations(50);
        static_cast<void>(harness.window->grabWindow());
        // A fresh drag after the transform uses the new axes and the new canvas dimensions.
        const qreal scale = preview->width() / expected[index].width();
        const QPointF first =
            viewport->mapToScene(QPointF(preview->x() + 20 * scale, preview->y() + 20 * scale));
        const QPointF last =
            viewport->mapToScene(QPointF(preview->x() + 40 * scale, preview->y() + 35 * scale));
        sendMousePress(*harness.window, first);
        const QPointF globalPos = harness.window->mapToGlobal(last.toPoint());
        QMouseEvent move{
            QEvent::MouseMove, last, globalPos, Qt::NoButton, Qt::LeftButton, Qt::NoModifier};
        QCoreApplication::sendEvent(harness.window, &move);
        sendMouseRelease(*harness.window, last);
        EXPECT_EQ(
            workspace->property("cropSelection").toMap().value(QStringLiteral("width")).toInt(),
            20);
        EXPECT_EQ(
            workspace->property("cropSelection").toMap().value(QStringLiteral("height")).toInt(),
            15);
        auto* const apply =
            harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditApplyCropButton"));
        ASSERT_NE(apply, nullptr);
        ASSERT_TRUE(QMetaObject::invokeMethod(apply, "clicked"));
        EXPECT_EQ(harness.imageEdit.editedImage(), expected[index].copy(20, 20, 20, 15));
        ASSERT_TRUE(QMetaObject::invokeMethod(undo, "clicked"));
        EXPECT_EQ(harness.imageEdit.editedImage(), expected[index]);
        workspace->setProperty("cropSelection",
                               QVariantMap{{QStringLiteral("x"), 1},
                                           {QStringLiteral("y"), 1},
                                           {QStringLiteral("width"), 5},
                                           {QStringLiteral("height"), 5}});
        ASSERT_TRUE(QMetaObject::invokeMethod(undo, "clicked"));
        EXPECT_EQ(harness.imageEdit.editedImage(), editingSecondary ? secondary : original);
        EXPECT_TRUE(workspace->property("cropSelection").isNull());
        ASSERT_TRUE(QMetaObject::invokeMethod(start, "clicked"));
        EXPECT_EQ(workspace->property("compareMode").toInt(), editingSecondary ? 0 : 2);
        EXPECT_TRUE(harness.imageEdit.active());
        EXPECT_FALSE(harness.imageEdit.editingVisible());
        // Each transform is a new fixture; returning to review now preserves the old one.
        harness.imageEdit.endSession();
    }
    EXPECT_EQ(harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot), original);
}

// Step-3 second increment: the brush paints through the workspace in image coordinates and
// the mosaic obscures a selected region; both share the same bounded undo history as crop.
TEST(MainQmlContractTests, ImageEditBrushAndMosaicToolsEditTheWorkingCopy) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage primary(64, 48, QImage::Format_ARGB32);
    primary.fill(QColor(10, 20, 30));
    QImage secondary(32, 32, QImage::Format_ARGB32);
    secondary.fill(QColor(40, 40, 40));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("a.png"),
                                                   std::move(secondary),
                                                   QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const viewport = harness.root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    auto* const preview = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    auto* const startButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditStartButton"));
    auto* const brushTool =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditToolBrushButton"));
    auto* const applyButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditApplyCropButton"));
    auto* const undoButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditUndoButton"));
    auto* const brushOpacitySlider =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditBrushOpacitySlider"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(preview, nullptr);
    ASSERT_NE(startButton, nullptr);
    ASSERT_NE(brushTool, nullptr);
    ASSERT_NE(applyButton, nullptr);
    ASSERT_NE(undoButton, nullptr);
    ASSERT_NE(brushOpacitySlider, nullptr);

    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
    harness.settle();

    // Mosaic now lives behind 「更多工具」; the menu must open before its row exists.
    auto* const mosaicTool =
        openEditToolsItem(harness.root.get(), QStringLiteral("imageEditToolMosaicButton"));
    ASSERT_NE(mosaicTool, nullptr);
    // The dropdown keeps its own 「更多工具」 label while a standalone tool (crop is the
    // edit-mode default) is active; it must not duplicate that tool's own button name.
    auto* const moreToolsButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditMoreToolsButton"));
    ASSERT_NE(moreToolsButton, nullptr);
    EXPECT_TRUE(moreToolsButton->property("text").toString().contains(QStringLiteral("更多工具")));

    // Brush tool: the tool switch changes what the left button does and shows its controls.
    ASSERT_TRUE(QMetaObject::invokeMethod(brushTool, "clicked"));
    harness.settle();
    EXPECT_EQ(workspace->property("editTool").toString(), QStringLiteral("brush"));
    EXPECT_TRUE(brushOpacitySlider->isVisible());
    EXPECT_FALSE(applyButton->isVisible());

    const qreal scale =
        preview->width() / static_cast<qreal>(preview->property("sourceSize").toSize().width());
    ASSERT_GT(scale, 0.0);
    const QVariant viewportArgument = QVariant::fromValue(static_cast<QObject*>(viewport));
    // The workspace functions take (view, mouseX, mouseY) — two numbers, not a point.
    const auto toViewportX = [&](const qreal imageX) {
        return QVariant{preview->x() + (imageX * scale)};
    };
    const auto toViewportY = [&](const qreal imageY) {
        return QVariant{preview->y() + (imageY * scale)};
    };
    const auto toViewportPoint = [&](const qreal imageX, const qreal imageY) {
        return QPointF{preview->x() + (imageX * scale), preview->y() + (imageY * scale)};
    };
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace,
                                          "beginBrushStroke",
                                          Q_ARG(QVariant, viewportArgument),
                                          Q_ARG(QVariant, toViewportX(10)),
                                          Q_ARG(QVariant, toViewportY(10))));
    EXPECT_TRUE(harness.imageEdit.strokeActive());
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace,
                                          "continueBrushStroke",
                                          Q_ARG(QVariant, viewportArgument),
                                          Q_ARG(QVariant, toViewportX(40)),
                                          Q_ARG(QVariant, toViewportY(10))));
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "endBrushStroke"));
    harness.settle();
    EXPECT_FALSE(harness.imageEdit.strokeActive());

    const QImage painted = harness.imageEdit.editedImage();
    const QColor strokePixel = painted.pixelColor(25, 10);
    EXPECT_GT(strokePixel.red(), 200);
    EXPECT_LT(strokePixel.green(), 90);
    EXPECT_EQ(painted.pixelColor(25, 40), QColor(10, 20, 30));
    EXPECT_TRUE(undoButton->property("enabled").toBool());

    // Mosaic tool: a rect selection becomes blocky opaque pixels; nothing outside moves.
    ASSERT_TRUE(QMetaObject::invokeMethod(mosaicTool, "clicked"));
    harness.settle();
    EXPECT_EQ(workspace->property("editTool").toString(), QStringLiteral("mosaic"));
    // A tool hidden inside the dropdown gets named on its button, so the selection stays
    // readable from the closed row.
    EXPECT_TRUE(moreToolsButton->property("text").toString().contains(QStringLiteral("马赛克")));
    EXPECT_TRUE(applyButton->isVisible());
    EXPECT_TRUE(applyButton->property("text").toString().contains(QStringLiteral("马赛克")));
    workspace->setProperty("mosaicBlock", 8);
    viewport->setProperty("cropStart", toViewportPoint(24, 24));
    viewport->setProperty("cropCurrent", toViewportPoint(40, 40));
    ASSERT_TRUE(QMetaObject::invokeMethod(
        workspace, "updateCropSelection", Q_ARG(QVariant, viewportArgument)));
    ASSERT_TRUE(QMetaObject::invokeMethod(applyButton, "clicked"));
    harness.settle();

    const QImage mosaic = harness.imageEdit.editedImage();
    EXPECT_EQ(mosaic.pixelColor(25, 25), mosaic.pixelColor(30, 30));
    EXPECT_EQ(mosaic.pixelColor(25, 25).alpha(), 255);
    EXPECT_EQ(mosaic.pixelColor(4, 4), QColor(10, 20, 30));
    EXPECT_TRUE(workspace->property("cropSelection").toMap().isEmpty());

    // Both tools share one ordered history: two undos return to the committed original.
    ASSERT_TRUE(QMetaObject::invokeMethod(undoButton, "clicked"));
    harness.settle();
    ASSERT_TRUE(QMetaObject::invokeMethod(undoButton, "clicked"));
    harness.settle();
    EXPECT_FALSE(harness.imageEdit.canUndo());
    EXPECT_FALSE(harness.imageEdit.dirty());
    EXPECT_EQ(harness.imageEdit.editedImage().pixelColor(25, 10), QColor(10, 20, 30));
    EXPECT_EQ(
        harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot).pixelColor(25, 10),
        QColor(10, 20, 30));
    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
}

// Step-3 third increment: fill/clear are one-shot rect edits, and the annotation tools build
// a flat list that renders into the working copy — selectable, movable and deletable, all on
// the same bounded history, with the committed original untouched throughout.
TEST(MainQmlContractTests, ImageEditAnnotationAndFillToolsEditTheWorkingCopy) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage primary(96, 64, QImage::Format_ARGB32);
    primary.fill(QColor(10, 20, 30));
    QImage secondary(32, 32, QImage::Format_ARGB32);
    secondary.fill(QColor(40, 40, 40));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("a.png"),
                                                   std::move(secondary),
                                                   QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const viewport = harness.root->findChild<QQuickItem*>(QStringLiteral("primaryViewport"));
    auto* const preview = harness.root->findChild<QQuickItem*>(QStringLiteral("imageViewport-2"));
    auto* const startButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditStartButton"));
    // Only the select tool stays on the row; rect/arrow/text and fill/clear moved into the
    // 「更多工具」 dropdown together with their delete/clear-all actions.
    auto* const selectTool =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditToolSelectButton"));
    auto* const deleteButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditDeleteAnnotationButton"));
    auto* const clearAllButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditClearAnnotationsButton"));
    auto* const undoButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditUndoButton"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(viewport, nullptr);
    ASSERT_NE(preview, nullptr);
    ASSERT_NE(startButton, nullptr);
    ASSERT_NE(selectTool, nullptr);
    ASSERT_NE(deleteButton, nullptr);
    ASSERT_NE(clearAllButton, nullptr);
    ASSERT_NE(undoButton, nullptr);

    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
    harness.settle();

    auto* const rectTool =
        openEditToolsItem(harness.root.get(), QStringLiteral("imageEditToolRectButton"));
    ASSERT_NE(rectTool, nullptr);
    auto* const arrowTool =
        openEditToolsItem(harness.root.get(), QStringLiteral("imageEditToolArrowButton"));
    ASSERT_NE(arrowTool, nullptr);
    auto* const textTool =
        openEditToolsItem(harness.root.get(), QStringLiteral("imageEditToolTextButton"));
    ASSERT_NE(textTool, nullptr);
    auto* const fillTool =
        openEditToolsItem(harness.root.get(), QStringLiteral("imageEditToolFillButton"));
    ASSERT_NE(fillTool, nullptr);
    auto* const clearTool =
        openEditToolsItem(harness.root.get(), QStringLiteral("imageEditToolClearButton"));
    ASSERT_NE(clearTool, nullptr);

    const qreal scale =
        preview->width() / static_cast<qreal>(preview->property("sourceSize").toSize().width());
    ASSERT_GT(scale, 0.0);
    const QVariant viewportArgument = QVariant::fromValue(static_cast<QObject*>(viewport));
    const auto toViewportX = [&](const qreal imageX) {
        return QVariant{preview->x() + (imageX * scale)};
    };
    const auto toViewportY = [&](const qreal imageY) {
        return QVariant{preview->y() + (imageY * scale)};
    };
    const auto toViewportPoint = [&](const qreal imageX, const qreal imageY) {
        return QPointF{preview->x() + (imageX * scale), preview->y() + (imageY * scale)};
    };
    QVariant applied;
    const auto dragRect = [&](const qreal x0, const qreal y0, const qreal x1, const qreal y1) {
        viewport->setProperty("cropStart", toViewportPoint(x0, y0));
        viewport->setProperty("cropCurrent", toViewportPoint(x1, y1));
        return QMetaObject::invokeMethod(
            workspace, "updateCropSelection", Q_ARG(QVariant, viewportArgument));
    };
    const auto applyRect = [&]() {
        return QMetaObject::invokeMethod(
            workspace, "applyRectTool", Q_RETURN_ARG(QVariant, applied));
    };

    // Rectangle annotation: the tool commits on release, so the list grows immediately.
    ASSERT_TRUE(QMetaObject::invokeMethod(rectTool, "clicked"));
    harness.settle();
    EXPECT_EQ(workspace->property("editTool").toString(), QStringLiteral("rect"));
    ASSERT_TRUE(dragRect(10, 10, 40, 30));
    ASSERT_TRUE(applyRect());
    EXPECT_TRUE(applied.toBool());
    harness.settle();
    EXPECT_EQ(harness.imageEdit.annotationCount(), 1);
    EXPECT_TRUE(workspace->property("cropSelection").toMap().isEmpty());
    EXPECT_GT(harness.imageEdit.editedImage().pixelColor(20, 10).red(), 180);

    // Arrow annotation on top of it.
    ASSERT_TRUE(QMetaObject::invokeMethod(arrowTool, "clicked"));
    ASSERT_TRUE(dragRect(50, 40, 80, 40));
    ASSERT_TRUE(applyRect());
    harness.settle();
    EXPECT_EQ(harness.imageEdit.annotationCount(), 2);

    // Text annotation: typed content placed by a click.
    ASSERT_TRUE(QMetaObject::invokeMethod(textTool, "clicked"));
    workspace->setProperty("annotationText", QStringLiteral("AB"));
    workspace->setProperty("annotationTextSize", 20);
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace,
                                          "placeTextAt",
                                          Q_ARG(QVariant, viewportArgument),
                                          Q_ARG(QVariant, toViewportX(8)),
                                          Q_ARG(QVariant, toViewportY(58))));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.annotationCount(), 3);

    // Select tool: a click on empty space clears the selection, then dragging the rectangle
    // moves it — one history step for the whole gesture.
    ASSERT_TRUE(QMetaObject::invokeMethod(selectTool, "clicked"));
    harness.settle();
    EXPECT_TRUE(deleteButton->isVisible());
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace,
                                          "beginAnnotationDrag",
                                          Q_ARG(QVariant, viewportArgument),
                                          Q_ARG(QVariant, toViewportX(90)),
                                          Q_ARG(QVariant, toViewportY(60))));
    EXPECT_EQ(harness.imageEdit.selectedAnnotation(), -1);
    EXPECT_FALSE(deleteButton->property("enabled").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace,
                                          "beginAnnotationDrag",
                                          Q_ARG(QVariant, viewportArgument),
                                          Q_ARG(QVariant, toViewportX(20)),
                                          Q_ARG(QVariant, toViewportY(10))));
    EXPECT_EQ(harness.imageEdit.selectedAnnotation(), 0);
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace,
                                          "continueAnnotationDrag",
                                          Q_ARG(QVariant, viewportArgument),
                                          Q_ARG(QVariant, toViewportX(25)),
                                          Q_ARG(QVariant, toViewportY(18))));
    ASSERT_TRUE(QMetaObject::invokeMethod(workspace, "endAnnotationDrag"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.editedImage().pixelColor(20, 10), QColor(10, 20, 30));
    EXPECT_GT(harness.imageEdit.editedImage().pixelColor(25, 18).red(), 180);
    ASSERT_TRUE(QMetaObject::invokeMethod(undoButton, "clicked"));
    harness.settle();
    EXPECT_GT(harness.imageEdit.editedImage().pixelColor(20, 10).red(), 180);

    EXPECT_TRUE(deleteButton->property("enabled").toBool());
    ASSERT_TRUE(QMetaObject::invokeMethod(deleteButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.annotationCount(), 2);
    ASSERT_TRUE(QMetaObject::invokeMethod(undoButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.annotationCount(), 3);

    // Fill then clear the same region: opaque block first, transparent after.
    ASSERT_TRUE(QMetaObject::invokeMethod(fillTool, "clicked"));
    ASSERT_TRUE(dragRect(60, 5, 80, 20));
    ASSERT_TRUE(applyRect());
    harness.settle();
    const QColor fillColor = harness.imageEdit.editedImage().pixelColor(70, 12);
    EXPECT_EQ(fillColor.alpha(), 255);
    EXPECT_GT(fillColor.red(), 180);
    EXPECT_EQ(harness.imageEdit.undoLabel(), QStringLiteral("填充"));

    ASSERT_TRUE(QMetaObject::invokeMethod(clearTool, "clicked"));
    ASSERT_TRUE(dragRect(60, 5, 80, 20));
    ASSERT_TRUE(applyRect());
    harness.settle();
    EXPECT_EQ(harness.imageEdit.editedImage().pixelColor(70, 12).alpha(), 0);
    EXPECT_EQ(harness.imageEdit.undoLabel(), QStringLiteral("清除"));
    ASSERT_TRUE(QMetaObject::invokeMethod(undoButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.editedImage().pixelColor(70, 12).alpha(), 255);

    // Clear-all is one step, and the committed original never carried any of this.
    ASSERT_TRUE(QMetaObject::invokeMethod(selectTool, "clicked"));
    ASSERT_TRUE(QMetaObject::invokeMethod(clearAllButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.annotationCount(), 0);
    ASSERT_TRUE(QMetaObject::invokeMethod(undoButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.annotationCount(), 3);
    const QImage original = harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot);
    EXPECT_EQ(original.pixelColor(20, 10), QColor(10, 20, 30));
    EXPECT_EQ(original.pixelColor(70, 12).alpha(), 255);

    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
}

// Phase-1 UI increment: the pixel-size and canvas-fill work moves off the header row into two
// small dialogs. Both still funnel through the same controller, so the contract that matters is
// unchanged: the working copy resizes or the original is centred on a larger canvas, the source
// file is never touched, and each action is exactly one undo step.
TEST(MainQmlContractTests, ImageEditScaleDialogResizesTheWorkingCopy) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage primary(96, 64, QImage::Format_ARGB32);
    primary.fill(QColor(30, 90, 150));
    QImage secondary(32, 32, QImage::Format_ARGB32);
    secondary.fill(QColor(40, 40, 40));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("a.png"),
                                                   std::move(secondary),
                                                   QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const startButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditStartButton"));
    auto* const scaleButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleButton"));
    auto* const undoButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditUndoButton"));
    auto* const openButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageOpenButton"));
    auto* const saveCopyButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditSaveCopyButton"));
    ASSERT_NE(startButton, nullptr);
    ASSERT_NE(scaleButton, nullptr);
    ASSERT_NE(undoButton, nullptr);
    ASSERT_NE(openButton, nullptr);
    ASSERT_NE(saveCopyButton, nullptr);
    EXPECT_FALSE(openButton->property("prominent").toBool())
        << "once an image is open, the opening action steps back";
    auto* const modeRow = harness.root->findChild<QQuickItem*>(QStringLiteral("imageModeRow"));
    ASSERT_NE(modeRow, nullptr);
    EXPECT_TRUE(modeRow->isVisible());

    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
    harness.settle();
    EXPECT_TRUE(scaleButton->isVisible());
    EXPECT_FALSE(modeRow->isVisible()) << "comparison modes do not compete with editing tools";
    // One filled button per view: while editing, 另存副本… is the primary action and
    // 打开图片… steps back to a neutral button.
    EXPECT_FALSE(openButton->property("prominent").toBool());
    EXPECT_TRUE(saveCopyButton->property("prominent").toBool());

    // Optional evidence capture for the visible QML change: the header row after the tool
    // trim, still inside edit mode so every action for this step is on screen.
    const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        harness.settleAnimations();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("image-edit-header.png"))));
        // The header row is the widest element in edit mode; it must stay complete at the
        // window's minimum width (Main.qml sets minimumWidth 960).
        harness.window->resize(960, 640);
        harness.settle();
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("image-edit-header-min-width.png"))));
        harness.window->resize(1280, 800);
        harness.settle();
    }

    ASSERT_TRUE(QMetaObject::invokeMethod(scaleButton, "clicked"));
    harness.settle();
    // The shell derives from Popup, not Item, so it is looked up as a plain object.
    auto* const dialog = harness.root->findChild<QObject*>(QStringLiteral("imageEditScaleDialog"));
    auto* const widthField =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleWidthField"));
    auto* const heightField =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleHeightField"));
    auto* const lockAspect =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleLockAspect"));
    auto* const applyButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleApplyButton"));
    ASSERT_NE(dialog, nullptr);
    ASSERT_NE(widthField, nullptr);
    ASSERT_NE(heightField, nullptr);
    ASSERT_NE(lockAspect, nullptr);
    ASSERT_NE(applyButton, nullptr);
    EXPECT_TRUE(dialog->property("visible").toBool());
    EXPECT_EQ(widthField->property("value").toInt(), 96);
    EXPECT_EQ(heightField->property("value").toInt(), 64);
    EXPECT_TRUE(lockAspect->property("checked").toBool());

    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("image-edit-scale-dialog.png"))));
    }

    // With the aspect locked, one edited edge recomputes the other by the ratio the dialog
    // opened with (96:64 = 3:2).
    ASSERT_TRUE(typeSpinBoxValue(heightField, 48));
    harness.settle();
    EXPECT_EQ(widthField->property("value").toInt(), 72);

    ASSERT_TRUE(QMetaObject::invokeMethod(applyButton, "clicked"));
    harness.settle();
    EXPECT_FALSE(dialog->property("visible").toBool());
    EXPECT_EQ(harness.imageEdit.imageWidth(), 72);
    EXPECT_EQ(harness.imageEdit.imageHeight(), 48);
    EXPECT_EQ(harness.imageEdit.undoLabel(), QStringLiteral("缩放"));
    EXPECT_TRUE(undoButton->property("enabled").toBool());

    // The committed original keeps its size; returning to review preserves redo history.
    ASSERT_TRUE(QMetaObject::invokeMethod(undoButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.imageWidth(), 96);
    EXPECT_EQ(harness.imageEdit.imageHeight(), 64);
    EXPECT_EQ(harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot).size(),
              QSize(96, 64));

    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
    harness.settle();
    EXPECT_TRUE(harness.imageEdit.active());
    EXPECT_FALSE(harness.imageEdit.editingVisible());
    EXPECT_TRUE(harness.imageEdit.canRedo());
    EXPECT_TRUE(modeRow->isVisible()) << "leaving edit mode restores comparison controls";
}

// The typed path of the scale dialog: a number keyed into an EdgeField must commit on
// Return, drive the aspect-locked partner, and reach the applied size. The shipped defect
// sat exactly here: the editor's editingFinished wrote the SpinBox value directly, so
// valueModified never fired and the locked partner (and the applied size) kept the values
// the dialog opened with.
TEST(MainQmlContractTests, ImageEditScaleDialogTypedEdgesDriveTheLockedPartner) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage primary(96, 64, QImage::Format_ARGB32);
    primary.fill(QColor(30, 90, 150));
    QImage secondary(32, 32, QImage::Format_ARGB32);
    secondary.fill(QColor(40, 40, 40));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("a.png"),
                                                   std::move(secondary),
                                                   QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const startButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditStartButton"));
    auto* const scaleButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleButton"));
    auto* const applyButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleApplyButton"));
    auto* const lockAspect =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleLockAspect"));
    auto* const widthField =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleWidthField"));
    auto* const heightField =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditScaleHeightField"));
    ASSERT_NE(startButton, nullptr);
    ASSERT_NE(scaleButton, nullptr);
    ASSERT_NE(applyButton, nullptr);
    ASSERT_NE(lockAspect, nullptr);
    ASSERT_NE(widthField, nullptr);
    ASSERT_NE(heightField, nullptr);

    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
    harness.settle();
    ASSERT_TRUE(QMetaObject::invokeMethod(scaleButton, "clicked"));
    harness.settle();
    EXPECT_TRUE(lockAspect->property("checked").toBool());

    // Typing 144 into the width commits on Return and recomputes the height by the ratio
    // the dialog opened with (96:64 = 3:2 -> 96).
    ASSERT_TRUE(typeEdgeFieldText(harness.window, widthField, QStringLiteral("144")));
    harness.settle();
    EXPECT_EQ(widthField->property("value").toInt(), 144);
    EXPECT_EQ(heightField->property("value").toInt(), 96);

    // The other direction: typing 50 into the height recomputes the width (50 * 3:2 = 75).
    ASSERT_TRUE(typeEdgeFieldText(harness.window, heightField, QStringLiteral("50")));
    harness.settle();
    EXPECT_EQ(heightField->property("value").toInt(), 50);
    EXPECT_EQ(widthField->property("value").toInt(), 75);

    // With the lock off, a typed edge commits alone and leaves the partner untouched. The
    // lock is a checkable button: its checked state only flips through real input, so this
    // is a real click rather than a forced clicked() emission.
    const QPointF lockCenter =
        lockAspect->mapToScene(QPointF{lockAspect->width() / 2, lockAspect->height() / 2});
    sendMouseMove(*harness.window, lockCenter);
    sendMousePress(*harness.window, lockCenter);
    sendMouseRelease(*harness.window, lockCenter);
    harness.settle();
    EXPECT_FALSE(lockAspect->property("checked").toBool());
    ASSERT_TRUE(typeEdgeFieldText(harness.window, heightField, QStringLiteral("40")));
    harness.settle();
    EXPECT_EQ(heightField->property("value").toInt(), 40);
    EXPECT_EQ(widthField->property("value").toInt(), 75);

    // Apply uses the typed numbers, not the sizes the dialog opened with.
    ASSERT_TRUE(QMetaObject::invokeMethod(applyButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.imageWidth(), 75);
    EXPECT_EQ(harness.imageEdit.imageHeight(), 40);
}

// The canvas-fill dialog's contract: the image keeps its pixels and lands in the middle of the
// requested canvas, the ring is the chosen colour, and the step is one undo away.
TEST(MainQmlContractTests, ImageEditFillDialogPadsTheCanvasAndKeepsTheImage) {
    WorkspaceHarness harness;
    harness.withImageEdit = true;
    ASSERT_TRUE(harness.create()) << harness.error;
    harness.window->show();
    harness.settle();

    QImage primary(64, 48, QImage::Format_ARGB32);
    primary.fill(QColor(200, 60, 40));
    QImage secondary(32, 32, QImage::Format_ARGB32);
    secondary.fill(QColor(40, 40, 40));
    ASSERT_TRUE(harness.imageReview.openPairImages(std::move(primary),
                                                   QStringLiteral("a.png"),
                                                   std::move(secondary),
                                                   QStringLiteral("b.png")));
    ASSERT_TRUE(harness.activateWorkspace(1));
    harness.settle();

    auto* const workspace =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageWorkspaceRoot"));
    auto* const startButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditStartButton"));
    auto* const fillCanvasButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditFillButton"));
    auto* const undoButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditUndoButton"));
    ASSERT_NE(workspace, nullptr);
    ASSERT_NE(startButton, nullptr);
    ASSERT_NE(fillCanvasButton, nullptr);
    ASSERT_NE(undoButton, nullptr);

    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
    harness.settle();
    ASSERT_TRUE(QMetaObject::invokeMethod(fillCanvasButton, "clicked"));
    harness.settle();

    auto* const dialog = harness.root->findChild<QObject*>(QStringLiteral("imageEditFillDialog"));
    auto* const widthField =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditFillWidthField"));
    auto* const heightField =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditFillHeightField"));
    auto* const applyButton =
        harness.root->findChild<QQuickItem*>(QStringLiteral("imageEditFillApplyButton"));
    ASSERT_NE(dialog, nullptr);
    ASSERT_NE(widthField, nullptr);
    ASSERT_NE(heightField, nullptr);
    ASSERT_NE(applyButton, nullptr);
    EXPECT_TRUE(dialog->property("visible").toBool());
    EXPECT_EQ(widthField->property("value").toInt(), 64);
    EXPECT_EQ(heightField->property("value").toInt(), 48);

    // Optional evidence capture: the canvas dialog with its target size and colour swatches.
    const auto evidenceDirectory = qEnvironmentVariable("DVS_REVIEW_EVIDENCE_DIR");
    if (!evidenceDirectory.isEmpty()) {
        ASSERT_TRUE(QDir().mkpath(evidenceDirectory));
        ASSERT_TRUE(harness.window->grabWindow().save(
            QDir(evidenceDirectory).filePath(QStringLiteral("image-edit-fill-dialog.png"))));
    }

    // The palette's black (Theme.canvas, #111111) is the pre-selected ring colour, and it is
    // what the dialog shows as selected - so applying without touching a swatch must pad with
    // that same colour. DS-05 converged the default, which used to be pure #000000 while the
    // visible selection said #111111: the two disagreed, and the applied value now agrees with
    // what the user saw. The image is 64x48 placed at (8,8) on 80x64.
    ASSERT_TRUE(typeSpinBoxValue(widthField, 80));
    ASSERT_TRUE(typeSpinBoxValue(heightField, 64));
    harness.settle();
    ASSERT_TRUE(QMetaObject::invokeMethod(applyButton, "clicked"));
    harness.settle();
    EXPECT_FALSE(dialog->property("visible").toBool());
    EXPECT_EQ(harness.imageEdit.imageWidth(), 80);
    EXPECT_EQ(harness.imageEdit.imageHeight(), 64);
    EXPECT_EQ(harness.imageEdit.undoLabel(), QStringLiteral("填充画布"));

    const QImage padded = harness.imageEdit.editedImage();
    EXPECT_EQ(padded.pixelColor(0, 0), QColor(17, 17, 17));
    EXPECT_EQ(padded.pixelColor(79, 63), QColor(17, 17, 17));
    EXPECT_EQ(padded.pixelColor(40, 32), QColor(200, 60, 40));
    EXPECT_EQ(padded.pixelColor(8, 8), QColor(200, 60, 40));

    // One undo restores the original geometry and the original buffer stays untouched.
    ASSERT_TRUE(QMetaObject::invokeMethod(undoButton, "clicked"));
    harness.settle();
    EXPECT_EQ(harness.imageEdit.editedImage().size(), QSize(64, 48));
    EXPECT_EQ(harness.imageReview.rawImageForSlot(ImageReviewController::PrimarySlot).size(),
              QSize(64, 48));

    ASSERT_TRUE(QMetaObject::invokeMethod(startButton, "clicked"));
    harness.settle();
}

} // namespace dvs::ui
