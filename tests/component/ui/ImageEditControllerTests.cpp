#include "dvs/ui/ImageEditController.h"
#include "dvs/ui/Sam2Segmenter.h"

#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QPoint>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QUrl>

#include <algorithm>
#include <gtest/gtest.h>

namespace {

using dvs::ui::ImageEditController;
using dvs::ui::Sam2Segmenter;

// Annotation rendering uses QFont/QFontMetrics, which need a QGuiApplication rather than a
// bare QCoreApplication.
void ensureGuiApplication() {
    if (QGuiApplication::instance() != nullptr) {
        return;
    }
    static int argumentCount = 1;
    static char applicationName[] = "ImageEditControllerTests";
    static char* arguments[] = {applicationName, nullptr};
    static QGuiApplication application{argumentCount, arguments};
    static_cast<void>(application);
}

class CoreApplicationEnvironment final : public ::testing::Environment {
public:
    void SetUp() override {
        ensureGuiApplication();
    }
};

[[maybe_unused]] const bool kCoreApplicationEnvironmentRegistered =
    ::testing::AddGlobalTestEnvironment(new CoreApplicationEnvironment) != nullptr;

// Distinct corner colours make a crop observable by pixel, not only by size.
[[nodiscard]] QImage cornerImage(const int width, const int height) {
    QImage image(width, height, QImage::Format_ARGB32);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image.setPixelColor(x, y, QColor(x * 3 % 256, y * 5 % 256, 40, 255));
        }
    }
    return image;
}

[[nodiscard]] QImage alphaImage(const int width, const int height) {
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image.setPixelColor(x, y, QColor(200, 30, 60, 128));
        }
    }
    return image;
}

void setSource(ImageEditController& controller, const QImage& image) {
    controller.setSourceImageProvider([image](const int slot) {
        static_cast<void>(slot);
        return image;
    });
}

// Spins this thread's event loop until the queued completion arrives. The inference worker
// posts its result with a queued invocation, so blocking on the signal directly would deadlock
// the only thread that can deliver it.
[[nodiscard]] bool spinUntilSmartSegmentFinished(const int& finishedCount,
                                                 const int timeoutMs = 10000) {
    QElapsedTimer elapsed;
    elapsed.start();
    while (finishedCount == 0 && elapsed.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    }
    return finishedCount > 0;
}

// A mask with a centred solid square: solidCoverage() stays above the degenerate limit and
// below the full-frame limit, and a tight cutout is exactly that square.
[[nodiscard]] QImage centredMask(const QImage& image) {
    QImage mask(image.size(), QImage::Format_Grayscale8);
    mask.fill(0);
    const int inset = std::max(1, std::min(image.width(), image.height()) / 8);
    for (int y = inset; y < image.height() - inset; ++y) {
        for (int x = inset; x < image.width() - inset; ++x) {
            mask.scanLine(y)[x] = 255;
        }
    }
    return mask;
}

} // namespace

// IMG-09: a text annotation is no longer write-once. The wording can be read back and
// rewritten in place as an undoable step, so a typo costs a keystroke instead of deleting
// the whole label and typing it again.
TEST(ImageEditControllerTests, TextAnnotationCanBeRewordedAndUndone) {
    ImageEditController controller;
    const QImage source = cornerImage(40, 30);
    setSource(controller, source);
    ASSERT_TRUE(controller.beginSession(2, QStringLiteral("original.png"), {}));
    ASSERT_TRUE(controller.addText(10, 12, QStringLiteral("AB"), QColor(Qt::red), 16));
    ASSERT_EQ(controller.annotationCount(), 1);

    // Read back: the editor opens with the label's own wording.
    EXPECT_EQ(controller.annotationTextAt(0), QStringLiteral("AB"));

    // Rewrite in place: only the wording changes.
    ASSERT_TRUE(controller.updateAnnotationText(0, QStringLiteral("ABC")));
    EXPECT_EQ(controller.annotationTextAt(0), QStringLiteral("ABC"));

    // Undo restores the previous wording, redo re-applies the new one.
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.annotationTextAt(0), QStringLiteral("AB"));
    ASSERT_TRUE(controller.redo());
    EXPECT_EQ(controller.annotationTextAt(0), QStringLiteral("ABC"));

    // An identical rewrite is refused rather than pushing a no-op history entry, and an
    // empty one is refused because it would erase the label's meaning.
    EXPECT_FALSE(controller.updateAnnotationText(0, QStringLiteral("ABC")));
    EXPECT_FALSE(controller.updateAnnotationText(0, QStringLiteral("   ")));
    EXPECT_EQ(controller.annotationTextAt(0), QStringLiteral("ABC"));

    // Out-of-range indices and non-text annotations report nothing rather than guessing.
    EXPECT_TRUE(controller.annotationTextAt(5).isEmpty());
    EXPECT_TRUE(controller.annotationTextAt(-1).isEmpty());
    EXPECT_FALSE(controller.updateAnnotationText(5, QStringLiteral("X")));
    ASSERT_TRUE(controller.addRectangle(2, 2, 20, 20, QColor(Qt::blue), 2));
    EXPECT_TRUE(controller.annotationTextAt(1).isEmpty());
    EXPECT_FALSE(controller.updateAnnotationText(1, QStringLiteral("X")));
}

TEST(ImageEditControllerTests, ReturningToReviewPreservesPixelsAnnotationsAndHistory) {
    ImageEditController controller;
    const QImage source = cornerImage(40, 30);
    setSource(controller, source);
    ASSERT_TRUE(controller.beginSession(2, QStringLiteral("original.png"), {}));
    ASSERT_TRUE(controller.cropToImageRect(4, 3, 24, 20));
    ASSERT_TRUE(controller.addRectangle(2, 2, 18, 14, Qt::red, 2));
    const QImage edited = controller.editedImage().copy();
    const int revision = controller.revision();

    controller.setEditingVisible(false);
    EXPECT_TRUE(controller.active());
    EXPECT_FALSE(controller.editingVisible());
    EXPECT_TRUE(controller.dirty());
    EXPECT_TRUE(controller.canUndo());
    EXPECT_EQ(controller.annotationCount(), 1);
    EXPECT_EQ(controller.revision(), revision);
    EXPECT_EQ(controller.editedImage(), edited);
    EXPECT_EQ(controller.sourceImage(), source);
    controller.setEditingVisible(true);
    EXPECT_TRUE(controller.editingVisible());
    EXPECT_EQ(controller.editedImage(), edited);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.annotationCount(), 0);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), source);
    ASSERT_TRUE(controller.redo());
    ASSERT_TRUE(controller.redo());
    EXPECT_EQ(controller.editedImage(), edited);

    controller.endSession();
    EXPECT_FALSE(controller.active());
    EXPECT_FALSE(controller.editingVisible());
    EXPECT_FALSE(controller.canUndo());
    EXPECT_TRUE(controller.editedImage().isNull());
}

TEST(ImageEditControllerTests, ReturningToReviewCommitsAnOpenStrokeAsOneUndoStep) {
    ImageEditController controller;
    const QImage source = cornerImage(40, 30);
    setSource(controller, source);
    ASSERT_TRUE(controller.beginSession(2, QStringLiteral("original.png"), {}));
    ASSERT_TRUE(controller.beginStroke(Qt::red, 4, 1.0));
    ASSERT_TRUE(controller.strokeTo(10, 10));
    ASSERT_TRUE(controller.strokeTo(20, 10));
    controller.setEditingVisible(false);
    EXPECT_FALSE(controller.strokeActive());
    EXPECT_TRUE(controller.dirty());
    EXPECT_NE(controller.editedImage(), source);
    controller.setEditingVisible(true);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), source);
    EXPECT_FALSE(controller.canUndo());
}

TEST(ImageEditControllerTests, BeginSessionKeepsTheOriginalImmutableWhileCropping) {
    ImageEditController controller;
    const QImage source = cornerImage(40, 30);
    setSource(controller, source);
    QImage providerCopy = source;
    const QImage providerBefore = providerCopy.copy();

    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    EXPECT_TRUE(controller.active());
    EXPECT_FALSE(controller.dirty());
    EXPECT_EQ(controller.imageWidth(), 40);
    EXPECT_EQ(controller.imageHeight(), 30);
    EXPECT_EQ(controller.sourceSlot(), 2);

    ASSERT_TRUE(controller.cropToImageRect(5, 4, 20, 10));
    EXPECT_EQ(controller.imageWidth(), 20);
    EXPECT_EQ(controller.imageHeight(), 10);
    EXPECT_TRUE(controller.dirty());

    // The working copy moved; the immutable original and the provider's buffer did not.
    const QImage edited = controller.editedImage();
    ASSERT_FALSE(edited.isNull());
    EXPECT_EQ(edited.size(), QSize(20, 10));
    EXPECT_EQ(edited.pixelColor(0, 0), source.pixelColor(5, 4));
    EXPECT_EQ(controller.sourceImage().size(), QSize(40, 30));
    EXPECT_EQ(controller.sourceImage().pixelColor(0, 0), source.pixelColor(0, 0));
    EXPECT_EQ(providerCopy, providerBefore);
}

TEST(ImageEditControllerTests, CropClampsToImageBoundsAndRejectsDegenerateRects) {
    ImageEditController controller;
    setSource(controller, cornerImage(20, 20));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    // Partly outside: clamped to the intersection.
    ASSERT_TRUE(controller.cropToImageRect(15, 15, 50, 50));
    EXPECT_EQ(controller.imageWidth(), 5);
    EXPECT_EQ(controller.imageHeight(), 5);

    // Fully outside / empty: rejected, image unchanged.
    EXPECT_FALSE(controller.cropToImageRect(50, 50, 4, 4));
    EXPECT_EQ(controller.imageWidth(), 5);
    EXPECT_FALSE(controller.cropToImageRect(0, 0, 0, 5));
    EXPECT_EQ(controller.imageWidth(), 5);

    // Whole-image rect is a no-op, not a history entry: the earlier crop is still the only
    // step, so a single undo returns to the full original size.
    EXPECT_FALSE(controller.cropToImageRect(0, 0, 5, 5));
    EXPECT_EQ(controller.imageWidth(), 5);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 20);
    EXPECT_FALSE(controller.canUndo());
}

