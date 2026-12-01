#pragma once

#include <QColor>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <functional>
#include <memory>

namespace dvs::ui {

// Lightweight still-image editing over the review workspace. The decoded original stays
// immutable; every tool edits a working copy, every operation is undoable through a
// bounded history, and saving always writes a new file. Crop, resample, canvas and
// annotation geometry is expressed in image pixels, so a zoomed or panned viewport cannot
// drift a selection. Geometry tools also mirror, flip and rotate the actual working pixels.
//
// Editing is deliberately separate from comparison: the workspace may show the edited
// copy, but the difference pipeline and metrics keep using the committed originals.
class ImageEditController final : public QObject {
    Q_OBJECT

    // Default JPEG quality for saveCopy. 90, not Qt's 75: this is a quality-review tool,
    // and a silently low default would re-introduce exactly the compression artefacts the
    // user is inspecting. The save dialog shows the value, so the default is visible.
    static constexpr int kDefaultJpegQuality = 90;
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(bool editingVisible READ editingVisible WRITE setEditingVisible NOTIFY stateChanged)
    Q_PROPERTY(bool dirty READ dirty NOTIFY stateChanged)
    Q_PROPERTY(int revision READ revision NOTIFY imageChanged)
    Q_PROPERTY(int sourceSlot READ sourceSlot NOTIFY stateChanged)
    Q_PROPERTY(QString sourceLabel READ sourceLabel NOTIFY stateChanged)
    Q_PROPERTY(int imageWidth READ imageWidth NOTIFY imageChanged)
    Q_PROPERTY(int imageHeight READ imageHeight NOTIFY imageChanged)
    // Pixel dimensions of the current canvas. Same values as imageWidth/imageHeight — the
    // canvas is the working image — but named for the scale/pad dialogs, where "canvas"
    // reads unambiguously as "the size the next step starts from".
    Q_PROPERTY(int canvasWidth READ canvasWidth NOTIFY imageChanged)
    Q_PROPERTY(int canvasHeight READ canvasHeight NOTIFY imageChanged)
    Q_PROPERTY(bool imageHasAlpha READ imageHasAlpha NOTIFY imageChanged)
    // Edge limits the resize and canvas-fill dialogs validate against. Exposed as a property
    // so QML reads the same clamp the controller enforces instead of repeating the numbers.
    Q_PROPERTY(int maximumEdge READ maximumEdge CONSTANT)
    Q_PROPERTY(int minimumEdge READ minimumEdge CONSTANT)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY historyChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY historyChanged)
    Q_PROPERTY(QString undoLabel READ undoLabel NOTIFY historyChanged)
    Q_PROPERTY(QString redoLabel READ redoLabel NOTIFY historyChanged)
    // Cache-busting URL of the working copy for the dvs-edit image provider; changes with
    // every edit so a QML Image binding reloads without any manual invalidation.
    Q_PROPERTY(QString editedImageUrl READ editedImageUrl NOTIFY imageChanged)
    // True while a brush stroke is being drawn (the workspace shows a live preview).
    Q_PROPERTY(bool strokeActive READ strokeActive NOTIFY stateChanged)
    // Flat annotation list state: count and selected index (-1 when nothing is selected).
    // The newest annotation is drawn last, so it sits on top.
    Q_PROPERTY(int annotationCount READ annotationCount NOTIFY annotationsChanged)
    Q_PROPERTY(int selectedAnnotation READ selectedAnnotation NOTIFY annotationsChanged)
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY statusChanged)
    Q_PROPERTY(
        bool smartSegmentAvailable READ smartSegmentAvailable NOTIFY smartSegmentStateChanged)
    Q_PROPERTY(QString smartSegmentStatus READ smartSegmentStatus NOTIFY smartSegmentStateChanged)
    // True while a segmentation runs, synchronous or asynchronous. The request path keeps it
    // set from launch until the mask has been applied or discarded.
    Q_PROPERTY(bool smartSegmentBusy READ smartSegmentBusy NOTIFY smartSegmentStateChanged)