TEST(ImageEditControllerTests, TransformsPermutePixelsAndComposeWithCropUndoAndSave) {
    using Transform = ImageEditController::ImageTransform;
    for (const Transform transform : {Transform::MirrorHorizontal,
                                      Transform::FlipVertical,
                                      Transform::RotateClockwise,
                                      Transform::RotateCounterclockwise,
                                      Transform::RotateHalfTurn}) {
        SCOPED_TRACE(static_cast<int>(transform));
        ImageEditController controller;
        QImage original = cornerImage(12, 10);
        original.setPixelColor(3, 2, QColor(7, 31, 99, 123));
        setSource(controller, original);
        QTemporaryDir directory;
        ASSERT_TRUE(directory.isValid());
        const QString originalPath = directory.filePath(QStringLiteral("original.png"));
        ASSERT_TRUE(original.save(originalPath));
        ASSERT_TRUE(controller.beginSession(
            2, QStringLiteral("original.png"), QUrl::fromLocalFile(originalPath)));
        ASSERT_TRUE(controller.cropToImageRect(2, 1, 8, 6));
        const QImage cropped = original.copy(2, 1, 8, 6);
        const bool quarterTurn = transform == Transform::RotateClockwise ||
                                 transform == Transform::RotateCounterclockwise;
        QImage expected(quarterTurn ? QSize(6, 8) : cropped.size(), cropped.format());
        for (int y = 0; y < cropped.height(); ++y) {
            for (int x = 0; x < cropped.width(); ++x) {
                QPoint target;
                switch (transform) {
                case Transform::MirrorHorizontal:
                    target = QPoint(7 - x, y);
                    break;
                case Transform::FlipVertical:
                    target = QPoint(x, 5 - y);
                    break;
                case Transform::RotateClockwise:
                    target = QPoint(5 - y, x);
                    break;
                case Transform::RotateCounterclockwise:
                    target = QPoint(y, 7 - x);
                    break;
                case Transform::RotateHalfTurn:
                    target = QPoint(7 - x, 5 - y);
                    break;
                }
                expected.setPixelColor(target, cropped.pixelColor(x, y));
            }
        }
        ASSERT_TRUE(controller.transformImage(transform));
        EXPECT_EQ(controller.editedImage(), expected);
        ASSERT_TRUE(controller.undo());
        EXPECT_EQ(controller.editedImage(), cropped);
        ASSERT_TRUE(controller.undo());
        EXPECT_EQ(controller.editedImage(), original);
        ASSERT_TRUE(controller.redo());
        ASSERT_TRUE(controller.redo());
        const QString copyPath = directory.filePath(QStringLiteral("copy.png"));
        ASSERT_TRUE(controller.saveCopy(QUrl::fromLocalFile(copyPath), false, Qt::white));
        EXPECT_EQ(QImage(copyPath), expected);
        EXPECT_EQ(QImage(originalPath), original);
        EXPECT_EQ(controller.sourceImage(), original);
    }
}

TEST(ImageEditControllerTests, TransformsPreserve16BitSamplesAndRespectTheHistoryBudget) {
    ImageEditController controller;
    QImage original(6, 4, QImage::Format_RGBA64);
    for (int y = 0; y < original.height(); ++y) {
        for (int x = 0; x < original.width(); ++x) {
            original.setPixelColor(x,
                                   y,
                                   QColor::fromRgba64(static_cast<quint16>(x * 901 + 123),
                                                      static_cast<quint16>(y * 811 + 321),
                                                      12345,
                                                      34567));
        }
    }
    setSource(controller, original);
    ASSERT_TRUE(controller.beginSession(2, QStringLiteral("16-bit.png"), QUrl()));
    controller.setHistoryByteBudget(original.sizeInBytes() * 2);
    ASSERT_TRUE(controller.mirrorImage());
    const QImage mirrored = controller.editedImage();
    EXPECT_EQ(mirrored.format(), QImage::Format_RGBA64);
    EXPECT_EQ(mirrored.pixelColor(0, 0).rgba64(), original.pixelColor(5, 0).rgba64());
    ASSERT_TRUE(controller.rotateImage(-1));
    EXPECT_EQ(controller.editedImage().format(), QImage::Format_RGBA64);
    EXPECT_EQ(controller.editedImage().size(), QSize(4, 6));
    EXPECT_EQ(controller.editedImage().pixelColor(0, 0).rgba64(),
              original.pixelColor(0, 0).rgba64());
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), mirrored);
    EXPECT_FALSE(controller.canUndo());
}

TEST(ImageEditControllerTests, TransformRejectsUnfinishedGesturesAndNoOpRotation) {
    ImageEditController controller;
    EXPECT_FALSE(controller.mirrorImage());
    const QImage original = cornerImage(80, 60);
    setSource(controller, original);
    ASSERT_TRUE(controller.beginSession(2, QStringLiteral("a.png"), QUrl()));
    EXPECT_FALSE(controller.rotateImage(4));
    EXPECT_FALSE(controller.transformImage(static_cast<ImageEditController::ImageTransform>(99)));
    EXPECT_FALSE(controller.canUndo());
    ASSERT_TRUE(controller.beginStroke(Qt::red, 4, 1.0));
    ASSERT_TRUE(controller.strokeTo(15, 15));
    const QImage preview = controller.editedImage();
    EXPECT_FALSE(controller.rotateImage());
    EXPECT_EQ(controller.editedImage(), preview);
    ASSERT_TRUE(controller.endStroke());
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), original);
    ASSERT_TRUE(controller.addRectangle(10, 10, 30, 30, Qt::red, 2));
    ASSERT_TRUE(controller.beginAnnotationDrag(15, 15));
    EXPECT_FALSE(controller.mirrorImage(true));
    ASSERT_TRUE(controller.dragAnnotationTo(18, 18));
    ASSERT_TRUE(controller.endAnnotationDrag());
    ASSERT_TRUE(controller.mirrorImage(true));
}

TEST(ImageEditControllerTests, TransformedTextAndShapesRemainSelectableAndUndoable) {
    ImageEditController controller;
    QImage original(120, 100, QImage::Format_ARGB32);
    original.fill(Qt::black);
    setSource(controller, original);
    ASSERT_TRUE(controller.beginSession(2, QStringLiteral("annotations.png"), QUrl()));
    ASSERT_TRUE(controller.addText(20, 40, QStringLiteral("AB"), Qt::red, 16));
    ASSERT_TRUE(controller.addArrow(10, 70, 40, 70, Qt::green, 2));
    const QImage before = controller.editedImage();
    // Locate an actual glyph pixel: the default font differs between Windows installations.
    QPoint textPixel{-1, -1};
    for (int y = 0; y < before.height() && textPixel.x() < 0; ++y) {
        for (int x = 0; x < before.width(); ++x) {
            if (before.pixelColor(x, y).red() > 200) {
                textPixel = QPoint{x, y};
                break;
            }
        }
    }
    ASSERT_GE(textPixel.x(), 0);
    ASSERT_TRUE(controller.rotateImage());
    const QImage rotated = controller.editedImage();
    const QPoint rotatedText{before.height() - 1 - textPixel.y(), textPixel.x()};
    // Text that was wide becomes tall, and its hit box follows that orientation.
    EXPECT_GT(rotated.pixelColor(rotatedText).red(), 0);
    ASSERT_TRUE(controller.selectAnnotationAt(rotatedText.x(), rotatedText.y()));
    EXPECT_EQ(controller.selectedAnnotation(), 0);
    ASSERT_TRUE(controller.deleteSelectedAnnotation());
    EXPECT_EQ(controller.editedImage().pixelColor(rotatedText), QColor(Qt::black));
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), rotated);
    ASSERT_TRUE(controller.selectAnnotationAt(30, 25));
    EXPECT_EQ(controller.selectedAnnotation(), 1);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), before);
    ASSERT_TRUE(controller.mirrorImage());
    const QPoint mirroredText{before.width() - 1 - textPixel.x(), textPixel.y()};
    EXPECT_GT(controller.editedImage().pixelColor(mirroredText).red(), 0);
    ASSERT_TRUE(controller.selectAnnotationAt(mirroredText.x(), mirroredText.y()));
    EXPECT_EQ(controller.selectedAnnotation(), 0);
}

TEST(ImageEditControllerTests, UndoRedoWalkTheCropHistoryWithLabels) {
    ImageEditController controller;
    setSource(controller, cornerImage(40, 40));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    ASSERT_TRUE(controller.cropToImageRect(0, 0, 30, 30));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 20, 20));
    EXPECT_EQ(controller.imageWidth(), 20);
    EXPECT_TRUE(controller.canUndo());
    EXPECT_FALSE(controller.canRedo());
    EXPECT_FALSE(controller.undoLabel().isEmpty());
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("裁剪"));

    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 30);
    EXPECT_TRUE(controller.canRedo());
    EXPECT_FALSE(controller.redoLabel().isEmpty());

    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 40);
    EXPECT_FALSE(controller.canUndo());
    EXPECT_FALSE(controller.dirty());

    ASSERT_TRUE(controller.redo());
    EXPECT_EQ(controller.imageWidth(), 30);
    ASSERT_TRUE(controller.redo());
    EXPECT_EQ(controller.imageWidth(), 20);
    EXPECT_FALSE(controller.canRedo());
    EXPECT_TRUE(controller.dirty());

    // Exhausted history is a clean failure, not a crash or a silent no-op.
    EXPECT_FALSE(controller.redo());
    EXPECT_FALSE(controller.lastStatus().isEmpty());
}

TEST(ImageEditControllerTests, HistoryLimitBoundsRetainedSteps) {
    ImageEditController controller;
    setSource(controller, cornerImage(60, 60));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    controller.setHistoryLimit(2);
    EXPECT_EQ(controller.historyLimit(), 2);

    ASSERT_TRUE(controller.cropToImageRect(0, 0, 50, 50));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 40, 40));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 30, 30));
    EXPECT_EQ(controller.imageWidth(), 30);

    // Only the two most recent steps are retained.
    ASSERT_TRUE(controller.undo());
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 50);
    EXPECT_FALSE(controller.canUndo());
}

TEST(ImageEditControllerTests, SaveCopyWritesPngAndTransparencySurvives) {
    ImageEditController controller;
    setSource(controller, alphaImage(24, 12));
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString sourcePath = directory.filePath(QStringLiteral("original.png"));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("original.png"), QUrl::fromLocalFile(sourcePath)));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 12, 12));

    const QString copyPath = directory.filePath(QStringLiteral("copy.png"));
    ASSERT_TRUE(controller.saveCopy(QUrl::fromLocalFile(copyPath), false, QColor(Qt::white)));
    EXPECT_TRUE(QFileInfo::exists(copyPath));
    EXPECT_FALSE(controller.dirty());

    const QImage saved{copyPath};
    ASSERT_FALSE(saved.isNull());
    EXPECT_EQ(saved.size(), QSize(12, 12));
    EXPECT_TRUE(saved.hasAlphaChannel());
    EXPECT_EQ(saved.pixelColor(6, 6).alpha(), 128);
    // The original file was never created or touched: edits are copies only.
    EXPECT_FALSE(QFileInfo::exists(sourcePath));
}

TEST(ImageEditControllerTests, SaveCopyJpegHonoursTheQualityParameter) {
    ImageEditController controller;
    setSource(controller, cornerImage(96, 96));
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    ASSERT_TRUE(controller.beginSession(
        2,
        QStringLiteral("original.png"),
        QUrl::fromLocalFile(directory.filePath(QStringLiteral("original.png")))));

    // PNG ignores the quality parameter entirely: the same pixels result with or without
    // it, and the status line stays the plain one. This half runs everywhere, with or
    // without the optional Qt JPEG plugin.
    const QString pngPlain = directory.filePath(QStringLiteral("plain.png"));
    const QString pngQuality = directory.filePath(QStringLiteral("quality.png"));
    ASSERT_TRUE(controller.saveCopy(QUrl::fromLocalFile(pngPlain), false, QColor(Qt::white)));
    ASSERT_TRUE(controller.saveCopy(QUrl::fromLocalFile(pngQuality), false, QColor(Qt::white), 30));
    EXPECT_EQ(QFileInfo{pngPlain}.size(), QFileInfo{pngQuality}.size());
    EXPECT_FALSE(controller.lastStatus().contains(QStringLiteral("质量")))
        << "a PNG save must not claim a JPEG quality";

    if (!ImageEditController::jpegEncodingAvailable()) {
        GTEST_SKIP() << "this build cannot encode JPEG: the encoder-side half of the quality "
                        "contract is unverified on this machine";
    }

    const auto saveAt = [&](const QString& name, const int quality) {
        const QString path = directory.filePath(name);
        EXPECT_TRUE(
            controller.saveCopy(QUrl::fromLocalFile(path), false, QColor(Qt::white), quality));
        return QFileInfo{path}.size();
    };

    // Quality must reach the encoder: a low quality is strictly smaller than a high one.
    const qint64 lowSize = saveAt(QStringLiteral("low.jpg"), 10);
    const qint64 highSize = saveAt(QStringLiteral("high.jpg"), 95);
    EXPECT_GT(highSize, lowSize) << "the quality parameter must reach the encoder";

    // The default argument is the visible 90 (kDefaultJpegQuality), not Qt's own 75:
    // identical size to an explicit 90 save. Called without the fourth argument on purpose.
    const QString defaultPath = directory.filePath(QStringLiteral("default.jpg"));
    ASSERT_TRUE(controller.saveCopy(QUrl::fromLocalFile(defaultPath), false, QColor(Qt::white)));
    const qint64 defaultSize = QFileInfo{defaultPath}.size();
    const qint64 explicit90 = saveAt(QStringLiteral("explicit90.jpg"), 90);
    EXPECT_EQ(defaultSize, explicit90) << "the default must be the documented 90, not Qt's 75";
    EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("90")))
        << "the status line must echo the quality actually used";

    // Out-of-range values clamp instead of failing or wrapping.
    EXPECT_EQ(saveAt(QStringLiteral("clamped-high.jpg"), 150),
              saveAt(QStringLiteral("hundred.jpg"), 100));
    EXPECT_EQ(saveAt(QStringLiteral("clamped-low.jpg"), -20),
              saveAt(QStringLiteral("zero.jpg"), 0));
}

TEST(ImageEditControllerTests, SaveCopyRefusesJpegWithAlphaUntilABackgroundIsChosen) {
    ImageEditController controller;
    setSource(controller, alphaImage(16, 16));
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    ASSERT_TRUE(controller.beginSession(
        2,
        QStringLiteral("original.png"),
        QUrl::fromLocalFile(directory.filePath(QStringLiteral("original.png")))));

    const QString jpegPath = directory.filePath(QStringLiteral("copy.jpg"));
    EXPECT_FALSE(controller.saveCopy(QUrl::fromLocalFile(jpegPath), false, QColor(Qt::white)));
    EXPECT_FALSE(QFileInfo::exists(jpegPath));
    EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("背景")));

    // The Qt JPEG plugin is optional in this build. When it is present the flattened save
    // must succeed; when it is absent the controller must say so instead of writing a
    // broken file. Either way the PNG fallback always works.
    if (ImageEditController::jpegEncodingAvailable()) {
        ASSERT_TRUE(controller.saveCopy(QUrl::fromLocalFile(jpegPath), true, QColor(12, 200, 60)));
        EXPECT_TRUE(QFileInfo::exists(jpegPath));
        const QImage saved{jpegPath};
        ASSERT_FALSE(saved.isNull());
        EXPECT_FALSE(saved.hasAlphaChannel());
    } else {
        EXPECT_FALSE(controller.saveCopy(QUrl::fromLocalFile(jpegPath), true, QColor(12, 200, 60)));
        EXPECT_FALSE(QFileInfo::exists(jpegPath));
        EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("JPEG")));
    }
    const QString pngPath = directory.filePath(QStringLiteral("copy.png"));
    ASSERT_TRUE(controller.saveCopy(QUrl::fromLocalFile(pngPath), false, QColor(Qt::white)));
    EXPECT_TRUE(QFileInfo::exists(pngPath));
}

TEST(ImageEditControllerTests, FlattenCompositesAlphaOverTheChosenBackground) {
    const QImage translucent = alphaImage(8, 8);
    const QImage flattened =
        ImageEditController::flattenOntoBackground(translucent, QColor(0, 240, 0));
    ASSERT_FALSE(flattened.isNull());
    EXPECT_EQ(flattened.size(), QSize(8, 8));
    EXPECT_FALSE(flattened.hasAlphaChannel());

    // A=128 over opaque green must land between the source red and the background, not on
    // implicit black: the composite has to keep the green channel dominant here.
    const QColor blended = flattened.pixelColor(4, 4);
    EXPECT_EQ(blended.alpha(), 255);
    EXPECT_GT(blended.green(), blended.red());
    EXPECT_GT(blended.green(), blended.blue());

    // An invalid colour falls back to white rather than producing an undefined buffer.
    const QImage fallback = ImageEditController::flattenOntoBackground(translucent, QColor());
    ASSERT_FALSE(fallback.isNull());
    EXPECT_EQ(fallback.pixelColor(4, 4).alpha(), 255);
    EXPECT_TRUE(ImageEditController::flattenOntoBackground(QImage(), QColor(Qt::white)).isNull());
}

TEST(ImageEditControllerTests, SaveCopyRefusesToOverwriteTheSourceFile) {
    ImageEditController controller;
    setSource(controller, cornerImage(10, 10));
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString sourcePath = directory.filePath(QStringLiteral("original.png"));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("original.png"), QUrl::fromLocalFile(sourcePath)));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 5, 5));

    EXPECT_FALSE(controller.saveCopy(QUrl::fromLocalFile(sourcePath), false, QColor(Qt::white)));
    EXPECT_FALSE(QFileInfo::exists(sourcePath));
    EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("副本")));
}

TEST(ImageEditControllerTests, SaveCopyRefusesToOverwriteTheComparisonPartner) {
    ImageEditController controller;
    setSource(controller, cornerImage(10, 10));
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString sourcePath = directory.filePath(QStringLiteral("a.png"));
    const QString partnerPath = directory.filePath(QStringLiteral("b.png"));
    const QString copyPath = directory.filePath(QStringLiteral("a_edit.png"));
    ASSERT_TRUE(
        controller.beginSession(2, QStringLiteral("a.png"), QUrl::fromLocalFile(sourcePath)));
    controller.setProtectedSourcePaths({partnerPath});
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 5, 5));

    for (const auto& path : {sourcePath, partnerPath}) {
        for (const auto& spelling : {path, path.toUpper(), QDir::toNativeSeparators(path)}) {
            SCOPED_TRACE(spelling.toStdString());
            EXPECT_FALSE(
                controller.saveCopy(QUrl::fromLocalFile(spelling), false, QColor(Qt::white)));
            EXPECT_FALSE(QFileInfo::exists(path));
            EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("副本")));
        }
    }

    // The protection does not block a real copy elsewhere.
    EXPECT_TRUE(controller.saveCopy(QUrl::fromLocalFile(copyPath), false, QColor(Qt::white)));
    EXPECT_TRUE(QFileInfo::exists(copyPath));
}

TEST(ImageEditControllerTests, BeginningASessionClearsThePreviousPartnerProtection) {
    ImageEditController controller;
    setSource(controller, cornerImage(10, 10));
    QTemporaryDir directory;
    ASSERT_TRUE(directory.isValid());
    const QString sourcePath = directory.filePath(QStringLiteral("a.png"));
    const QString partnerPath = directory.filePath(QStringLiteral("b.png"));
    ASSERT_TRUE(
        controller.beginSession(2, QStringLiteral("a.png"), QUrl::fromLocalFile(sourcePath)));
    controller.setProtectedSourcePaths({partnerPath});

    // A new session owns its own protection list; the previous session's partner must not
    // linger (the workspace declares the new partner right after beginSession).
    ASSERT_TRUE(
        controller.beginSession(2, QStringLiteral("a.png"), QUrl::fromLocalFile(sourcePath)));
    EXPECT_TRUE(controller.saveCopy(QUrl::fromLocalFile(partnerPath), false, QColor(Qt::white)));
}