public:
    enum class ImageTransform {
        MirrorHorizontal,
        FlipVertical,
        RotateClockwise,
        RotateCounterclockwise,
        RotateHalfTurn,
    };
    Q_ENUM(ImageTransform)

    // Decoded original for one display slot, injected by the composition root so the
    // controller never reaches into the review workspace directly.
    using SourceImageProvider = std::function<QImage(int slot)>;

    explicit ImageEditController(QObject* parent = nullptr);
    ~ImageEditController() override;

    void setSourceImageProvider(SourceImageProvider provider);

    [[nodiscard]] bool active() const noexcept;
    [[nodiscard]] bool editingVisible() const noexcept;
    void setEditingVisible(bool visible);
    [[nodiscard]] bool dirty() const noexcept;
    [[nodiscard]] int revision() const noexcept;
    [[nodiscard]] int sourceSlot() const noexcept;
    [[nodiscard]] QString sourceLabel() const;
    [[nodiscard]] int imageWidth() const noexcept;
    [[nodiscard]] int imageHeight() const noexcept;
    [[nodiscard]] int canvasWidth() const noexcept;
    [[nodiscard]] int canvasHeight() const noexcept;
    [[nodiscard]] bool imageHasAlpha() const noexcept;
    [[nodiscard]] int maximumEdge() const noexcept;
    [[nodiscard]] int minimumEdge() const noexcept;
    [[nodiscard]] bool canUndo() const noexcept;
    [[nodiscard]] bool canRedo() const noexcept;
    [[nodiscard]] QString undoLabel() const;
    [[nodiscard]] QString redoLabel() const;
    [[nodiscard]] QString lastStatus() const;

    // Starts an edit session from the committed original of the given display slot. The
    // original buffer is copied once and never modified; all tools work on the copy.
    Q_INVOKABLE bool beginSession(int slot, const QString& label, const QUrl& sourceUrl);
    // Other review sources the active comparison still refers to (the partner side). Saving a
    // copy must not overwrite them either: the argument that protects the session's own source -
    // overwriting would destroy material the comparison is judged against - applies to the
    // partner too. Cleared by beginSession() and endSession(); local paths, empty entries ignored.
    Q_INVOKABLE void setProtectedSourcePaths(const QStringList& paths);
    // Explicit discard/clean teardown only. Returning to review uses editingVisible=false
    // and keeps the working copy and history; callers must confirm discarding dirty work.
    Q_INVOKABLE void endSession();
    // Crops the working copy to an image-pixel rect, clamped to the current image. The
    // rect is in image coordinates, never viewport coordinates.
    Q_INVOKABLE bool cropToImageRect(int x, int y, int width, int height);
    // Exact axis flips / quarter turns, with alpha and format preserved. Annotations follow
    // the pixels and remain editable; the entire operation is one bounded history step.
    Q_INVOKABLE bool transformImage(ImageTransform transform);
    Q_INVOKABLE bool mirrorImage(bool vertical = false);
    Q_INVOKABLE bool rotateImage(int quarterTurnsClockwise = 1);
    // Resize: changes the pixel dimensions of the working copy (this is the review's
    // "缩放", not a viewport zoom) and resamples the pixels. Aspect ratio is the caller's
    // business; this only clamps both edges to the supported range and refuses a no-op.
    // Annotation geometry and text size scale with the image, one history step in total.
    Q_INVOKABLE bool resizeImage(int width, int height, bool smooth = true);
    // Pad: centres the working copy on a new width x height canvas and fills the remaining
    // pixels with the given colour (transparent when asked). The canvas may not be smaller
    // than the current image. Annotations shift by the centring offset, one history step.
    Q_INVOKABLE bool padToCanvas(int width, int height, const QColor& fillColor);
    // Largest edge this controller will resample or pad to, and the smallest; exposed so the
    // dialogs can clamp their inputs against the same rule the controller enforces.
    [[nodiscard]] static int maximumImageEdge() noexcept;
    [[nodiscard]] static int minimumImageEdge() noexcept;
    // Brush. One stroke is one undo step; the stroke is painted live into the working copy
    // and committed with a dirty-rect patch, so history never stores a full image per
    // stroke. Points are image pixels: a zoomed or panned viewport cannot drift them.
    // Opacity is 0..1 and width is in image pixels.
    Q_INVOKABLE bool beginStroke(const QColor& color, int width, qreal opacity);
    Q_INVOKABLE bool strokeTo(int x, int y);
    Q_INVOKABLE bool endStroke();
    [[nodiscard]] bool strokeActive() const noexcept;
    // Mosaic: pixelates an image-pixel rect into opaque blocks of the given size.
    Q_INVOKABLE bool mosaicImageRect(int x, int y, int width, int height, int blockSize);
    // Fill / clear an image-pixel rect: an opaque colour block (the review's preferred way
    // to mask sensitive content) or transparent pixels. Both are undoable pixel edits.
    Q_INVOKABLE bool fillImageRect(int x, int y, int width, int height, const QColor& color);
    Q_INVOKABLE bool clearImageRect(int x, int y, int width, int height);
    // Annotations live above the pixel edits as a flat, bounded list — deliberately not a
    // layer panel. They are rendered into the displayed and saved image but never into the
    // live review's comparison metrics or difference pipeline. An explicit edit-comparison
    // snapshot includes annotations as flattened pixels. Geometry is in image pixels.
    Q_INVOKABLE bool
    addArrow(int fromX, int fromY, int toX, int toY, const QColor& color, int width);
    Q_INVOKABLE bool
    addRectangle(int fromX, int fromY, int toX, int toY, const QColor& color, int width);
    Q_INVOKABLE bool addText(int x, int y, const QString& text, const QColor& color, int pixelSize);
    Q_INVOKABLE bool selectAnnotationAt(int x, int y);
    // Drag gesture: the live preview never touches the history — one gesture commits one
    // move step on release.
    Q_INVOKABLE bool beginAnnotationDrag(int x, int y);
    Q_INVOKABLE bool dragAnnotationTo(int x, int y);
    Q_INVOKABLE bool endAnnotationDrag();
    Q_INVOKABLE bool moveSelectedAnnotation(int deltaX, int deltaY);
    Q_INVOKABLE bool deleteSelectedAnnotation();
    // IMG-09: read back one annotation's text so the editor can open it, and rewrite it in
    // place as an undoable step. A text annotation used to be write-once: a typo meant
    // deleting it and typing the whole label again, so a label was never refined. Out-of-range
    // indices and non-text annotations return an empty string / false rather than guessing.
    Q_INVOKABLE QString annotationTextAt(int index) const;
    Q_INVOKABLE bool updateAnnotationText(int index, const QString& text);
    Q_INVOKABLE void clearAnnotations();
    Q_INVOKABLE bool undo();
    Q_INVOKABLE bool redo();
    // Cache-busting URL of the working copy for the dvs-edit image provider.
    [[nodiscard]] QString editedImageUrl() const;
    // Writes the working copy as a new file. PNG keeps transparency; JPEG cannot, so a
    // JPEG target with alpha present requires flattenAlpha plus an opaque background.
    // Writing to the session's own source file is refused: edits are saved as a copy.
    // jpegQuality is the JPEG quality (0-100, clamped) and is ignored for PNG; the default
    // is kDefaultJpegQuality, which the save dialog shows explicitly - a compression tool
    // must never pick a quality the user cannot see (IMG-03).
    Q_INVOKABLE bool saveCopy(const QUrl& target,
                              bool flattenAlpha,
                              const QColor& background,
                              int jpegQuality = kDefaultJpegQuality);
    // Composites the working copy onto an opaque background (JPEG has no alpha). Exposed
    // because the background rule must hold even when this build cannot encode JPEG.
    [[nodiscard]] static QImage flattenOntoBackground(const QImage& image,
                                                      const QColor& background);
    // Whether this build can encode JPEG at all (the Qt JPEG plugin is optional).
    [[nodiscard]] static bool jpegEncodingAvailable();
    // Bounded history depth (default 8). Exposed for tests.
    void setHistoryLimit(int steps);
    [[nodiscard]] int historyLimit() const noexcept;
    // Byte budget for the retained history (default 256 MiB, matching the decoded-frame
    // cache ceiling). Crop, resize and pad keep a whole pre-step buffer, so a byte cap is
    // what actually bounds memory on a large image. A single step is always kept, so the
    // budget can never make history unusable; exposed mainly for tests.
    void setHistoryByteBudget(qint64 bytes);
    [[nodiscard]] qint64 historyByteBudget() const noexcept;
    [[nodiscard]] int annotationCount() const noexcept;
    [[nodiscard]] int selectedAnnotation() const noexcept;

    // Provider and test access to the current buffers.
    [[nodiscard]] QImage editedImage() const;
    [[nodiscard]] QImage sourceImage() const;

    // Optional SAM 2.1 AI smart segmentation
    [[nodiscard]] bool smartSegmentAvailable() const noexcept;
    [[nodiscard]] QString smartSegmentStatus() const;
    [[nodiscard]] bool smartSegmentBusy() const;
    Q_INVOKABLE bool probeSmartSegment(const QString& explicitDir = QString());
    Q_INVOKABLE bool smartSegmentRect(int x, int y, int width, int height, bool tightCrop = true);
    // Same segmentation, but the inference runs on the global thread pool and the result is
    // applied back on the GUI thread. Returns false without starting when the session or the
    // selection is invalid, or while a previous request is still running; smartSegmentFinished
    // reports whether a mask was applied (false covers both errors and discarded stale results).
    Q_INVOKABLE bool
    requestSmartSegmentRect(int x, int y, int width, int height, bool tightCrop = true);
    // Test seam: substitutes mask inference so the post-processing can be exercised without
    // the ONNX models. Production never sets it. The producer receives the image actually fed
    // to the encoder (a crop on the small-target path) and the prompt box in that image's
    // coordinates, and must return a same-size mask.
    void
    setSmartMaskProducerForTesting(std::function<QImage(const QImage&, const QRect&)> producer);