TEST(ImageEditControllerTests, EndSessionDropsTheWorkingCopyAndTheOriginalStaysReadable) {
    ImageEditController controller;
    const QImage source = cornerImage(18, 9);
    setSource(controller, source);
    ASSERT_TRUE(controller.beginSession(
        3, QStringLiteral("b.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/b.png"))));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 9, 9));

    controller.endSession();
    EXPECT_FALSE(controller.active());
    EXPECT_FALSE(controller.dirty());
    EXPECT_EQ(controller.imageWidth(), 0);
    EXPECT_TRUE(controller.editedImage().isNull());
    EXPECT_TRUE(controller.sourceImage().isNull());
    EXPECT_FALSE(controller.canUndo());

    // The provider buffer that seeded the session is still intact.
    EXPECT_EQ(source.size(), QSize(18, 9));

    // A new session starts from the original again, not from the discarded working copy.
    ASSERT_TRUE(controller.beginSession(
        3, QStringLiteral("b.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/b.png"))));
    EXPECT_EQ(controller.imageWidth(), 18);
    EXPECT_FALSE(controller.dirty());
}

TEST(ImageEditControllerTests, EditedImageUrlTracksEveryImageChange) {
    ImageEditController controller;
    setSource(controller, cornerImage(12, 12));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    const QString beginUrl = controller.editedImageUrl();

    ASSERT_TRUE(controller.cropToImageRect(0, 0, 6, 6));
    const QString croppedUrl = controller.editedImageUrl();
    EXPECT_NE(beginUrl, croppedUrl);

    ASSERT_TRUE(controller.undo());
    const QString undoneUrl = controller.editedImageUrl();
    EXPECT_NE(croppedUrl, undoneUrl);
    EXPECT_NE(beginUrl, undoneUrl);
}

namespace {

[[nodiscard]] QImage solidImage(const int width, const int height, const QColor& color) {
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(color);
    return image;
}

// A genuinely opaque source: Format_RGB32 has no alpha channel at all, which is what the
// "cannot fill with transparency" rule keys on. An ARGB32 buffer with alpha 255 still has a
// channel and would take a transparent fill.
[[nodiscard]] QImage opaqueImage(const int width, const int height, const QColor& color) {
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(color);
    return image;
}

// A horizontal gradient makes both "changed" and "untouched" pixels easy to assert.
[[nodiscard]] QImage gradientImage(const int width, const int height) {
    QImage image(width, height, QImage::Format_ARGB32);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const int value = (x * 255) / std::max(1, width - 1);
            image.setPixelColor(x, y, QColor(value, value, value));
        }
    }
    return image;
}

} // namespace

TEST(ImageEditControllerTests, BrushStrokePaintsAtImageCoordinatesAndUndoesExactly) {
    ImageEditController controller;
    const QImage source = gradientImage(40, 30);
    setSource(controller, source);
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    // A pre-existing edit outside the stroke proves the undo patch is dirty-rect scoped and
    // does not restore a whole stale image over unrelated pixels.
    ASSERT_TRUE(controller.mosaicImageRect(0, 20, 10, 8, 4));
    const QColor mosaicPixel = controller.editedImage().pixelColor(4, 24);

    ASSERT_TRUE(controller.beginStroke(QColor(255, 0, 0), 8, 1.0));
    EXPECT_TRUE(controller.strokeActive());
    ASSERT_TRUE(controller.strokeTo(5, 5));
    ASSERT_TRUE(controller.strokeTo(20, 5));
    ASSERT_TRUE(controller.strokeTo(30, 12));
    ASSERT_TRUE(controller.endStroke());
    EXPECT_FALSE(controller.strokeActive());

    // Stroke pixels are the brush colour; the untouched gradient and the earlier mosaic
    // survive.
    const QImage painted = controller.editedImage();
    const QColor onStroke = painted.pixelColor(20, 5);
    EXPECT_GT(onStroke.red(), 200);
    EXPECT_LT(onStroke.green(), 60);
    EXPECT_LT(onStroke.blue(), 60);
    EXPECT_EQ(painted.pixelColor(20, 25), source.pixelColor(20, 25));
    EXPECT_EQ(painted.pixelColor(4, 24), mosaicPixel);
    EXPECT_TRUE(controller.dirty());
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("画笔"));

    // Undo restores exactly the stroke footprint (and nothing else); redo re-applies it.
    ASSERT_TRUE(controller.undo());
    const QImage undone = controller.editedImage();
    EXPECT_EQ(undone.pixelColor(20, 5), source.pixelColor(20, 5));
    EXPECT_EQ(undone.pixelColor(4, 24), mosaicPixel);
    ASSERT_TRUE(controller.redo());
    EXPECT_GT(controller.editedImage().pixelColor(20, 5).red(), 200);

    // The immutable original never received a pixel.
    EXPECT_EQ(controller.sourceImage().pixelColor(20, 5), source.pixelColor(20, 5));
}

TEST(ImageEditControllerTests, OneStrokeIsOneUndoStepRegardlessOfSegmentCount) {
    ImageEditController controller;
    setSource(controller, solidImage(32, 32, QColor(0, 0, 0)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    ASSERT_TRUE(controller.beginStroke(QColor(0, 255, 0), 4, 1.0));
    for (int x = 2; x < 30; ++x) {
        ASSERT_TRUE(controller.strokeTo(x, 16));
    }
    ASSERT_TRUE(controller.endStroke());

    // A single undo returns to the pristine image: the whole gesture is one history step.
    ASSERT_TRUE(controller.undo());
    EXPECT_FALSE(controller.canUndo());
    EXPECT_FALSE(controller.dirty());
    EXPECT_EQ(controller.editedImage().pixelColor(16, 16), QColor(0, 0, 0));
}

TEST(ImageEditControllerTests, BrushWidthAndOpacityShapeTheStroke) {
    ImageEditController controller;
    setSource(controller, solidImage(40, 40, QColor(0, 0, 0)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    // Opaque thin stroke: the centre line is the pure brush colour, a pixel 6 px away is not.
    ASSERT_TRUE(controller.beginStroke(QColor(255, 255, 255), 3, 1.0));
    ASSERT_TRUE(controller.strokeTo(5, 20));
    ASSERT_TRUE(controller.strokeTo(35, 20));
    ASSERT_TRUE(controller.endStroke());
    EXPECT_GT(controller.editedImage().pixelColor(20, 20).red(), 240);
    EXPECT_EQ(controller.editedImage().pixelColor(20, 26), QColor(0, 0, 0));
    ASSERT_TRUE(controller.undo());

    // Half-opacity: the same geometry lands as a blend instead of pure white.
    ASSERT_TRUE(controller.beginStroke(QColor(255, 255, 255), 3, 0.5));
    ASSERT_TRUE(controller.strokeTo(5, 20));
    ASSERT_TRUE(controller.strokeTo(35, 20));
    ASSERT_TRUE(controller.endStroke());
    const int blended = controller.editedImage().pixelColor(20, 20).red();
    EXPECT_GT(blended, 90);
    EXPECT_LT(blended, 170);

    // Width is a diameter: a wide stroke covers a pixel the thin one left alone.
    ASSERT_TRUE(controller.undo());
    ASSERT_TRUE(controller.beginStroke(QColor(255, 255, 255), 16, 1.0));
    ASSERT_TRUE(controller.strokeTo(5, 20));
    ASSERT_TRUE(controller.strokeTo(35, 20));
    ASSERT_TRUE(controller.endStroke());
    EXPECT_GT(controller.editedImage().pixelColor(20, 26).red(), 240);
}

TEST(ImageEditControllerTests, MosaicObscuresTheRegionAndUndoes) {
    ImageEditController controller;
    const QImage source = gradientImage(48, 24);
    setSource(controller, source);
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    const QImage before = controller.editedImage();

    ASSERT_TRUE(controller.mosaicImageRect(8, 4, 24, 12, 8));
    const QImage mosaic = controller.editedImage();
    // The gradient is gone: pixels inside one block share a value, and the region is opaque.
    EXPECT_EQ(mosaic.pixelColor(8, 4), mosaic.pixelColor(14, 10));
    EXPECT_EQ(mosaic.pixelColor(8, 4).alpha(), 255);
    // Outside the rect nothing moved.
    EXPECT_EQ(mosaic.pixelColor(40, 20), before.pixelColor(40, 20));
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("马赛克"));

    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), before);
    ASSERT_TRUE(controller.redo());
    EXPECT_EQ(controller.editedImage(), mosaic);
    EXPECT_EQ(controller.sourceImage(), source);
}

TEST(ImageEditControllerTests, BrushAndMosaicShareOneOrderedHistory) {
    ImageEditController controller;
    setSource(controller, solidImage(40, 40, QColor(20, 20, 20)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    ASSERT_TRUE(controller.beginStroke(QColor(200, 0, 0), 6, 1.0));
    ASSERT_TRUE(controller.strokeTo(10, 10));
    ASSERT_TRUE(controller.strokeTo(30, 10));
    ASSERT_TRUE(controller.endStroke());
    ASSERT_TRUE(controller.mosaicImageRect(6, 24, 20, 10, 6));

    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("画笔"));
    ASSERT_TRUE(controller.undo());
    EXPECT_FALSE(controller.canUndo());
    EXPECT_FALSE(controller.dirty());
    EXPECT_EQ(controller.editedImage().pixelColor(20, 10), QColor(20, 20, 20));
    EXPECT_EQ(controller.editedImage().pixelColor(16, 28), QColor(20, 20, 20));
}

TEST(ImageEditControllerTests, PixelToolsRejectWithoutASession) {
    ImageEditController controller;
    QImage probe = solidImage(8, 8, QColor(0, 0, 0));
    setSource(controller, probe);

    EXPECT_FALSE(controller.beginStroke(QColor(255, 0, 0), 4, 1.0));
    EXPECT_FALSE(controller.strokeTo(1, 1));
    EXPECT_FALSE(controller.endStroke());
    EXPECT_FALSE(controller.mosaicImageRect(0, 0, 4, 4, 4));
    EXPECT_FALSE(controller.strokeActive());
    EXPECT_FALSE(controller.lastStatus().isEmpty());

    // A session that ends mid-stroke cannot leave the stroke flag behind.
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    ASSERT_TRUE(controller.beginStroke(QColor(255, 0, 0), 4, 1.0));
    ASSERT_TRUE(controller.strokeTo(2, 2));
    controller.endSession();
    EXPECT_FALSE(controller.strokeActive());
    EXPECT_TRUE(controller.editedImage().isNull());
}

TEST(ImageEditControllerTests, FillAndClearEditTheRectAndUndoExactly) {
    ImageEditController controller;
    const QImage source = solidImage(32, 32, QColor(10, 20, 30));
    setSource(controller, source);
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    ASSERT_TRUE(controller.fillImageRect(4, 4, 10, 10, QColor(220, 40, 40)));
    const QImage filled = controller.editedImage();
    EXPECT_EQ(filled.pixelColor(8, 8), QColor(220, 40, 40));
    EXPECT_EQ(filled.pixelColor(8, 8).alpha(), 255);
    EXPECT_EQ(filled.pixelColor(20, 20), QColor(10, 20, 30));
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("填充"));

    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), source);
    ASSERT_TRUE(controller.redo());
    EXPECT_EQ(controller.editedImage(), filled);

    // Clear punches the rect to transparent without touching anything else.
    ASSERT_TRUE(controller.clearImageRect(4, 4, 10, 10));
    const QImage cleared = controller.editedImage();
    EXPECT_EQ(cleared.pixelColor(8, 8).alpha(), 0);
    EXPECT_EQ(cleared.pixelColor(20, 20), QColor(10, 20, 30));
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("清除"));
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), filled);

    // Degenerate and out-of-bounds rects are refused, not silently applied.
    EXPECT_FALSE(controller.fillImageRect(0, 0, 0, 5, QColor(Qt::red)));
    EXPECT_FALSE(controller.clearImageRect(100, 100, 4, 4));
    EXPECT_FALSE(controller.fillImageRect(0, 0, 4, 4, QColor()));
}

TEST(ImageEditControllerTests, AnnotationsRenderIntoLedgerImagesButNotTheOriginal) {
    ImageEditController controller;
    const QImage source = solidImage(64, 48, QColor(0, 0, 0));
    setSource(controller, source);
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    EXPECT_EQ(controller.annotationCount(), 0);
    EXPECT_EQ(controller.selectedAnnotation(), -1);

    // Rectangle outline in red, 3 px wide.
    ASSERT_TRUE(controller.addRectangle(10, 10, 30, 30, QColor(255, 0, 0), 3));
    EXPECT_EQ(controller.annotationCount(), 1);
    EXPECT_EQ(controller.selectedAnnotation(), 0);
    const QImage withRectangle = controller.editedImage();
    // A 3 px pen centres on the path, so the fully covered row is y == 10 (y == 11 is the
    // antialiased half-coverage row).
    EXPECT_GT(withRectangle.pixelColor(20, 10).red(), 180);
    EXPECT_LT(withRectangle.pixelColor(20, 10).green(), 80);
    EXPECT_EQ(withRectangle.pixelColor(20, 20).red(), 0); // outline only, interior untouched

    // Arrow from (10, 40) to (50, 40).
    ASSERT_TRUE(controller.addArrow(10, 40, 50, 40, QColor(0, 255, 0), 3));
    EXPECT_EQ(controller.annotationCount(), 2);
    EXPECT_GT(controller.editedImage().pixelColor(30, 40).green(), 180);

    // Text is drawn at the requested pixel size.
    ASSERT_TRUE(controller.addText(6, 20, QStringLiteral("AB"), QColor(255, 255, 0), 24));
    EXPECT_EQ(controller.annotationCount(), 3);
    const QImage withText = controller.editedImage();
    int textInk = 0;
    for (int y = 0; y < 30; ++y) {
        for (int x = 0; x < 60; ++x) {
            const QColor pixel = withText.pixelColor(x, y);
            if (pixel.red() > 180 && pixel.green() > 180 && pixel.blue() < 90) {
                ++textInk;
            }
        }
    }
    EXPECT_GT(textInk, 10);

    // The immutable original and the saved-copy source never carry annotations.
    EXPECT_EQ(controller.sourceImage(), source);
    EXPECT_FALSE(controller.addText(4, 4, QStringLiteral("   "), QColor(Qt::white), 20));
    EXPECT_FALSE(controller.addRectangle(4, 4, 4, 4, QColor(Qt::white), 2));
}

TEST(ImageEditControllerTests, AnnotationsAreSelectableMovableAndDeletable) {
    ImageEditController controller;
    setSource(controller, solidImage(80, 60, QColor(0, 0, 0)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    ASSERT_TRUE(controller.addRectangle(10, 10, 30, 30, QColor(255, 0, 0), 3));

    // Hit test picks the annotation, a miss clears the selection.
    EXPECT_TRUE(controller.selectAnnotationAt(20, 11));
    EXPECT_EQ(controller.selectedAnnotation(), 0);
    EXPECT_FALSE(controller.selectAnnotationAt(70, 55));
    EXPECT_EQ(controller.selectedAnnotation(), -1);
    EXPECT_FALSE(controller.moveSelectedAnnotation(5, 5));
    EXPECT_FALSE(controller.deleteSelectedAnnotation());

    ASSERT_TRUE(controller.selectAnnotationAt(20, 11));
    ASSERT_TRUE(controller.moveSelectedAnnotation(10, 5));
    // The outline moved: the old top edge is now background, the new centre row is red.
    EXPECT_EQ(controller.editedImage().pixelColor(20, 10).red(), 0);
    EXPECT_GT(controller.editedImage().pixelColor(30, 15).red(), 180);
    ASSERT_TRUE(controller.undo());
    EXPECT_GT(controller.editedImage().pixelColor(20, 10).red(), 180);

    ASSERT_TRUE(controller.deleteSelectedAnnotation());
    EXPECT_EQ(controller.annotationCount(), 0);
    EXPECT_FALSE(controller.editedImage().isNull());
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.annotationCount(), 1);

    controller.clearAnnotations();
    EXPECT_EQ(controller.annotationCount(), 0);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.annotationCount(), 1);
}

TEST(ImageEditControllerTests, AnnotationDragGestureCommitsOneHistoryStep) {
    ImageEditController controller;
    setSource(controller, solidImage(80, 60, QColor(0, 0, 0)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    ASSERT_TRUE(controller.addRectangle(10, 10, 30, 30, QColor(255, 0, 0), 3));

    ASSERT_TRUE(controller.beginAnnotationDrag(20, 11));
    ASSERT_TRUE(controller.dragAnnotationTo(25, 15));
    ASSERT_TRUE(controller.dragAnnotationTo(30, 20));
    ASSERT_TRUE(controller.dragAnnotationTo(35, 25));
    ASSERT_TRUE(controller.endAnnotationDrag());

    // One undo returns to the pre-drag position, not to an intermediate one.
    ASSERT_TRUE(controller.undo());
    EXPECT_GT(controller.editedImage().pixelColor(20, 10).red(), 180);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.annotationCount(), 0);

    // A drag with no movement commits nothing, so one undo removes the add itself.
    ASSERT_TRUE(controller.redo());
    ASSERT_TRUE(controller.beginAnnotationDrag(20, 11));
    EXPECT_FALSE(controller.endAnnotationDrag());
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.annotationCount(), 0);
    EXPECT_FALSE(controller.canUndo());
    EXPECT_FALSE(controller.beginAnnotationDrag(70, 55));
}

TEST(ImageEditControllerTests, CropTranslatesSurvivingAnnotationsAndDropsTheRest) {
    ImageEditController controller;
    setSource(controller, solidImage(80, 80, QColor(0, 0, 0)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    ASSERT_TRUE(controller.addRectangle(40, 40, 60, 60, QColor(255, 0, 0), 3));
    ASSERT_TRUE(controller.addRectangle(2, 2, 8, 8, QColor(0, 255, 0), 3));
    EXPECT_EQ(controller.annotationCount(), 2);

    ASSERT_TRUE(controller.cropToImageRect(20, 20, 40, 40));
    // The far annotation fell outside the kept area; the other followed the crop exactly.
    EXPECT_EQ(controller.annotationCount(), 1);
    const QImage cropped = controller.editedImage();
    EXPECT_EQ(cropped.size(), QSize(40, 40));
    EXPECT_GT(cropped.pixelColor(20, 21).red(), 180);

    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.annotationCount(), 2);
    EXPECT_EQ(controller.editedImage().size(), QSize(80, 80));
    EXPECT_GT(controller.editedImage().pixelColor(40, 41).red(), 180);
}

TEST(ImageEditControllerTests, AnnotationCountIsBounded) {
    ImageEditController controller;
    setSource(controller, solidImage(16, 16, QColor(0, 0, 0)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    for (int index = 0; index < 64; ++index) {
        ASSERT_TRUE(controller.addRectangle(1, 1, 14, 14, QColor(255, 0, 0), 1)) << index;
    }
    EXPECT_EQ(controller.annotationCount(), 64);
    EXPECT_FALSE(controller.addArrow(1, 1, 14, 14, QColor(255, 0, 0), 1));
    EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("上限")));
}

TEST(ImageEditControllerTests, ResizeChangesPixelDimensionsAndResamplesPixels) {
    ImageEditController controller;
    setSource(controller, solidImage(40, 30, QColor(10, 20, 30)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    EXPECT_EQ(controller.canvasWidth(), 40);
    EXPECT_EQ(controller.canvasHeight(), 30);

    ASSERT_TRUE(controller.resizeImage(100, 75));
    EXPECT_EQ(controller.imageWidth(), 100);
    EXPECT_EQ(controller.imageHeight(), 75);
    EXPECT_EQ(controller.canvasWidth(), 100);
    EXPECT_EQ(controller.canvasHeight(), 75);
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("缩放"));
    EXPECT_TRUE(controller.dirty());

    // A solid colour survives the resample, so this checks the resampled buffer is the one
    // being served — not merely that a size field changed.
    const QImage resized = controller.editedImage();
    ASSERT_EQ(resized.size(), QSize(100, 75));
    EXPECT_EQ(resized.pixelColor(50, 40), QColor(10, 20, 30));
    EXPECT_EQ(resized.pixelColor(0, 0), QColor(10, 20, 30));
    // The immutable original keeps its own dimensions.
    EXPECT_EQ(controller.sourceImage().size(), QSize(40, 30));
}

TEST(ImageEditControllerTests, ResizeIsOneUndoStepAndRestoresExactPixels) {
    ImageEditController controller;
    const QImage source = cornerImage(40, 30);
    setSource(controller, source);
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    ASSERT_TRUE(controller.resizeImage(13, 7));
    ASSERT_TRUE(controller.resizeImage(70, 21));
    EXPECT_EQ(controller.imageWidth(), 70);

    // Undo restores the pre-resize buffer byte for byte, so a redo would be pixel-identical
    // too; a nearest-neighbour step is enough to show the pipeline is untouched.
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 13);
    EXPECT_EQ(controller.imageHeight(), 7);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), source);
    EXPECT_FALSE(controller.canUndo());
}