signals:
    void stateChanged();
    void imageChanged();
    void historyChanged();
    void annotationsChanged();
    void statusChanged();
    void smartSegmentStateChanged();
    // Emitted on the GUI thread once an asynchronous request has been applied or discarded.
    void smartSegmentFinished(bool applied);

private:
    class Impl;

    void setStatus(QString text);

    // Blocking half of a segmentation: the producer or the encoder/decoder pair only. The
    // prompt geometry and both images arrive as values, so the worker never reads impl_ state
    // except through smartSegmentMutex_. Returns a null image when inference fails and leaves
    // the specific failure text in smartMaskFailureStatus_ for the caller's status line.
    QImage computeSmartMask(const QImage& working,
                            const QImage& inferenceImage,
                            const QRect& prompt,
                            const QRect& bounded,
                            bool cropped,
                            bool hasProducer);
    // Consumes the encode-failure text recorded by computeSmartMask. Empty means the mask was
    // null for a producer/decoder reason, so the caller uses its generic message.
    QString takeSmartMaskFailureStatus();

    // Set for the duration of a segmentation, synchronous or asynchronous.
    bool smartSegmentBusy_ = false;
    // Identity of the in-flight asynchronous request. A completion whose token no longer
    // matches belongs to a session that has since been replaced.
    quint64 smartSegmentJobToken_ = 0;
    // Serialises inference: the segmenter and its embedding cache are single-instance state, so
    // two inferences must never touch them at once. Also protects the failure text below.
    QMutex smartSegmentMutex_;
    QString smartMaskFailureStatus_;

    std::unique_ptr<Impl> impl_;
};

} // namespace dvs::ui