TEST(ImageEditControllerTests, ResizeClampsToTheSupportedEdgeRangeAndRejectsTheNoOp) {
    ImageEditController controller;
    setSource(controller, cornerImage(20, 20));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    // Same size in, same size out: no history entry, so the following undo has nothing to
    // do rather than silently walking past a phantom step.
    EXPECT_FALSE(controller.resizeImage(20, 20));
    EXPECT_FALSE(controller.canUndo());
    EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("相同")));

    // Zero/negative and oversized requests are clamped, never rejected with a broken state.
    ASSERT_TRUE(controller.resizeImage(0, -5));
    EXPECT_EQ(controller.imageWidth(), ImageEditController::minimumImageEdge());
    EXPECT_EQ(controller.imageHeight(), ImageEditController::minimumImageEdge());
    ASSERT_TRUE(controller.undo());

    // Check both clamps without allocating a maximum-width by maximum-height image.
    ASSERT_TRUE(controller.resizeImage(999999, 20));
    EXPECT_EQ(controller.imageWidth(), ImageEditController::maximumImageEdge());
    EXPECT_EQ(controller.imageHeight(), 20);
    ASSERT_TRUE(controller.undo());
    ASSERT_TRUE(controller.resizeImage(20, 999999));
    EXPECT_EQ(controller.imageWidth(), 20);
    EXPECT_EQ(controller.imageHeight(), ImageEditController::maximumImageEdge());
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 20);
}

TEST(ImageEditControllerTests, ResizeScalesAnnotationGeometryAndTextSize) {
    ImageEditController controller;
    setSource(controller, solidImage(40, 30, QColor(0, 0, 0)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    ASSERT_TRUE(controller.addRectangle(5, 5, 15, 15, QColor(255, 0, 0), 2));
    ASSERT_TRUE(controller.addText(2, 2, QStringLiteral("AB"), QColor(0, 255, 0), 10));

    // 2x in both axes: a 2px rectangle border at 5..15 lands at 10..30, so (10, 20) is on
    // the scaled left edge and (20, 20) is inside the scaled rectangle. The previous
    // (25, 25) corner is now well inside the shape rather than on a border.
    ASSERT_TRUE(controller.resizeImage(80, 60));
    const QImage scaled = controller.editedImage();
    ASSERT_EQ(scaled.size(), QSize(80, 60));
    EXPECT_GT(scaled.pixelColor(10, 20).red(), 180);
    EXPECT_GT(scaled.pixelColor(20, 9).red(), 180);
    EXPECT_LT(scaled.pixelColor(20, 20).red(), 180);
    // The text annotation was scaled too, not dropped: it is still listed and still paints.
    EXPECT_EQ(controller.annotationCount(), 2);
    bool sawText = false;
    for (int y = 0; y < scaled.height() && !sawText; ++y) {
        for (int x = 0; x < scaled.width(); ++x) {
            if (scaled.pixelColor(x, y).green() > 180) {
                sawText = true;
                break;
            }
        }
    }
    EXPECT_TRUE(sawText);

    // Undo restores the geometry, so the annotations follow the pixels in both directions:
    // the un-scaled rectangle is up to 10 px wide again, not 20.
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage().size(), QSize(40, 30));
    EXPECT_GT(controller.editedImage().pixelColor(5, 10).red(), 180);
    EXPECT_EQ(controller.annotationCount(), 2);
}

TEST(ImageEditControllerTests, PadCentresTheImageAndFillsTheRemainder) {
    ImageEditController controller;
    setSource(controller, cornerImage(20, 20));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    const QColor fill{200, 100, 50, 255};
    ASSERT_TRUE(controller.padToCanvas(40, 30, fill));
    EXPECT_EQ(controller.canvasWidth(), 40);
    EXPECT_EQ(controller.canvasHeight(), 30);
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("填充画布"));

    const QImage padded = controller.editedImage();
    ASSERT_EQ(padded.size(), QSize(40, 30));
    // The image sits in the middle: a 20x20 image on a 40x30 canvas starts at (10, 5), so
    // the one-pixel ring around that rect is fill and the rect corners are the source's.
    const QImage source = cornerImage(20, 20);
    EXPECT_EQ(padded.pixelColor(9, 4), fill);
    EXPECT_EQ(padded.pixelColor(10, 4), fill);
    EXPECT_EQ(padded.pixelColor(30, 25), fill);
    EXPECT_EQ(padded.pixelColor(29, 25), fill);
    EXPECT_EQ(padded.pixelColor(10, 5), source.pixelColor(0, 0));
    EXPECT_EQ(padded.pixelColor(29, 24), source.pixelColor(19, 19));
    EXPECT_EQ(padded.pixelColor(15, 10), source.pixelColor(5, 5));
}

TEST(ImageEditControllerTests, PadIsOneUndoStepAndShiftsAnnotationsByTheCentringOffset) {
    ImageEditController controller;
    setSource(controller, solidImage(20, 20, QColor(0, 0, 0)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    ASSERT_TRUE(controller.addRectangle(2, 2, 8, 8, QColor(255, 0, 0), 2));

    ASSERT_TRUE(controller.padToCanvas(40, 40, QColor(0, 0, 255)));
    const QImage padded = controller.editedImage();
    ASSERT_EQ(padded.size(), QSize(40, 40));
    // The rectangle moved by the centring offset (10, 10): 2..8 became 12..18.
    EXPECT_GT(padded.pixelColor(15, 12).red(), 180);
    EXPECT_GT(padded.pixelColor(12, 15).red(), 180);
    EXPECT_EQ(padded.pixelColor(5, 5), QColor(0, 0, 255));

    ASSERT_TRUE(controller.undo());
    const QImage restored = controller.editedImage();
    ASSERT_EQ(restored.size(), QSize(20, 20));
    EXPECT_GT(restored.pixelColor(5, 2).red(), 180);
    EXPECT_EQ(restored.pixelColor(15, 15), QColor(0, 0, 0));
}

TEST(ImageEditControllerTests, PadRejectsATransparentFillWhenTheImageHasNoAlpha) {
    ImageEditController controller;
    setSource(controller, opaqueImage(16, 16, QColor(0, 0, 0)));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    EXPECT_FALSE(controller.imageHasAlpha());

    EXPECT_FALSE(controller.padToCanvas(20, 20, QColor(Qt::transparent)));
    EXPECT_EQ(controller.canvasWidth(), 16);
    EXPECT_FALSE(controller.canUndo());
    EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("透明")));

    // An opaque fill is fine on the same image.
    ASSERT_TRUE(controller.padToCanvas(20, 20, QColor(Qt::white)));
    EXPECT_EQ(controller.canvasWidth(), 20);
}

TEST(ImageEditControllerTests, PadAcceptsTransparencyWhenTheImageHasAlpha) {
    ImageEditController controller;
    setSource(controller, alphaImage(16, 16));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    EXPECT_TRUE(controller.imageHasAlpha());

    ASSERT_TRUE(controller.padToCanvas(20, 20, QColor(Qt::transparent)));
    const QImage padded = controller.editedImage();
    ASSERT_EQ(padded.size(), QSize(20, 20));
    // The border is fully transparent, and the pasted pixels kept their own alpha: a
    // SourceOver paste would have made the transparent original show a blended ghost.
    EXPECT_EQ(padded.pixelColor(0, 0).alpha(), 0);
    EXPECT_EQ(padded.pixelColor(10, 10).alpha(), 128);

    // A padding target smaller than the image is a crop, and crop is a different tool.
    EXPECT_FALSE(controller.padToCanvas(8, 30, QColor(Qt::white)));
    EXPECT_EQ(controller.canvasWidth(), 20);
    EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("不能小于")));
}

TEST(ImageEditControllerTests, CropResizeAndPadComposeInOneOrderedHistory) {
    ImageEditController controller;
    setSource(controller, cornerImage(60, 40));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    ASSERT_TRUE(controller.cropToImageRect(0, 0, 30, 20));
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("裁剪"));
    ASSERT_TRUE(controller.resizeImage(90, 60));
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("缩放"));
    ASSERT_TRUE(controller.padToCanvas(120, 80, QColor(Qt::black)));
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("填充画布"));

    EXPECT_EQ(controller.imageWidth(), 120);
    EXPECT_EQ(controller.imageHeight(), 80);

    // Each undo walks exactly one step back through the three different step kinds.
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage().size(), QSize(90, 60));
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage().size(), QSize(30, 20));
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage(), cornerImage(60, 40));
    EXPECT_FALSE(controller.canUndo());
}

TEST(ImageEditControllerTests, HistoryByteBudgetPrunesTheOldestRetainedBuffer) {
    ImageEditController controller;
    setSource(controller, cornerImage(40, 40));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    // Each step keeps roughly one 40x40 ARGB buffer; a budget of one and a half buffers
    // forces the oldest step out even though the depth limit would have kept eight.
    ASSERT_EQ(controller.historyLimit(), 8);
    controller.setHistoryByteBudget(40 * 40 * 4 + (40 * 40 * 4 / 2));
    EXPECT_EQ(controller.historyByteBudget(), 40 * 40 * 4 + (40 * 40 * 4 / 2));

    ASSERT_TRUE(controller.cropToImageRect(0, 0, 35, 35));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 30, 30));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 25, 25));
    EXPECT_EQ(controller.imageWidth(), 25);

    ASSERT_TRUE(controller.undo());
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 35);
    // The oldest step was pruned for memory, so the full original is not reachable.
    EXPECT_FALSE(controller.canUndo());
}

TEST(ImageEditControllerTests, HistoryByteBudgetAlwaysKeepsTheStepJustPushed) {
    ImageEditController controller;
    setSource(controller, cornerImage(30, 30));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    // A budget smaller than a single buffer must not delete the step that was just pushed,
    // or a large image would leave the user unable to undo anything at all.
    controller.setHistoryByteBudget(1);
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 20, 20));
    EXPECT_TRUE(controller.canUndo());
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 30);
    EXPECT_FALSE(controller.canUndo());

    // The requested depth is restored for the next session, not left at whatever the byte
    // budget shrank it to.
    controller.endSession();
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    EXPECT_EQ(controller.historyLimit(), 8);
}

TEST(ImageEditControllerTests, HistoryDepthLimitPrunesTheOldestSteps) {
    ImageEditController controller;
    setSource(controller, cornerImage(40, 40));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    controller.setHistoryLimit(3);
    EXPECT_EQ(controller.historyLimit(), 3);
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 36, 36));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 32, 32));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 28, 28));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 24, 24));

    // Four steps were taken and the depth limit is three, so only the newest three remain.
    ASSERT_TRUE(controller.undo());
    ASSERT_TRUE(controller.undo());
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 36);
    EXPECT_FALSE(controller.canUndo());
    // The pruned step was still the saved state? No: the session began clean at the original,
    // and that state is unreachable now, so the document must report unsaved changes.
    EXPECT_TRUE(controller.dirty());
}

TEST(ImageEditControllerTests, HistoryByteBudgetChargesOnlyBufferRetainingSteps) {
    ImageEditController controller;
    setSource(controller, cornerImage(40, 40));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    // Annotation steps hold a coordinate pair, not a buffer, so they cost nothing against the
    // budget and must not be pruned by a budget that only a crop can exhaust.
    controller.setHistoryByteBudget(40 * 40 * 4 * 3);
    ASSERT_TRUE(controller.addRectangle(1, 1, 10, 10, QColor(Qt::red), 2));
    ASSERT_TRUE(controller.addRectangle(2, 2, 12, 12, QColor(Qt::green), 2));
    ASSERT_TRUE(controller.cropToImageRect(0, 0, 30, 30));
    EXPECT_EQ(controller.annotationCount(), 2);

    // Annotations are coordinates in image pixels, so a crop that drops them would also have
    // to renumber the list; they must survive the crop and the undo.
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.editedImage().size(), QSize(40, 40));
    EXPECT_EQ(controller.annotationCount(), 2);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.annotationCount(), 1);
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.annotationCount(), 0);
}

TEST(ImageEditControllerTests, SmartSegmentGracefullyDegradesWhenModelAbsent) {
    ImageEditController controller;
    setSource(controller, cornerImage(40, 40));
    ASSERT_TRUE(controller.beginSession(
        2, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    QTemporaryDir tempDir;
    ASSERT_TRUE(tempDir.isValid());
    EXPECT_FALSE(controller.probeSmartSegment(tempDir.path()));
    EXPECT_FALSE(controller.smartSegmentAvailable());
    EXPECT_FALSE(controller.smartSegmentStatus().isEmpty());

    // When model is absent, calling smartSegmentRect fails gracefully without crashing
    EXPECT_FALSE(controller.smartSegmentRect(0, 0, 20, 20));
    EXPECT_FALSE(controller.lastStatus().isEmpty());
    // The message names the concrete missing artifact so the user has a next step.
    EXPECT_TRUE(controller.lastStatus().contains(QStringLiteral("onnxruntime.dll")));
    EXPECT_FALSE(controller.canUndo());
}

TEST(ImageEditControllerTests, Sam2SegmenterDirectCutoutAlphaChannel) {
    // 10x10 test image with semi-transparent pixels (Alpha = 120) and opaque pixels (Alpha = 255)
    QImage original(10, 10, QImage::Format_ARGB32);
    original.fill(qRgba(0, 0, 0, 0));
    // Set a semi-transparent pixel at (3, 3)
    const QRgb semiTransparent = qRgba(100, 150, 200, 120);
    original.setPixel(3, 3, semiTransparent);
    // Set an opaque pixel at (4, 4)
    const QRgb opaque = qRgba(255, 0, 0, 255);
    original.setPixel(4, 4, opaque);

    // Create mask where (3, 3) and (4, 4) are foreground (255) and rest are background (0)
    QImage mask(10, 10, QImage::Format_Grayscale8);
    mask.fill(0);
    mask.scanLine(3)[3] = 255;
    mask.scanLine(4)[4] = 255;

    QRect bbox;
    const QImage cutout = Sam2Segmenter::applyCutout(original, mask, true, &bbox);
    EXPECT_FALSE(cutout.isNull());
    EXPECT_EQ(bbox, QRect(QPoint(3, 3), QPoint(4, 4)));
    EXPECT_EQ(cutout.width(), 2);
    EXPECT_EQ(cutout.height(), 2);

    // Pixel at (3, 3) mapped to cutout (0, 0) must preserve original alpha channel (120)
    EXPECT_EQ(qAlpha(cutout.pixel(0, 0)), 120);
    // Pixel at (4, 4) mapped to cutout (1, 1) must preserve opaque alpha (255)
    EXPECT_EQ(qAlpha(cutout.pixel(1, 1)), 255);
    // Non-foreground pixel in cutout (0, 1) or (1, 0) must be fully transparent
    EXPECT_EQ(qAlpha(cutout.pixel(0, 1)), 0);
    EXPECT_EQ(qAlpha(cutout.pixel(1, 0)), 0);
}

TEST(ImageEditControllerTests, Sam2SegmenterSoftAlphaKeepsForegroundColourAndTightBBox) {
    QImage original(5, 5, QImage::Format_ARGB32);
    for (int y = 0; y < 5; ++y) {
        for (int x = 0; x < 5; ++x) {
            original.setPixel(x, y, qRgba(10 * x, 20 * y, 200, 255));
        }
    }

    // Three bands: a solid core, the middle of the soft ramp, and background.
    QImage mask(5, 5, QImage::Format_Grayscale8);
    mask.fill(0);
    for (int y = 0; y < 5; ++y) {
        mask.scanLine(y)[0] = 255;
        mask.scanLine(y)[1] = 128;
    }

    QRect bbox;
    const QImage soft = Sam2Segmenter::applyCutout(original, mask, false, &bbox);
    ASSERT_FALSE(soft.isNull());

    // The tight bbox keeps the soft ramp: cropping at the solid core would slice the feather
    // off and hand back the hard edge this path exists to avoid.
    EXPECT_EQ(bbox, QRect(0, 0, 2, 5));
    EXPECT_EQ(qAlpha(soft.pixel(0, 2)), 255);
    EXPECT_EQ(soft.pixelColor(0, 2).rgb(), original.pixelColor(0, 2).rgb());

    // The mid-ramp pixel keeps its RGB but gets a partial alpha: neither 0 nor 255.
    const int edgeAlpha = qAlpha(soft.pixel(1, 2));
    EXPECT_GT(edgeAlpha, 0);
    EXPECT_LT(edgeAlpha, 255);
    EXPECT_EQ(soft.pixelColor(1, 2).rgb(), original.pixelColor(1, 2).rgb());

    // Outside the band the background is fully transparent.
    EXPECT_EQ(qAlpha(soft.pixel(2, 2)), 0);

    QRect tightBbox;
    const QImage tight = Sam2Segmenter::applyCutout(original, mask, true, &tightBbox);
    EXPECT_EQ(tightBbox, QRect(0, 0, 2, 5));
    EXPECT_EQ(tight.size(), QSize(2, 5));
}

TEST(ImageEditControllerTests, ApplyCutoutRejectsAnEmptyMask) {
    QImage original(4, 4, QImage::Format_ARGB32);
    original.fill(qRgba(20, 30, 40, 255));
    QImage mask(4, 4, QImage::Format_Grayscale8);
    mask.fill(0);

    QRect bbox;
    EXPECT_TRUE(Sam2Segmenter::applyCutout(original, mask, false, &bbox).isNull());
    EXPECT_FALSE(bbox.isValid());
    EXPECT_DOUBLE_EQ(Sam2Segmenter::solidCoverage(mask), 0.0);
}

TEST(ImageEditControllerTests, SmartSegmentRejectsDegenerateMasksWithoutTouchingHistory) {
    ImageEditController controller;
    setSource(controller, cornerImage(64, 64));
    ASSERT_TRUE(controller.beginSession(
        1, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    ASSERT_FALSE(controller.canUndo());

    controller.setSmartMaskProducerForTesting([](const QImage& image, const QRect& box) {
        static_cast<void>(box);
        QImage mask(image.size(), QImage::Format_Grayscale8);
        mask.fill(0);
        return mask;
    });
    EXPECT_FALSE(controller.smartSegmentRect(8, 8, 48, 48, true));
    EXPECT_FALSE(controller.canUndo());
    EXPECT_EQ(controller.imageWidth(), 64);
    EXPECT_FALSE(controller.lastStatus().isEmpty());

    // An all-foreground mask would be a no-op cutout, so it is rejected the same way.
    controller.setSmartMaskProducerForTesting([](const QImage& image, const QRect& box) {
        static_cast<void>(box);
        QImage mask(image.size(), QImage::Format_Grayscale8);
        mask.fill(255);
        return mask;
    });
    EXPECT_FALSE(controller.smartSegmentRect(8, 8, 48, 48, true));
    EXPECT_FALSE(controller.canUndo());
    EXPECT_EQ(controller.imageWidth(), 64);
}

TEST(ImageEditControllerTests, SmartSegmentSmallTargetEncodesACropAndMapsTheBBoxBack) {
    ImageEditController controller;
    setSource(controller, cornerImage(400, 300));
    ASSERT_TRUE(controller.beginSession(
        1, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    QSize seenImageSize;
    QRect seenPrompt;
    controller.setSmartMaskProducerForTesting(
        [&seenImageSize, &seenPrompt](const QImage& image, const QRect& prompt) {
            seenImageSize = image.size();
            seenPrompt = prompt;
            QImage mask(image.size(), QImage::Format_Grayscale8);
            mask.fill(0);
            for (int y = 5; y <= 14; ++y) {
                for (int x = 10; x <= 29; ++x) {
                    mask.scanLine(y)[x] = 255;
                }
            }
            return mask;
        });

    // An 80x60 prompt inside 400x300 is a small target: the encoder should see the 1.5x
    // expanded 120x90 crop, with the prompt translated into crop coordinates.
    ASSERT_TRUE(controller.smartSegmentRect(200, 120, 80, 60, false));
    EXPECT_EQ(seenImageSize, QSize(120, 90));
    EXPECT_EQ(seenPrompt, QRect(20, 15, 80, 60));

    // Without a tight crop the result keeps the original canvas; the cutout is pasted back at
    // the crop offset, so the bbox in working coordinates is (190, 110)-(209, 119).
    const QImage kept = controller.editedImage();
    ASSERT_EQ(kept.size(), QSize(400, 300));
    EXPECT_EQ(qAlpha(kept.pixel(190, 110)), 255);
    EXPECT_EQ(qAlpha(kept.pixel(189, 110)), 0);
    EXPECT_TRUE(controller.canUndo());

    ASSERT_TRUE(controller.undo());
    ASSERT_TRUE(controller.smartSegmentRect(200, 120, 80, 60, true));
    // The tight crop is the 20x10 core, proving the bbox offset was added back.
    EXPECT_EQ(controller.editedImage().size(), QSize(20, 10));
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("智能抠图"));
}

TEST(ImageEditControllerTests, SmartSegmentWithStagedModelExecutesAndCanUndo) {
    QString modelsDir;
    for (const QString& candidate : {
             QStringLiteral("out/models"),
             QStringLiteral("../../../models"),
             QDir(QCoreApplication::applicationDirPath())
                 .filePath(QStringLiteral("../../../models")),
             QDir(QCoreApplication::applicationDirPath())
                 .filePath(QStringLiteral("../../../../out/models")),
         }) {
        if (QDir(candidate).exists(QStringLiteral("onnxruntime.dll"))) {
            modelsDir = candidate;
            break;
        }
    }
    if (modelsDir.isEmpty()) {
        GTEST_SKIP() << "out/models/onnxruntime.dll not present, skipping live model test.";
    }

    ImageEditController controller;
    ASSERT_TRUE(controller.probeSmartSegment(modelsDir));
    EXPECT_TRUE(controller.smartSegmentAvailable());

    // Create a 200x200 canvas with a 60x60 solid red box in the center
    QImage canvas(200, 200, QImage::Format_RGB32);
    canvas.fill(Qt::white);
    for (int y = 70; y < 130; ++y) {
        for (int x = 70; x < 130; ++x) {
            canvas.setPixel(x, y, qRgb(255, 0, 0));
        }
    }

    setSource(controller, canvas);
    ASSERT_TRUE(controller.beginSession(
        1, QStringLiteral("box.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/box.png"))));

    // Select the red box with a bounding box prompt
    ASSERT_TRUE(controller.smartSegmentRect(65, 65, 70, 70, true));
    EXPECT_TRUE(controller.canUndo());
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("智能抠图"));

    const QImage cutout = controller.editedImage();
    EXPECT_FALSE(cutout.isNull());
    // Tight crop should result in roughly 60x60 dimensions (not 200x200)
    EXPECT_LT(cutout.width(), 100);
    EXPECT_LT(cutout.height(), 100);
    EXPECT_TRUE(controller.imageHasAlpha());

    // Undo restores original 200x200 image
    ASSERT_TRUE(controller.undo());
    EXPECT_EQ(controller.imageWidth(), 200);
    EXPECT_EQ(controller.imageHeight(), 200);

    // Redo restores the cutout
    ASSERT_TRUE(controller.redo());
    EXPECT_LT(controller.imageWidth(), 100);
    EXPECT_LT(controller.imageHeight(), 100);
}

// The busy window has to cover the inference and nothing else: the producer runs inside it, and
// an error return afterwards must not leave the interface claiming a segmentation is running.
// Without it, the asynchronous path that replaces this call cannot tell a stale result from a
// fresh one, so the flag is asserted here before that path exists.
TEST(ImageEditControllerTests, SmartSegmentBusyCoversTheInferenceAndClearsOnFailures) {
    ImageEditController controller;
    setSource(controller, cornerImage(64, 64));
    ASSERT_TRUE(controller.beginSession(
        1, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    EXPECT_FALSE(controller.smartSegmentBusy());

    bool busyInsideTheProducer = false;
    controller.setSmartMaskProducerForTesting(
        [&controller, &busyInsideTheProducer](const QImage& image, const QRect& box) {
            static_cast<void>(box);
            busyInsideTheProducer = controller.smartSegmentBusy();
            QImage mask(image.size(), QImage::Format_Grayscale8);
            mask.fill(0); // Degenerate: this case is about the flag, not about a successful cutout.
            return mask;
        });

    EXPECT_FALSE(controller.smartSegmentRect(8, 8, 48, 48, true));
    EXPECT_TRUE(busyInsideTheProducer) << "the inference must run inside the busy window";
    EXPECT_FALSE(controller.smartSegmentBusy()) << "an error path must clear the flag";
}

// The asynchronous path must throw away a mask computed against a revision the user has
// already left. Without the generation guard the stale cutout lands on the changed image.
TEST(ImageEditControllerTests, AsyncSmartSegmentDiscardsAResultForAChangedImage) {
    ImageEditController controller;
    setSource(controller, cornerImage(64, 64));
    ASSERT_TRUE(controller.beginSession(
        1, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));
    ASSERT_FALSE(controller.canUndo());

    QSemaphore entered;
    QSemaphore release;
    controller.setSmartMaskProducerForTesting(
        [&entered, &release](const QImage& image, const QRect& box) {
            static_cast<void>(box);
            entered.release();
            release.acquire();
            return centredMask(image);
        });

    int finishedCount = 0;
    bool finishedApplied = true;
    const QMetaObject::Connection connection =
        QObject::connect(&controller,
                         &ImageEditController::smartSegmentFinished,
                         [&finishedCount, &finishedApplied](const bool applied) {
                             ++finishedCount;
                             finishedApplied = applied;
                         });

    ASSERT_TRUE(controller.requestSmartSegmentRect(8, 8, 48, 48, true));
    ASSERT_TRUE(entered.tryAcquire(1, 10000)) << "the producer must start on the pool";
    EXPECT_TRUE(controller.smartSegmentBusy()) << "the busy window covers the inference";

    // The image changes while the mask is still being computed, so the captured revision is
    // stale when the result comes back.
    ASSERT_TRUE(controller.fillImageRect(0, 0, 4, 4, QColor(Qt::blue)));
    const int changedRevision = controller.revision();
    EXPECT_GT(changedRevision, 0);

    release.release();
    ASSERT_TRUE(spinUntilSmartSegmentFinished(finishedCount))
        << "the discarded completion must still arrive";
    EXPECT_EQ(finishedCount, 1);
    EXPECT_FALSE(finishedApplied);
    EXPECT_FALSE(controller.smartSegmentBusy());
    EXPECT_EQ(controller.lastStatus(), QStringLiteral("图片已更改，分割结果已丢弃。"));
    // The fill is the only history entry. A stale tight cutout would be a second, later step
    // and would also have shrunk the image from 64x64 to the mask's 48x48 bbox.
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("填充"));
    EXPECT_EQ(controller.imageWidth(), 64);
    EXPECT_EQ(controller.imageHeight(), 64);
    ASSERT_TRUE(controller.undo());
    EXPECT_FALSE(controller.canUndo());
    QObject::disconnect(connection);
}

// The failure branches of the asynchronous entry point are user visible: each one must close
// the busy window, report finished(false), say why in the status line, and leave no step behind.
// A producer that finds nothing returns a null mask, which is the cheapest branch to provoke.
TEST(ImageEditControllerTests, AsyncSmartSegmentReportsAnEmptyMaskWithoutAddingAStep) {
    ImageEditController controller;
    setSource(controller, cornerImage(64, 64));
    ASSERT_TRUE(controller.beginSession(
        1, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    controller.setSmartMaskProducerForTesting([](const QImage& image, const QRect& box) {
        static_cast<void>(image);
        static_cast<void>(box);
        return QImage{};
    });

    int finishedCount = 0;
    bool finishedApplied = true;
    const QMetaObject::Connection connection =
        QObject::connect(&controller,
                         &ImageEditController::smartSegmentFinished,
                         [&finishedCount, &finishedApplied](const bool applied) {
                             ++finishedCount;
                             finishedApplied = applied;
                         });

    ASSERT_TRUE(controller.requestSmartSegmentRect(8, 8, 48, 48, true));
    ASSERT_TRUE(spinUntilSmartSegmentFinished(finishedCount))
        << "a failed inference must still report completion";
    EXPECT_EQ(finishedCount, 1);
    EXPECT_FALSE(finishedApplied);
    EXPECT_FALSE(controller.smartSegmentBusy()) << "the busy window must close on failure";
    EXPECT_EQ(controller.lastStatus(), QStringLiteral("智能抠图失败: 未能生成有效分割。"));
    EXPECT_FALSE(controller.canUndo()) << "a failure must not leave a step behind";
    EXPECT_EQ(controller.imageWidth(), 64);
    EXPECT_EQ(controller.imageHeight(), 64);
    QObject::disconnect(connection);
}
// Matching positive control for the case above: with no intervening edit the same request
// applies the mask, so the discard above is the guard's decision and not a broken apply path.
TEST(ImageEditControllerTests, AsyncSmartSegmentAppliesAResultForAnUnchangedImage) {
    ImageEditController controller;
    setSource(controller, cornerImage(64, 64));
    ASSERT_TRUE(controller.beginSession(
        1, QStringLiteral("a.png"), QUrl::fromLocalFile(QStringLiteral("C:/tmp/a.png"))));

    controller.setSmartMaskProducerForTesting([](const QImage& image, const QRect& box) {
        static_cast<void>(box);
        return centredMask(image);
    });

    int finishedCount = 0;
    bool finishedApplied = false;
    const QMetaObject::Connection connection =
        QObject::connect(&controller,
                         &ImageEditController::smartSegmentFinished,
                         [&finishedCount, &finishedApplied](const bool applied) {
                             ++finishedCount;
                             finishedApplied = applied;
                         });

    ASSERT_TRUE(controller.requestSmartSegmentRect(8, 8, 48, 48, true));
    ASSERT_TRUE(spinUntilSmartSegmentFinished(finishedCount));
    EXPECT_EQ(finishedCount, 1);
    EXPECT_TRUE(finishedApplied);
    EXPECT_FALSE(controller.smartSegmentBusy());
    EXPECT_TRUE(controller.canUndo());
    EXPECT_EQ(controller.undoLabel(), QStringLiteral("智能抠图"));
    // A tight crop keeps the mask's 48x48 bbox instead of the 64x64 canvas.
    EXPECT_EQ(controller.imageWidth(), 48);
    EXPECT_EQ(controller.imageHeight(), 48);
    QObject::disconnect(connection);
}